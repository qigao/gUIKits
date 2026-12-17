#include "application.h"

#include <graphics/tango.h>
#include <tui.h>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace {

using gUIkits::KeyCode;
using namespace std::chrono_literals;

constexpr int shift_flag = 0x1000;
constexpr int pointer_message = 0x2000;
// Tango 0.0.15 dispatches update immediately after event_map on the UI
// thread. Copy the event because the mapping callback only returns an int.
thread_local tui_event_t pointer_event{};
constexpr std::uint32_t tick_message = 1;

// The clock publishes ticks. The Tango owner thread is the sole UI/model writer.
class QueueClock {
public:
    explicit QueueClock(tui_async_queue_t* queue) : queue_(queue), thread_([this] { run(); }) {}

    ~QueueClock() {
        {
            const std::lock_guard lock(mutex_);
            stopping_ = true;
        }
        wake_.notify_one();
        thread_.join();
    }

    void arm(std::uint64_t generation) {
        {
            const std::lock_guard lock(mutex_);
            if (generation_ == generation) return;
            generation_ = generation;
        }
        wake_.notify_one();
    }

private:
    void run() {
        std::unique_lock lock(mutex_);
        for (;;) {
            wake_.wait(lock, [this] { return stopping_ || generation_ != 0; });
            if (stopping_) return;
            const auto generation = generation_;
            if (wake_.wait_for(lock, 160ms, [this, generation] {
                    return stopping_ || generation_ != generation;
                })) continue;

            const auto status = tui_async_queue_post(queue_, tick_message, generation, nullptr, 0, nullptr);
            if (status == TUI_ASYNC_CLOSED) return;
            if (status != TUI_ASYNC_OK && status != TUI_ASYNC_FULL) {
                tui_async_queue_close(queue_);
                return;
            }
        }
    }

    tui_async_queue_t* queue_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::uint64_t generation_ = 0;
    bool stopping_ = false;
    std::thread thread_;
};

struct Host {
    tango_demo::Application* ui = nullptr;
    QueueClock* clock = nullptr;
    tui_async_queue_t* mailbox = nullptr;
    std::exception_ptr error;
    bool quit = false;
};

int map_input(const tui_event_t* event) {
    if (tui_event_is_mouse(event)) {
        pointer_event = *event;
        return pointer_message;
    }
    if (tui_event_is_char(event, 'q') || tui_event_is_char(event, 'Q') || tui_event_is_ctrl(event, 'c'))
        return static_cast<int>(KeyCode::Q);
    if (!tui_event_is_key(event) || (event->mod & (TUI_MOD_ALT | TUI_MOD_CTRL))) return -1;

    switch (event->key) {
    case TUI_KEY_TAB: return static_cast<int>(KeyCode::Tab) | (event->mod & TUI_MOD_SHIFT ? shift_flag : 0);
    case TUI_KEY_ENTER: return static_cast<int>(KeyCode::Enter);
    case TUI_KEY_SPACE: return static_cast<int>(KeyCode::Space);
    case TUI_KEY_ESCAPE: return static_cast<int>(KeyCode::Escape);
    case TUI_KEY_LEFT: return static_cast<int>(KeyCode::Left);
    case TUI_KEY_RIGHT: return static_cast<int>(KeyCode::Right);
    case TUI_KEY_UP: return static_cast<int>(KeyCode::Up);
    case TUI_KEY_DOWN: return static_cast<int>(KeyCode::Down);
    case TUI_KEY_PAGE_UP: return static_cast<int>(KeyCode::PageUp);
    case TUI_KEY_PAGE_DOWN: return static_cast<int>(KeyCode::PageDown);
    default: return -1;
    }
}

bool mouse_update(const tui_event_t* event, void* model) {
    auto& host = *static_cast<Host*>(model);
    using namespace stun::graphics::tango;
    using gUIkits::Event;
    using gUIkits::MouseButton;
    // Hit test the center of the terminal cell in gUIkits layout coordinates.
    const float x = (event->x + 0.5f) * cell_width;
    const float y = (event->y + 0.5f) * cell_height;
    auto input = Event::mouse_move(x, y);
    if (event->key == TUI_KEY_MOUSE_WHEEL_UP || event->key == TUI_KEY_MOUSE_WHEEL_DOWN) {
        input = Event::mouse_wheel(x, y, 0, event->key == TUI_KEY_MOUSE_WHEEL_UP ? 1.f : -1.f);
    } else if (event->type != TUI_EVENT_MOUSE_MOVE) {
        const auto button = event->key == TUI_KEY_MOUSE_RIGHT ? MouseButton::Right :
                            event->key == TUI_KEY_MOUSE_MIDDLE ? MouseButton::Middle : MouseButton::Left;
        input = event->type == TUI_EVENT_MOUSE_PRESS ? Event::mouse_down(x, y, button)
                                                     : Event::mouse_up(x, y, button);
    }
    if (event->mod & TUI_MOD_CTRL) input.mods |= static_cast<int>(gUIkits::KeyMod::Control);
    if (event->mod & TUI_MOD_ALT) input.mods |= static_cast<int>(gUIkits::KeyMod::Alt);
    if (event->mod & TUI_MOD_SHIFT) input.mods |= static_cast<int>(gUIkits::KeyMod::Shift);
    try {
        host.ui->pointer(input);
        host.clock->arm(host.ui->active_generation());
        return true;
    } catch (...) {
        host.error = std::current_exception();
        return false;
    }
}

bool update(int message, void* model) {
    if (message == pointer_message) return mouse_update(&pointer_event, model);
    auto& host = *static_cast<Host*>(model);
    const auto key = static_cast<KeyCode>(message & ~shift_flag);
    const int mods = message & shift_flag ? static_cast<int>(gUIkits::KeyMod::Shift) : 0;
    try {
        host.quit = !host.ui->input(key, mods);
        host.clock->arm(host.ui->active_generation());
        return !host.quit;
    } catch (...) {
        host.error = std::current_exception();
        return false;
    }
}

void view(const void* model, tui_buffer_t* buffer) {
    auto& host = *const_cast<Host*>(static_cast<const Host*>(model));
    try {
        host.ui->draw(buffer->width, buffer->height);
    } catch (...) {
        host.error = std::current_exception();
        tui_async_queue_close(host.mailbox);
    }
}

bool receive(const tui_async_event_t* event, const void*, void* model) {
    auto& host = *static_cast<Host*>(model);
    if (host.error) return false;
    try {
        if (event->type == tick_message) host.ui->tick(event->generation);
        host.clock->arm(host.ui->active_generation());
        return true;
    } catch (...) {
        host.error = std::current_exception();
        return false;
    }
}

} // namespace

int main() {
    try {
        Host host;
        const std::unique_ptr<tui_app_t, decltype(&tui_app_destroy)> app(
            tui_app_create(&host, update, view, map_input), &tui_app_destroy);
        if (!app || !tui_app_set_async_update(app.get(), receive))
            throw std::runtime_error("Could not create the Tango app");

        host.mailbox = tui_app_async_queue(app.get());
        auto renderer = stun::graphics::tango::create_renderer(tui_app_terminal(app.get()));
        tango_demo::Application ui(*renderer);
        QueueClock clock(host.mailbox);
        host.ui = &ui;
        host.clock = &clock;
        tui_app_run(app.get());
        if (host.error) std::rethrow_exception(host.error);
        if (!host.quit) throw std::runtime_error("Tango could not complete the terminal session");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "guikits_tango_demo: %s\n", error.what());
        return 1;
    }
}
