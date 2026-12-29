#include <atomic>
#include <future>

#include <tinytest.hpp>
#undef group

#include <graphics/tango.h>
#include <gUIkits/tango/transcript_window.h>
#include <gUIkits/tango/transcript_height_index.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/components/divider_widget.h>
#include <gUIkits/components/markdown_widget.h>
#include <gUIkits/stream_scroll_follow.h>
#include <tui.h>
#include <tui_transcript.h>
#include "tui_async_wait_internal.h"
#include "tui_app_internal.h"
#include "tui_terminal_internal.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <cstdlib>
#include <new>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

constexpr uint64_t kMessageId = 42u;
// Namespace scope avoids MSVC C++17 lambda capture of an array extent.
constexpr std::size_t kLongSessionMaxChunk = 64u;
#ifdef _WIN32
constexpr intptr_t kNoInputHandle = 0;
#else
constexpr intptr_t kNoInputHandle = -1;
#endif

bool submit_message(tui_async_queue_t* queue, uint64_t message_id,
                    uint32_t type, uint64_t generation,
                    std::string_view chunk) {
    constexpr std::size_t kMaxChunk = 32u;
    if (chunk.size() > kMaxChunk) return false;
    std::array<unsigned char, sizeof(tui_stream_packet_header_t) + kMaxChunk>
        packet{};
    const tui_stream_packet_header_t header{message_id};
    std::memcpy(packet.data(), &header, sizeof(header));
    if (!chunk.empty())
        std::memcpy(packet.data() + sizeof(header), chunk.data(), chunk.size());
    return tui_async_queue_post(queue, type, generation, packet.data(),
             sizeof(header) + chunk.size(), nullptr) == TUI_ASYNC_OK;
}

bool submit(tui_async_queue_t* queue, uint32_t type, uint64_t generation,
            std::string_view chunk) {
    return submit_message(queue, kMessageId, type, generation, chunk);
}

bool contains_visible_cells(const tui_buffer_t* buffer,
                            uint32_t left = 'A', uint32_t right = 'B') {
    for (int y = 0; y < buffer->height; ++y) {
        for (int x = 0; x + 3 < buffer->width; ++x) {
            const auto* a = tui_buffer_at_const(buffer, x, y);
            const auto* cjk = tui_buffer_at_const(buffer, x + 1, y);
            const auto* second = tui_buffer_at_const(buffer, x + 2, y);
            const auto* b = tui_buffer_at_const(buffer, x + 3, y);
            if (a && cjk && second && b &&
                a->ch == left && cjk->ch == 0x4e2du &&
                cjk->span == TUI_CELL_SPAN_WIDE &&
                second->span == TUI_CELL_SPAN_CONTINUATION &&
                b->ch == right) return true;
        }
    }
    return false;
}


struct gUIkitsOwner {
    tui_stream_t* stream = nullptr;
    gUIkits::MarkdownWidget* markdown = nullptr;
    gUIkits::Box* box = nullptr;
    gUIkits::Element* host = nullptr;
    std::size_t views = 0u;
    std::size_t chunks = 0u;
    bool ended = false;
    bool ok = true;
};
bool keyboard_noop(int, void*) { return true; }
int input_noop(const tui_event_t*) { return -1; }
void view_noop(const void*, tui_buffer_t*) {}
bool mock_terminal_write(tui_terminal_t*, const char*, size_t) {
    return true;
}
void owner_guikits_view(const void* context, tui_buffer_t* back) {
    auto* owner = const_cast<gUIkitsOwner*>(
        static_cast<const gUIkitsOwner*>(context));
    if (!owner || !back || !owner->box || !owner->host ||
        !owner->markdown) {
        if (owner) owner->ok = false;
        return;
    }
    ++owner->views;
    owner->markdown->update(0.0f, *owner->host);
    owner->box->invalidate();
    owner->box->update();
}
bool owner_async_update(const tui_async_event_t* event,
                        const void* payload, void* context) {
    auto* owner = static_cast<gUIkitsOwner*>(context);
    const auto status = tui_stream_apply(owner->stream, event, payload);
    if (status == TUI_STREAM_STALE) return true;
    if (status != TUI_STREAM_OK) {
        owner->ok = false;
        return false;
    }
    if (event->type == TUI_STREAM_BEGIN) {
        owner->ended = false;
        owner->markdown->set_markdown("");
    } else if (event->type == TUI_STREAM_CHUNK) {
        const auto prefix = sizeof(tui_stream_packet_header_t);
        if (event->payload_size < prefix) {
            owner->ok = false;
            return false;
        }
        const auto delta = std::string_view(
            static_cast<const char*>(payload) + prefix,
            event->payload_size - prefix);
        if (owner->markdown->append_markdown(delta) !=
            gUIkits::MarkdownAppendStatus::Appended) {
            owner->ok = false;
            return false;
        }
        ++owner->chunks;
    } else if (event->type == TUI_STREAM_END) {
        owner->ended = true;
    }
    return true;
}

struct MultiStreamSlot {
    uint64_t message_id = 0u;
    gUIkits::Element* host = nullptr;       // borrowed from Box, stable ID
    gUIkits::MarkdownWidget* markdown = nullptr;
    bool dirty = false;
};

struct MultiStreamOwner {
    tui_transcript_t* transcript = nullptr; // owner-only C11 registry
    std::array<MultiStreamSlot, 2u> slots{};
    gUIkits::Box* box = nullptr;
    gUIkits::Element* viewport = nullptr;
    std::size_t views = 0u;
    std::size_t accepted = 0u;
    std::size_t stale = 0u;
    std::size_t unknown = 0u;
    bool ok = true;
};

bool multi_stream_update(const tui_async_event_t* event,
                         const void* payload, void* context) {
    auto* owner = static_cast<MultiStreamOwner*>(context);
    if (!owner || !owner->transcript || !event || !payload ||
        event->payload_size < sizeof(tui_stream_packet_header_t)) {
        if (owner) owner->ok = false;
        return false;
    }

    // C11 registry validates message identity, generation, ordering, bytes
    // and terminal states. The C++ owner adapts only accepted UI deltas.
    const auto result = tui_transcript_apply(
        owner->transcript, event, payload, nullptr);
    if (result == TUI_TRANSCRIPT_STALE) {
        ++owner->stale;
        return true;
    }
    if (result == TUI_TRANSCRIPT_UNKNOWN) {
        ++owner->unknown;
        return true;
    }
    if (result != TUI_TRANSCRIPT_OK) {
        owner->ok = false;
        return false;
    }
    ++owner->accepted;
    tui_stream_packet_header_t header{};
    std::memcpy(&header, payload, sizeof(header));
    for (auto& slot : owner->slots) {
        if (slot.message_id != header.message_id) continue;
        if (event->type == TUI_STREAM_BEGIN) {
            slot.markdown->set_markdown("");
            slot.dirty = true;
        } else if (event->type == TUI_STREAM_CHUNK) {
            const auto prefix = sizeof(tui_stream_packet_header_t);
            const auto delta = std::string_view(
                static_cast<const char*>(payload) + prefix,
                event->payload_size - prefix);
            if (slot.markdown->append_markdown(delta) !=
                gUIkits::MarkdownAppendStatus::Appended) {
                owner->ok = false;
                return false;
            }
            slot.dirty = true;
        }
        return true;
    }
    owner->ok = false; // model ID without any widget mapping
    return false;
}

void multi_stream_view(const void* context, tui_buffer_t*) {
    auto* owner = const_cast<MultiStreamOwner*>(
        static_cast<const MultiStreamOwner*>(context));
    if (!owner || !owner->box || !owner->viewport) return;
    const auto follow = gUIkits::StreamScrollFollow::before_content_update(
        *owner->viewport);
    for (auto& slot : owner->slots) {
        if (!slot.dirty) continue;
        slot.markdown->update(0.0f, *slot.host);
        slot.dirty = false;
    }
    owner->box->invalidate();
    owner->box->update();
    (void)follow.apply(*owner->viewport);
    ++owner->views;
}

} // namespace

spec("gUIkits decorative paths use the Tango capability profile") {
    it("renders a divider label on the actual cell buffer without path support") {
        std::unique_ptr<tui_buffer_t, decltype(&tui_buffer_destroy)> buffer(
            tui_buffer_create(40, 8), &tui_buffer_destroy);
        check(buffer != nullptr);
        auto renderer = gUIkits::graphics::tango::create_buffer_renderer(buffer.get());
        check(renderer != nullptr);
        check_false(renderer->capabilities().path_drawing);

        gUIkits::Box box(renderer.get());
        auto* divider = box.create_widget<gUIkits::DividerWidget>("divider", "divider");
        auto* widget = static_cast<gUIkits::DividerWidget*>(divider->widget);
        widget->set_label("A\xE4\xB8\xAD" "B");
        box.set_root(divider);
        box.set_viewport(320, 128);
        box.load_style_layer(([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("divider")}).set({
              {"width", "320px"},
              {"height", "64px"},
              {"color", "white"},
          });
          return layer;
        }()));
        box.update();

        check(contains_visible_cells(buffer.get()));
    }
}

spec("Tango text layout") {
    it("draws flags, skin tones and joined emoji in complete terminal cells") {
        std::unique_ptr<tui_buffer_t, decltype(&tui_buffer_destroy)> buffer(
            tui_buffer_create(12, 2), &tui_buffer_destroy);
        check(buffer != nullptr);
        if (!buffer) return;
        auto renderer = gUIkits::graphics::tango::create_buffer_renderer(buffer.get());
        const std::string text = u8"🇸🇬👍🏽👩🏽‍💻";
        gUIkits::graphics::TextMetrics metrics{};
        check(renderer->measure_text(text, "", 16, false, metrics));
        check_equal(metrics.width, 6.0f * gUIkits::graphics::tango::cell_width);
        renderer->begin_frame(96, 32, 1);
        renderer->draw_text(text + "X", 0, 0, "", 16, false, {1, 1, 1, 1});
        renderer->end_frame();
        for (int x : {0, 2, 4}) {
            check(tui_buffer_at_const(buffer.get(), x, 0)->span == TUI_CELL_SPAN_WIDE);
            check(tui_buffer_at_const(buffer.get(), x+1, 0)->span == TUI_CELL_SPAN_CONTINUATION);
        }
        check_equal(tui_buffer_at_const(buffer.get(), 6, 0)->ch, uint32_t{'X'});
    }

    it("keeps text backgrounds and bold weight across a terminal panel") {
        using gUIkits::graphics::Color;
        using gUIkits::graphics::Paint;
        std::unique_ptr<tui_buffer_t, decltype(&tui_buffer_destroy)> buffer(
            tui_buffer_create(8, 3), &tui_buffer_destroy);
        check(buffer != nullptr);
        auto renderer = gUIkits::graphics::tango::create_buffer_renderer(buffer.get());
        renderer->begin_frame(64, 48, 1);
        renderer->clear(Color::Blue);
        renderer->draw_rect(16, 16, 16, 16, 0, Paint::solid(Color::Red), Paint::none(), 0);
        renderer->draw_text("A中B", 8, 16, "", 16, true, Color::White);

        const auto& label = *tui_buffer_at_const(buffer.get(), 1, 1);
        const auto& wide = *tui_buffer_at_const(buffer.get(), 2, 1);
        const auto& tail = *tui_buffer_at_const(buffer.get(), 3, 1);
        const auto& suffix = *tui_buffer_at_const(buffer.get(), 4, 1);
        check(label.ch == 'A' && (label.style & TUI_STYLE_BOLD) != 0);
        check(wide.ch == 0x4e2d && tail.span == TUI_CELL_SPAN_CONTINUATION);
        check(tui_color_eq(label.bg, TUI_COLOR(0, 0, 255)));
        check(tui_color_eq(wide.bg, TUI_COLOR(255, 0, 0)) && tui_color_eq(wide.bg, tail.bg));
        check(suffix.ch == 'B' && tui_color_eq(suffix.bg, label.bg));

        renderer->draw_text("Label", 8, 32, "", 16, false, Color::White);
        check(tui_color_eq(tui_buffer_at_const(buffer.get(), 1, 2)->bg, label.bg));
    }

    it("uses rounded box glyphs and clips the original border") {
        using gUIkits::graphics::Color;
        using gUIkits::graphics::Paint;
        std::unique_ptr<tui_buffer_t, decltype(&tui_buffer_destroy)> buffer(
            tui_buffer_create(8, 4), &tui_buffer_destroy);
        check(buffer != nullptr);
        auto renderer = gUIkits::graphics::tango::create_buffer_renderer(buffer.get());
        renderer->begin_frame(64, 64, 1);
        renderer->clear(Color::Blue);
        renderer->clip_rect(16, 0, 48, 64);
        renderer->draw_rect(8, 0, 48, 64, 8, Paint::none(), Paint::solid(Color::White), 1);

        const auto& top = *tui_buffer_at_const(buffer.get(), 2, 0);
        check(top.ch == 0x2500 && tui_color_eq(top.bg, TUI_COLOR(0, 0, 255)));
        check(tui_buffer_at_const(buffer.get(), 1, 0)->ch == ' ');
        check(tui_buffer_at_const(buffer.get(), 6, 0)->ch == 0x256e);
        check(tui_buffer_at_const(buffer.get(), 6, 3)->ch == 0x256f);
    }

    it("measures glyph advances in the same cells it draws") {
        std::unique_ptr<tui_buffer_t, decltype(&tui_buffer_destroy)> buffer(
            tui_buffer_create(10, 2), &tui_buffer_destroy);
        check(buffer != nullptr);
        auto renderer = gUIkits::graphics::tango::create_buffer_renderer(buffer.get());
        const std::string text = "Ae\xCC\x81\xE4\xB8\xAD";
        gUIkits::graphics::TextMetrics metrics{};
        check(renderer->measure_text(text, "", 16, false, metrics));
        check_equal(metrics.width, 4.0f * gUIkits::graphics::tango::cell_width);
        check_equal(metrics.height, 1.0f * gUIkits::graphics::tango::cell_height);

        renderer->begin_frame(80, 32, 1);
        renderer->draw_text(text, 0, 0, "", 16, false, {1, 1, 1, 1});
        renderer->draw_text("B", metrics.width, 0, "", 16, false, {1, 1, 1, 1});
        renderer->end_frame();
        check_equal(tui_buffer_at_const(buffer.get(), 1, 0)->ch, uint32_t{'e'});
        check_equal(tui_buffer_at_const(buffer.get(), 2, 0)->ch, uint32_t{0x4e2d});
        check_equal(tui_buffer_at_const(buffer.get(), 4, 0)->ch, uint32_t{'B'});
        check_false(renderer->measure_text("\x80", "", 16, false, metrics));
    }
}

spec("gUIkits MarkdownWidget through Tango async transport and cell renderer") {
    it("clips scrolling TUI text before writing header/footer cells") {
        std::unique_ptr<tui_buffer_t, decltype(&tui_buffer_destroy)> buffer(
            tui_buffer_create(14, 8), &tui_buffer_destroy);
        check(buffer != nullptr);
        if (!buffer) return;
        auto renderer = gUIkits::graphics::tango::create_buffer_renderer(buffer.get());
        check(renderer != nullptr);
        if (!renderer) return;

        const gUIkits::graphics::Color color(1.0f, 1.0f, 1.0f);
        const auto draw = [&](const std::string& str, int col, int row) {
            renderer->draw_text(str, static_cast<float>(col * 8),
                static_cast<float>(row * 16), "", 14.0f, false, color);
        };
        const auto character = [&](int col, int row) -> uint32_t {
            return tui_buffer_at_const(buffer.get(), col, row)->ch;
        };
        renderer->begin_frame(14.0f * 8.0f, 8.0f * 16.0f, 1.0f);
        draw("HEADER", 0, 0);
        draw("FOOTER", 0, 7);

        // Transcript content scrolls under the fixed header/footer, but the
        // renderer must honor the actual clip after translations.
        renderer->save();
        renderer->clip_rect(0.0f, 2.0f * 16.0f, 14.0f * 8.0f,
                            4.0f * 16.0f);
        draw("OUTSIDE_TOP", 0, 0);
        draw("OUTSIDE_BOTTOM", 0, 7);
        draw("OUTSIDE_NEGATIVE", 0, -1);
        draw("VISIBLE", 0, 2);
        renderer->restore();

        check(character(0, 0) == 'H');
        check(character(5, 0) == 'R');
        check(character(0, 7) == 'F');
        check(character(5, 7) == 'R');
        check(character(0, 1) == ' ');
        check(character(0, 6) == ' ');
        check(character(0, 2) == 'V');

        // A horizontal clip must never publish half of a wide CJK
        // grapheme, nor draw any glyph in the preceding cell.
        renderer->save();
        renderer->clip_rect(2.0f * 8.0f, 3.0f * 16.0f,
                            5.0f * 8.0f, 3.0f * 16.0f);
        draw("A中BCDE", 0, 3);
        draw("A中B", 4, 4);
        draw("A中", 5, 5);
        renderer->restore();
        renderer->end_frame();

        check(character(0, 3) == ' ');
        check(character(1, 3) == ' ');
        check(character(2, 3) == ' ');
        check(character(3, 3) == 'B');
        check(character(6, 3) == 'E');
        check(character(4, 4) == 'A');
        const auto* wide = tui_buffer_at_const(buffer.get(), 5, 4);
        const auto* continuation = tui_buffer_at_const(buffer.get(), 6, 4);
        check(wide->ch == 0x4e2du && wide->span == TUI_CELL_SPAN_WIDE);
        check(continuation->span == TUI_CELL_SPAN_CONTINUATION);
        check(character(7, 4) == ' ');
        check(character(5, 5) == 'A');
        check(character(6, 5) == ' '); // wide glyph straddles right clip
        check(character(0, 0) == 'H' && character(0, 7) == 'F');
    }

    it("consumes a worker-produced UTF-8 stream on one owner and draws real cells") {
        std::unique_ptr<tui_buffer_t, decltype(&tui_buffer_destroy)> buffer(
            tui_buffer_create(80, 24), &tui_buffer_destroy);
        check(buffer != nullptr);
        if (!buffer) return;

        auto renderer = gUIkits::graphics::tango::create_buffer_renderer(buffer.get());
        check(renderer != nullptr);
        check(gUIkits::graphics::tango::create_buffer_renderer(nullptr) == nullptr);
        if (!renderer) return;

        gUIkits::Box box(renderer.get());
        box.set_viewport(80.0f * 8.0f, 24.0f * 16.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("root")}).set({
              {"display", "flex"},
              {"flex-direction", "column"},
              {"width", "100%"},
              {"height", "100%"},
          });
          layer.rule({id("stream-output")}).set("width", "100%");
          return layer;
        }())
        );
        auto* root = box.create("div", "root");
        auto* host = box.create_widget<gUIkits::MarkdownWidget>(
            "div", "stream-output", "");
        check(root != nullptr && host != nullptr && host->widget != nullptr);
        if (!root || !host || !host->widget) return;
        root->append(host);
        box.set_root(root);
        auto* widget = static_cast<gUIkits::MarkdownWidget*>(host->widget);

        tui_stream_t* stream = tui_stream_create(kMessageId, 512u, 32u);
        check(stream != nullptr);
        if (!stream) return;
        gUIkitsOwner owner{stream, widget};
        tui_app_t* app = tui_app_create(
            &owner, keyboard_noop, view_noop, input_noop);
        check(app != nullptr);
        if (!app) {
            (void)tui_stream_destroy(stream);
            return;
        }
        check(tui_app_set_async_update(app, owner_async_update));
        tui_async_queue_t* queue = tui_app_async_queue(app);
        check(queue != nullptr && tui_async_queue_is_owner(queue));
        if (!queue) {
            tui_app_destroy(app);
            (void)tui_stream_destroy(stream);
            return;
        }

        bool producer_ok = false;
        std::thread worker([&] {
            // The UI model and widget are never touched from this producer.
            // Schedule real cross-thread publication after the owner begins
            // waiting on the POSIX wake pipe or Windows waitable event.
            std::this_thread::sleep_for(std::chrono::milliseconds(12));
            const char cjk[] = "中";
            producer_ok = submit(queue, TUI_STREAM_BEGIN, 1u, {}) &&
                submit(queue, TUI_STREAM_CHUNK, 1u, "A") &&
                submit(queue, TUI_STREAM_CHUNK, 1u,
                       std::string_view(cjk, 1u)) &&
                submit(queue, TUI_STREAM_CHUNK, 1u,
                       std::string_view(cjk + 1u, 2u)) &&
                submit(queue, TUI_STREAM_CHUNK, 1u, "B") &&
                submit(queue, TUI_STREAM_END, 1u, {});
        });
        // Start empty: only the queue's kernel wake endpoint can unblock
        // this owner wait; no busy polling, synthetic wake, or test condition
        // variable is involved. The queue checks the predicate under its
        // publication lock just before sleeping (post-before-wait is safe).
        const auto wake_result = tui_async_wait_io(
            queue, kNoInputHandle, 1000);
        worker.join();
        check(producer_ok);
        check(wake_result == TUI_ASYNC_WAIT_MESSAGE);

        // Use the production Tango app's owner-affine message dispatch,
        // not a test-owned queue-draining implementation. One owner turn
        // consumes the full burst, then gUIkits lays out/renders once.
        check(tui_app_pump_messages(app, 32u) == 6u);
        check(owner.ok && owner.ended && owner.chunks == 4u);

        std::size_t text_size = 0u;
        const char* text = tui_stream_text(stream, &text_size);
        check(text != nullptr);
        if (text) check(std::string(text, text_size) == "A中B");
        check(widget->markdown() == "A中B");

        // One gUIkits owner update for the entire producer burst. The real
        // MarkdownWidget publishes its C11 RichDoc-backed Element projection.
        widget->update(0.0f, *host);
        check(host->child_count() == 1u);
        if (host->child_count() == 1u) {
            const auto* p = host->child_at(0u);
            check(p->has_class(gUIkits::graphics::Symbol("md-p")));
            check(p->text() == "A中B");
        }

        box.invalidate();
        box.update();
        // The real gUIkits RenderManager → tango_renderer → Tango cell
        // buffer must preserve the CJK wide-cell continuation.
        check(contains_visible_cells(buffer.get()));

        // Resize must use the same gUIkits layout pipeline and native Tango
        // renderer without recreating the message or its C11 projection.
        tui_buffer_resize(buffer.get(), 48, 16);
        check(buffer->width == 48 && buffer->height == 16);
        box.set_viewport(48.0f * 8.0f, 16.0f * 16.0f);
        box.invalidate();
        box.update();
        check(contains_visible_cells(buffer.get()));
        check(widget->markdown() == "A中B");

        // After terminal state, late data must not modify either consumer.
        const char late[] = "late";
        std::array<unsigned char, sizeof(tui_stream_packet_header_t)+4u> stale{};
        const tui_stream_packet_header_t header{kMessageId};
        std::memcpy(stale.data(), &header, sizeof(header));
        std::memcpy(stale.data()+sizeof(header), late, 4u);
        tui_stream_snapshot_t stream_snapshot{};
        check(tui_stream_get_snapshot(stream, &stream_snapshot) ==
              TUI_STREAM_OK);
        const tui_async_event_t old_chunk{
            TUI_STREAM_CHUNK, 1u, stream_snapshot.last_sequence + 1u,
            stale.size()};
        check(tui_stream_apply(stream, &old_chunk, stale.data()) ==
              TUI_STREAM_STALE);
        check(widget->markdown() == "A中B");

        tui_app_destroy(app);
        check(tui_stream_destroy(stream) == TUI_STREAM_OK);
    }

    it("runs real Tango wake, owner dispatch and gUIkits draw as one UI turn") {
        // No physical console: Tango's real terminal buffers and failure-
        // atomic terminal diff operate through a test-only output sink.
        std::unique_ptr<tui_stream_t, decltype(&tui_stream_destroy)> stream(
            tui_stream_create(kMessageId, 512u, 32u), &tui_stream_destroy);
        check(stream != nullptr);
        if (!stream) return;
        gUIkitsOwner owner{};
        owner.stream = stream.get();
        std::unique_ptr<tui_app_t, decltype(&tui_app_destroy)> app(
            tui_app_create(&owner, keyboard_noop, owner_guikits_view,
                           input_noop), &tui_app_destroy);
        check(app != nullptr);
        if (!app) return;
        auto* terminal = tui_app_terminal(app.get());
        terminal->width = 80;
        terminal->height = 24;
        terminal->front = tui_buffer_create(80, 24);
        terminal->back = tui_buffer_create(80, 24);
        check(terminal->front && terminal->back);
        if (!terminal->front || !terminal->back) return;
        terminal->initialized = true;
        terminal->color_mode = TUI_COLOR_TRUECOLOR;
        terminal->write_output = mock_terminal_write;

        auto renderer = gUIkits::graphics::tango::create_renderer(terminal);
        check(renderer != nullptr);
        if (!renderer) {
            terminal->initialized = false;
            return;
        }
        gUIkits::Box box(renderer.get());
        owner.box = &box;
        box.set_viewport(80.0f * 8.0f, 24.0f * 16.0f);
        box.load_style_layer(([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("root")}).set({
              {"width", "100%"},
              {"height", "100%"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({id("stream-output")}).set("width", "100%");
          return layer;
        }()));
        auto* root = box.create("div", "root");
        auto* host = box.create_widget<gUIkits::MarkdownWidget>(
            "div", "stream-output", "");
        check(root && host && host->widget);
        if (!root || !host || !host->widget) {
            terminal->initialized = false;
            return;
        }
        root->append(host);
        box.set_root(root);
        owner.host = host;
        owner.markdown =
            static_cast<gUIkits::MarkdownWidget*>(host->widget);
        check(tui_app_set_async_update(app.get(), owner_async_update));
        auto* queue = tui_app_async_queue(app.get());
        check(queue != nullptr);
        if (!queue) {
            terminal->initialized = false;
            return;
        }
        app->needs_redraw = false;

        bool posted = false;
        std::thread producer([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(12));
            posted = submit(queue, TUI_STREAM_BEGIN, 1u, {}) &&
                submit(queue, TUI_STREAM_CHUNK, 1u, "A") &&
                submit(queue, TUI_STREAM_CHUNK, 1u, "中") &&
                submit(queue, TUI_STREAM_CHUNK, 1u, "B") &&
                submit(queue, TUI_STREAM_END, 1u, {});
        });
        const auto wake = tui_async_wait_io(queue, kNoInputHandle, 1000);
        producer.join();
        check(posted && wake == TUI_ASYNC_WAIT_MESSAGE);
        check(tui_app_dispatch_once(app.get()));
        check(owner.ok && owner.ended && owner.chunks == 3u);
        check(owner.views == 1u);
        check(contains_visible_cells(terminal->front));
        check(!app->needs_redraw);

        // An idle owner turn must not rebuild/redraw on a periodic timer.
        check(tui_app_dispatch_once(app.get()));
        check(owner.views == 1u);
        // After the only burst has been drained the real wake must retire;
        // subsequent idle turns must not spin on a stale pipe byte/event.
        check(tui_async_wait_io(queue, kNoInputHandle, 0) ==
              TUI_ASYNC_WAIT_TIMEOUT);

        // Publication before entering the kernel wait uses the mailbox
        // predicate and is not lost. The same owner completes a second frame.
        check(submit(queue, TUI_STREAM_BEGIN, 2u, {}));
        check(submit(queue, TUI_STREAM_CHUNK, 2u, "C中D"));
        check(submit(queue, TUI_STREAM_END, 2u, {}));
        check(tui_async_wait_io(queue, kNoInputHandle, 0) ==
              TUI_ASYNC_WAIT_MESSAGE);
        check(tui_app_dispatch_once(app.get()));
        check(owner.ok && owner.ended && owner.views == 2u);
        check(owner.markdown->markdown() == "C中D");
        check(contains_visible_cells(terminal->front, 'C', 'D'));
        terminal->initialized = false; // Synthetic terminal: no OS restore
    }

    it("preserves user scroll-away and independent focus across Markdown updates") {
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 160.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("root")}).set({
              {"width", "320px"},
              {"height", "160px"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({id("scroll")}).set({
              {"width", "160px"},
              {"height", "64px"},
              {"overflow-y", "scroll"},
          });
          layer.rule({id("document")}).set({
              {"width", "160px"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({id("focus-target")}).set({
              {"width", "70px"},
              {"height", "20px"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "root");
        auto* scroll = box.create("div", "scroll");
        auto* doc = box.create_widget<gUIkits::MarkdownWidget>(
            "div", "document", "");
        auto* focus = box.create("button", "focus-target");
        check(root && scroll && doc && doc->widget && focus);
        if (!root || !scroll || !doc || !doc->widget || !focus) return;
        root->append(scroll);
        scroll->append(doc);
        root->append(focus);
        box.set_root(root);
        auto* widget = static_cast<gUIkits::MarkdownWidget*>(doc->widget);

        std::string initial;
        for (unsigned i = 0u; i < 40u; ++i)
            initial += "Paragraph content for scrolling\n\n";
        check(widget->append_markdown(initial) ==
              gUIkits::MarkdownAppendStatus::Appended);
        widget->update(0.0f, *doc);
        box.update();
        check(scroll->can_scroll_y());
        check(scroll->max_scroll_y() > 40.0f);
        if (!scroll->can_scroll_y() || scroll->max_scroll_y() <= 40.0f)
            return;

        // A user who moved away from the tail must not be forced back by
        // an unrelated content append, layout invalidation or resize.
        // Produce a real native SGR mouse-wheel event on POSIX (the same
        // private Tango decoder used by live terminal polling), then deliver
        // the normalized input through gUIkits's retained event router.
#ifndef _WIN32
        std::unique_ptr<tui_terminal_t, decltype(&tui_terminal_destroy)> native(
            tui_terminal_create(), &tui_terminal_destroy);
        check(native != nullptr);
        if (!native) return;
        native->mouse_enabled = true;
        const char wheel_sequence[] = "\x1b[<65;3;3M";
        tui_event_t native_wheel{};
        check(tui_terminal_input_push(native.get(), wheel_sequence,
                                      sizeof(wheel_sequence) - 1u));
        const bool decoded = tui_terminal_input_next(native.get(), &native_wheel);
        check(decoded);
        check(native_wheel.type == TUI_EVENT_MOUSE_PRESS);
        check(native_wheel.key == TUI_KEY_MOUSE_WHEEL_DOWN);
        if (!decoded || native_wheel.key != TUI_KEY_MOUSE_WHEEL_DOWN) return;
        const float mx = (static_cast<float>(native_wheel.x) + 0.5f) * 8.0f;
        const float my = (static_cast<float>(native_wheel.y) + 0.5f) * 16.0f;
#else
        // The Windows console RECORD decoder is exercised in Tango Native;
        // here the cross-platform gUIkits test uses its equivalent event.
        const float mx = 20.0f, my = 40.0f;
#endif
        auto wheel = gUIkits::Event::mouse_wheel(mx, my, 0.0f, -1.0f);
        box.dispatch_event(wheel);
        check(scroll->scroll_y() > 0.0f);
        if (scroll->scroll_y() <= 0.0f) return;
        box.set_focus(focus);
        check(box.focused_element() == focus);
        const float before = scroll->scroll_y();
        check(widget->append_markdown("New streaming paragraph\n\n") ==
              gUIkits::MarkdownAppendStatus::Appended);
        widget->update(0.0f, *doc);
        box.invalidate();
        box.update();
        check(std::fabs(scroll->scroll_y() - before) < 0.01f);
        check(box.focused_element() == focus);
        box.set_viewport(280.0f, 150.0f);
        box.update();
        check(std::fabs(scroll->scroll_y() - before) < 0.01f);
        check(box.focused_element() == focus);
    }

    it("closes admission during a live producer and drains every accepted Markdown chunk") {
        gUIkits::Box box(nullptr);
        auto* root = box.create("div", "shutdown-root");
        auto* host = box.create_widget<gUIkits::MarkdownWidget>(
            "div", "shutdown-message", "");
        check(root && host && host->widget);
        if (!root || !host || !host->widget) return;
        root->append(host);
        box.set_root(root);
        auto* widget = static_cast<gUIkits::MarkdownWidget*>(host->widget);
        auto* stream = tui_stream_create(kMessageId, 512u, 32u);
        check(stream != nullptr);
        if (!stream) return;
        gUIkitsOwner owner{stream, widget};
        auto* app = tui_app_create(
            &owner, keyboard_noop, view_noop, input_noop);
        check(app != nullptr);
        if (!app) {
            check(tui_stream_destroy(stream) == TUI_STREAM_OK);
            return;
        }
        check(tui_app_set_async_update(app, owner_async_update));
        auto* queue = tui_app_async_queue(app);
        check(queue != nullptr);
        if (!queue) {
            tui_app_destroy(app);
            check(tui_stream_destroy(stream) == TUI_STREAM_OK);
            return;
        }
        check(submit(queue, TUI_STREAM_BEGIN, 9u, {}));

        std::promise<void> first_post;
        auto first_ready = first_post.get_future();
        std::atomic<std::size_t> accepted{0u};
        std::atomic<bool> shutdown_signaled{false};
        std::atomic<tui_async_status_t> late_status{
            TUI_ASYNC_INVALID_ARGUMENT};
        std::thread producer([&] {
            // Only copied queue payloads leave this worker. No Box/Element,
            // MarkdownWidget, or stream state is borrowed across threads.
            if (submit(queue, TUI_STREAM_CHUNK, 9u, "x"))
                accepted.fetch_add(1u, std::memory_order_relaxed);
            first_post.set_value();
            for (unsigned i = 0u; i < 80u; ++i) {
                if (!submit(queue, TUI_STREAM_CHUNK, 9u, "x")) break;
                accepted.fetch_add(1u, std::memory_order_relaxed);
            }
            while (!shutdown_signaled.load(std::memory_order_acquire))
                std::this_thread::yield();
            // Post-close admission must be explicit CLOSED, not silently
            // dropped or allowed to race owner destruction.
            std::array<unsigned char, sizeof(tui_stream_packet_header_t) + 1u>
                packet{};
            const tui_stream_packet_header_t header{kMessageId};
            std::memcpy(packet.data(), &header, sizeof(header));
            packet[sizeof(header)] = static_cast<unsigned char>('z');
            late_status.store(tui_async_queue_post(
                queue, TUI_STREAM_CHUNK, 9u, packet.data(), packet.size(),
                nullptr), std::memory_order_release);
        });
        const bool first_seen =
            first_ready.wait_for(std::chrono::seconds(2)) ==
            std::future_status::ready;
        check(first_seen);
        check(tui_async_queue_close(queue) == TUI_ASYNC_OK);
        shutdown_signaled.store(true, std::memory_order_release);
        producer.join();
        check(accepted.load() >= 1u);
        check(late_status.load(std::memory_order_acquire) == TUI_ASYNC_CLOSED);

        const auto expected = accepted.load(std::memory_order_relaxed);
        tui_async_queue_stats_t stats{};
        check(tui_async_queue_get_stats(queue, &stats) == TUI_ASYNC_OK);
        check(stats.closed && stats.queued == expected + 1u);
        check(stats.rejected_closed >= 1u);
        // The app owner must consume precisely the records admitted before
        // shutdown, then retire the queue only after worker join/quiescence.
        check(tui_app_pump_messages(app, 128u) == expected + 1u);
        check(owner.ok && owner.chunks == expected);
        check(widget->markdown() == std::string(expected, 'x'));
        widget->update(0.0f, *host);
        box.update();
        check(host->child_count() == 1u);
        if (host->child_count() == 1u)
            check(host->child_at(0u)->text() == std::string(expected, 'x'));
        check(tui_app_pump_messages(app, 128u) == 0u);
        check(tui_async_queue_get_stats(queue, &stats) == TUI_ASYNC_OK);
        check(stats.queued == 0u);
        tui_app_destroy(app);
        check(tui_stream_destroy(stream) == TUI_STREAM_OK);
    }

    it("keeps two interleaved message identities and user-tail intent isolated") {
        // One bounded Tango queue, exactly two application-owned streams and
        // two independent MarkdownWidget projections. No second parser/queue.
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 176.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("root")}).set({
              {"display", "flex"},
              {"flex-direction", "column"},
              {"width", "320px"},
              {"height", "176px"},
          });
          layer.rule({id("transcript")}).set({
              {"width", "180px"},
              {"height", "72px"},
              {"overflow-y", "scroll"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({
              {id("message41")},
              {id("message42")}
          }).set({
              {"width", "180px"},
              {"display", "flex"},
              {"flex-direction", "column"},
              {"flex-shrink", "0"},
          });
          layer.rule({id("other-focus")}).set({
              {"width", "70px"},
              {"height", "20px"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "root");
        auto* transcript = box.create("div", "transcript");
        auto* msg41 = box.create_widget<gUIkits::MarkdownWidget>(
            "div", "message41", "");
        auto* msg42 = box.create_widget<gUIkits::MarkdownWidget>(
            "div", "message42", "");
        auto* focus = box.create("button", "other-focus");
        check(root && transcript && msg41 && msg41->widget &&
              msg42 && msg42->widget && focus);
        if (!root || !transcript || !msg41 || !msg41->widget ||
            !msg42 || !msg42->widget || !focus) return;
        root->append(transcript);
        transcript->append(msg41);
        transcript->append(msg42);
        root->append(focus);
        box.set_root(root);
        box.update();
        const auto handle41 = box.handle_for(*msg41);
        const auto handle42 = box.handle_for(*msg42);

        tui_transcript_t* transcript_state = tui_transcript_create(
            2u, 4096u, 32u);
        check(transcript != nullptr);
        if (!transcript) return;
        uint64_t evicted = 999u;
        check(tui_transcript_open(transcript_state, 41u, &evicted) ==
              TUI_TRANSCRIPT_OK);
        check(evicted == 0u);
        check(tui_transcript_open(transcript_state, 42u, &evicted) ==
              TUI_TRANSCRIPT_OK);
        check(tui_transcript_count(transcript_state) == 2u);
        MultiStreamOwner owner{};
        owner.transcript = transcript_state;
        owner.box = &box;
        owner.viewport = transcript;
        owner.slots[0] = {
            41u, msg41,
            static_cast<gUIkits::MarkdownWidget*>(msg41->widget), false};
        owner.slots[1] = {
            42u, msg42,
            static_cast<gUIkits::MarkdownWidget*>(msg42->widget), false};
        auto* app = tui_app_create(&owner, keyboard_noop,
                                   multi_stream_view, input_noop);
        check(app != nullptr);
        if (!app) {
            check(tui_transcript_destroy(transcript_state) == TUI_TRANSCRIPT_OK);
            
            return;
        }
        auto* term = tui_app_terminal(app);
        term->width = 8;
        term->height = 2;
        term->front = tui_buffer_create(8, 2);
        term->back = tui_buffer_create(8, 2);
        check(term->front && term->back);
        if (!term->front || !term->back) {
            tui_app_destroy(app);
            check(tui_transcript_destroy(transcript_state) == TUI_TRANSCRIPT_OK);
            
            return;
        }
        term->initialized = true;
        term->color_mode = TUI_COLOR_TRUECOLOR;
        term->write_output = mock_terminal_write;
        check(tui_app_set_async_update(app, multi_stream_update));
        auto* queue = tui_app_async_queue(app);
        check(queue != nullptr);
        if (!queue) {
            term->initialized = false;
            tui_app_destroy(app);
            check(tui_transcript_destroy(transcript_state) == TUI_TRANSCRIPT_OK);
            
            return;
        }
        app->needs_redraw = false;

        check(submit_message(queue, 41u, TUI_STREAM_BEGIN, 1u, {}));
        check(submit_message(queue, 42u, TUI_STREAM_BEGIN, 1u, {}));
        std::string alpha, beta;
        for (unsigned i = 0u; i < 12u; ++i) {
            check(submit_message(queue, 41u, TUI_STREAM_CHUNK,
                                 1u, "alpha paragraph\n\n"));
            check(submit_message(queue, 42u, TUI_STREAM_CHUNK,
                                 1u, "beta paragraph\n\n"));
            alpha += "alpha paragraph\n\n";
            beta += "beta paragraph\n\n";
        }
        check(submit_message(queue, 41u, TUI_STREAM_END, 1u, {}));
        check(tui_app_dispatch_once(app));
        check(owner.ok && owner.views == 1u);
        check(owner.accepted == 27u);
        check(owner.slots[0].markdown->markdown() == alpha);
        check(owner.slots[1].markdown->markdown() == beta);
        check(transcript->can_scroll_y());
        check(transcript->max_scroll_y() > 20.0f);
        check(std::fabs(transcript->scroll_y() -
                        transcript->max_scroll_y()) <= 2.0f);
        check(box.resolve_handle(handle41) == msg41);
        check(box.resolve_handle(handle42) == msg42);
        if (!transcript->can_scroll_y() ||
            transcript->max_scroll_y() <= 20.0f) {
            term->initialized = false;
            tui_app_destroy(app);
            check(tui_transcript_destroy(transcript_state) == TUI_TRANSCRIPT_OK);
            
            return;
        }

        // A manual scroll-away and focus are durable application state, not
        // an instruction for the next message to force a tail-follow.
        check(transcript->set_scroll_offset(0.0f, 3.0f));
        const float away = transcript->scroll_y();
        box.set_focus(focus);
        check(box.focused_element() == focus);
        check(submit_message(queue, 41u, TUI_STREAM_CHUNK, 1u, "stale"));
        check(submit_message(queue, 42u, TUI_STREAM_CHUNK,
                             1u, "still active\n\n"));
        beta += "still active\n\n";
        check(submit_message(queue, 41u, TUI_STREAM_BEGIN, 2u, {}));
        check(submit_message(queue, 41u, TUI_STREAM_CHUNK,
                             2u, "fresh gen two\n\n"));
        check(submit_message(queue, 42u, TUI_STREAM_CANCEL, 1u, {}));
        check(submit_message(queue, 42u, TUI_STREAM_CHUNK, 1u, "late"));
        check(submit_message(queue, 41u, TUI_STREAM_END, 2u, {}));
        // Unknown IDs consume bounded queue admission, but no slots.
        check(submit_message(queue, 404u, TUI_STREAM_BEGIN, 1u, {}));
        check(tui_app_dispatch_once(app));
        check(owner.ok && owner.views == 2u);
        check(owner.stale == 2u && owner.unknown == 1u);
        check(owner.slots[0].markdown->markdown() == "fresh gen two\n\n");
        check(owner.slots[1].markdown->markdown() == beta);
        check(std::fabs(transcript->scroll_y() - away) <= 0.01f);
        check(box.focused_element() == focus);
        check(box.resolve_handle(handle41) == msg41);
        check(box.resolve_handle(handle42) == msg42);

        // The user explicitly returns to End. Only then may the next owner
        // publication follow new content at the bottom of the transcript.
        check(transcript->set_scroll_offset(
            transcript->scroll_x(), transcript->max_scroll_y()));
        const float previous_max = transcript->max_scroll_y();
        check(submit_message(queue, 42u, TUI_STREAM_BEGIN, 2u, {}));
        std::string gamma;
        for (unsigned i = 0u; i < 24u; ++i) {
            check(submit_message(queue, 42u, TUI_STREAM_CHUNK,
                                 2u, "gamma paragraph\n\n"));
            gamma += "gamma paragraph\n\n";
        }
        check(submit_message(queue, 42u, TUI_STREAM_END, 2u, {}));
        check(tui_app_dispatch_once(app));
        check(owner.ok && owner.views == 3u);
        check(owner.slots[1].markdown->markdown() == gamma);
        check(transcript->max_scroll_y() > previous_max);
        check(std::fabs(transcript->scroll_y() -
                        transcript->max_scroll_y()) <= 2.0f);
        check(box.focused_element() == focus);
        check(transcript->child_count() == 2u);
        check(box.resolve_handle(handle41) == msg41);
        check(box.resolve_handle(handle42) == msg42);

        // Both native stream snapshots are independently settled despite
        // sharing one global mailbox with interleaved sequence numbers.
        tui_transcript_message_t snap41{}, snap42{};
        check(tui_transcript_get(transcript_state, 41u, &snap41) ==
              TUI_TRANSCRIPT_OK);
        check(tui_transcript_get(transcript_state, 42u, &snap42) ==
              TUI_TRANSCRIPT_OK);
        check(snap41.message_id == 41u &&
              snap41.stream.generation == 2u &&
              snap41.stream.state == TUI_STREAM_DONE);
        check(snap42.message_id == 42u &&
              snap42.stream.generation == 2u &&
              snap42.stream.state == TUI_STREAM_DONE);
        tui_transcript_message_t visible[2]{};
        size_t visible_count = 99u;
        check(tui_transcript_window(transcript_state, 0u, 2u, visible, 2u,
                                    &visible_count) == TUI_TRANSCRIPT_OK);
        check(visible_count == 2u && visible[0].message_id == 41u &&
              visible[1].message_id == 42u);
        check(tui_async_queue_close(queue) == TUI_ASYNC_OK);
        term->initialized = false; // synthetic sink has no terminal mode
        tui_app_destroy(app);
        check(tui_transcript_destroy(transcript_state) == TUI_TRANSCRIPT_OK);
        
    }

    it("recycles bounded transcript slots while invalidating evicted UiHandles") {
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 160.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("root")}).set({
              {"display", "flex"},
              {"flex-direction", "column"},
              {"width", "320px"},
              {"height", "160px"},
          });
          layer.rule({id("window")}).set({
              {"display", "flex"},
              {"flex-direction", "column"},
              {"width", "180px"},
              {"height", "54px"},
              {"overflow-y", "scroll"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "180px"},
              {"flex-shrink", "0"},
          });
          layer.rule({id("focus")}).set({
              {"width", "80px"},
              {"height", "20px"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "root");
        auto* viewport = box.create("div", "window");
        auto* focus = box.create("button", "focus");
        check(root && viewport && focus);
        if (!root || !viewport || !focus) return;
        root->append(viewport);
        root->append(focus);
        box.set_root(root);
        gUIkits::tango::TranscriptWindow window(box, *viewport, 2u);
        check(window.slot_capacity() == 2u);
        const std::size_t initial_owned = box.owned_element_count();
        check(initial_owned <= 6u);

        tui_transcript_t* transcript_state =
            tui_transcript_create(3u, 4096u, 128u);
        check(transcript_state != nullptr);
        if (!transcript_state) return;
        std::uint64_t next_sequence = 0u;
        const auto emit = [&](std::uint64_t id, std::uint32_t type,
                              std::uint64_t generation,
                              std::string_view payload) {
            std::array<unsigned char,
                       sizeof(tui_stream_packet_header_t) + 128u> data{};
            if (payload.size() > 128u) return TUI_TRANSCRIPT_INVALID;
            const tui_stream_packet_header_t header{id};
            std::memcpy(data.data(), &header, sizeof(header));
            if (!payload.empty())
                std::memcpy(data.data() + sizeof(header),
                            payload.data(), payload.size());
            const tui_async_event_t event{
                type, generation, ++next_sequence,
                sizeof(header) + payload.size()
            };
            return tui_transcript_apply(
                transcript_state, &event, data.data(), nullptr);
        };
        std::string long_text;
        for (unsigned i = 0u; i < 14u; ++i)
            long_text += "message paragraph\n\n";
        check(long_text.size() <= 4096u);

        // Admission and UI rendering remain independent. Opening/evicting a
        // C11 stream does not create any new Element or MarkdownWidget.
        for (std::uint64_t id = 101u; id <= 103u; ++id) {
            std::uint64_t evicted = 99u;
            check(tui_transcript_open(transcript_state, id, &evicted) ==
                  TUI_TRANSCRIPT_OK);
            check(evicted == 0u);
            check(emit(id, TUI_STREAM_BEGIN, 1u, {}) ==
                  TUI_TRANSCRIPT_OK);
            for (std::size_t offset = 0u; offset < long_text.size();
                 offset += 64u) {
                const std::size_t remaining =
                    std::min<std::size_t>(64u, long_text.size() - offset);
                check(emit(id, TUI_STREAM_CHUNK, 1u,
                           std::string_view(long_text.data() + offset,
                                            remaining)) ==
                      TUI_TRANSCRIPT_OK);
            }
            check(emit(id, TUI_STREAM_END, 1u, {}) ==
                  TUI_TRANSCRIPT_OK);
        }
        using Status = gUIkits::tango::TranscriptWindow::Status;
        check(window.show(transcript_state, 0u) == Status::Updated);
        check(window.show(transcript_state, 0u) == Status::Unchanged);
        check(viewport->child_count() == 2u);
        check(window.visible_count() == 2u);
        auto* first_host = window.visible_host(101u);
        auto* held_host = window.visible_host(102u);
        check(first_host && held_host);
        if (!first_host || !held_host) {
            check(tui_transcript_destroy(transcript_state) ==
                  TUI_TRANSCRIPT_OK);
            return;
        }
        const auto retired_handle = box.handle_for(*first_host);
        const auto held_handle = box.handle_for(*held_host);
        check(box.resolve_handle(retired_handle) == first_host);
        check(box.resolve_handle(held_handle) == held_host);
        check(viewport->can_scroll_y());
        if (!viewport->can_scroll_y()) {
            check(tui_transcript_destroy(transcript_state) ==
                  TUI_TRANSCRIPT_OK);
            return;
        }

        check(viewport->set_scroll_offset(0.0f, 3.0f));
        const float away = viewport->scroll_y();
        box.set_focus(focus);
        check(box.focused_element() == focus);

        // Window shift keeps message 102 on its exact original host; only
        // message 101 is reused. Its prior UiHandle must become invalid.
        check(window.show(transcript_state, 1u) == Status::Updated);
        check(viewport->child_count() == 2u);
        check(window.visible_host(101u) == nullptr);
        check(window.visible_host(102u) == held_host);
        check(window.visible_host(103u) == first_host);
        check(box.resolve_handle(retired_handle) == nullptr);
        check(box.resolve_handle(held_handle) == held_host);
        check(std::fabs(viewport->scroll_y() - away) < 0.01f);
        check(box.focused_element() == focus);

        // A settled C11 message may now be evicted. UI handle/slot identity
        // stays associated with the two still-visible messages until the
        // caller explicitly changes the presentation window.
        std::uint64_t evicted = 99u;
        check(tui_transcript_open(transcript_state, 104u, &evicted) ==
              TUI_TRANSCRIPT_OK);
        check(evicted == 101u);
        check(emit(101u, TUI_STREAM_BEGIN, 999u, {}) ==
              TUI_TRANSCRIPT_STALE);
        check(emit(104u, TUI_STREAM_BEGIN, 1u, {}) ==
              TUI_TRANSCRIPT_OK);
        check(emit(104u, TUI_STREAM_CHUNK, 1u, "new message\n\n") ==
              TUI_TRANSCRIPT_OK);
        check(emit(104u, TUI_STREAM_END, 1u, {}) ==
              TUI_TRANSCRIPT_OK);
        check(window.show_from_id(transcript_state, 101u) ==
              Status::Unchanged);
        check(window.visible_host(102u) == held_host);
        check(window.visible_host(103u) == first_host);

        const auto old_102 = box.handle_for(*held_host);
        // Tail follows the newest two retained messages (103,104), no
        // reallocation of the fixed host slots.
        check(window.show_tail(transcript_state) == Status::Updated);
        check(viewport->child_count() == 2u);
        check(window.visible_host(102u) == nullptr);
        check(window.visible_host(103u) == first_host);
        check(window.visible_host(104u) == held_host);
        check(box.resolve_handle(old_102) == nullptr);
        check(box.focused_element() == focus);
        check(box.owned_element_count() <= initial_owned + 64u);

        // Simulate a longer bounded session. Every explicit admission
        // recycles only a settled native slot and only two UI host slots.
        for (std::uint64_t id = 105u; id <= 136u; ++id) {
            check(tui_transcript_open(transcript_state, id, &evicted) ==
                  TUI_TRANSCRIPT_OK);
            check(evicted > 0u);
            check(emit(id, TUI_STREAM_BEGIN, 1u, {}) ==
                  TUI_TRANSCRIPT_OK);
            check(emit(id, TUI_STREAM_CHUNK, 1u, "cycle\n\n") ==
                  TUI_TRANSCRIPT_OK);
            check(emit(id, TUI_STREAM_END, 1u, {}) ==
                  TUI_TRANSCRIPT_OK);
            check(window.show_tail(transcript_state) == Status::Updated);
            check(window.visible_count() == 2u);
            check(viewport->child_count() == 2u);
            check(tui_transcript_count(transcript_state) == 3u);
            check(box.owned_element_count() <= initial_owned + 64u);
        }
        check(window.visible_host(136u) != nullptr);
        check(window.visible_host(135u) != nullptr);

        // A caller-supplied message anchor above the latest retained ID
        // must clamp to the newest two slots, not silently jump back to
        // the oldest history. This was previously a hidden fallback to 0.
        check(window.show(transcript_state, 0u) == Status::Updated);
        check(window.visible_host(134u) != nullptr);
        check(window.visible_host(136u) == nullptr);
        check(window.show_from_id(transcript_state,
                  std::numeric_limits<std::uint64_t>::max()) ==
              Status::Updated);
        check(window.visible_host(134u) == nullptr);
        check(window.visible_host(135u) != nullptr);
        check(window.visible_host(136u) != nullptr);
        check(window.visible_count() == 2u);
        check(viewport->child_count() == 2u);
        check(box.owned_element_count() <= initial_owned + 64u);
        check(box.resolve_handle(retired_handle) == nullptr);
        check(box.resolve_handle(held_handle) == nullptr);
        check(box.focused_element() == focus);
        check(tui_transcript_destroy(transcript_state) ==
              TUI_TRANSCRIPT_OK);
    }

    it("keeps a bounded variable-height message anchor across reflow and eviction") {
        // Test the actual C11 transcript -> MarkdownWidget -> Box layout
        // instead of estimating offscreen heights. No full-history DOM tree.
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 176.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("root")}).set({
              {"display", "flex"},
              {"flex-direction", "column"},
              {"width", "100%"},
              {"height", "100%"},
          });
          layer.rule({id("anchor-window")}).set({
              {"display", "flex"},
              {"flex-direction", "column"},
              {"width", "80%"},
              {"height", "72px"},
              {"overflow-y", "scroll"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "root");
        auto* viewport = box.create("div", "anchor-window");
        check(root && viewport);
        if (!root || !viewport) return;
        root->append(viewport);
        box.set_root(root);
        gUIkits::tango::TranscriptWindow window(box, *viewport, 3u);
        const std::size_t original_nodes = box.owned_element_count();
        auto* transcript = tui_transcript_create(3u, 8192u, 128u);
        check(transcript != nullptr);
        if (!transcript) return;
        std::uint64_t sequence = 0u;
        const auto emit = [&](std::uint64_t id, std::uint32_t type,
                              std::string_view chunk) {
            if (chunk.size() > 128u) return false;
            std::array<unsigned char,
                       sizeof(tui_stream_packet_header_t) + 128u> bytes{};
            const tui_stream_packet_header_t header{id};
            std::memcpy(bytes.data(), &header, sizeof(header));
            if (!chunk.empty())
                std::memcpy(bytes.data() + sizeof(header),
                            chunk.data(), chunk.size());
            const tui_async_event_t event{
                type, 1u, ++sequence, sizeof(header) + chunk.size()
            };
            return tui_transcript_apply(
                transcript, &event, bytes.data(), nullptr) ==
                TUI_TRANSCRIPT_OK;
        };
        const auto paragraphs = [](std::uint64_t id, unsigned n) {
            std::string source = "# Message " + std::to_string(id) + "\n\n";
            for (unsigned i = 0u; i < n; ++i)
                source += "Wrapped 中 **Markdown** paragraph for layout.\n\n";
            return source;
        };
        const auto send_source = [&](std::uint64_t id, const std::string& source) {
            for (std::size_t offset = 0u; offset < source.size(); offset += 96u) {
                const auto size = std::min<std::size_t>(96u, source.size() - offset);
                if (!emit(id, TUI_STREAM_CHUNK,
                          std::string_view(source.data() + offset, size)))
                    return false;
            }
            return true;
        };
        bool accepted = true;
        for (std::uint64_t id = 1u; id <= 3u; ++id) {
            std::uint64_t evicted = 99u;
            const std::string text = paragraphs(id, id == 3u ? 16u : 5u);
            accepted = accepted &&
                tui_transcript_open(transcript, id, &evicted) ==
                    TUI_TRANSCRIPT_OK && evicted == 0u &&
                emit(id, TUI_STREAM_BEGIN, {}) &&
                send_source(id, text) &&
                (id == 1u || emit(id, TUI_STREAM_END, {}));
        }
        check(accepted);
        if (!accepted) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        using Status = gUIkits::tango::TranscriptWindow::Status;
        check(window.show(transcript, 0u) == Status::Updated);
        box.update();
        auto* host2 = window.visible_host(2u);
        auto* host3 = window.visible_host(3u);
        check(host2 && host3 && viewport->can_scroll_y());
        if (!host2 || !host3 || !viewport->can_scroll_y()) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        const float requested = host2->y() + 6.0f;
        check(viewport->max_scroll_y() > requested + 2.0f);
        if (viewport->max_scroll_y() <= requested + 2.0f) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        check(viewport->set_scroll_offset(0.0f, requested));
        const auto anchor = window.capture_scroll_anchor();
        check(!anchor.follow_tail && anchor.message_id == 2u);
        check(std::fabs(anchor.within_message_y - 6.0f) < 2.0f);
        if (anchor.follow_tail || anchor.message_id != 2u) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        const float previous_top = host2->y();
        check(send_source(1u, paragraphs(1u, 12u)));
        check(window.show_preserving_anchor(transcript, anchor) ==
              Status::Updated);
        check(window.visible_host(2u) == host2);
        check(host2->y() > previous_top + 2.0f);
        check(std::fabs(viewport->scroll_y() -
                        (host2->y() + anchor.within_message_y)) < 2.0f);

        // The stored value survives a real Box/CSS reflow. The caller captures
        // it before resize; the bounded owner then repositions the same ID.
        box.set_viewport(240.0f, 176.0f);
        box.update();
        const auto resized = window.show_preserving_anchor(transcript, anchor);
        check(resized == Status::Updated || resized == Status::Unchanged);
        check(window.visible_host(2u) == host2);
        check(std::fabs(viewport->scroll_y() -
                        (host2->y() + anchor.within_message_y)) < 2.0f);

        // Only explicit follow-tail requests may override a scroll-away.
        check(viewport->set_scroll_offset(0.0f, viewport->max_scroll_y()));
        const auto following = window.capture_scroll_anchor();
        check(following.follow_tail);
        const auto tail_result = window.show_preserving_anchor(transcript, following);
        check(tail_result == Status::Updated || tail_result == Status::Unchanged);
        check(std::fabs(viewport->scroll_y() - viewport->max_scroll_y()) < 2.0f);

        // Oldest completed message is evicted while the chosen anchor (2)
        // remains retained: keep its host identity, not an absolute scrollY.
        check(emit(1u, TUI_STREAM_END, {}));
        std::uint64_t evicted = 0u;
        check(tui_transcript_open(transcript, 4u, &evicted) ==
              TUI_TRANSCRIPT_OK && evicted == 1u);
        check(emit(4u, TUI_STREAM_BEGIN, {}));
        check(send_source(4u, paragraphs(4u, 12u)));
        check(emit(4u, TUI_STREAM_END, {}));
        check(window.show_preserving_anchor(transcript, anchor) ==
              Status::Updated);
        check(window.visible_host(2u) == host2);
        check(window.visible_host(3u) == host3);
        check(std::fabs(viewport->scroll_y() -
                        (host2->y() + anchor.within_message_y)) < 2.0f);

        // Once message 2 is evicted, an old anchor clamps to oldest retained
        // #3 at its start; it must NOT force End/tail or reuse ID 2's host.
        check(tui_transcript_open(transcript, 5u, &evicted) ==
              TUI_TRANSCRIPT_OK && evicted == 2u);
        check(emit(5u, TUI_STREAM_BEGIN, {}));
        check(send_source(5u, paragraphs(5u, 10u)));
        check(emit(5u, TUI_STREAM_END, {}));
        check(window.show_preserving_anchor(transcript, anchor) ==
              Status::Updated);
        check(window.visible_host(2u) == nullptr);
        check(window.visible_host(3u) == host3);
        check(viewport->scroll_y() < 1.0f);
        check(window.visible_count() <= 3u);
        check(viewport->child_count() <= 3u);
        // Three simultaneously visible variable-height documents include
        // dozens of real paragraph/inline Markdown projection nodes.
        // Bound their *total* owned forest separately from the tighter
        // 512 tiny-message turnover test (initial + 32), and report the
        // observed value so future CI can reduce this budget if justified.
        std::printf("TUI_ANCHOR_VISIBLE box_elements=%zu "
                    "style_baselines=%zu visible_hosts=%zu\n",
                    box.owned_element_count(),
                    box.cached_style_element_count(), window.visible_count());
        // Observed three-host projection high-water was 160 nodes on
        // Linux ASan/LSan; leave bounded growth room for other compilers.
        check(box.owned_element_count() <= original_nodes + 192u);
        check(box.cached_style_element_count() <= original_nodes + 192u);
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("tracks bounded C11 message heights without stale geometry ownership") {
        // This private cache is a numeric precursor for offscreen spacers.
        // Actual heights come from two Box-owned MarkdownWidget hosts; the
        // other retained messages only carry explicit fallback estimates.
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 176.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("root")}).set({
              {"width", "320px"},
              {"height", "176px"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({id("height-window")}).set({
              {"width", "180px"},
              {"height", "72px"},
              {"overflow-y", "scroll"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "180px"},
              {"flex-shrink", "0"},
          });
          layer.rule({cls("tui-virtual-spacer")}).set({
              {"width", "180px"},
              {"flex-shrink", "0"},
              {"height", "var(--tui-virtual-height)"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "root");
        auto* viewport = box.create("div", "height-window");
        check(root && viewport);
        if (!root || !viewport) return;
        root->append(viewport);
        box.set_root(root);
        gUIkits::tango::TranscriptWindow window(box, *viewport, 2u);
        box.update();
        window.enable_height_tracking(4u, 24.0f);
        window.enable_virtual_spacers();
        const auto initial_owned = box.owned_element_count();
        auto* transcript = tui_transcript_create(4u, 4096u, 128u);
        check(transcript != nullptr);
        if (!transcript) return;

        std::uint64_t sequence = 0u;
        const auto emit = [&](std::uint64_t id, std::uint32_t type,
                              std::string_view text) {
            if (text.size() > 128u) return false;
            std::array<unsigned char,
                       sizeof(tui_stream_packet_header_t) + 128u> data{};
            const tui_stream_packet_header_t header{id};
            std::memcpy(data.data(), &header, sizeof(header));
            if (!text.empty())
                std::memcpy(data.data() + sizeof(header),
                            text.data(), text.size());
            const tui_async_event_t event{
                type, 1u, ++sequence, sizeof(header) + text.size()
            };
            return tui_transcript_apply(
                transcript, &event, data.data(), nullptr) ==
                TUI_TRANSCRIPT_OK;
        };
        bool accepted = true;
        for (std::uint64_t id = 10u; id <= 13u; ++id) {
            std::uint64_t evicted = 99u;
            accepted = accepted &&
                tui_transcript_open(transcript, id, &evicted) ==
                    TUI_TRANSCRIPT_OK && evicted == 0u &&
                emit(id, TUI_STREAM_BEGIN, {}) &&
                emit(id, TUI_STREAM_CHUNK, "## Typed 中\n\nBody paragraph\n\n") &&
                (id == 12u || emit(id, TUI_STREAM_END, {}));
        }
        check(accepted);
        if (!accepted) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        check(window.show(transcript, 1u) ==
              gUIkits::tango::TranscriptWindow::Status::Updated);
        box.update();
        auto* host11 = window.visible_host(11u);
        auto* host12 = window.visible_host(12u);
        check(host11 && host12 && viewport->width() > 0.0f);
        const auto* live_index = window.tracked_heights();
        check(live_index != nullptr && live_index->size() == 4u);
        check(window.virtual_spacers_enabled());
        check(viewport->child_count() == 4u);
        check(std::fabs(window.leading_spacer_height() - 24.0f) < 1.0f);
        check(std::fabs(window.trailing_spacer_height() - 24.0f) < 1.0f);
        if (live_index && host11 && host12) {
            check(live_index->lookup(11u)->measured);
            check(live_index->lookup(12u)->measured);
            check(!live_index->lookup(10u)->measured);
            check(!live_index->lookup(13u)->measured);
        }
        if (!host11 || !host12 || viewport->width() <= 0.0f) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }

        using Index = gUIkits::tango::TranscriptHeightIndex;
        Index heights(4u, 24.0f);
        const float width = viewport->width();
        check(heights.sync(transcript, width) == Index::Status::Updated);
        check(heights.size() == 4u && heights.capacity() == 4u);
        const auto first_prefix = heights.height_before(11u);
        check(first_prefix && std::fabs(*first_prefix - 24.0) < 0.01);
        const float height11 = host11->height();
        const float height12 = host12->height();
        check(height11 > 0.0f && height12 > 0.0f);
        check(heights.record_height(11u, height11));
        check(heights.record_height(12u, height12));
        const auto extents = heights.window_extent(11u, 2u);
        check(extents.has_value());
        if (extents) {
            check(!extents->leading_exact && extents->visible_exact &&
                  !extents->trailing_exact);
            check(std::fabs(extents->leading - 24.0) < 0.01);
            check(std::fabs(extents->visible -
                            static_cast<double>(height11 + height12)) < 0.01);
            check(std::fabs(extents->trailing - 24.0) < 0.01);
            check(std::fabs(extents->total -
                            (extents->leading + extents->visible +
                             extents->trailing)) < 0.01);
        }
        check(!heights.window_extent(9u, 2u).has_value());
        check(!heights.window_extent(13u, 2u).has_value());
        check(!heights.window_extent(11u, 0u).has_value());
        check(!heights.locate_offset(-1.0));
        check(!heights.locate_offset(
            std::numeric_limits<double>::quiet_NaN()));
        const auto estimated_start = heights.locate_offset(2.0);
        check(estimated_start && estimated_start->message_id == 10u &&
              estimated_start->prefix_exact &&
              !estimated_start->message_measured);
        const auto measured_middle =
            heights.locate_offset(24.0 + height11 / 2.0);
        check(measured_middle && measured_middle->message_id == 11u &&
              !measured_middle->prefix_exact &&
              measured_middle->message_measured);
        const auto last_retain =
            heights.locate_offset(heights.total_height_estimate());
        check(last_retain && last_retain->message_id == 13u &&
              !last_retain->message_measured);
        const auto height_info12 = heights.lookup(12u);
        check(height_info12 && height_info12->measured);
        const auto before12 = heights.height_before(12u);
        check(before12 &&
              std::fabs(*before12 - (24.0 + height11)) < 0.01);
        bool exact_prefix = true;
        (void)heights.height_before(12u, &exact_prefix);
        check(!exact_prefix); // ID 10 is retained, but not measured.
        check(!heights.height_before(99u));
        check(!heights.record_height(99u, 1.0f));
        check(!heights.record_height(12u,
                std::numeric_limits<float>::infinity()));

        check(heights.sync(transcript, width) == Index::Status::Unchanged);
        check(heights.lookup(12u)->measured);
        // A late chunk changes only message 12's revision: id 11's actual
        // height stays valid, while id 12 falls back until remeasured.
        check(emit(12u, TUI_STREAM_CHUNK, "Extra **new** paragraph\n\n"));
        check(heights.sync(transcript, width) == Index::Status::Updated);
        check(heights.lookup(11u)->measured);
        check(!heights.lookup(12u)->measured);
        const auto after_delta = heights.window_extent(11u, 2u);
        check(after_delta && !after_delta->visible_exact);
        if (after_delta) {
            check(std::fabs(after_delta->visible -
                            (height11 + 24.0)) < 0.01);
        }
        check(window.show(transcript, 1u) ==
              gUIkits::tango::TranscriptWindow::Status::Updated);
        box.update();
        check(live_index->lookup(12u)->measured);
        check(heights.record_height(12u, host12->height()));
        // Width invalidation is conservative: an unchanged C11 revision
        // needs a new Box measurement after wrapping changes.
        check(heights.sync(transcript, width - 20.0f) ==
              Index::Status::Updated);
        check(!heights.lookup(11u)->measured);
        check(!heights.lookup(12u)->measured);
        check(heights.record_height(11u, height11));
        // A font/CSS change invalidates the sample even if viewport width
        // and native stream sequence did not change.
        check(heights.sync(transcript, width - 20.0f, 1u) ==
              Index::Status::Updated);
        check(!heights.lookup(11u)->measured);
        check(heights.layout_revision() == 1u);
        window.set_height_layout_revision(1u);
        const auto unchanged_source = window.show(transcript, 1u);
        check(unchanged_source ==
                  gUIkits::tango::TranscriptWindow::Status::Unchanged ||
              unchanged_source ==
                  gUIkits::tango::TranscriptWindow::Status::Updated);
        check(live_index->layout_revision() == 1u);
        check(live_index->lookup(11u)->measured);
        const auto frozen_size = heights.size();
        check(heights.sync(
                  transcript, std::numeric_limits<float>::quiet_NaN(), 2u) ==
              Index::Status::Invalid);
        check(heights.size() == frozen_size);
        check(heights.layout_revision() == 1u);
        check(heights.width() == width - 20.0f);
        check(emit(12u, TUI_STREAM_END, {}));

        // Full C11 capacity admits a new message by evicting only the
        // earliest settled message. Its numeric measurements disappear.
        std::uint64_t evicted = 0u;
        check(tui_transcript_open(transcript, 14u, &evicted) ==
              TUI_TRANSCRIPT_OK && evicted == 10u);
        check(emit(14u, TUI_STREAM_BEGIN, {}));
        check(emit(14u, TUI_STREAM_CHUNK, "New retained content\n\n"));
        check(emit(14u, TUI_STREAM_END, {}));
        check(heights.sync(transcript, width - 20.0f) ==
              Index::Status::Updated);
        check(heights.size() == 4u);
        check(!heights.lookup(10u));
        check(heights.lookup(11u).has_value());
        check(heights.lookup(14u).has_value());
        check(!heights.height_before(10u));
        check(heights.height_before(11u).has_value());
        check(!heights.window_extent(10u, 2u));
        const auto now_oldest = heights.locate_offset(0.0);
        check(now_oldest && now_oldest->message_id == 11u &&
              now_oldest->prefix_exact);
        const auto evicted_plan = heights.window_extent(11u, 2u);
        check(evicted_plan && std::fabs(evicted_plan->leading) < 0.01);
        check(window.show_tail(transcript) ==
              gUIkits::tango::TranscriptWindow::Status::Updated);
        check(viewport->child_count() == 4u);
        check(window.leading_spacer_height() > 24.0f);
        check(window.trailing_spacer_height() < 1.0f);
        check(box.owned_element_count() == initial_owned ||
              box.owned_element_count() <= initial_owned + 40u);
        check(!live_index->lookup(10u));
        check(live_index->lookup(14u)->measured);
        const auto scroll_origin = window.virtual_location(0.0);
        check(scroll_origin && scroll_origin->message_id == 11u &&
              scroll_origin->prefix_exact);
        check(!window.virtual_location(-1.0).has_value());
        const auto scrolled = window.show_at_scroll_offset(transcript, 0.0);
        check(scrolled ==
                  gUIkits::tango::TranscriptWindow::Status::Updated ||
              scrolled ==
                  gUIkits::tango::TranscriptWindow::Status::Unchanged);
        check(window.visible_host(11u) != nullptr);
        check(window.visible_host(14u) == nullptr);
        check(window.leading_spacer_height() < 1.0f);
        check(viewport->child_count() == 4u);
        check(std::fabs(viewport->scroll_y()) < 1.0f);
        // A measured middle message may be selected without materializing
        // the newest history; the existing first Host is retained.
        const auto* current11 = window.visible_host(11u);
        const auto* current12 = window.visible_host(12u);
        const auto middle_start = live_index->height_before(12u);
        check(middle_start.has_value());
        if (middle_start && live_index->lookup(12u) &&
            live_index->lookup(12u)->measured) {
            const auto requested_y = *middle_start + 2.0;
            const auto mapped = window.virtual_location(requested_y);
            check(mapped && mapped->message_id == 12u &&
                  mapped->prefix_exact && mapped->message_measured);
            const auto reposition = window.show_at_scroll_offset(
                transcript, requested_y);
            check(reposition ==
                      gUIkits::tango::TranscriptWindow::Status::Updated ||
                  reposition ==
                      gUIkits::tango::TranscriptWindow::Status::Unchanged);
            check(window.visible_host(11u) == current11);
            check(window.visible_host(12u) == current12);
            check(std::fabs(viewport->scroll_y() -
                            (current12->y() + 2.0)) < 2.0);
        }
        const auto rejected_scroll = window.show_at_scroll_offset(
            transcript, std::numeric_limits<double>::quiet_NaN());
        check(rejected_scroll ==
              gUIkits::tango::TranscriptWindow::Status::Invalid);
        check(window.visible_host(11u) == current11);
        check(window.visible_host(12u) == current12);
        check(viewport->child_count() == 4u);
        // Offscreen retained ID 11 keeps a valid measured sample when its
        // generation, source revision and layout epoch have not changed.
        check(live_index->lookup(11u)->measured);

        // A smaller cache refuses oversized native retention before changing
        // any entries, without silently discarding newest message geometry.
        Index too_small(3u, 24.0f);
        check(too_small.sync(transcript, width) == Index::Status::Capacity);
        check(too_small.size() == 0u);
        // Constructor admission MUST reject impossible sizes before making
        // a vector allocation; this guards the private cache against API
        // misuse and preserves fixed-capacity ownership.
        bool rejected_capacity = false;
        try {
            Index invalid(std::numeric_limits<std::size_t>::max(), 24.0f);
        } catch (const std::invalid_argument&) {
            rejected_capacity = true;
        }
        check(rejected_capacity);
        bool rejected_fallback = false;
        try {
            Index invalid(4u, std::numeric_limits<float>::infinity());
        } catch (const std::invalid_argument&) {
            rejected_fallback = true;
        }
        check(rejected_fallback);
        bool all_measured = true;
        check(heights.total_height_estimate(&all_measured) > 0.0);
        check(!all_measured);

        // New empty C11 session, same bounded Box owner: prior offscreen
        // placeholders must collapse to zero and all old identities retire.
        const auto old_host_handle = box.handle_for(*current11);
        auto* empty_session = tui_transcript_create(4u, 4096u, 128u);
        check(empty_session != nullptr);
        if (empty_session) {
            check(window.show(empty_session, 0u) ==
                  gUIkits::tango::TranscriptWindow::Status::Updated);
            check(window.visible_count() == 0u);
            check(viewport->child_count() == 2u);
            check(std::fabs(window.leading_spacer_height()) < 1.0f);
            check(std::fabs(window.trailing_spacer_height()) < 1.0f);
            check(live_index->size() == 0u);
            check(box.resolve_handle(old_host_handle) == nullptr);
            check(tui_transcript_destroy(empty_session) ==
                  TUI_TRANSCRIPT_OK);
        }
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("keeps 256 retained C11 geometry samples linear and revision-safe") {
        // Maximum private geometry-index capacity, with a real 256-message
        // native transcript. This rejects quadratic old-ID lookup growth
        // without requiring Box nodes for the 255 offscreen messages.
        using Index = gUIkits::tango::TranscriptHeightIndex;
        auto* transcript = tui_transcript_create(256u, 4096u, 64u);
        check(transcript != nullptr);
        if (!transcript) return;
        std::uint64_t sequence = 0u;
        const auto emit = [&](std::uint64_t id, std::uint32_t type) {
            std::array<unsigned char, sizeof(tui_stream_packet_header_t)> data{};
            const tui_stream_packet_header_t header{id};
            std::memcpy(data.data(), &header, sizeof(header));
            const tui_async_event_t event{
                type, 1u, ++sequence, sizeof(header)
            };
            return tui_transcript_apply(
                transcript, &event, data.data(), nullptr) ==
                TUI_TRANSCRIPT_OK;
        };
        bool admitted = true;
        for (std::uint64_t id = 1u; id <= 256u && admitted; ++id) {
            std::uint64_t evicted = 99u;
            admitted =
                tui_transcript_open(transcript, id, &evicted) ==
                    TUI_TRANSCRIPT_OK && evicted == 0u &&
                emit(id, TUI_STREAM_BEGIN) &&
                (id == 256u || emit(id, TUI_STREAM_END));
        }
        check(admitted);
        if (!admitted) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }

        Index heights(256u, 24.0f);
        check(heights.sync(transcript, 180.0f, 7u) ==
              Index::Status::Updated);
        check(heights.size() == 256u);
        for (std::uint64_t id = 1u; id <= 256u; ++id)
            check(heights.record_height(
                id, static_cast<float>(24u + id % 11u)));
        check(heights.lookup(1u) && heights.lookup(1u)->measured);
        check(heights.lookup(128u) && heights.lookup(128u)->measured);
        check(heights.lookup(256u) && heights.lookup(256u)->measured);

        std::array<std::int64_t, 96u> latencies_us{};
        bool all_reused = true;
        for (std::size_t turn = 0u; turn < latencies_us.size(); ++turn) {
            const auto start = std::chrono::steady_clock::now();
            const auto mapped =
                heights.preview_locate_offset(transcript, 180.0f, 7u, 0.0);
            const auto result = heights.sync(transcript, 180.0f, 7u);
            latencies_us[turn] =
                std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::steady_clock::now() - start).count();
            all_reused = all_reused &&
                mapped && mapped->message_id == 1u &&
                mapped->message_measured &&
                result == Index::Status::Unchanged &&
                heights.lookup(1u) && heights.lookup(1u)->measured &&
                heights.lookup(128u) && heights.lookup(128u)->measured &&
                heights.lookup(256u) && heights.lookup(256u)->measured;
        }
        check(all_reused);
        const auto original_256 = heights.lookup(256u);
        check(original_256 && original_256->measured);
        check(emit(256u, TUI_STREAM_CANCEL));
        const auto prospective = heights.preview_locate_offset(
            transcript, 180.0f, 7u, 100000.0);
        check(prospective && prospective->message_id == 256u &&
              !prospective->message_measured);
        // An unpublished preview must preserve the committed sample.
        check(heights.lookup(256u) && heights.lookup(256u)->measured);
        check(heights.sync(transcript, 180.0f, 7u) ==
              Index::Status::Updated);
        check(!heights.lookup(256u)->measured);
        check(heights.lookup(128u) && heights.lookup(128u)->measured);

        // Evict a settled prefix, preserving all surviving measurements.
        std::uint64_t evicted = 0u;
        check(tui_transcript_open(transcript, 257u, &evicted) ==
              TUI_TRANSCRIPT_OK && evicted == 1u);
        check(emit(257u, TUI_STREAM_BEGIN));
        check(emit(257u, TUI_STREAM_END));
        const auto preview = heights.preview_locate_offset(
            transcript, 180.0f, 7u, 0.0);
        check(preview && preview->message_id == 2u);
        check(heights.lookup(1u) && heights.lookup(1u)->measured);
        check(heights.sync(transcript, 180.0f, 7u) ==
              Index::Status::Updated);
        check(heights.size() == 256u && !heights.lookup(1u) &&
              heights.lookup(2u) && heights.lookup(2u)->measured &&
              heights.lookup(128u) && heights.lookup(128u)->measured &&
              heights.lookup(257u) && !heights.lookup(257u)->measured);
        std::sort(latencies_us.begin(), latencies_us.end());
        const auto p50 = latencies_us[latencies_us.size() / 2u];
        const auto p95 =
            latencies_us[(latencies_us.size() - 1u) * 95u / 100u];
        check(p50 <= p95);
        std::printf(
            "TUI_HEIGHT_INDEX_SYNC turns=96 retained=256 "
            "p50_sync_us=%lld p95_sync_us=%lld\n",
            static_cast<long long>(p50),
            static_cast<long long>(p95));
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("resolves value-only virtual spacer heights through real gUIkits CSS") {
        // Stage-test native CSS custom-property height rendering before any
        // private transcript virtualization is enabled in the live demo.
        // Offscreen history must require only two owned spacer Elements,
        // never one Element per retained C11 message.
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 176.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("spacer-root")}).set({
              {"display", "flex"},
              {"flex-direction", "column"},
              {"width", "320px"},
              {"height", "176px"},
          });
          layer.rule({id("spacer-viewport")}).set({
              {"display", "flex"},
              {"flex-direction", "column"},
              {"width", "160px"},
              {"height", "70px"},
              {"overflow-y", "scroll"},
          });
          layer.rule({cls("tui-virtual-spacer")}).set({
              {"width", "160px"},
              {"flex-shrink", "0"},
              {"height", "var(--tui-virtual-height)"},
          });
          layer.rule({cls("tui-visible")}).set({
              {"width", "160px"},
              {"flex-shrink", "0"},
              {"height", "30px"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "spacer-root");
        auto* viewport = box.create("div", "spacer-viewport");
        auto* before = box.create("div");
        auto* visible = box.create("div");
        auto* after = box.create("div");
        check(root && viewport && before && visible && after);
        if (!root || !viewport || !before || !visible || !after) return;
        before->add_class("tui-virtual-spacer");
        after->add_class("tui-virtual-spacer");
        visible->add_class("tui-visible");
        before->set_custom_property("--tui-virtual-height", "120px");
        after->set_custom_property("--tui-virtual-height", "160px");
        root->append(viewport);
        viewport->append(before);
        viewport->append(visible);
        viewport->append(after);
        box.set_root(root);
        const auto owned = box.owned_element_count();
        box.update();
        check(viewport->child_count() == 3u);
        check(std::fabs(before->height() - 120.0f) < 1.0f);
        check(std::fabs(visible->height() - 30.0f) < 1.0f);
        check(std::fabs(after->height() - 160.0f) < 1.0f);
        check(viewport->max_scroll_y() >= 238.0f);
        check(viewport->set_scroll_offset(0.0f, 100.0f));
        before->set_custom_property("--tui-virtual-height", "80px");
        box.update();
        check(std::fabs(before->height() - 80.0f) < 1.0f);
        check(std::fabs(after->height() - 160.0f) < 1.0f);
        check(std::fabs(viewport->scroll_y() - 100.0f) < 1.0f);
        check(box.owned_element_count() == owned);
        check(box.cached_style_element_count() <= owned);
    }

    it("clamps oversized virtual scroll estimates after actual Box measurement") {
        // Regression for fallback > actual GFM height. The original
        // numeric lookup targets #1 inside an unmeasured 400px spacer;
        // once the fixed host lays it out the caller MUST NOT receive a
        // stale 200px message-local anchor for a much shorter document.
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 176.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("estimate-root")}).set({
              {"width", "100%"},
              {"height", "100%"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({id("estimate-window")}).set({
              {"width", "180px"},
              {"height", "60px"},
              {"overflow-y", "scroll"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
          });
          layer.rule({cls("tui-virtual-spacer")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
              {"height", "var(--tui-virtual-height)"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "estimate-root");
        auto* viewport = box.create("div", "estimate-window");
        check(root && viewport);
        if (!root || !viewport) return;
        root->append(viewport);
        box.set_root(root);
        box.update();

        gUIkits::tango::TranscriptWindow window(box, *viewport, 1u);
        window.enable_height_tracking(2u, 400.0f);
        window.enable_virtual_spacers();
        const auto base_nodes = box.owned_element_count();
        auto* transcript = tui_transcript_create(2u, 1024u, 64u);
        check(transcript != nullptr);
        if (!transcript) return;
        std::uint64_t sequence = 0u;
        const auto emit = [&](std::uint64_t id, std::uint32_t type,
                              std::string_view source) {
            if (source.size() > 64u) return false;
            std::array<unsigned char,
                       sizeof(tui_stream_packet_header_t) + 64u> bytes{};
            const tui_stream_packet_header_t header{id};
            std::memcpy(bytes.data(), &header, sizeof(header));
            if (!source.empty())
                std::memcpy(bytes.data() + sizeof(header),
                            source.data(), source.size());
            const tui_async_event_t event{
                type, 1u, ++sequence, sizeof(header) + source.size()
            };
            return tui_transcript_apply(transcript, &event, bytes.data(),
                                        nullptr) == TUI_TRANSCRIPT_OK;
        };
        bool admitted = true;
        for (std::uint64_t id = 1u; id <= 2u; ++id) {
            std::uint64_t evicted = 99u;
            admitted = admitted &&
                tui_transcript_open(transcript, id, &evicted) ==
                    TUI_TRANSCRIPT_OK && evicted == 0u &&
                emit(id, TUI_STREAM_BEGIN, {}) &&
                emit(id, TUI_STREAM_CHUNK,
                     id == 1u ? "# Short\n\n中文 😀\n" :
                                "## Tail\n\nAnother short document.\n") &&
                emit(id, TUI_STREAM_END, {});
        }
        check(admitted);
        if (!admitted) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        using Status = gUIkits::tango::TranscriptWindow::Status;
        check(window.show_tail(transcript) == Status::Updated);
        const auto* heights = window.tracked_heights();
        const auto estimated = window.virtual_location(200.0);
        check(estimated && estimated->message_id == 1u &&
              !estimated->message_measured &&
              std::fabs(estimated->local_y - 200.0) < 1.0);

        gUIkits::tango::TranscriptScrollAnchor resolved{};
        const auto projected =
            window.show_at_scroll_offset(transcript, 200.0, &resolved);
        check(projected == Status::Updated ||
              projected == Status::Unchanged);
        const auto sample = heights ? heights->lookup(1u) : std::nullopt;
        const auto* actual_host = window.visible_host(1u);
        check(sample && sample->measured && sample->height > 0.0f &&
              sample->height < 200.0f);
        check(actual_host != nullptr);
        if (sample && sample->measured && actual_host) {
            check(resolved.message_id == 1u && !resolved.follow_tail);
            check(resolved.within_message_y >= 0.0f &&
                  resolved.within_message_y <= sample->height + 0.01f);
            check(std::fabs(resolved.within_message_y -
                            sample->height) < 0.05f);
            check(std::fabs(viewport->scroll_y() -
                            (actual_host->y() + resolved.within_message_y))
                  < 2.5f);
            gUIkits::tango::TranscriptScrollAnchor reversed{};
            const auto moved =
                window.scroll_from_anchor(transcript, resolved, -8.0,
                                          &reversed);
            check(moved == Status::Updated || moved == Status::Unchanged);
            check(reversed.message_id == 1u && !reversed.follow_tail &&
                  reversed.within_message_y <= sample->height);
            check(window.visible_host(1u) == actual_host);
        }
        check(viewport->child_count() == 3u);
        check(box.owned_element_count() <= base_nodes + 48u);
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("anchors GFM tables, fenced code and wide glyphs while estimates become measurements") {
        // Drive real C11 source -> MarkdownWidget -> Box layout. Message #1
        // starts outside the two-host window with only an estimated height;
        // a user scroll promotes it into an actual measured GFM document.
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 176.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("gfm-root")}).set({
              {"width", "100%"},
              {"height", "100%"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({id("gfm-window")}).set({
              {"width", "75%"},
              {"height", "72px"},
              {"overflow-y", "scroll"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
          });
          layer.rule({cls("tui-virtual-spacer")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
              {"height", "var(--tui-virtual-height)"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "gfm-root");
        auto* viewport = box.create("div", "gfm-window");
        check(root && viewport);
        if (!root || !viewport) return;
        root->append(viewport);
        box.set_root(root);
        box.update();

        gUIkits::tango::TranscriptWindow window(box, *viewport, 2u);
        window.enable_height_tracking(3u, 24.0f);
        window.enable_virtual_spacers();
        auto* transcript = tui_transcript_create(3u, 8192u, 64u);
        check(transcript != nullptr);
        if (!transcript) return;

        std::uint64_t sequence = 0u;
        const auto emit = [&](std::uint64_t id, std::uint32_t type,
                              std::string_view source) {
            if (source.size() > 64u) return false;
            std::array<unsigned char,
                       sizeof(tui_stream_packet_header_t) + 64u> packet{};
            const tui_stream_packet_header_t header{id};
            std::memcpy(packet.data(), &header, sizeof(header));
            if (!source.empty())
                std::memcpy(packet.data() + sizeof(header),
                            source.data(), source.size());
            const tui_async_event_t event{
                type, 1u, ++sequence, sizeof(header) + source.size()
            };
            return tui_transcript_apply(
                transcript, &event, packet.data(), nullptr) ==
                TUI_TRANSCRIPT_OK;
        };
        const auto send = [&](std::uint64_t id, std::string_view source) {
            for (std::size_t offset = 0u; offset < source.size();
                 offset += 48u) {
                if (!emit(id, TUI_STREAM_CHUNK, source.substr(offset, 48u)))
                    return false;
            }
            return true;
        };
        const std::array<std::string, 3> sources{{
            "| 名称 | 结果 |\n| --- | --- |\n"
            "| 中文中中 | 😀 emoji |\n| longer 中文 | more 😀 emoji |\n\n",
            "```c\n// 中文 + 😀 emoji\n"
            "int calculate(void) {\n  return 42;\n}\n```\n\n",
            "### Last response\n\nParagraph one.\n\nParagraph two.\n\n"
        }};
        bool accepted = true;
        for (std::uint64_t id = 1u; id <= 3u; ++id) {
            std::uint64_t evicted = 99u;
            accepted = accepted &&
                tui_transcript_open(transcript, id, &evicted) ==
                    TUI_TRANSCRIPT_OK && evicted == 0u &&
                emit(id, TUI_STREAM_BEGIN, {}) &&
                send(id, sources[static_cast<std::size_t>(id - 1u)]) &&
                (id == 1u || emit(id, TUI_STREAM_END, {}));
        }
        check(accepted);
        if (!accepted) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }

        using Status = gUIkits::tango::TranscriptWindow::Status;
        check(window.show_tail(transcript) == Status::Updated);
        const auto* heights = window.tracked_heights();
        check(heights && heights->lookup(1u) && heights->lookup(2u));
        if (!heights || !heights->lookup(1u) || !heights->lookup(2u)) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        check(!heights->lookup(1u)->measured);
        check(heights->lookup(2u)->measured);
        check(std::fabs(window.leading_spacer_height() - 24.0f) < 1.0f);
        const auto estimated = window.virtual_location(8.0);
        check(estimated && estimated->message_id == 1u &&
              !estimated->message_measured);

        // Scroll into the LEADING estimated spacer before materializing
        // message #1. The owner must capture its retained ID, not silently
        // clamp to visible message #2 at within-message offset zero.
        (void)viewport->set_scroll_offset(0.0f, 8.0f);
        const auto offscreen_anchor = window.capture_scroll_anchor();
        check(!offscreen_anchor.follow_tail &&
              offscreen_anchor.message_id == 1u &&
              std::fabs(offscreen_anchor.within_message_y - 8.0f) < 2.5f);
        check(window.show_preserving_anchor(transcript, offscreen_anchor) ==
              Status::Updated);
        const auto scroll_result =
            window.show_at_scroll_offset(transcript, 8.0);
        check(scroll_result == Status::Updated ||
              scroll_result == Status::Unchanged);
        auto* host1 = window.visible_host(1u);
        auto* host2 = window.visible_host(2u);
        check(host1 && host2);
        if (!host1 || !host2) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        const auto measured = heights->lookup(1u);
        check(measured && measured->measured &&
              measured->height > 24.0f);
        const auto resolved = window.virtual_location(8.0);
        check(resolved && resolved->message_id == 1u &&
              resolved->message_measured);
        // Exercise the owner-facing relative scroll interface, not just a
        // direct lookup. One step should remain within the measured GFM
        // block, preserving its message ID; reversing it restores its
        // message-local offset without rematerializing every history host.
        gUIkits::tango::TranscriptScrollAnchor moved{};
        const auto downward = window.scroll_by_offset(transcript, 16.0, &moved);
        check(downward == Status::Updated || downward == Status::Unchanged);
        check(moved.message_id == 1u && !moved.follow_tail);
        check(std::fabs(viewport->scroll_y() -
                        (host1->y() + 24.0f)) < 2.5f);
        const auto upward = window.scroll_by_offset(transcript, -16.0, &moved);
        check(upward == Status::Updated || upward == Status::Unchanged);
        check(moved.message_id == 1u && !moved.follow_tail);
        check(std::fabs(viewport->scroll_y() -
                        (host1->y() + 8.0f)) < 2.5f);
        const float before_invalid_delta = viewport->scroll_y();
        check(window.scroll_by_offset(
                  transcript, std::numeric_limits<double>::quiet_NaN()) ==
              Status::Invalid);
        check(std::fabs(viewport->scroll_y() - before_invalid_delta) < 0.01f);
        check(viewport->child_count() == 4u);
        const auto anchor = window.capture_scroll_anchor();
        check(!anchor.follow_tail && anchor.message_id == 1u);
        check(std::fabs(anchor.within_message_y - 8.0f) < 2.5f);

        // Complete a GFM source while it remains visible: line wraps,
        // table cells and code fences can all change actual Box height.
        check(send(1u,
                   "| 新增行中文 | 😀 😀 emoji |\n\n"
                   "```c\nint second(void) {\n  return 7;\n}\n```\n"));
        check(window.show_preserving_anchor(transcript, anchor) ==
              Status::Updated);
        check(window.visible_host(1u) == host1);
        check(window.visible_host(2u) == host2);
        check(heights->lookup(1u) && heights->lookup(1u)->measured);
        check(std::fabs(viewport->scroll_y() -
                        (host1->y() + anchor.within_message_y)) < 2.5f);

        // A narrower viewport invalidates all cached widths. Preserve
        // message identity/local position after the real Box reflow.
        const float previous_width = viewport->width();
        box.set_viewport(224.0f, 176.0f);
        box.update();
        check(viewport->width() + 1.0f < previous_width);
        const auto reflow = window.show_preserving_anchor(transcript, anchor);
        check(reflow == Status::Updated || reflow == Status::Unchanged);
        check(window.visible_host(1u) == host1);
        check(heights->lookup(1u) && heights->lookup(1u)->measured);
        check(std::fabs(heights->width() - viewport->width()) < 1.0f);
        check(std::fabs(viewport->scroll_y() -
                        (host1->y() + anchor.within_message_y)) < 2.5f);
        check(viewport->child_count() == 4u);

        // Width invalidation turns a previously MEASURED deep local offset
        // into a too-short (24px) fallback. The owner must still preserve
        // message #1 at +40px, not numerically roll across that provisional
        // estimate into message #2 before Box measures the new width.
        check(host1->height() > 44.0f);
        const float deeper_y = host1->y() + 40.0f;
        check(viewport->max_scroll_y() > deeper_y + 2.0f);
        (void)viewport->set_scroll_offset(0.0f, deeper_y);
        const auto deeper_anchor = window.capture_scroll_anchor();
        check(!deeper_anchor.follow_tail &&
              deeper_anchor.message_id == 1u &&
              std::fabs(deeper_anchor.within_message_y - 40.0f) < 2.5f);
        box.set_viewport(200.0f, 176.0f);
        box.update();
        gUIkits::tango::TranscriptScrollAnchor deep_rebased{};
        const auto deep_result = window.scroll_from_anchor(
            transcript, deeper_anchor, 0.0, &deep_rebased);
        check(deep_result == Status::Updated ||
              deep_result == Status::Unchanged);
        check(deep_rebased.message_id == 1u &&
              std::fabs(deep_rebased.within_message_y - 40.0f) < 2.5f);
        check(window.visible_host(1u) == host1);
        check(std::fabs(viewport->scroll_y() -
                        (host1->y() + 40.0f)) < 2.5f);
        check(heights->lookup(1u) && heights->lookup(1u)->measured);
        check(std::fabs(heights->width() - viewport->width()) < 1.0f);
        const auto returned_anchor =
            window.show_preserving_anchor(transcript, anchor);
        check(returned_anchor == Status::Updated ||
              returned_anchor == Status::Unchanged);
        check(window.visible_host(1u) == host1);

        // A REAL retained-message eviction and viewport width change now
        // happen in one owner turn. The old GFM anchor (#1) must clamp to
        // the first still-retained message (#2) at local offset zero, NOT to
        // the tail. A surviving #2 host/handle keeps its identity.
        const auto retired1 = box.handle_for(*host1);
        const auto kept2 = box.handle_for(*host2);
        check(emit(1u, TUI_STREAM_END, {}));
        std::uint64_t evicted = 0u;
        check(tui_transcript_open(transcript, 4u, &evicted) ==
              TUI_TRANSCRIPT_OK && evicted == 1u);
        check(emit(4u, TUI_STREAM_BEGIN, {}));
        check(send(4u,
                   "| 后续 | 结果 |\n| --- | --- |\n"
                   "| emoji 😀 | wide 中中 |\n\n"
                   "```c\nint next(void) {return 4;}\n```\n"));
        check(emit(4u, TUI_STREAM_END, {}));
        box.set_viewport(176.0f, 176.0f);
        box.update();
        const auto first_eviction = window.show_preserving_anchor(
            transcript, anchor);
        check(first_eviction == Status::Updated ||
              first_eviction == Status::Unchanged);
        check(window.visible_host(1u) == nullptr);
        check(window.visible_host(2u) == host2);
        check(box.resolve_handle(retired1) == nullptr);
        check(box.resolve_handle(kept2) == host2);
        check(heights->lookup(1u) == std::nullopt);
        check(heights->lookup(2u) && heights->lookup(2u)->measured);
        check(std::fabs(heights->width() - viewport->width()) < 1.0f);
        check(std::fabs(viewport->scroll_y() - host2->y()) < 2.5f);
        check(window.visible_host(4u) == nullptr);
        check(window.trailing_spacer_height() > 0.0f);
        check(viewport->child_count() == 4u);

        // Evict #2 as well, still holding its OLD anchor; clamp to #3.
        // The intervening #3 host survives with the same UiHandle.
        auto* host3 = window.visible_host(3u);
        check(host3 != nullptr);
        if (host3) {
            const auto old2 = box.handle_for(*host2);
            const auto kept3 = box.handle_for(*host3);
            check(tui_transcript_open(transcript, 5u, &evicted) ==
                  TUI_TRANSCRIPT_OK && evicted == 2u);
            check(emit(5u, TUI_STREAM_BEGIN, {}));
            check(send(5u, "Another 中 😀 body\n\n"));
            check(emit(5u, TUI_STREAM_END, {}));
            const auto second_eviction = window.show_preserving_anchor(
                transcript, {2u, 8.0f, false});
            check(second_eviction == Status::Updated ||
                  second_eviction == Status::Unchanged);
            check(window.visible_host(2u) == nullptr);
            check(window.visible_host(3u) == host3);
            check(box.resolve_handle(old2) == nullptr);
            check(box.resolve_handle(kept3) == host3);
            check(!heights->lookup(2u));
            check(heights->lookup(3u) && heights->lookup(3u)->measured);
            check(std::fabs(viewport->scroll_y() - host3->y()) < 2.5f);
            check(viewport->child_count() == 4u);
            check(window.slot_capacity() == 2u);

            // Resize and a user wheel step in the SAME owner turn after
            // two real native evictions. Update Box viewport dimensions
            // first (as on_view does), then map a layout scroll delta.
            // No old ID may reappear, and the resolved anchor must refer
            // to an actual retained/projection host, not an estimated
            // coordinate masquerading as an exact character position.
            box.set_viewport(152.0f, 176.0f);
            box.update();
            gUIkits::tango::TranscriptScrollAnchor wheel_anchor{};
            const auto fast_before_eviction =
                window.in_message_scroll_fast_paths();
            const auto next_coordinate = window.scroll_from_anchor(
                transcript, {2u, 8.0f, false},
                16.0, &wheel_anchor);
            // Evicted semantic ID #2 MUST use the conservative rewindow
            // path, not a same-host optimization for a recycled Element.
            check(window.in_message_scroll_fast_paths() ==
                  fast_before_eviction);
            check(next_coordinate == Status::Updated ||
                  next_coordinate == Status::Unchanged);
            // At this point the width changed, so cached Box heights
            // were invalidated to 24px estimates. Three estimates total
            // 72px, exactly the 72px viewport height; subtracting the
            // viewport from that provisional total would have suppressed
            // the wheel step entirely, despite real scrollable Markdown.
            // The evicted #2 anchor must first clamp to retained #3 at
            // local zero, then admit the requested +16px within #3.
            check(!wheel_anchor.follow_tail &&
                  wheel_anchor.message_id == 3u &&
                  std::fabs(wheel_anchor.within_message_y - 16.0f) < 2.5f);
            auto* measured3 = window.visible_host(3u);
            check(measured3 != nullptr);
            if (measured3)
                check(std::fabs(viewport->scroll_y() -
                         (measured3->y() + 16.0f)) < 2.5f);
            // Invalid/non-retained anchors never resurrect an evicted ID,
            // and an invalid value cannot mutate live Box scroll state.
            const float before_bad_anchor = viewport->scroll_y();
            check(window.scroll_from_anchor(
                      transcript, {3u, -1.0f, false}, 4.0) ==
                  Status::Invalid);
            check(std::fabs(viewport->scroll_y() - before_bad_anchor) < 0.01f);
            check(window.visible_host(wheel_anchor.message_id) != nullptr);
            check(!heights->lookup(1u) && !heights->lookup(2u));
            check(std::fabs(heights->width() - viewport->width()) < 1.0f);
            check(viewport->child_count() == 4u);
            check(window.visible_count() <= 2u);

            // Only an explicit End/tail policy may now follow the newest
            // message. The earlier evicted anchor cannot cause that jump.
            check(window.show_tail(transcript) == Status::Updated);
            check(window.visible_host(5u) != nullptr);
            check(std::fabs(viewport->max_scroll_y() -
                            viewport->scroll_y()) < 2.5f);
        }
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("rolls back real allocator failure before mutating virtual Markdown projection") {
        // Real malloc/free-backed source and Slot* scratch buffers. Inject
        // two explicit allocation failures by returning nullptr from the
        // same allocation callback that otherwise calls native malloc.
        // This portable OS allocation contract needs no PMR exception
        // propagation and still proves cleanup of actually used buffers.
        struct FailOnceResource {
            bool fail_next = false;
            int successful_allocations_before_failure = -1;
            std::size_t failure_count = 0u;
            std::size_t live_allocations = 0u;
            std::size_t allocations = 0u;
            std::size_t frees = 0u;
        } staging;
        const auto allocate = +[](void* context, std::size_t bytes)
            noexcept -> void* {
            auto& state = *static_cast<FailOnceResource*>(context);
            if (state.fail_next ||
                state.successful_allocations_before_failure == 0) {
                state.fail_next = false;
                state.successful_allocations_before_failure = -1;
                ++state.failure_count;
                return nullptr;
            }
            if (state.successful_allocations_before_failure > 0)
                --state.successful_allocations_before_failure;
            void* memory = std::malloc(bytes);
            if (memory) {
                ++state.live_allocations;
                ++state.allocations;
            }
            return memory;
        };
        const auto release = +[](void* context, void* memory) noexcept {
            auto& state = *static_cast<FailOnceResource*>(context);
            if (memory) {
                --state.live_allocations;
                ++state.frees;
                std::free(memory);
            }
        };
        const auto trace = [](const char* stage) {
            std::fprintf(stderr, "TUI_ALLOC_STAGE %s\n", stage);
            std::fflush(stderr);
        };

        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 160.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("alloc-root")}).set({
              {"width", "100%"},
              {"height", "100%"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({id("alloc-window")}).set({
              {"width", "180px"},
              {"height", "72px"},
              {"overflow-y", "scroll"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
          });
          layer.rule({cls("tui-virtual-spacer")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
              {"height", "var(--tui-virtual-height)"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "alloc-root");
        auto* viewport = box.create("div", "alloc-window");
        check(root && viewport);
        if (!root || !viewport) return;
        root->append(viewport);
        box.set_root(root);
        box.update();
        gUIkits::tango::TranscriptWindow window(
            box, *viewport, 1u,
            {&staging, allocate, release});
        window.enable_height_tracking(2u, 24.0f);
        window.enable_virtual_spacers();
        auto* transcript = tui_transcript_create(2u, 4096u, 64u);
        check(transcript != nullptr);
        if (!transcript) return;
        std::uint64_t sequence = 0u;
        const auto emit = [&](std::uint64_t id, std::uint32_t type,
                              std::string_view text) {
            if (text.size() > 64u) return TUI_TRANSCRIPT_INVALID;
            std::array<unsigned char,
                       sizeof(tui_stream_packet_header_t) + 64u> packet{};
            const tui_stream_packet_header_t header{id};
            std::memcpy(packet.data(), &header, sizeof(header));
            if (!text.empty())
                std::memcpy(packet.data() + sizeof(header),
                            text.data(), text.size());
            const tui_async_event_t event{
                type, 1u, ++sequence, sizeof(header) + text.size()
            };
            return tui_transcript_apply(
                transcript, &event, packet.data(), nullptr);
        };
        std::uint64_t evicted = 99u;
        check(tui_transcript_open(transcript, 11u, &evicted) ==
              TUI_TRANSCRIPT_OK && evicted == 0u);
        check(emit(11u, TUI_STREAM_BEGIN, {}) == TUI_TRANSCRIPT_OK);
        check(emit(11u, TUI_STREAM_CHUNK,
                   "## First\n\nCJK 中 and emoji 😀.\n\n") ==
              TUI_TRANSCRIPT_OK);
        check(emit(11u, TUI_STREAM_END, {}) == TUI_TRANSCRIPT_OK);
        using Status = gUIkits::tango::TranscriptWindow::Status;
        trace("before-first-layout");
        check(window.show_tail(transcript) == Status::Updated);
        trace("after-first-layout");
        auto* old_host = window.visible_host(11u);
        check(old_host != nullptr);
        if (!old_host) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        const auto old_handle = box.handle_for(*old_host);
        const auto* index = window.tracked_heights();
        check(index && index->lookup(11u) && index->lookup(11u)->measured);
        const auto owned = box.owned_element_count();
        const auto styles = box.cached_style_element_count();
        const auto old_y = viewport->scroll_y();
        const auto old_first = window.first_visible_message_id();

        // This native admission SUCCEEDS: presentation failure does not
        // unwind message sequencing or fabricate a C11 rollback.
        check(tui_transcript_open(transcript, 12u, &evicted) ==
              TUI_TRANSCRIPT_OK && evicted == 0u);
        check(emit(12u, TUI_STREAM_BEGIN, {}) == TUI_TRANSCRIPT_OK);
        check(emit(12u, TUI_STREAM_CHUNK,
                   "## Second\n\nA replacement GFM viewport.\n\n") ==
              TUI_TRANSCRIPT_OK);
        // Leave message #12 ACTIVE: a later CANCEL preserves the exact
        // same Markdown bytes but changes native stream generation/state.
        check(tui_transcript_count(transcript) == 2u);
        // A NULL allocation result is the actual resource failure.
        // The projection returns without changing the live window.
        staging.fail_next = true;
        check(window.show_tail(transcript) == Status::ResourceExhausted);
        check(staging.failure_count == 1u);
        check(staging.live_allocations == 0u);
        check(window.visible_host(11u) == old_host);
        check(window.visible_host(12u) == nullptr);
        check(window.first_visible_message_id() == old_first);
        check(box.resolve_handle(old_handle) == old_host);
        check(index && index->lookup(11u) && !index->lookup(12u));
        check(viewport->child_count() == 3u);
        check(std::fabs(viewport->scroll_y() - old_y) < 0.01f);
        check(box.owned_element_count() == owned);
        check(box.cached_style_element_count() == styles);

        // A second independent rejection happens during anchor-based
        // rewindowing; both failures return an explicit status, not an
        // uncaught exception or a half-recycled UiHandle.
        trace("before-anchor-rejection");
        staging.fail_next = true;
        check(window.show_preserving_anchor(
                  transcript, {12u, 0.0f, false}) ==
              Status::ResourceExhausted);
        check(staging.failure_count == 2u);
        check(staging.live_allocations == 0u);
        trace("after-anchor-rejection");
        check(window.visible_host(11u) == old_host);
        check(box.resolve_handle(old_handle) == old_host);
        check(index && !index->lookup(12u));

        // A third REAL allocation rejection happens after the initial
        // desired source copies have succeeded: fail while reserving the
        // bounded Slot* plan. It must still preserve the Box/UiHandle and
        // not even change the admitted height-index or Spacer state.
        trace("before-slot-plan-rejection");
        staging.successful_allocations_before_failure = 1;
        check(window.show_tail(transcript) == Status::ResourceExhausted);
        trace("after-slot-plan-rejection");
        check(staging.failure_count == 3u);
        check(staging.live_allocations == 0u);
        check(window.first_visible_message_id() == old_first);
        check(window.visible_host(11u) == old_host);
        check(window.visible_host(12u) == nullptr);
        check(box.resolve_handle(old_handle) == old_host);
        check(index && index->lookup(11u) && !index->lookup(12u));
        check(viewport->child_count() == 3u);
        check(std::fabs(viewport->scroll_y() - old_y) < 0.01f);
        check(box.owned_element_count() == owned);
        check(box.cached_style_element_count() == styles);

        // Offset-based navigation must have the SAME failure-atomicity as
        // direct window admission. A rejected projected #12 must not be
        // added to the committed index by the coordinate lookup itself.
        trace("before-offset-rejection");
        staging.fail_next = true;
        gUIkits::tango::TranscriptScrollAnchor rejected_anchor{};
        check(window.show_at_scroll_offset(
                  transcript, 100000.0, &rejected_anchor) ==
              Status::ResourceExhausted);
        check(staging.failure_count == 4u);
        check(staging.live_allocations == 0u);
        check(rejected_anchor.message_id == 0u);
        check(window.visible_host(11u) == old_host);
        check(window.visible_host(12u) == nullptr);
        check(window.first_visible_message_id() == old_first);
        check(box.resolve_handle(old_handle) == old_host);
        check(index && index->lookup(11u) && !index->lookup(12u));
        check(viewport->child_count() == 3u);
        check(std::fabs(viewport->scroll_y() - old_y) < 0.01f);
        check(box.owned_element_count() == owned);
        check(box.cached_style_element_count() == styles);

        // Release the allocator fault: same exact C11 source now projects.
        trace("before-recovery");
        check(window.show_tail(transcript) == Status::Updated);
        trace("after-recovery");
        check(window.visible_host(11u) == nullptr);
        check(window.visible_host(12u) == old_host);
        check(box.resolve_handle(old_handle) == nullptr);
        check(index && index->lookup(12u) && index->lookup(12u)->measured);
        check(viewport->child_count() == 3u);
        check(box.owned_element_count() <= owned + 48u);
        check(box.cached_style_element_count() <= styles + 48u);
        check(staging.live_allocations == 0u);
        check(staging.allocations == staging.frees);

        // Source/ID equality is checked directly against owner-admitted C11
        // bytes. A normal repaint of the same projected message must avoid
        // BOTH scratch malloc calls, even if the fault injector remains
        // armed. This does NOT bypass native generation/revision checks.
        const auto allocations_before_reuse = staging.allocations;
        const auto failures_before_reuse = staging.failure_count;
        const auto samples_before_reuse =
            window.visible_height_sample_passes();
        std::array<std::int64_t, 96u> reuse_latencies_us{};
        staging.fail_next = true;
        for (unsigned turn = 0u; turn < reuse_latencies_us.size(); ++turn) {
            const auto before = std::chrono::steady_clock::now();
            const auto redraw = window.show_tail(transcript);
            reuse_latencies_us[turn] =
                std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::steady_clock::now() - before).count();
            check(redraw == Status::Updated ||
                  redraw == Status::Unchanged);
            check(window.visible_host(12u) == old_host);
        }
        check(staging.allocations == allocations_before_reuse);
        check(staging.failure_count == failures_before_reuse);
        check(staging.fail_next);
        check(staging.live_allocations == 0u);
        // An unchanged message must also avoid needless Box height sampling.
        check(window.visible_height_sample_passes() == samples_before_reuse);

        // CANCEL does not change content bytes, but MUST still invalidate
        // height samples by native revision and update Box geometry. The
        // source-equal fast path must not mask this state transition.
        const auto samples_before_cancel =
            window.visible_height_sample_passes();
        const auto sequence_before_cancel =
            index && index->lookup(12u) ? index->lookup(12u)->last_sequence
                                        : 0u;
        check(emit(12u, TUI_STREAM_CANCEL, {}) == TUI_TRANSCRIPT_OK);
        const auto after_cancel = window.show_tail(transcript);
        const bool cancel_reflow =
            after_cancel == Status::Updated &&
            window.visible_height_sample_passes() > samples_before_cancel &&
            index && index->lookup(12u) &&
            index->lookup(12u)->measured &&
            index->lookup(12u)->last_sequence > sequence_before_cancel;
        check(cancel_reflow);
        check(staging.allocations == allocations_before_reuse);
        check(staging.failure_count == failures_before_reuse);
        check(staging.fail_next);
        check(index && index->lookup(12u) &&
              index->lookup(12u)->measured);
        check(box.resolve_handle(old_handle) == nullptr);
        check(window.visible_host(12u) == old_host);
        staging.fail_next = false;
        check(staging.allocations == staging.frees);
        std::sort(reuse_latencies_us.begin(), reuse_latencies_us.end());
        const auto reuse_p50 = reuse_latencies_us[
            reuse_latencies_us.size() / 2u];
        const auto reuse_p95 = reuse_latencies_us[
            (reuse_latencies_us.size() - 1u) * 95u / 100u];
        const std::size_t staging_mallocs =
            staging.allocations - allocations_before_reuse;
        check(staging_mallocs == 0u);
        check(reuse_p50 <= reuse_p95);
        // Compare ASan and LSan baselines independently; avoid a frame
        // budget claim from this tiny, fixed native-source fixture.
        std::printf(
            "TUI_PROJECTION_REUSE turns=96 staging_mallocs=%zu "
            "p50_reuse_us=%lld p95_reuse_us=%lld cancel_reflow=%u\n",
            staging_mallocs, static_cast<long long>(reuse_p50),
            static_cast<long long>(reuse_p95),
            static_cast<unsigned>(cancel_reflow));
        trace("before-destroy");
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
        trace("after-destroy");
    }

    it("rejects an unrenderable message before recycling a visible slot") {
        gUIkits::Box box(nullptr);
        auto* viewport = box.create("div");
        box.set_root(viewport);
        box.set_viewport(320, 180);
        using Window = gUIkits::tango::TranscriptWindow;
        Window window(box, *viewport, 1);
        auto* transcript = tui_transcript_create(3, 4096, 64);
        check(transcript != nullptr);
        if (!transcript) return;
        std::uint64_t sequence = 0;
        auto send = [&](std::uint64_t id, std::string_view body) {
            std::uint64_t evicted = 0;
            check(tui_transcript_open(transcript, id, &evicted) == TUI_TRANSCRIPT_OK);
            for (auto type : {TUI_STREAM_BEGIN, TUI_STREAM_CHUNK, TUI_STREAM_END}) {
                const tui_stream_packet_header_t header{id};
                std::string packet(reinterpret_cast<const char*>(&header), sizeof(header));
                if (type == TUI_STREAM_CHUNK) packet.append(body);
                const tui_async_event_t event{type, 1u, ++sequence, packet.size()};
                check(tui_transcript_apply(transcript, &event, packet.data(), nullptr) == TUI_TRANSCRIPT_OK);
            }
        };
        send(1, "first message");
        check(window.show_tail(transcript) == Window::Status::Updated);
        send(2, "![photo](mailto:user@example.org)");
        check(window.show_tail(transcript) == Window::Status::QueryRejected);
        check(!window.visible_host(2) && window.visible_host(1));
        check(window.show_tail(transcript) == Window::Status::QueryRejected);
        send(3, "recovered 🇸🇬");
        check(window.show_tail(transcript) == Window::Status::Updated);
        check(window.visible_host(3)->child_at(0)->text() == "recovered 🇸🇬");
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("rebinds distinct retained message IDs even when GFM source is byte-identical") {
        // A recyclable MarkdownWidget host is not the identity of the
        // native message. Moving between two windows with identical GFM
        // bytes must still retire old UiHandles and admit the new IDs.
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 176.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("same-root")}).set({
              {"width", "100%"},
              {"height", "100%"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({id("same-window")}).set({
              {"width", "75%"},
              {"height", "72px"},
              {"overflow-y", "scroll"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
          });
          layer.rule({cls("tui-virtual-spacer")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
              {"height", "var(--tui-virtual-height)"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "same-root");
        auto* viewport = box.create("div", "same-window");
        check(root && viewport);
        if (!root || !viewport) return;
        root->append(viewport);
        box.set_root(root);
        box.update();
        gUIkits::tango::TranscriptWindow window(box, *viewport, 2u);
        window.enable_height_tracking(4u, 24.0f);
        window.enable_virtual_spacers();
        auto* transcript = tui_transcript_create(4u, 4096u, 64u);
        check(transcript != nullptr);
        if (!transcript) return;
        std::uint64_t sequence = 0u;
        const auto emit = [&](std::uint64_t id, std::uint32_t type,
                              std::string_view text) {
            if (text.size() > 64u) return TUI_TRANSCRIPT_INVALID;
            std::array<unsigned char,
                       sizeof(tui_stream_packet_header_t) + 64u> data{};
            const tui_stream_packet_header_t header{id};
            std::memcpy(data.data(), &header, sizeof(header));
            if (!text.empty())
                std::memcpy(data.data() + sizeof(header),
                            text.data(), text.size());
            const tui_async_event_t event{
                type, 1u, ++sequence, sizeof(header) + text.size()
            };
            return tui_transcript_apply(
                transcript, &event, data.data(), nullptr);
        };
        const std::string same_markdown =
            "| item | value |\n| --- | --- |\n"
            "| 中文 😀 | **same** |\n\n"
            "```c\nint equal(void) {return 1;}\n```\n\n";
        bool admitted = true;
        for (std::uint64_t id = 1u; id <= 4u && admitted; ++id) {
            std::uint64_t evicted = 99u;
            admitted = tui_transcript_open(transcript, id, &evicted) ==
                TUI_TRANSCRIPT_OK && evicted == 0u &&
                emit(id, TUI_STREAM_BEGIN, {}) == TUI_TRANSCRIPT_OK;
            for (std::size_t offset = 0u; offset < same_markdown.size() &&
                 admitted; offset += 48u) {
                admitted = emit(id, TUI_STREAM_CHUNK,
                    std::string_view(same_markdown).substr(offset, 48u)) ==
                    TUI_TRANSCRIPT_OK;
            }
            admitted = admitted &&
                emit(id, TUI_STREAM_END, {}) == TUI_TRANSCRIPT_OK;
            if (id == 2u && admitted) {
                check(window.show(transcript, 0u) ==
                      gUIkits::tango::TranscriptWindow::Status::Updated);
            }
        }
        check(admitted);
        if (!admitted) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        auto* host1 = window.visible_host(1u);
        auto* host2 = window.visible_host(2u);
        check(host1 && host2);
        if (!host1 || !host2) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        const auto handle1 = box.handle_for(*host1);
        const auto handle2 = box.handle_for(*host2);
        using Status = gUIkits::tango::TranscriptWindow::Status;
        check(window.show_tail(transcript) == Status::Updated);
        check(window.visible_host(1u) == nullptr);
        check(window.visible_host(2u) == nullptr);
        check(window.visible_host(3u) == host1);
        check(window.visible_host(4u) == host2);
        check(box.resolve_handle(handle1) == nullptr);
        check(box.resolve_handle(handle2) == nullptr);
        check(viewport->child_count() == 4u);
        const auto handle3 = box.handle_for(*host1);
        check(window.first_visible_message_id() == 3u);
        check(window.show(transcript, 0u) == Status::Updated);
        check(window.visible_host(1u) == host1);
        check(window.visible_host(3u) == nullptr);
        check(box.resolve_handle(handle3) == nullptr);
        check(window.first_visible_message_id() == 1u);
        check(viewport->child_count() == 4u);
        check(window.tracked_heights()->size() == 4u);
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("rebinds identical GFM source to the correct retained message and retires old UiHandles") {
        // A fixed Markdown host is recycled for a DIFFERENT native ID with
        // byte-identical Markdown. Identity must not be inferred from text
        // equality or an unchanged Box slot pointer.
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 160.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("ident-root")}).set({
              {"width", "100%"},
              {"height", "100%"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({id("ident-window")}).set({
              {"width", "200px"},
              {"height", "72px"},
              {"overflow-y", "scroll"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
          });
          layer.rule({cls("tui-virtual-spacer")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
              {"height", "var(--tui-virtual-height)"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "ident-root");
        auto* viewport = box.create("div", "ident-window");
        check(root && viewport);
        if (!root || !viewport) return;
        root->append(viewport);
        box.set_root(root);
        box.update();
        gUIkits::tango::TranscriptWindow window(box, *viewport, 1u);
        window.enable_height_tracking(2u, 24.0f);
        window.enable_virtual_spacers();
        auto* transcript = tui_transcript_create(2u, 2048u, 64u);
        check(transcript != nullptr);
        if (!transcript) return;
        std::uint64_t sequence = 0u;
        const auto emit = [&](std::uint64_t id, std::uint32_t type,
                              std::string_view chunk) {
            if (chunk.size() > 64u) return TUI_TRANSCRIPT_INVALID;
            std::array<unsigned char,
                       sizeof(tui_stream_packet_header_t) + 64u> data{};
            const tui_stream_packet_header_t header{id};
            std::memcpy(data.data(), &header, sizeof(header));
            if (!chunk.empty())
                std::memcpy(data.data() + sizeof(header),
                            chunk.data(), chunk.size());
            const tui_async_event_t event{
                type, 1u, ++sequence, sizeof(header) + chunk.size()
            };
            return tui_transcript_apply(
                transcript, &event, data.data(), nullptr);
        };
        const std::string common =
            "## Same source\n\n| key | value |\n| --- | --- |\n"
            "| 中 | 😀 |\n\n";
        bool native_ok = true;
        for (const std::uint64_t id : {11u, 12u}) {
            std::uint64_t evicted = 99u;
            native_ok = native_ok &&
                tui_transcript_open(transcript, id, &evicted) ==
                    TUI_TRANSCRIPT_OK && evicted == 0u &&
                emit(id, TUI_STREAM_BEGIN, {}) == TUI_TRANSCRIPT_OK;
            for (std::size_t off = 0u;
                 off < common.size() && native_ok; off += 40u) {
                native_ok = emit(id, TUI_STREAM_CHUNK,
                    std::string_view(common.data() + off,
                        std::min<std::size_t>(40u, common.size() - off))) ==
                    TUI_TRANSCRIPT_OK;
            }
            native_ok = native_ok &&
                emit(id, TUI_STREAM_END, {}) == TUI_TRANSCRIPT_OK;
        }
        check(native_ok);
        if (!native_ok) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        using Status = gUIkits::tango::TranscriptWindow::Status;
        check(window.show_from_id(transcript, 11u) == Status::Updated);
        auto* host = window.visible_host(11u);
        check(host != nullptr);
        if (!host) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        const auto handle11 = box.handle_for(*host);
        const auto* heights = window.tracked_heights();
        check(heights && heights->lookup(11u) &&
              heights->lookup(11u)->measured);
        check(viewport->child_count() == 3u);
        const std::size_t owned = box.owned_element_count();

        // The next visible source has exactly the same content, so the
        // only reason to update is the different C11 message identity.
        check(window.show_from_id(transcript, 12u) == Status::Updated);
        check(window.first_visible_message_id() == 12u);
        check(window.visible_host(11u) == nullptr);
        check(window.visible_host(12u) == host);
        check(box.resolve_handle(handle11) == nullptr);
        const auto handle12 = box.handle_for(*host);
        check(box.resolve_handle(handle12) == host);
        auto* markdown = static_cast<gUIkits::MarkdownWidget*>(host->widget);
        check(markdown && markdown->markdown() == common);
        check(heights && heights->lookup(12u) &&
              heights->lookup(12u)->measured);
        check(viewport->child_count() == 3u);

        // Rebinding back must also retire handle12; never leave a handle
        // pointing at a different logical message despite identical bytes.
        check(window.show_from_id(transcript, 11u) == Status::Updated);
        check(window.first_visible_message_id() == 11u);
        check(window.visible_host(12u) == nullptr);
        check(window.visible_host(11u) == host);
        check(box.resolve_handle(handle12) == nullptr);
        check(box.owned_element_count() <= owned + 32u);
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("asserts actual GFM pixel height increase and reversible width reflow") {
        // Real C11 Transcript -> MarkdownWidget -> Box. Separately prove
        // (1) content adds height, (2) narrower layout wraps into MORE rows,
        // (3) restoring width SHRINKS to the prior measured height.
        gUIkits::Box box(nullptr);
        constexpr float wide_width = 560.0f;
        constexpr float narrow_width = 152.0f;
        box.set_viewport(wide_width, 176.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("height-root")}).set({
              {"width", "100%"},
              {"height", "100%"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({id("height-window")}).set({
              {"width", "100%"},
              {"height", "72px"},
              {"overflow-y", "scroll"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
          });
          layer.rule({cls("tui-virtual-spacer")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
              {"height", "var(--tui-virtual-height)"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "height-root");
        auto* viewport = box.create("div", "height-window");
        check(root && viewport);
        if (!root || !viewport) return;
        root->append(viewport);
        box.set_root(root);
        box.update();

        gUIkits::tango::TranscriptWindow window(box, *viewport, 1u);
        window.enable_height_tracking(1u, 24.0f);
        window.enable_virtual_spacers();
        const auto initial_elements = box.owned_element_count();
        auto* transcript = tui_transcript_create(1u, 16384u, 64u);
        check(transcript != nullptr);
        if (!transcript) return;
        std::uint64_t sequence = 0u;
        const auto emit = [&](std::uint32_t type, std::string_view bytes) {
            if (bytes.size() > 64u) return false;
            std::array<unsigned char,
                       sizeof(tui_stream_packet_header_t) + 64u> packet{};
            const tui_stream_packet_header_t header{1u};
            std::memcpy(packet.data(), &header, sizeof(header));
            if (!bytes.empty())
                std::memcpy(packet.data() + sizeof(header),
                            bytes.data(), bytes.size());
            const tui_async_event_t event{
                type, 1u, ++sequence, sizeof(header) + bytes.size()
            };
            return tui_transcript_apply(transcript, &event, packet.data(),
                                        nullptr) == TUI_TRANSCRIPT_OK;
        };
        const auto append = [&](std::string_view source) {
            for (std::size_t i = 0u; i < source.size(); i += 48u) {
                if (!emit(TUI_STREAM_CHUNK, source.substr(i, 48u)))
                    return false;
            }
            return true;
        };
        std::uint64_t evicted = 99u;
        const std::string initial =
            "| 名称 | 内容 |\n| --- | --- |\n"
            "| 中文 😀 | **GFM** |\n\n"
            "~~~c\nint answer(void) {\n  return 42;\n}\n~~~\n\n"
            "First variable-height 中文 😀 paragraph with some text.\n\n";
        const bool admitted = tui_transcript_open(transcript, 1u,
                                                   &evicted) ==
                                  TUI_TRANSCRIPT_OK &&
                              evicted == 0u &&
                              emit(TUI_STREAM_BEGIN, {}) &&
                              append(initial);
        check(admitted);
        if (!admitted) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        using Status = gUIkits::tango::TranscriptWindow::Status;
        const auto good = [](Status s) {
            return s == Status::Updated || s == Status::Unchanged;
        };
        check(window.show_tail(transcript) == Status::Updated);
        auto* host = window.visible_host(1u);
        check(host != nullptr);
        if (!host) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        const auto handle = box.handle_for(*host);
        const auto* heights = window.tracked_heights();
        const auto measured = [&]() {
            const auto result = heights ? heights->lookup(1u) : std::nullopt;
            return result && result->measured &&
                   std::fabs(result->height - host->height()) < 1.0f;
        };
        const float baseline_px = host->height();
        check(measured());
        check(std::isfinite(baseline_px) && baseline_px > 72.0f);
        const gUIkits::tango::TranscriptScrollAnchor anchor{
            1u, 12.0f, false};
        check(good(window.show_preserving_anchor(transcript, anchor)));
        const auto stable = [&]() {
            return window.visible_host(1u) == host &&
                box.resolve_handle(handle) == host && measured() &&
                std::fabs(viewport->scroll_y() -
                          (host->y() + anchor.within_message_y)) < 2.0f;
        };
        check(stable());

        // Additional GFM blocks must actually increase content height.
        std::string more;
        for (unsigned i = 0u; i < 8u; ++i)
            more += "Additional paragraph " + std::to_string(i) +
                " with very long wrapped content and 中文 😀 **emphasis** "
                "that must participate in real Box text layout. "
                "Many extra English words for predictable wrap testing.\n\n";
        more += "~~~c\n"
                "int one(void) { return 1; }\n"
                "int two(void) { return 2; }\n"
                "int three(void) { return 3; }\n"
                "~~~\n\n";
        check(append(more));
        check(good(window.show_preserving_anchor(transcript, anchor)));
        const float content_px = host->height();
        check(stable());
        check(content_px > baseline_px + 1.0f);

        // Unchanged native bytes at a narrower width: REAL extra wrap rows.
        box.set_viewport(narrow_width, 176.0f);
        box.update();
        check(good(window.show_preserving_anchor(transcript, anchor)));
        const float narrow_px = host->height();
        check(stable());
        check(std::fabs(viewport->width() - narrow_width) < 1.0f);
        check(narrow_px > content_px + 1.0f);

        // Restoring the wide viewport must shrink and converge to the
        // exact original wide-width source geometry.
        box.set_viewport(wide_width, 176.0f);
        box.update();
        check(good(window.show_preserving_anchor(transcript, anchor)));
        const float restored_px = host->height();
        check(stable());
        check(std::fabs(viewport->width() - wide_width) < 1.0f);
        check(restored_px < narrow_px - 1.0f);
        check(std::fabs(restored_px - content_px) < 2.0f);
        check(window.visible_count() == 1u &&
              viewport->child_count() == 3u);
        check(box.owned_element_count() <= initial_elements + 256u);
        check(box.cached_style_element_count() <= initial_elements + 256u);

        const float source_delta = content_px - baseline_px;
        const float wrap_delta = narrow_px - content_px;
        const float unwrap_delta = narrow_px - restored_px;
        const bool height_ok =
            std::isfinite(source_delta) && source_delta > 1.0f &&
            std::isfinite(wrap_delta) && wrap_delta > 1.0f &&
            std::isfinite(unwrap_delta) && unwrap_delta > 1.0f &&
            std::fabs(restored_px - content_px) < 2.0f && stable();
        check(height_ok);
        if (height_ok)
            std::printf(
                "TUI_GFM_HEIGHT initial_px=%.2f content_px=%.2f "
                "narrow_px=%.2f restored_px=%.2f "
                "source_delta_px=%.2f wrap_delta_px=%.2f "
                "unwrap_delta_px=%.2f anchor_preserved=1\n",
                static_cast<double>(baseline_px),
                static_cast<double>(content_px),
                static_cast<double>(narrow_px),
                static_cast<double>(restored_px),
                static_cast<double>(source_delta),
                static_cast<double>(wrap_delta),
                static_cast<double>(unwrap_delta));
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("keeps GFM scroll anchors bounded across 32 incremental reflows, cancels and resizes") {
        // Exercise actual C11 source, MarkdownWidget, and Box over repeated
        // UI Owner turns with GFM tables/code/CJK, source growth, cancellation
        // and width changes. No offscreen native text or UI pointer escapes.
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 176.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("mixed-root")}).set({
              {"width", "100%"},
              {"height", "100%"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({id("mixed-window")}).set({
              {"width", "75%"},
              {"height", "72px"},
              {"overflow-y", "scroll"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
          });
          layer.rule({cls("tui-virtual-spacer")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
              {"height", "var(--tui-virtual-height)"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "mixed-root");
        auto* viewport = box.create("div", "mixed-window");
        check(root && viewport);
        if (!root || !viewport) return;
        root->append(viewport);
        box.set_root(root);
        box.update();
        gUIkits::tango::TranscriptWindow window(box, *viewport, 2u);
        window.enable_height_tracking(4u, 24.0f);
        window.enable_virtual_spacers();
        const auto initial_nodes = box.owned_element_count();
        auto* transcript = tui_transcript_create(4u, 4096u, 64u);
        check(transcript != nullptr);
        if (!transcript) return;
        std::uint64_t sequence = 0u;
        const auto emit = [&](std::uint64_t id, std::uint32_t type,
                              std::string_view text) {
            if (text.size() > 64u) return TUI_TRANSCRIPT_INVALID;
            std::array<unsigned char,
                       sizeof(tui_stream_packet_header_t) + 64u> packet{};
            const tui_stream_packet_header_t header{id};
            std::memcpy(packet.data(), &header, sizeof(header));
            if (!text.empty())
                std::memcpy(packet.data() + sizeof(header),
                            text.data(), text.size());
            const tui_async_event_t event{
                type, 1u, ++sequence, sizeof(header) + text.size()
            };
            return tui_transcript_apply(
                transcript, &event, packet.data(), nullptr);
        };
        const auto append = [&](std::uint64_t id, std::string_view text) {
            for (std::size_t offset = 0u; offset < text.size();
                 offset += 48u) {
                if (emit(id, TUI_STREAM_CHUNK,
                         text.substr(offset, 48u)) != TUI_TRANSCRIPT_OK)
                    return false;
            }
            return true;
        };
        using Status = gUIkits::tango::TranscriptWindow::Status;
        constexpr std::size_t kTurns = 32u;
        const std::array<float, 4u> widths{{320.0f, 216.0f, 176.0f, 280.0f}};
        bool accepted = true;
        std::uint64_t last_id = 0u;
        const char* stage = "startup";
        std::uint64_t observed_id = 0u;
        float observed_local = 0.0f;
        std::size_t peak_nodes = initial_nodes;
        std::size_t cancellations = 0u;
        std::size_t cross_window_round_trips = 0u;
        for (std::uint64_t id = 1u; id <= kTurns && accepted; ++id) {
            last_id = id;
            stage = "native-open-and-begin";
            std::uint64_t evicted = 99u;
            accepted = tui_transcript_open(transcript, id, &evicted) ==
                TUI_TRANSCRIPT_OK &&
                evicted == (id > 4u ? id - 4u : 0u) &&
                emit(id, TUI_STREAM_BEGIN, {}) == TUI_TRANSCRIPT_OK;
            if (!accepted) break;
            const std::string first =
                "| 名称 | 值 |\n| --- | --- |\n"
                "| 中文 😀 | **GFM** |\n\n"
                "```c\nint sample(void) {\n  return 42;\n}\n```\n\n";
            stage = "first-gfm-chunks";
            accepted = append(id, first);
            if (!accepted) break;
            box.set_viewport(widths[static_cast<std::size_t>(id % 4u)],
                             176.0f);
            box.update();
            stage = "partial-tail-projection";
            const auto partial = window.show_tail(transcript);
            accepted = partial == Status::Updated ||
                       partial == Status::Unchanged;
            if (!accepted) break;
            // Another source revision increases actual height while the
            // message retains its original permanent Markdown host.
            auto* current = window.visible_host(id);
            stage = "second-gfm-chunks";
            accepted = current &&
                append(id, "More long text with wrapping and 中 😀.\n\n"
                           "Another paragraph for viewport scroll.\n\n");
            if (!accepted) break;
            const bool cancelled = id % 6u == 0u;
            stage = "settle-or-cancel";
            accepted = emit(id, cancelled ? TUI_STREAM_CANCEL :
                                           TUI_STREAM_END, {}) ==
                       TUI_TRANSCRIPT_OK;
            if (!accepted) break;
            if (cancelled) {
                stage = "stale-post-cancel-chunk";
                ++cancellations;
                accepted = emit(id, TUI_STREAM_CHUNK, "late") ==
                           TUI_TRANSCRIPT_STALE;
                if (!accepted) break;
            }
            stage = "settled-tail-projection";
            const auto updated = window.show_tail(transcript);
            accepted = (updated == Status::Updated ||
                        updated == Status::Unchanged) &&
                       window.visible_host(id) == current;
            if (!accepted) break;
            const std::uint64_t oldest = id > 4u ? id - 3u : 1u;
            gUIkits::tango::TranscriptScrollAnchor mapped{};
            stage = "oldest-anchor-seek-plus8";
            const auto seek = window.scroll_from_anchor(
                transcript, {oldest, 4.0f, false}, 8.0, &mapped);
            observed_id = mapped.message_id;
            observed_local = mapped.within_message_y;
            accepted = (seek == Status::Updated ||
                        seek == Status::Unchanged) &&
                       mapped.message_id == oldest &&
                       std::fabs(mapped.within_message_y - 12.0f) < 2.5f &&
                       window.visible_host(oldest) != nullptr;
            if (!accepted) break;
            // Resize again, invalidating the measured prefix. Preserve the
            // semantic anchor rather than reducing it to a fallback height.
            box.set_viewport(widths[static_cast<std::size_t>((id + 1u) % 4u)],
                             176.0f);
            box.update();
            stage = "reflow-anchor-minus4";
            const auto reflowed = window.scroll_from_anchor(
                transcript, mapped, -4.0, &mapped);
            observed_id = mapped.message_id;
            observed_local = mapped.within_message_y;
            accepted = (reflowed == Status::Updated ||
                        reflowed == Status::Unchanged) &&
                       mapped.message_id == oldest &&
                       std::fabs(mapped.within_message_y - 8.0f) < 2.5f &&
                       window.visible_host(oldest) != nullptr;
            if (!accepted) break;

            // Cross a REAL fixed-Host window boundary, not merely a wheel
            // movement inside a previously measured message. After the
            // viewport-width reflow, #oldest and #(oldest+1) were measured
            // by Box, but #(oldest+2) remains an unmeasured offscreen GFM
            // estimate. Advance from the last eight pixels of the second
            // message by sixteen pixels; the owner must materialize the
            // third and resolve its local offset to eight. Then reverse
            // the same step and recover the original second-message anchor
            // without following tail or resurrecting a retired UiHandle.
            if (id >= 3u) {
                const std::uint64_t second_id = oldest + 1u;
                const std::uint64_t third_id = oldest + 2u;
                const auto* index_before = window.tracked_heights();
                const auto second = index_before
                    ? index_before->lookup(second_id) : std::nullopt;
                const auto third = index_before
                    ? index_before->lookup(third_id) : std::nullopt;
                stage = "cross-window-preflight";
                accepted = second && second->measured &&
                           second->height > 24.0f &&
                           third && !third->measured &&
                           window.visible_host(second_id) != nullptr &&
                           window.visible_host(third_id) == nullptr;
                if (!accepted) break;
                const float second_local = second->height - 8.0f;
                gUIkits::tango::TranscriptScrollAnchor forward_anchor{};
                stage = "cross-window-into-unmeasured-gfm";
                const auto forward = window.scroll_from_anchor(
                    transcript, {second_id, second_local, false},
                    16.0, &forward_anchor);
                observed_id = forward_anchor.message_id;
                observed_local = forward_anchor.within_message_y;
                const auto third_after = index_before->lookup(third_id);
                accepted = (forward == Status::Updated ||
                            forward == Status::Unchanged) &&
                           !forward_anchor.follow_tail &&
                           forward_anchor.message_id == third_id &&
                           std::fabs(forward_anchor.within_message_y -
                                     8.0f) < 2.5f &&
                           window.visible_host(third_id) != nullptr &&
                           window.visible_host(oldest) == nullptr &&
                           third_after && third_after->measured;
                if (!accepted) break;

                gUIkits::tango::TranscriptScrollAnchor backward_anchor{};
                stage = "cross-window-reverse-into-measured-gfm";
                const auto backward = window.scroll_from_anchor(
                    transcript, forward_anchor, -16.0, &backward_anchor);
                observed_id = backward_anchor.message_id;
                observed_local = backward_anchor.within_message_y;
                accepted = (backward == Status::Updated ||
                            backward == Status::Unchanged) &&
                           !backward_anchor.follow_tail &&
                           backward_anchor.message_id == second_id &&
                           std::fabs(backward_anchor.within_message_y -
                                     second_local) < 2.5f &&
                           window.visible_host(second_id) != nullptr &&
                           window.slot_capacity() == 2u &&
                           viewport->child_count() ==
                               window.visible_count() + 2u;
                if (!accepted) break;
                ++cross_window_round_trips;
            }
            stage = "bounded-retainer-index-and-box";
            const auto* index = window.tracked_heights();
            accepted = window.slot_capacity() == 2u &&
                window.visible_count() <= 2u &&
                viewport->child_count() == window.visible_count() + 2u &&
                index && index->size() ==
                    std::min<std::size_t>(4u, static_cast<std::size_t>(id)) &&
                index->lookup(id).has_value() &&
                (id <= 4u || !index->lookup(id - 4u));
            if (!accepted) break;
            peak_nodes = std::max(peak_nodes, box.owned_element_count());
            check(box.owned_element_count() <= initial_nodes + 256u);
            check(box.cached_style_element_count() <= initial_nodes + 256u);
        }
        if (!accepted)
            std::fprintf(stderr,
                "TUI_GFM_REFLOW_FAIL turn=%llu stage=%s resolved_id=%llu "
                "local=%.2f visible=%zu children=%zu scroll=%.2f\n",
                static_cast<unsigned long long>(last_id), stage,
                static_cast<unsigned long long>(observed_id),
                static_cast<double>(observed_local), window.visible_count(),
                viewport->child_count(),
                static_cast<double>(viewport->scroll_y()));
        check(accepted);
        check(cancellations == 5u);
        check(cross_window_round_trips == kTurns - 2u);
        check(tui_transcript_count(transcript) == 4u);
        if (accepted) std::printf(
            "TUI_GFM_REFLOW turns=%zu cancels=%zu crossings=%zu "
            "peak_elements=%zu visible_hosts=%zu\n",
            kTurns, cancellations, cross_window_round_trips,
            peak_nodes, window.visible_count());
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("keeps mixed GFM history stable through capacity refusal, cancel, resize and eviction") {
        // One retained ACTIVE stream: refused admission must leave both C11
        // bytes and Box projection unchanged. Cancellation makes the same
        // capacity reusable; late chunks must never change MarkdownWidget.
        gUIkits::Box box(nullptr);
        box.set_viewport(240.0f, 160.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("cancel-root")}).set({
              {"width", "100%"},
              {"height", "100%"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({id("cancel-window")}).set({
              {"width", "75%"},
              {"height", "68px"},
              {"overflow-y", "scroll"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
          });
          layer.rule({cls("tui-virtual-spacer")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
              {"height", "var(--tui-virtual-height)"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "cancel-root");
        auto* viewport = box.create("div", "cancel-window");
        check(root && viewport);
        if (!root || !viewport) return;
        root->append(viewport);
        box.set_root(root);
        box.update();

        gUIkits::tango::TranscriptWindow window(box, *viewport, 1u);
        window.enable_height_tracking(1u, 24.0f);
        window.enable_virtual_spacers();
        auto* transcript = tui_transcript_create(1u, 4096u, 64u);
        check(transcript != nullptr);
        if (!transcript) return;

        std::uint64_t sequence = 0u;
        const auto apply = [&](std::uint64_t id, std::uint32_t type,
                               std::string_view text) {
            if (text.size() > 64u) return TUI_TRANSCRIPT_INVALID;
            std::array<unsigned char,
                       sizeof(tui_stream_packet_header_t) + 64u> packet{};
            const tui_stream_packet_header_t header{id};
            std::memcpy(packet.data(), &header, sizeof(header));
            if (!text.empty())
                std::memcpy(packet.data() + sizeof(header),
                            text.data(), text.size());
            const tui_async_event_t event{
                type, 1u, ++sequence, sizeof(header) + text.size()
            };
            return tui_transcript_apply(
                transcript, &event, packet.data(), nullptr);
        };
        const auto append = [&](std::uint64_t id, std::string_view text) {
            for (std::size_t offset = 0u; offset < text.size();
                 offset += 48u) {
                if (apply(id, TUI_STREAM_CHUNK,
                          text.substr(offset, 48u)) != TUI_TRANSCRIPT_OK)
                    return false;
            }
            return true;
        };
        std::uint64_t evicted = 99u;
        check(tui_transcript_open(transcript, 1u, &evicted) ==
              TUI_TRANSCRIPT_OK && evicted == 0u);
        check(apply(1u, TUI_STREAM_BEGIN, {}) == TUI_TRANSCRIPT_OK);
        const std::string gfm =
            "| 名称 | 渲染 |\n| --- | --- |\n"
            "| 中文 😀 | 宽字符 |\n| long text | 代码 |\n\n"
            "```c\nint value(void) {\n  return 42;\n}\n```\n\n"
            "First paragraph with 中文 and emoji 😀.\n\n"
            "Second paragraph with a longer wrapped GFM line.\n\n"
            "Third paragraph for scrollable height.\n\n";
        check(append(1u, gfm));
        using Status = gUIkits::tango::TranscriptWindow::Status;
        check(window.show_tail(transcript) == Status::Updated);
        auto* host1 = window.visible_host(1u);
        check(host1 != nullptr);
        if (!host1) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        check(host1->height() > 36.0f);
        check(viewport->can_scroll_y());
        check(viewport->child_count() == 3u);
        const auto old_handle = box.handle_for(*host1);
        const auto owned = box.owned_element_count();
        const auto styles = box.cached_style_element_count();

        // Capacity failure is transactional: an ACTIVE stream is never
        // evicted just to admit a newer ID; a bad frame also cannot mutate
        // its retained source or measured geometry.
        check(tui_transcript_open(transcript, 2u, &evicted) ==
              TUI_TRANSCRIPT_FULL);
        check(evicted == 0u);
        tui_transcript_message_t before{};
        check(tui_transcript_get(transcript, 1u, &before) ==
              TUI_TRANSCRIPT_OK &&
              before.stream.state == TUI_STREAM_ACTIVE);
        const tui_stream_packet_header_t header{1u};
        const tui_async_event_t malformed{
            TUI_STREAM_CHUNK, 1u, ++sequence,
            sizeof(tui_stream_packet_header_t) - 1u};
        check(tui_transcript_apply(
                  transcript, &malformed, &header, nullptr) ==
              TUI_TRANSCRIPT_INVALID);
        const auto unchanged = window.show_tail(transcript);
        check(unchanged == Status::Unchanged ||
              unchanged == Status::Updated);
        check(window.visible_host(1u) == host1);
        check(box.resolve_handle(old_handle) == host1);
        check(tui_transcript_count(transcript) == 1u);
        check(viewport->child_count() == 3u);
        std::size_t source_bytes = 0u;
        const char* source = tui_transcript_text(
            transcript, 1u, &source_bytes);
        check(source && std::string_view(source, source_bytes) == gfm);

        // Capture a genuine message-local coordinate, then cancel an
        // in-flight producer while GFM remains visible. A late CHUNK is
        // rejected, and the source is identical to the original bytes.
        check(viewport->set_scroll_offset(0.0f, 12.0f));
        const auto anchor = window.capture_scroll_anchor();
        check(!anchor.follow_tail && anchor.message_id == 1u &&
              std::fabs(anchor.within_message_y - 12.0f) < 2.5f);
        check(apply(1u, TUI_STREAM_CANCEL, {}) == TUI_TRANSCRIPT_OK);
        tui_transcript_message_t cancelled{};
        check(tui_transcript_get(transcript, 1u, &cancelled) ==
              TUI_TRANSCRIPT_OK &&
              cancelled.stream.state == TUI_STREAM_CANCELLED);
        check(apply(1u, TUI_STREAM_CHUNK, "late fragment") ==
              TUI_TRANSCRIPT_STALE);
        source = tui_transcript_text(transcript, 1u, &source_bytes);
        check(source && std::string_view(source, source_bytes) == gfm);

        // The same owner turn changes width and applies wheel movement;
        // the cancel revision invalidates the cached height, so remeasure
        // the retained GFM host before moving +8px within that message.
        box.set_viewport(184.0f, 160.0f);
        box.update();
        gUIkits::tango::TranscriptScrollAnchor resolved{};
        const auto moved = window.scroll_from_anchor(
            transcript, anchor, 8.0, &resolved);
        check(moved == Status::Updated || moved == Status::Unchanged);
        check(resolved.message_id == 1u && !resolved.follow_tail &&
              std::fabs(resolved.within_message_y - 20.0f) < 2.5f);
        check(window.visible_host(1u) == host1);
        check(std::fabs(viewport->scroll_y() -
                        (host1->y() + 20.0f)) < 2.5f);
        check(window.tracked_heights()->lookup(1u) &&
              window.tracked_heights()->lookup(1u)->measured);
        check(box.resolve_handle(old_handle) == host1);

        // Native cancellation now permits eviction. The recycled host
        // changes its generational UiHandle; no old payload or old height
        // is permitted to leak into the newly admitted C11 message.
        check(tui_transcript_open(transcript, 2u, &evicted) ==
              TUI_TRANSCRIPT_OK && evicted == 1u);
        check(apply(1u, TUI_STREAM_CHUNK, "after eviction") ==
              TUI_TRANSCRIPT_STALE);
        check(apply(2u, TUI_STREAM_BEGIN, {}) == TUI_TRANSCRIPT_OK);
        check(append(2u, "## Fresh response\n\nA new settled message.\n"));
        check(apply(2u, TUI_STREAM_END, {}) == TUI_TRANSCRIPT_OK);
        check(window.show_tail(transcript) == Status::Updated);
        check(window.visible_host(1u) == nullptr);
        check(window.visible_host(2u) == host1);
        check(box.resolve_handle(old_handle) == nullptr);
        check(!window.tracked_heights()->lookup(1u));
        check(window.tracked_heights()->lookup(2u) &&
              window.tracked_heights()->lookup(2u)->measured);
        check(viewport->child_count() == 3u);
        check(box.owned_element_count() <= owned + 48u);
        check(box.cached_style_element_count() <= styles + 48u);
        check(tui_transcript_count(transcript) == 1u);
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("drains real async cancellation and rejects posts after close while virtual history reflows") {
        // A genuine worker only publishes copied C11 packets. Native stream
        // mutation, host remapping, and Box layout occur on the actual
        // tui_app_dispatch_once() UI Owner. Promises establish the producer
        // ordering without sleeping or racing an owner-owned pointer.
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 176.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("race-root")}).set({
              {"width", "100%"},
              {"height", "100%"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({id("race-window")}).set({
              {"width", "75%"},
              {"height", "68px"},
              {"overflow-y", "scroll"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
          });
          layer.rule({cls("tui-virtual-spacer")}).set({
              {"width", "100%"},
              {"flex-shrink", "0"},
              {"height", "var(--tui-virtual-height)"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "race-root");
        auto* viewport = box.create("div", "race-window");
        check(root && viewport);
        if (!root || !viewport) return;
        root->append(viewport);
        box.set_root(root);
        box.update();
        gUIkits::tango::TranscriptWindow window(box, *viewport, 1u);
        window.enable_height_tracking(1u, 24.0f);
        window.enable_virtual_spacers();
        auto* transcript = tui_transcript_create(1u, 4096u, 64u);
        check(transcript != nullptr);
        if (!transcript) return;

        struct Owner {
            tui_transcript_t* transcript;
            gUIkits::tango::TranscriptWindow* window;
            gUIkits::Box* box;
            gUIkits::Element* viewport;
            gUIkits::tango::TranscriptScrollAnchor pending_anchor{};
            gUIkits::tango::TranscriptScrollAnchor resolved{};
            std::size_t accepted = 0u;
            std::size_t stale = 0u;
            std::size_t frames = 0u;
            std::uint64_t evicted_id = 0u;
            bool apply_wheel = false;
            bool valid = true;
        } owner{transcript, &window, &box, viewport};
        const auto update = +[](const tui_async_event_t* event,
                                const void* payload, void* context) -> bool {
            auto& o = *static_cast<Owner*>(context);
            if (!event || !payload ||
                event->payload_size < sizeof(tui_stream_packet_header_t))
                return o.valid = false;
            tui_stream_packet_header_t header{};
            std::memcpy(&header, payload, sizeof(header));
            if (event->type == TUI_STREAM_BEGIN) {
                tui_transcript_message_t previous{};
                if (tui_transcript_get(o.transcript, header.message_id,
                                       &previous) == TUI_TRANSCRIPT_UNKNOWN) {
                    std::uint64_t evicted = 0u;
                    if (tui_transcript_open(
                            o.transcript, header.message_id, &evicted) !=
                        TUI_TRANSCRIPT_OK)
                        return o.valid = false;
                    if (evicted) o.evicted_id = evicted;
                }
            }
            const auto result = tui_transcript_apply(
                o.transcript, event, payload, nullptr);
            if (result == TUI_TRANSCRIPT_STALE) {
                ++o.stale;
                return true;
            }
            if (result != TUI_TRANSCRIPT_OK)
                return o.valid = false;
            ++o.accepted;
            return true;
        };
        const auto view = +[](const void* context, tui_buffer_t*) {
            auto& o = *const_cast<Owner*>(static_cast<const Owner*>(context));
            ++o.frames;
            using Status = gUIkits::tango::TranscriptWindow::Status;
            const Status result = o.apply_wheel
                ? o.window->scroll_from_anchor(
                    o.transcript, o.pending_anchor, 16.0, &o.resolved)
                : o.window->show_tail(o.transcript);
            if (result != Status::Updated && result != Status::Unchanged)
                o.valid = false;
            o.apply_wheel = false;
            o.box->update();
        };
        auto* app = tui_app_create(&owner, keyboard_noop, view, input_noop);
        check(app != nullptr);
        if (!app) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        auto* terminal = tui_app_terminal(app);
        terminal->width = 80;
        terminal->height = 24;
        terminal->front = tui_buffer_create(80, 24);
        terminal->back = tui_buffer_create(80, 24);
        check(terminal->front && terminal->back);
        if (!terminal->front || !terminal->back) {
            tui_app_destroy(app);
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        terminal->initialized = true;
        terminal->color_mode = TUI_COLOR_TRUECOLOR;
        terminal->write_output = mock_terminal_write;
        check(tui_app_set_async_update(app, update));
        auto* queue = tui_app_async_queue(app);
        check(queue != nullptr);
        if (!queue) {
            terminal->initialized = false;
            tui_app_destroy(app);
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        app->needs_redraw = false;

        std::promise<void> first_ready, continue_cancel, second_ready;
        std::promise<void> allow_after_close;
        auto first_future = first_ready.get_future();
        auto cancel_future = continue_cancel.get_future();
        auto second_future = second_ready.get_future();
        auto close_future = allow_after_close.get_future();
        std::atomic<bool> producer_ok{true};
        std::atomic<tui_async_status_t> after_close{
            TUI_ASYNC_INVALID_ARGUMENT};
        std::thread worker([&] {
            const auto post = [&](std::uint64_t id, std::uint32_t type,
                                  std::string_view text) {
                if (text.size() > 64u) return TUI_ASYNC_INVALID_ARGUMENT;
                std::array<unsigned char,
                           sizeof(tui_stream_packet_header_t) + 64u> packet{};
                const tui_stream_packet_header_t header{id};
                std::memcpy(packet.data(), &header, sizeof(header));
                if (!text.empty())
                    std::memcpy(packet.data() + sizeof(header),
                                text.data(), text.size());
                return tui_async_queue_post(queue, type, 1u, packet.data(),
                                            sizeof(header) + text.size(),
                                            nullptr);
            };
            const auto send = [&](std::uint64_t id, std::string_view text) {
                for (std::size_t offset = 0u; offset < text.size();
                     offset += 48u) {
                    if (post(id, TUI_STREAM_CHUNK, text.substr(offset, 48u)) !=
                        TUI_ASYNC_OK)
                        return false;
                }
                return true;
            };
            const std::string gfm =
                "| 中文 | emoji |\n| --- | --- |\n"
                "| 中中 | 😀 |\n\n"
                "```c\nint value(void) {return 1;}\n```\n\n"
                "A long text paragraph with wrapping and 中文.\n\n"
                "Another paragraph across terminal rows.\n\n";
            const bool initial =
                post(1u, TUI_STREAM_BEGIN, {}) == TUI_ASYNC_OK &&
                send(1u, gfm);
            producer_ok.store(initial, std::memory_order_release);
            first_ready.set_value();
            cancel_future.wait();
            const bool second = initial &&
                post(1u, TUI_STREAM_CANCEL, {}) == TUI_ASYNC_OK &&
                post(1u, TUI_STREAM_CHUNK, "late") == TUI_ASYNC_OK &&
                post(2u, TUI_STREAM_BEGIN, {}) == TUI_ASYNC_OK &&
                send(2u, "## Replacement\n\nFresh after cancel.\n\n") &&
                post(2u, TUI_STREAM_END, {}) == TUI_ASYNC_OK;
            producer_ok.store(initial && second, std::memory_order_release);
            second_ready.set_value();
            close_future.wait();
            after_close.store(post(2u, TUI_STREAM_CHUNK, "post-close"),
                              std::memory_order_release);
        });
        const bool initial_delivered =
            first_future.wait_for(std::chrono::seconds(6)) ==
            std::future_status::ready;
        check(initial_delivered);
        if (initial_delivered) {
            check(tui_app_dispatch_once(app));
            check(owner.valid && owner.frames == 1u);
            check(tui_transcript_count(transcript) == 1u);
            check(window.visible_host(1u) != nullptr);
        }
        auto* old_host = window.visible_host(1u);
        auto old_handle = old_host ? box.handle_for(*old_host) :
                                     decltype(box.handle_for(*root)){};
        const bool layout_ready = old_host && viewport->can_scroll_y() &&
                                  viewport->max_scroll_y() > 30.0f;
        check(layout_ready);
        if (layout_ready) {
            check(viewport->set_scroll_offset(0.0f, 12.0f));
            owner.pending_anchor = window.capture_scroll_anchor();
            check(owner.pending_anchor.message_id == 1u &&
                  !owner.pending_anchor.follow_tail);
        }
        continue_cancel.set_value();
        const bool cancel_delivered =
            second_future.wait_for(std::chrono::seconds(6)) ==
            std::future_status::ready;
        check(cancel_delivered);
        if (cancel_delivered && layout_ready) {
            owner.apply_wheel = true;
            box.set_viewport(224.0f, 176.0f);
            box.update();
        }
        // Close admission while CANCEL, stale CHUNK, replacement BEGIN,
        // CHUNK and END are still queued. Closing must NOT discard any of
        // those already copied events, and the worker's subsequent post
        // must observe CLOSED before the queue/Owner are destroyed.
        tui_async_queue_stats_t stats{};
        check(tui_async_queue_get_stats(queue, &stats) == TUI_ASYNC_OK);
        const std::size_t queued_before_close = stats.queued;
        check(queued_before_close >= 5u && !stats.closed);
        check(tui_async_queue_close(queue) == TUI_ASYNC_OK);
        allow_after_close.set_value();
        worker.join();
        check(producer_ok.load(std::memory_order_acquire));
        check(after_close.load(std::memory_order_acquire) ==
              TUI_ASYNC_CLOSED);
        check(tui_async_queue_get_stats(queue, &stats) == TUI_ASYNC_OK);
        check(stats.closed && stats.queued == queued_before_close);

        // The very next real UI Owner dispatch must drain those accepted
        // records in FIFO order even though new admission is closed. Its
        // ONE coalesced frame must reflow the virtual Box and retire #1.
        if (cancel_delivered) {
            check(tui_app_dispatch_once(app));
            check(owner.valid && owner.frames == 2u);
            check(owner.evicted_id == 1u && owner.stale == 1u);
            check(window.visible_host(1u) == nullptr);
            check(window.visible_host(2u) == old_host);
            if (old_host) check(box.resolve_handle(old_handle) == nullptr);
            check(!window.tracked_heights()->lookup(1u));
            check(window.tracked_heights()->lookup(2u) &&
                  window.tracked_heights()->lookup(2u)->measured);
            if (layout_ready) {
                check(owner.resolved.message_id == 2u &&
                      !owner.resolved.follow_tail);
            }
            check(viewport->child_count() == 3u);
        }
        check(tui_async_queue_get_stats(queue, &stats) == TUI_ASYNC_OK);
        check(stats.closed && stats.queued == 0u);
        check(tui_app_pump_messages(app, 128u) == 0u);
        check(box.owned_element_count() <= 72u);
        check(box.cached_style_element_count() <= 72u);
        terminal->initialized = false;
        tui_app_destroy(app);
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("follows the new tail after a hidden message invalidates measured spacer height") {
        // A hidden ACTIVE message changes its generation/sequence revision.
        // Its *previously measured* short height becomes an estimated 400px
        // spacer while the two visible MarkdownWidget hosts stay identical.
        // Follow-tail must use the NEW Box max_scroll_y, not the old one.
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 176.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("tail-root")}).set({
              {"display", "flex"},
              {"flex-direction", "column"},
              {"width", "320px"},
              {"height", "176px"},
          });
          layer.rule({id("tail-window")}).set({
              {"display", "flex"},
              {"flex-direction", "column"},
              {"width", "180px"},
              {"height", "60px"},
              {"overflow-y", "scroll"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "180px"},
              {"flex-shrink", "0"},
          });
          layer.rule({cls("tui-virtual-spacer")}).set({
              {"width", "180px"},
              {"flex-shrink", "0"},
              {"height", "var(--tui-virtual-height)"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "tail-root");
        auto* viewport = box.create("div", "tail-window");
        check(root && viewport);
        if (!root || !viewport) return;
        root->append(viewport);
        box.set_root(root);
        box.update();
        gUIkits::tango::TranscriptWindow window(box, *viewport, 2u);
        window.enable_height_tracking(3u, 400.0f);
        window.enable_virtual_spacers();
        auto* transcript = tui_transcript_create(3u, 4096u, 128u);
        check(transcript != nullptr);
        if (!transcript) return;

        std::uint64_t sequence = 0u;
        const auto emit = [&](std::uint64_t id, std::uint32_t type,
                              std::string_view chunk) {
            if (chunk.size() > 128u) return false;
            std::array<unsigned char,
                       sizeof(tui_stream_packet_header_t) + 128u> packet{};
            const tui_stream_packet_header_t header{id};
            std::memcpy(packet.data(), &header, sizeof(header));
            if (!chunk.empty())
                std::memcpy(packet.data() + sizeof(header),
                            chunk.data(), chunk.size());
            const tui_async_event_t event{
                type, 1u, ++sequence, sizeof(header) + chunk.size()
            };
            return tui_transcript_apply(
                transcript, &event, packet.data(), nullptr) ==
                TUI_TRANSCRIPT_OK;
        };
        bool admitted = true;
        for (std::uint64_t id = 1u; id <= 3u; ++id) {
            std::uint64_t evicted = 99u;
            admitted = admitted &&
                tui_transcript_open(transcript, id, &evicted) ==
                    TUI_TRANSCRIPT_OK && evicted == 0u &&
                emit(id, TUI_STREAM_BEGIN, {}) &&
                emit(id, TUI_STREAM_CHUNK, "Tiny markdown line.\n") &&
                (id == 1u || emit(id, TUI_STREAM_END, {}));
        }
        check(admitted);
        if (!admitted) {
            check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
            return;
        }
        using Status = gUIkits::tango::TranscriptWindow::Status;
        check(window.show(transcript, 0u) == Status::Updated);
        const auto* index = window.tracked_heights();
        check(index && index->lookup(1u).has_value());
        check(index && index->lookup(1u)->measured);
        const float measured_before = index->lookup(1u)->height;
        check(measured_before < 300.0f);
        check(window.show_tail(transcript) == Status::Updated);
        auto* host2 = window.visible_host(2u);
        auto* host3 = window.visible_host(3u);
        check(host2 && host3 && viewport->child_count() == 4u);
        const float previous_max = viewport->max_scroll_y();
        check(viewport->scroll_y() >= previous_max - 1.0f);
        check(window.leading_spacer_height() < 300.0f);

        // The C11 owner still admits content for old active message #1;
        // neither visible message #2 nor #3 has changed.
        check(emit(1u, TUI_STREAM_CHUNK, "More words.\n"));
        check(window.show_tail(transcript) == Status::Updated);
        const float new_max = viewport->max_scroll_y();
        check(new_max >= previous_max + 30.0f);
        check(std::fabs(viewport->scroll_y() - new_max) < 2.0f);
        check(window.leading_spacer_height() > 399.0f);
        check(window.visible_host(1u) == nullptr);
        check(window.visible_host(2u) == host2);
        check(window.visible_host(3u) == host3);
        check(viewport->child_count() == 4u);
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("keeps opt-in virtual spacers and fixed hosts bounded for 128 messages") {
        // Exercise projection churn + explicit scroll-position rewindowing
        // with the real C11 retainer and only two permanent Markdown hosts.
        // This is an owner-only qualification, not an input-event loop.
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 176.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("virtual-root")}).set({
              {"display", "flex"},
              {"flex-direction", "column"},
              {"width", "320px"},
              {"height", "176px"},
          });
          layer.rule({id("virtual-window")}).set({
              {"display", "flex"},
              {"flex-direction", "column"},
              {"width", "200px"},
              {"height", "68px"},
              {"overflow-y", "scroll"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "200px"},
              {"flex-shrink", "0"},
          });
          layer.rule({cls("tui-virtual-spacer")}).set({
              {"width", "200px"},
              {"flex-shrink", "0"},
              {"height", "var(--tui-virtual-height)"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "virtual-root");
        auto* viewport = box.create("div", "virtual-window");
        check(root && viewport);
        if (!root || !viewport) return;
        root->append(viewport);
        box.set_root(root);
        box.update();
        gUIkits::tango::TranscriptWindow window(box, *viewport, 2u);
        window.enable_height_tracking(4u, 24.0f);
        window.enable_virtual_spacers();
        const auto initial_owned = box.owned_element_count();
        auto* transcript = tui_transcript_create(4u, 512u, 64u);
        check(transcript != nullptr);
        if (!transcript) return;
        std::uint64_t sequence = 0u;
        const auto emit = [&](std::uint64_t id, std::uint32_t type,
                              std::string_view text) {
            if (text.size() > 64u) return false;
            std::array<unsigned char,
                       sizeof(tui_stream_packet_header_t) + 64u> data{};
            const tui_stream_packet_header_t header{id};
            std::memcpy(data.data(), &header, sizeof(header));
            if (!text.empty())
                std::memcpy(data.data() + sizeof(header),
                            text.data(), text.size());
            const tui_async_event_t event{
                type, 1u, ++sequence, sizeof(header) + text.size()
            };
            return tui_transcript_apply(
                transcript, &event, data.data(), nullptr) ==
                TUI_TRANSCRIPT_OK;
        };
        using Status = gUIkits::tango::TranscriptWindow::Status;
        bool qualified = true;
        std::size_t peak_owned = initial_owned;
        std::size_t peak_styles = 0u;
        for (std::uint64_t id = 1u; id <= 128u; ++id) {
            std::uint64_t evicted = 0u;
            const auto admitted = tui_transcript_open(transcript, id, &evicted);
            const std::string markdown =
                "## Response " + std::to_string(id) +
                "\n\n中 **stream** with fixed slot reuse.\n\n";
            if (admitted != TUI_TRANSCRIPT_OK ||
                evicted != (id > 4u ? id - 4u : 0u) ||
                !emit(id, TUI_STREAM_BEGIN, {}) ||
                !emit(id, TUI_STREAM_CHUNK, markdown) ||
                !emit(id, TUI_STREAM_END, {})) {
                qualified = false;
                break;
            }
            const auto tail = window.show_tail(transcript);
            if (tail != Status::Updated) {
                qualified = false;
                break;
            }
            const auto* index = window.tracked_heights();
            const auto retained = std::min<std::size_t>(
                4u, static_cast<std::size_t>(id));
            check(window.slot_capacity() == 2u);
            check(window.visible_count() ==
                  std::min<std::size_t>(2u, retained));
            check(viewport->child_count() == window.visible_count() + 2u);
            check(window.visible_host(id) != nullptr);
            check(index && index->size() == retained);
            check(index && index->lookup(id).has_value());
            if (id > 4u) check(index && !index->lookup(id - 4u));
            peak_owned = std::max(peak_owned, box.owned_element_count());
            peak_styles = std::max(
                peak_styles, box.cached_style_element_count());
            check(box.owned_element_count() <= initial_owned + 64u);
            check(box.cached_style_element_count() <= initial_owned + 64u);

            // Simulate a user seeking to the oldest retained coordinate
            // while new messages arrive. The owner must not fabricate DOM.
            const auto browsed = window.show_at_scroll_offset(transcript, 0.0);
            check(browsed == Status::Updated || browsed == Status::Unchanged);
            check(viewport->child_count() == window.visible_count() + 2u);
            check(viewport->scroll_y() < 1.0f);
            const auto returned = window.show_tail(transcript);
            check(returned == Status::Updated || returned == Status::Unchanged);
            check(window.visible_host(id) != nullptr);
            check(box.owned_element_count() <= initial_owned + 64u);
            check(box.cached_style_element_count() <= initial_owned + 64u);
        }
        check(qualified);
        check(tui_transcript_count(transcript) == 4u);
        check(window.visible_count() == 2u);
        std::printf("TUI_VIRTUAL_STRESS turns=128 peak_elements=%zu "
                    "peak_styles=%zu visible_hosts=%zu\n",
                    peak_owned, peak_styles, window.visible_count());
        // Exercise the REAL semantic-anchor / coordinate-scroll path against
        // settled native-retained Markdown, not just the numeric height
        // index or a synthetic scrollbar. Two Box hosts stay permanent.
        // Report p50/p95 per owner turn as a comparable CI baseline.
        constexpr std::size_t kWheelTurns = 96u;
        std::vector<std::int64_t> wheel_us;
        wheel_us.reserve(kWheelTurns);
        bool wheel_ok = qualified;
        std::size_t peak_wheel_elements = box.owned_element_count();
        const auto fast_paths_before = window.in_message_scroll_fast_paths();
        const auto wheel_start = std::chrono::steady_clock::now();
        for (std::size_t turn = 0u; turn < kWheelTurns && wheel_ok; ++turn) {
            const bool backward = (turn & 1u) != 0u;
            const gUIkits::tango::TranscriptScrollAnchor request{
                125u, backward ? 12.0f : 4.0f, false};
            gUIkits::tango::TranscriptScrollAnchor mapped{};
            const auto begin = std::chrono::steady_clock::now();
            const auto status = window.scroll_from_anchor(
                transcript, request, backward ? -8.0 : 8.0, &mapped);
            wheel_us.push_back(
                std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::steady_clock::now() - begin).count());
            wheel_ok = (status == Status::Updated ||
                        status == Status::Unchanged) &&
                mapped.message_id == 125u && !mapped.follow_tail &&
                std::fabs(mapped.within_message_y -
                          (backward ? 4.0f : 12.0f)) < 2.5f &&
                window.visible_host(125u) != nullptr &&
                window.visible_count() == 2u &&
                viewport->child_count() == 4u;
            peak_wheel_elements = std::max(
                peak_wheel_elements, box.owned_element_count());
            check(box.owned_element_count() <= initial_owned + 64u);
            check(box.cached_style_element_count() <= initial_owned + 64u);
        }
        const auto wheel_ms =
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - wheel_start).count();
        check(wheel_ok);
        check(wheel_us.size() == kWheelTurns);
        // All requests remain inside the same already measured Box host.
        // They must take the fast path rather than reconstructing a second
        // native snapshot and Markdown projection in every owner turn.
        check(window.in_message_scroll_fast_paths() -
              fast_paths_before == kWheelTurns);
        if (!wheel_us.empty()) {
            std::sort(wheel_us.begin(), wheel_us.end());
            const auto p50 = wheel_us[wheel_us.size() / 2u];
            const auto p95 = wheel_us[
                (wheel_us.size() - 1u) * 95u / 100u];
            std::printf(
                "TUI_VIRTUAL_WHEEL turns=%zu elapsed_ms=%lld "
                "p50_scroll_us=%lld p95_scroll_us=%lld "
                "peak_elements=%zu visible_hosts=%zu fast_path_hits=%zu\n",
                wheel_us.size(), static_cast<long long>(wheel_ms),
                static_cast<long long>(p50),
                static_cast<long long>(p95), peak_wheel_elements,
                window.visible_count(),
                window.in_message_scroll_fast_paths() - fast_paths_before);
            // Wide growth envelope, not a product frame-time SLA:
            // ASan, LSan, CI architecture and host load differ.
            check(wheel_ms <= 30000);
            check(p95 <= 100000);
        }
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("bounds real transcript projection ownership over 512 owner turns") {
        // Exercise the actual C11 registry + fixed-slot gUIkits window, not a
        // fake list or benchmark-only renderer. Structural budgets are hard
        // assertions; observed p50/p95 timings establish an exact-head CI
        // baseline before choosing any machine-dependent latency threshold.
        constexpr std::uint64_t kMessages = 512u;
        constexpr std::size_t kRetained = 4u;
        constexpr std::size_t kVisible = 3u;
        constexpr std::size_t kMaxChunk = kLongSessionMaxChunk;
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 160.0f);
        box.load_style_layer(
            ([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("root")}).set({
              {"width", "320px"},
              {"height", "160px"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({id("long-window")}).set({
              {"width", "280px"},
              {"height", "96px"},
              {"overflow-y", "scroll"},
              {"display", "flex"},
              {"flex-direction", "column"},
          });
          layer.rule({cls("transcript-message")}).set({
              {"width", "280px"},
              {"flex-shrink", "0"},
          });
          return layer;
        }()));
        auto* root = box.create("div", "root");
        auto* viewport = box.create("div", "long-window");
        check(root && viewport);
        if (!root || !viewport) return;
        root->append(viewport);
        box.set_root(root);
        gUIkits::tango::TranscriptWindow window(box, *viewport, kVisible);
        const std::size_t initial_owned = box.owned_element_count();

        auto* transcript = tui_transcript_create(kRetained, 512u, kMaxChunk);
        check(transcript != nullptr);
        if (!transcript) return;
        std::uint64_t sequence = 0u;
        const auto emit = [&](std::uint64_t id, std::uint32_t type,
                              std::string_view text) {
            if (text.size() > kMaxChunk) return false;
            std::array<unsigned char,
                       sizeof(tui_stream_packet_header_t) +
                           kLongSessionMaxChunk> data{};
            const tui_stream_packet_header_t header{id};
            std::memcpy(data.data(), &header, sizeof(header));
            if (!text.empty())
                std::memcpy(data.data() + sizeof(header),
                            text.data(), text.size());
            const tui_async_event_t event{
                type, 1u, ++sequence, sizeof(header) + text.size()
            };
            return tui_transcript_apply(
                transcript, &event, data.data(), nullptr) ==
                TUI_TRANSCRIPT_OK;
        };

        std::vector<std::int64_t> update_us;
        update_us.reserve(static_cast<std::size_t>(kMessages));
        std::size_t peak_owned = initial_owned;
        std::size_t peak_cached_styles = 0u;
        const auto session_start = std::chrono::steady_clock::now();
        bool all_accepted = true;
        for (std::uint64_t id = 1u; id <= kMessages; ++id) {
            std::uint64_t evicted = 0u;
            if (tui_transcript_open(transcript, id, &evicted) !=
                    TUI_TRANSCRIPT_OK ||
                evicted != (id > kRetained ? id - kRetained : 0u)) {
                all_accepted = false;
                break;
            }
            const std::string markdown =
                "# Response " + std::to_string(id) +
                "\n\nStreaming 中 **content**.\n";
            if (!emit(id, TUI_STREAM_BEGIN, {}) ||
                !emit(id, TUI_STREAM_CHUNK, markdown) ||
                !emit(id, TUI_STREAM_END, {})) {
                all_accepted = false;
                break;
            }

            const auto start = std::chrono::steady_clock::now();
            const auto status = window.show_tail(transcript);
            box.update();
            update_us.push_back(
                std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::steady_clock::now() - start).count());
            peak_owned = std::max(peak_owned, box.owned_element_count());
            peak_cached_styles = std::max(
                peak_cached_styles, box.cached_style_element_count());
            const auto expected_visible = std::min<std::size_t>(
                kVisible, static_cast<std::size_t>(id));
            const auto expected_retained = std::min<std::size_t>(
                kRetained, static_cast<std::size_t>(id));
            check(status == gUIkits::tango::TranscriptWindow::Status::Updated);
            check(window.slot_capacity() == kVisible);
            check(window.visible_count() == expected_visible);
            check(viewport->child_count() == expected_visible);
            check(window.visible_host(id) != nullptr);
            check(tui_transcript_count(transcript) == expected_retained);
            // These budgets cover Box-owned projections and pointer-keyed
            // style baselines. LSan independently checks teardown leaks.
            check(box.owned_element_count() <= initial_owned + 32u);
            check(box.cached_style_element_count() <= initial_owned + 32u);
        }
        const auto elapsed_ms =
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - session_start).count();
        check(all_accepted);
        check(update_us.size() == static_cast<std::size_t>(kMessages));
        if (!update_us.empty()) {
            std::sort(update_us.begin(), update_us.end());
            const auto p50 = update_us[update_us.size() / 2u];
            const auto p95 = update_us[
                (update_us.size() - 1u) * 95u / 100u];
            std::printf(
                "TUI_LONG_SESSION iterations=%zu elapsed_ms=%lld "
                "p50_update_us=%lld p95_update_us=%lld "
                "peak_box_elements=%zu peak_style_baselines=%zu\n",
                update_us.size(), static_cast<long long>(elapsed_ms),
                static_cast<long long>(p50),
                static_cast<long long>(p95),
                peak_owned, peak_cached_styles);
            // Coarse CI regression envelope with substantial headroom over
            // measured ASan/UBSan and LSan baselines, not a product latency
            // SLA: pathological CPU growth must fail rather than just log.
            check(elapsed_ms <= 30000);
            check(p95 <= 50000);
        }
        check(tui_transcript_destroy(transcript) == TUI_TRANSCRIPT_OK);
    }

    it("retires intermediate Markdown projections during repeated owner updates") {
        gUIkits::Box box(nullptr);
        box.set_viewport(320.0f, 120.0f);
        auto* root = box.create("div", "root");
        auto* host = box.create_widget<gUIkits::MarkdownWidget>(
            "div", "repeated", "");
        check(root && host && host->widget);
        if (!root || !host || !host->widget) return;
        root->append(host);
        box.set_root(root);
        auto* widget = static_cast<gUIkits::MarkdownWidget*>(host->widget);
        for (unsigned i = 0u; i < 120u; ++i) {
            check(widget->append_markdown("x") ==
                  gUIkits::MarkdownAppendStatus::Appended);
            widget->update(0.0f, *host);
            box.update();
            // This document has one paragraph regardless of stream length.
            // Previously detached projections and style records must not
            // accumulate across UI-owner turns.
            check(host->child_count() == 1u);
            check(box.owned_element_count() <= 32u);
            check(box.cached_style_element_count() <= 32u);
        }
        check(widget->markdown() == std::string(120u, 'x'));
        check(host->child_count() == 1u);
    }

    it("converges incomplete GFM tables and fenced code across owner turns") {
        gUIkits::Box box(nullptr);
        auto* root = box.create("div", "markdown-batches");
        auto* host = box.create_widget<gUIkits::MarkdownWidget>(
            "div", "markdown", "");
        check(root && host && host->widget);
        if (!root || !host || !host->widget) return;
        root->append(host);
        box.set_root(root);
        auto* widget = static_cast<gUIkits::MarkdownWidget*>(host->widget);

        const tui_async_queue_config_t config{16u, 128u};
        auto* queue = tui_async_queue_create(&config);
        auto* stream = tui_stream_create(kMessageId, 512u, 32u);
        check(queue && stream);
        if (!queue || !stream) {
            if (stream) (void)tui_stream_destroy(stream);
            if (queue) {
                (void)tui_async_queue_close(queue);
                (void)tui_async_queue_destroy(queue);
            }
            return;
        }

        const auto pump = [&](std::size_t expected) {
            std::array<unsigned char, 128u> payload{};
            tui_async_event_t event{};
            std::size_t accepted = 0u;
            for (;;) {
                auto result = tui_async_queue_try_pop(
                    queue, &event, payload.data(), payload.size());
                if (result == TUI_ASYNC_EMPTY) break;
                check(result == TUI_ASYNC_OK);
                if (result != TUI_ASYNC_OK) break;
                const auto stream_result = tui_stream_apply(
                    stream, &event, payload.data());
                if (stream_result == TUI_STREAM_STALE) continue;
                check(stream_result == TUI_STREAM_OK);
                if (stream_result != TUI_STREAM_OK) break;
                ++accepted;
                if (event.type == TUI_STREAM_BEGIN) {
                    widget->set_markdown("");
                } else if (event.type == TUI_STREAM_CHUNK) {
                    const auto prefix = sizeof(tui_stream_packet_header_t);
                    check(event.payload_size >= prefix);
                    if (event.payload_size < prefix) break;
                    const auto delta = std::string_view(
                        reinterpret_cast<const char*>(payload.data() + prefix),
                        event.payload_size - prefix);
                    check(widget->append_markdown(delta) ==
                          gUIkits::MarkdownAppendStatus::Appended);
                }
            }
            check(accepted == expected);
            widget->update(0.0f, *host);
        };

        const std::string first = "# Title\n\n| H | V |\n|---|";
        const std::string second = "---|\n| 中 | A |\n\n";
        const std::string fence(3u, char(0x60));
        const std::string code_start = fence + "c\nint x = 1;\n";
        const std::string code_end = fence + "\n";
        const std::string source = first + second + code_start + code_end;

        check(submit(queue, TUI_STREAM_BEGIN, 4u, {}));
        check(submit(queue, TUI_STREAM_CHUNK, 4u, first));
        pump(2u);
        check(widget->markdown() == first);

        check(submit(queue, TUI_STREAM_CHUNK, 4u, second));
        check(submit(queue, TUI_STREAM_CHUNK, 4u, code_start));
        check(submit(queue, TUI_STREAM_CHUNK, 4u, code_end));
        check(submit(queue, TUI_STREAM_END, 4u, {}));
        pump(4u);
        check(widget->markdown() == source);
        check(host->child_count() == 3u);
        if (host->child_count() == 3u) {
            check(host->child_at(0u)->has_class(gUIkits::graphics::Symbol("h1")));
            check(host->child_at(1u)->has_class(gUIkits::graphics::Symbol("md-table")));
            check(host->child_at(2u)->has_class(gUIkits::graphics::Symbol("md-code-block")));
        }
        gUIkits::Box reference(nullptr);
        auto* root_reference = reference.create("div", "reference");
        auto* one_shot = reference.create_widget<gUIkits::MarkdownWidget>(
            "div", "md-reference", source);
        check(root_reference && one_shot && one_shot->widget);
        if (root_reference && one_shot && one_shot->widget) {
            root_reference->append(one_shot);
            reference.set_root(root_reference);
            one_shot->widget->update(0.0f, *one_shot);
            check(host->child_count() == one_shot->child_count());
        }

        // A new generation replaces the current projection. Once cancelled,
        // a queued old chunk may still dequeue but must not reach gUIkits.
        check(submit(queue, TUI_STREAM_BEGIN, 5u, {}));
        check(submit(queue, TUI_STREAM_CHUNK, 5u, "# Cancelled\n"));
        check(submit(queue, TUI_STREAM_CANCEL, 5u, {}));
        check(submit(queue, TUI_STREAM_CHUNK, 5u, "late"));
        pump(3u);
        check(widget->markdown() == "# Cancelled\n");
        tui_stream_snapshot_t snapshot{};
        check(tui_stream_get_snapshot(stream, &snapshot) == TUI_STREAM_OK);
        check(snapshot.state == TUI_STREAM_CANCELLED);

        check(tui_async_queue_close(queue) == TUI_ASYNC_OK);
        check(tui_async_queue_destroy(queue) == TUI_ASYNC_OK);
        check(tui_stream_destroy(stream) == TUI_STREAM_OK);
    }
}
