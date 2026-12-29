#include <editor_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/components/markdown_widget.h>
#include <graphics/tango.h>
#include <tui.h>
#include <tui_stream.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

namespace {

using namespace std::chrono_literals;
namespace terminal = gUIkits::graphics::tango;

constexpr uint64_t message_id = 1;
constexpr std::size_t chunk_size = 29;
constexpr std::string_view sample = u8R"md(# Markdown over Tango

Lucid highlights the source in **real time**.

## Unicode

The same text reaches both panes: 你好, café, 🇸🇬 👍🏽 👩🏽‍💻 ❤️.

> Even a quote arrives in chunks.

## Checklist

- [x] Post bytes to the Tango mailbox
- [x] Append complete UTF-8 to Lucid
- [x] Render the Markdown preview

## Code

```cpp
for (auto chunk : stream) {
    publish(chunk);
}
```

## Reading the stream

Press Home to read from the beginning.
Press End to follow the newest content again.

### End of stream

Both panes received the same Markdown.
)md";

gUIkits::StyleLayerSpec styles_layer() {
  using namespace gUIkits;
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  layer.rule({id("console")}).apply("w-full h-full flex flex-col bg-[#101923] text-[#dce8f5]");
  layer.rule({
      {id("console")},
      {id("console"), tag("*")}
  }).apply("text-[16px] leading-[16px]");
  layer.rule({
      {id("status")},
      {id("keys")},
      {cls("pane-title")}
  }).apply("h-[16px] shrink-0 whitespace-nowrap overflow-hidden").set("padding", "0 8px");
  layer.rule({id("status")}).apply("text-[#8de8cf] bg-[#1c3440]").set("font-weight", "bold");
  layer.rule({id("keys")}).apply("text-[#aabed0] bg-[#1c3440]");
  layer.rule({id("panes")}).apply("flex flex-row min-h-[0]").set("flex", "1");
  layer.rule({cls("pane")}).apply("flex flex-col min-w-[0] min-h-[0]").set("flex", "1");
  layer.rule({cls("pane-title")}).apply("text-[#b7cbdc] bg-[#273748]");
  layer.rule({cls("pane").has_attr("data-active"), cls("pane-title")}).apply("text-[#101923] bg-[#8de8cf]").set("font-weight", "bold");
  layer.rule({
      {id("panes").attr("data-view", "source"), id("preview-pane")},
      {id("panes").attr("data-view", "preview"), id("source-pane")}
  }).apply("hidden");
  layer.rule({id("source")}).apply("min-h-[0] bg-[#121e2a]").set({
      {"flex", "1"},
      {"--editor-gutter-bg", "#1b2b39"},
      {"--editor-keyword", "#82bfff"},
      {"--editor-type", "#d4adf2"},
      {"--editor-constant", "#f0b78b"},
      {"--editor-string", "#a3d58e"},
      {"--editor-punctuation", "#9bb4d1"},
  });
  layer.rule({id("preview-scroll")}).apply("min-h-[0]").set({
      {"flex", "1"},
      {"overflow-y", "scroll"},
      {"padding", "0 8px"},
  });
  layer.rule({id("markdown")}).apply("w-full flex flex-col");
  layer.rule({
      {id("markdown"), cls("md-p")},
      {id("markdown"), cls("md-header")}
  }).apply("flex flex-row flex-wrap").set("white-space", "pre-wrap");
  layer.rule({id("markdown"), cls("md-header")}).apply("text-[#8de8cf]").set("font-weight", "bold");
  layer.rule({id("markdown"), cls("md-strong")}).apply("text-[#f0b78b]").set("font-weight", "bold");
  layer.rule({id("markdown"), cls("md-quote")}).apply("text-[#adc9e0] pl-[16px]");
  layer.rule({id("markdown"), cls("md-code-block")}).apply("text-[#a3d58e] pl-[8px]");
  layer.rule({
      {id("markdown"), cls("md-code-line")},
      {id("markdown"), cls("md-code-line"), tag("span")}
  }).set("white-space", "pre");
  layer.rule({id("markdown"), cls("md-task-item")}).apply("flex flex-row gap-[8px]");
  return layer;
}

class Console {
public:
    explicit Console(gUIkits::graphics::Renderer& renderer)
        : box_(&renderer), stream_(tui_stream_create(message_id, sample.size(), chunk_size),
                                  &tui_stream_destroy) {
        if (!stream_) throw std::runtime_error("Could not create the Markdown stream");

        auto* root = box_.create("div", "console");
        status_ = label(*root, "status", "Markdown | Waiting for stream");
        panes_ = box_.create("div", "panes");
        root->append(panes_);
        label(*root, "keys", u8"Tab pane  ↑↓ PgUp/Dn  Home/End  Q quit");

        source_pane_ = pane("source-pane", "Lucid source");
        source_ = box_.create_widget<lucid::EditorWidget>("div", "source");
        source_pane_->append(source_);
        document_ = std::make_shared<lucid::Document>(box_.clipboard_port(),
                                                     std::filesystem::path{}, "", "markdown");
        document_->read_only = true;
        static_cast<lucid::EditorWidget*>(source_->widget)->set_document(document_);

        preview_pane_ = pane("preview-pane", "Markdown preview");
        preview_scroll_ = box_.create("div", "preview-scroll");
        preview_pane_->append(preview_scroll_);
        auto* preview = box_.create_widget<gUIkits::MarkdownWidget>("div", "markdown", "");
        preview_scroll_->append(preview);
        markdown_ = static_cast<gUIkits::MarkdownWidget*>(preview->widget);

        box_.set_root(root);
        box_.load_style_layer(styles_layer());
    }

    void receive(const tui_async_event_t& event, const void* payload) {
        if (tui_stream_apply(stream_.get(), &event, payload) != TUI_STREAM_OK)
            throw std::runtime_error("Tango rejected a Markdown stream packet");
        if (event.type == TUI_STREAM_BEGIN) status_->set_text("Markdown | Streaming");
        if (event.type == TUI_STREAM_END) status_->set_text("Markdown | Complete");

        // Tango exposes only complete UTF-8. Both widgets consume the same suffix.
        std::size_t size = 0;
        const char* text = tui_stream_text(stream_.get(), &size);
        const auto delta = std::string_view(text, size).substr(markdown_->markdown().size());
        if (delta.empty()) return;
        if (markdown_->append_markdown(delta) != gUIkits::MarkdownAppendStatus::Appended)
            throw std::runtime_error("Could not append to the Markdown preview");

        auto& commands = document_->commands;
        const int row = document_->view.row;
        const int column = document_->view.column;
        commands.moveDocEnd(false);
        commands.typeText(std::string(delta));
        if (!follow_source_) commands.setCursor(row, column);
    }

    void navigate(int key) {
        if (key == TUI_KEY_TAB) {
            preview_active_ = !preview_active_;
        } else if (preview_active_) {
            navigate_preview(key);
        } else {
            navigate_source(key);
        }
    }

    void draw(int columns, int rows) {
        const bool wide = columns >= 88;
        panes_->set_attribute("data-view", wide ? "both" : preview_active_ ? "preview" : "source");
        auto* active = preview_active_ ? preview_pane_ : source_pane_;
        auto* inactive = preview_active_ ? source_pane_ : preview_pane_;
        active->set_attribute("data-active");
        inactive->remove_attribute("data-active");

        box_.set_viewport(columns * terminal::cell_width, rows * terminal::cell_height);
        box_.update_time(0);
        box_.update();
        if (wide || preview_active_) {
            const float y = follow_preview_ ? preview_scroll_->max_scroll_y() : preview_position_;
            if (preview_scroll_->set_scroll_offset(0, y)) box_.update();
        }
    }

private:
    gUIkits::Element* label(gUIkits::Element& parent, const char* id, const char* text) {
        auto* element = box_.create("div", id);
        element->set_text(text);
        parent.append(element);
        return element;
    }

    gUIkits::Element* pane(const char* id, const char* title) {
        auto* element = box_.create("div", id);
        element->set_classes("pane");
        panes_->append(element);
        label(*element, "", title)->set_classes("pane-title");
        return element;
    }

    void navigate_source(int key) {
        auto& commands = document_->commands;
        const int page = std::max(1, static_cast<int>(source_->height() / terminal::cell_height) - 1);
        switch (key) {
        case TUI_KEY_UP: commands.moveUp(false); break;
        case TUI_KEY_DOWN: commands.moveDown(false); break;
        case TUI_KEY_LEFT: commands.moveLeft(false); break;
        case TUI_KEY_RIGHT: commands.moveRight(false); break;
        case TUI_KEY_PAGE_UP: commands.moveLines(-page, false); break;
        case TUI_KEY_PAGE_DOWN: commands.moveLines(page, false); break;
        case TUI_KEY_HOME: commands.moveDocStart(false); break;
        case TUI_KEY_END: commands.moveDocEnd(false); break;
        }
        const int last = document_->state.lineCount() - 1;
        const bool at_end = document_->view.row == last &&
            document_->view.column == document_->state.lineLength(last);
        follow_source_ = key != TUI_KEY_HOME && at_end;
    }

    void navigate_preview(int key) {
        const float cell = terminal::cell_height;
        const float page = std::max(cell, preview_scroll_->height() - cell);
        switch (key) {
        case TUI_KEY_UP: preview_scroll_->scroll_by(0, -cell); break;
        case TUI_KEY_DOWN: preview_scroll_->scroll_by(0, cell); break;
        case TUI_KEY_PAGE_UP: preview_scroll_->scroll_by(0, -page); break;
        case TUI_KEY_PAGE_DOWN: preview_scroll_->scroll_by(0, page); break;
        case TUI_KEY_HOME: preview_scroll_->set_scroll_offset(0, 0); break;
        case TUI_KEY_END:
            preview_scroll_->set_scroll_offset(0, preview_scroll_->max_scroll_y());
            break;
        default: return;
        }
        preview_position_ = preview_scroll_->scroll_y();
        follow_preview_ = key != TUI_KEY_HOME && preview_position_ >= preview_scroll_->max_scroll_y();
    }

    gUIkits::Box box_;
    std::unique_ptr<tui_stream_t, decltype(&tui_stream_destroy)> stream_;
    std::shared_ptr<lucid::Document> document_;
    gUIkits::Element* status_ = nullptr;
    gUIkits::Element* panes_ = nullptr;
    gUIkits::Element* source_pane_ = nullptr;
    gUIkits::Element* source_ = nullptr;
    gUIkits::Element* preview_pane_ = nullptr;
    gUIkits::Element* preview_scroll_ = nullptr;
    gUIkits::MarkdownWidget* markdown_ = nullptr;
    float preview_position_ = 0;
    bool preview_active_ = false;
    bool follow_source_ = true;
    bool follow_preview_ = true;
};

int map_input(const tui_event_t* event) {
    if (tui_event_is_char(event, 'q') || tui_event_is_char(event, 'Q') || tui_event_is_ctrl(event, 'c'))
        return TUI_KEY_ESCAPE;
    if (!tui_event_is_key(event)) return -1;
    switch (event->key) {
    case TUI_KEY_ESCAPE: case TUI_KEY_TAB:
    case TUI_KEY_UP: case TUI_KEY_DOWN: case TUI_KEY_LEFT: case TUI_KEY_RIGHT:
    case TUI_KEY_PAGE_UP: case TUI_KEY_PAGE_DOWN: case TUI_KEY_HOME: case TUI_KEY_END:
        return event->key;
    default:
        return -1;
    }
}

struct Owner {
    Console* console = nullptr;
    tui_async_queue_t* queue = nullptr;
    std::exception_ptr failure;
    bool drew_frame = false;
    bool quit = false;
};

bool update(int key, void* model) {
    auto& owner = *static_cast<Owner*>(model);
    if (key == TUI_KEY_ESCAPE) {
        owner.quit = true;
        return false;
    }
    try {
        owner.console->navigate(key);
        return true;
    } catch (...) {
        owner.failure = std::current_exception();
        return false;
    }
}

void view(const void* model, tui_buffer_t* buffer) {
    auto& owner = *static_cast<Owner*>(const_cast<void*>(model));
    try {
        owner.console->draw(buffer->width, buffer->height);
        owner.drew_frame = true;
    } catch (...) {
        owner.failure = std::current_exception();
        tui_async_queue_close(owner.queue);
    }
}

bool receive(const tui_async_event_t* event, const void* payload, void* model) {
    auto& owner = *static_cast<Owner*>(model);
    if (owner.failure) return false;
    try {
        owner.console->receive(*event, payload);
        return true;
    } catch (...) {
        owner.failure = std::current_exception();
        return false;
    }
}

tui_async_status_t post(tui_async_queue_t* queue, uint32_t type, std::string_view text = {}) {
    const tui_stream_packet_header_t header{message_id};
    std::array<char, sizeof(header) + chunk_size> packet{};
    std::memcpy(packet.data(), &header, sizeof(header));
    if (!text.empty()) std::memcpy(packet.data() + sizeof(header), text.data(), text.size());
    return tui_async_queue_post(queue, type, 1, packet.data(), sizeof(header) + text.size(), nullptr);
}

void produce(tui_async_queue_t* queue, const std::atomic_bool& stopping) {
    auto send = [queue, &stopping](uint32_t type, std::string_view text = {}) {
        if (stopping.load()) return false;
        const auto status = post(queue, type, text);
        if (status != TUI_ASYNC_OK && status != TUI_ASYNC_CLOSED) tui_async_queue_close(queue);
        return status == TUI_ASYNC_OK;
    };

    if (!send(TUI_STREAM_BEGIN)) return;
    for (std::size_t offset = 0; offset < sample.size(); offset += chunk_size) {
        std::this_thread::sleep_for(125ms);
        if (!send(TUI_STREAM_CHUNK, sample.substr(offset, chunk_size))) return;
    }
    send(TUI_STREAM_END);
}

} // namespace

int main() {
    try {
        Owner owner;
        const std::unique_ptr<tui_app_t, decltype(&tui_app_destroy)> app(
            tui_app_create(&owner, update, view, map_input), &tui_app_destroy);
        if (!app || !tui_app_set_async_update(app.get(), receive))
            throw std::runtime_error("Could not create the Tango app");

        auto renderer = terminal::create_renderer(tui_app_terminal(app.get()));
        Console console(*renderer);
        owner.console = &console;
        owner.queue = tui_app_async_queue(app.get());

        std::atomic_bool stopping = false;
        std::thread worker(produce, owner.queue, std::cref(stopping));
        tui_app_run(app.get());
        stopping.store(true);
        worker.join();

        if (owner.failure) std::rethrow_exception(owner.failure);
        if (!owner.quit) {
            throw std::runtime_error(owner.drew_frame ? "Tango stopped before receiving Quit"
                                                     : "Could not initialize an interactive Tango terminal");
        }
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "tango_markdown_demo: %s\n", error.what());
        return 1;
    }
}
