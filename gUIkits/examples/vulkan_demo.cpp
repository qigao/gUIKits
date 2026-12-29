#include "glfw_vulkan.h"
#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include "win32_ime_helper.h"
#endif
#include <graphics/gcanvas.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/host_bridge.h>
#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/label_widget.h>
#include <gUIkits/components/progressbar_widget.h>
#include <gUIkits/components/textarea_widget.h>
#include "host_input_bridge.h"
#include "host_media_bridge.h"
#include "renderer_capability_label.h"

#include <iostream>
#include <memory>
#include <string>

namespace {

gUIkits::StyleLayerSpec kStyles_layer() {
  using namespace gUIkits;
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  layer.rule({id("root")}).apply("w-full h-full flex flex-col gap-[14px] p-[24px] bg-[#101418]");
  layer.rule({id("hero")}).apply("flex flex-col gap-[8px] p-[20px] bg-[#172026] rounded-[10px]");
  layer.rule({id("title")}).apply("text-[26px] text-[#d8f3ff]");
  layer.rule({id("subtitle")}).apply("text-[13px] text-[#8fb8c9]");
  layer.rule({id("backend-note")}).apply("text-[12px] text-[#6f94a2]");
  layer.rule({id("controls")}).apply("flex flex-row gap-[10px] items-center");
  layer.rule({id("search")}).apply("w-[260px] h-[36px]");
  layer.rule({id("editor")}).apply("w-full h-[110px]");
  layer.rule({id("progress")}).apply("w-full h-[18px]");
  layer.rule({cls("btn-ghost")}).apply("bg-[#1f313a] text-[#d8f3ff]");
  return layer;
}

bool load_demo_fonts(gUIkits::graphics::Renderer& renderer) {
    bool ok = false;
    ok |= renderer.register_font("Arial", "C:/Windows/Fonts/arial.ttf");
    ok |= renderer.register_font("Consolas", "C:/Windows/Fonts/consola.ttf");
    ok |= renderer.register_font("Segoe UI", "C:/Windows/Fonts/segoeui.ttf");
    return ok;
}

gUIkits::MouseButton glfw_to_button(int button) {
    switch (button) {
        case GLFW_MOUSE_BUTTON_RIGHT: return gUIkits::MouseButton::Right;
        case GLFW_MOUSE_BUTTON_MIDDLE: return gUIkits::MouseButton::Middle;
        default: return gUIkits::MouseButton::Left;
    }
}

gUIkits::KeyCode glfw_to_keycode(int key) {
    switch (key) {
        case GLFW_KEY_LEFT: return gUIkits::KeyCode::Left;
        case GLFW_KEY_RIGHT: return gUIkits::KeyCode::Right;
        case GLFW_KEY_UP: return gUIkits::KeyCode::Up;
        case GLFW_KEY_DOWN: return gUIkits::KeyCode::Down;
        case GLFW_KEY_HOME: return gUIkits::KeyCode::Home;
        case GLFW_KEY_END: return gUIkits::KeyCode::End;
        case GLFW_KEY_PAGE_UP: return gUIkits::KeyCode::PageUp;
        case GLFW_KEY_PAGE_DOWN: return gUIkits::KeyCode::PageDown;
        case GLFW_KEY_BACKSPACE: return gUIkits::KeyCode::Backspace;
        case GLFW_KEY_DELETE: return gUIkits::KeyCode::Delete;
        case GLFW_KEY_ENTER: return gUIkits::KeyCode::Enter;
        case GLFW_KEY_TAB: return gUIkits::KeyCode::Tab;
        case GLFW_KEY_ESCAPE: return gUIkits::KeyCode::Escape;
        case GLFW_KEY_SPACE: return gUIkits::KeyCode::Space;
        default:
            if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) {
                return static_cast<gUIkits::KeyCode>('A' + (key - GLFW_KEY_A));
            }
            if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9) {
                return static_cast<gUIkits::KeyCode>('0' + (key - GLFW_KEY_0));
            }
            return gUIkits::KeyCode::Unknown;
    }
}

int glfw_to_mods(int mods) {
    int result = 0;
    if (mods & GLFW_MOD_SHIFT) result |= static_cast<int>(gUIkits::KeyMod::Shift);
    if (mods & GLFW_MOD_CONTROL) result |= static_cast<int>(gUIkits::KeyMod::Control);
    if (mods & GLFW_MOD_ALT) result |= static_cast<int>(gUIkits::KeyMod::Alt);
    if (mods & GLFW_MOD_SUPER) result |= static_cast<int>(gUIkits::KeyMod::Super);
    return result;
}

std::string utf8_from_codepoint(unsigned int codepoint) {
    std::string utf8;
    if (codepoint <= 0x7F) {
        utf8.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FF) {
        utf8.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        utf8.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
        utf8.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        utf8.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        utf8.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        utf8.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        utf8.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        utf8.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        utf8.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    return utf8;
}

GLFWcursor* ensure_standard_cursor(GLFWcursor*& slot, int shape) {
    if (!slot) slot = glfwCreateStandardCursor(shape);
    return slot;
}

void destroy_standard_cursor(GLFWcursor*& cursor) {
    if (!cursor) return;
    glfwDestroyCursor(cursor);
    cursor = nullptr;
}

class VulkanDemo {
public:
    bool init() {
        glfwInitVulkanLoader(vkGetInstanceProcAddr);
        if (!glfwInit()) {
            std::cerr << "GLFW init failed\n";
            return false;
        }

        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        window_ = glfwCreateWindow(1100, 760, "gUIkits Vulkan Demo", nullptr, nullptr);
        if (!window_) {
            std::cerr << "Window creation failed\n";
            glfwTerminate();
            return false;
        }

        glfwSetWindowUserPointer(window_, this);
        glfwSetMouseButtonCallback(window_, mouse_button_callback);
        glfwSetCursorPosCallback(window_, cursor_pos_callback);
        glfwSetScrollCallback(window_, scroll_callback);
        glfwSetKeyCallback(window_, key_callback);
        glfwSetCharCallback(window_, char_callback);
        glfwSetFramebufferSizeCallback(window_, framebuffer_size_callback);
#ifdef _WIN32
        HWND hwnd = glfwGetWin32Window(window_);
        original_wnd_proc_ = guikits_examples::win32_ime::subclass_window(hwnd, this, hook_wnd_proc);
        guikits_examples::win32_ime::enable_ime(hwnd);
#endif

        canvas_ = guikits_examples::create_vulkan_canvas(window_);
        renderer_ = gUIkits::graphics::gcanvas::create_renderer(*canvas_);
        if (!renderer_) {
            std::cerr << "Vulkan renderer creation failed\n";
            return false;
        }
        load_demo_fonts(*renderer_);

        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window_, &width, &height);
        glfwGetWindowContentScale(window_, &content_scale_x_, &content_scale_y_);

        box_ = std::make_unique<gUIkits::Box>(renderer_.get());
        box_->set_viewport(static_cast<float>(width), static_cast<float>(height));
        guikits_examples::media::sync_environment(box_.get());
        box_->load_style_layer(kStyles_layer());
        build_ui();
        return true;
    }

    ~VulkanDemo() {
        box_.reset();
        renderer_.reset();
        canvas_.reset();
#ifdef _WIN32
        if (window_ && original_wnd_proc_) {
            HWND hwnd = glfwGetWin32Window(window_);
            guikits_examples::win32_ime::restore_window_proc(hwnd, original_wnd_proc_);
        }
#endif
        destroy_standard_cursor(arrow_cursor_);
        destroy_standard_cursor(ibeam_cursor_);
        destroy_standard_cursor(hand_cursor_);
        destroy_standard_cursor(crosshair_cursor_);
        destroy_standard_cursor(hresize_cursor_);
        destroy_standard_cursor(vresize_cursor_);
        if (window_) glfwDestroyWindow(window_);
        glfwTerminate();
    }

    void run() {
        double last = glfwGetTime();
        while (!glfwWindowShouldClose(window_)) {
            double now = glfwGetTime();
            float dt = static_cast<float>(now - last);
            last = now;

            glfwPollEvents();
            if (glfwGetWindowAttrib(window_, GLFW_ICONIFIED)) {
                glfwWaitEventsTimeout(0.05);
                continue;
            }
            guikits_examples::media::sync_environment(box_.get());
            progress_ += dt * 22.0f;
            if (progress_ > 100.0f) progress_ = 0.0f;
            if (progress_elem_ && progress_elem_->widget) {
                static_cast<gUIkits::ProgressBarWidget*>(progress_elem_->widget)->set_value(progress_);
                progress_elem_->mark_paint_dirty();
            }

            box_->update_time(dt * 1000.0f);
            box_->update();
            sync_ime_caret();
            sync_host_cursor();
            canvas_->present_frame();
        }
    }

private:
    void build_ui() {
        auto* root = box_->create("div", "root");
        box_->set_root(root);

        auto* hero = box_->create("div", "hero");
        root->append(hero);

        auto* title = box_->create_widget<gUIkits::LabelWidget>("div", "title", "gUIkits on Vulkan");
        hero->append(title);

        auto* subtitle = box_->create_widget<gUIkits::LabelWidget>(
            "div", "subtitle", "Minimal GLFW + Vulkan host with gUIkits events, input and progress.");
        hero->append(subtitle);

        const auto caps = box_->renderer_capabilities();
        auto* backend_note = box_->create_widget<gUIkits::LabelWidget>(
            "div", "backend-note",
            std::string("Vulkan ") + guikits_examples::renderer_capability_label(caps));
        hero->append(backend_note);

        auto* controls = box_->create("div", "controls");
        root->append(controls);

        auto* button = box_->create_widget<gUIkits::ButtonWidget>("button", "", "Trigger");
        button->on_click([this]() {
            status_label_->set_text("Action fired");
            status_elem_->mark_paint_dirty();
        });
        controls->append(button);

        auto* ghost = box_->create_widget<gUIkits::ButtonWidget>("button", "", "Secondary");
        ghost->add_class("btn-ghost");
        controls->append(ghost);

        auto* search = box_->create_widget<gUIkits::InputWidget>("input", "search");
        static_cast<gUIkits::InputWidget*>(search->widget)->set_placeholder("Type to test text input...");
        controls->append(search);

        status_elem_ = box_->create_widget<gUIkits::LabelWidget>("div", "", "Ready");
        status_label_ = static_cast<gUIkits::LabelWidget*>(status_elem_->widget);
        controls->append(status_elem_);

        auto* editor = box_->create_widget<gUIkits::TextAreaWidget>("div", "editor");
        static_cast<gUIkits::TextAreaWidget*>(editor->widget)->set_placeholder("Textarea on Vulkan...");
        root->append(editor);

        progress_elem_ = box_->create_widget<gUIkits::ProgressBarWidget>("div", "progress");
        static_cast<gUIkits::ProgressBarWidget*>(progress_elem_->widget)->set_value(progress_);
        root->append(progress_elem_);
    }

    void on_mouse_button(int button, int action) {
        double x = 0.0;
        double y = 0.0;
        glfwGetCursorPos(window_, &x, &y);
        x *= content_scale_x_;
        y *= content_scale_y_;
        auto event = (action == GLFW_PRESS)
            ? gUIkits::Event::mouse_down(static_cast<float>(x), static_cast<float>(y), glfw_to_button(button))
            : gUIkits::Event::mouse_up(static_cast<float>(x), static_cast<float>(y), glfw_to_button(button));
        box_->dispatch_event(event);
        sync_host_cursor();
    }

    void on_cursor_pos(double x, double y) {
        auto event = gUIkits::Event::mouse_move(static_cast<float>(x * content_scale_x_),
                                               static_cast<float>(y * content_scale_y_));
        box_->dispatch_event(event);
        sync_host_cursor();
    }

    void on_scroll(double dx, double dy) {
        double x = 0.0;
        double y = 0.0;
        glfwGetCursorPos(window_, &x, &y);
        x *= content_scale_x_;
        y *= content_scale_y_;
        auto event = gUIkits::Event::mouse_wheel(static_cast<float>(x), static_cast<float>(y),
                                                static_cast<float>(dx), static_cast<float>(dy));
        box_->dispatch_event(event);
        sync_host_cursor();
    }

    void on_key(int key, int action, int mods) {
        auto event = (action == GLFW_PRESS || action == GLFW_REPEAT)
            ? gUIkits::Event::key_down(glfw_to_keycode(key), glfw_to_mods(mods))
            : gUIkits::Event::key_up(glfw_to_keycode(key), glfw_to_mods(mods));
        box_->dispatch_event(event);
        sync_host_cursor();
    }

    void on_char(unsigned int codepoint) {
        guikits_examples::dispatch_text_input_if_focused(
            box_.get(), utf8_from_codepoint(codepoint));
    }

    void on_resize(int width, int height) {
        if (!canvas_ || !box_ || width <= 0 || height <= 0) return;
        guikits_examples::resize_vulkan_canvas(*canvas_, width, height);
        glfwGetWindowContentScale(window_, &content_scale_x_, &content_scale_y_);
        box_->set_viewport(static_cast<float>(width), static_cast<float>(height));
        box_->invalidate();
        sync_host_cursor();
    }

    GLFWcursor* resolve_host_cursor(const std::string& cursor_name) {
        if (cursor_name == "text" || cursor_name == "vertical-text") {
            return ensure_standard_cursor(ibeam_cursor_, GLFW_IBEAM_CURSOR);
        }
        if (cursor_name == "pointer") {
            return ensure_standard_cursor(hand_cursor_, GLFW_HAND_CURSOR);
        }
        if (cursor_name == "crosshair") {
            return ensure_standard_cursor(crosshair_cursor_, GLFW_CROSSHAIR_CURSOR);
        }
#ifdef GLFW_HRESIZE_CURSOR
        if (cursor_name == "ew-resize" || cursor_name == "col-resize" ||
            cursor_name == "e-resize" || cursor_name == "w-resize") {
            return ensure_standard_cursor(hresize_cursor_, GLFW_HRESIZE_CURSOR);
        }
#endif
#ifdef GLFW_VRESIZE_CURSOR
        if (cursor_name == "ns-resize" || cursor_name == "row-resize" ||
            cursor_name == "n-resize" || cursor_name == "s-resize") {
            return ensure_standard_cursor(vresize_cursor_, GLFW_VRESIZE_CURSOR);
        }
#endif
        return ensure_standard_cursor(arrow_cursor_, GLFW_ARROW_CURSOR);
    }

    void sync_host_cursor() {
        if (!window_) return;
        gUIkits::host::sync_cursor(box_.get(), current_cursor_name_,
                                  [this](const std::string& desired) {
                                      current_cursor_name_ = desired;
                                      glfwSetCursor(window_, resolve_host_cursor(desired));
                                  });
    }

#ifdef _WIN32
    void sync_ime_caret() {
        guikits_examples::win32_ime::sync_ime_caret(
            glfwGetWin32Window(window_), box_.get(), content_scale_y_);
    }

    static LRESULT CALLBACK hook_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        auto* app = reinterpret_cast<VulkanDemo*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
        if (guikits_examples::win32_ime::handle_ime_for_box(
                hwnd,
                msg,
                lp,
                app ? app->box_.get() : nullptr,
                app ? app->content_scale_y_ : 1.0f)) {
            return 0;
        }
        (void)wp;
        return CallWindowProc(app ? app->original_wnd_proc_ : DefWindowProc, hwnd, msg, wp, lp);
    }
#else
    void sync_ime_caret() {}
#endif

    static void mouse_button_callback(GLFWwindow* window, int button, int action, int) {
        static_cast<VulkanDemo*>(glfwGetWindowUserPointer(window))->on_mouse_button(button, action);
    }

    static void cursor_pos_callback(GLFWwindow* window, double x, double y) {
        static_cast<VulkanDemo*>(glfwGetWindowUserPointer(window))->on_cursor_pos(x, y);
    }

    static void scroll_callback(GLFWwindow* window, double dx, double dy) {
        static_cast<VulkanDemo*>(glfwGetWindowUserPointer(window))->on_scroll(dx, dy);
    }

    static void key_callback(GLFWwindow* window, int key, int, int action, int mods) {
        static_cast<VulkanDemo*>(glfwGetWindowUserPointer(window))->on_key(key, action, mods);
    }

    static void char_callback(GLFWwindow* window, unsigned int codepoint) {
        static_cast<VulkanDemo*>(glfwGetWindowUserPointer(window))->on_char(codepoint);
    }

    static void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
        static_cast<VulkanDemo*>(glfwGetWindowUserPointer(window))->on_resize(width, height);
    }

    GLFWwindow* window_ = nullptr;
    std::unique_ptr<gcanvas::Context> canvas_;
    std::unique_ptr<gUIkits::graphics::Renderer> renderer_;
    std::unique_ptr<gUIkits::Box> box_;
    float content_scale_x_ = 1.0f;
    float content_scale_y_ = 1.0f;
    std::string current_cursor_name_ = "default";
    GLFWcursor* arrow_cursor_ = nullptr;
    GLFWcursor* ibeam_cursor_ = nullptr;
    GLFWcursor* hand_cursor_ = nullptr;
    GLFWcursor* crosshair_cursor_ = nullptr;
    GLFWcursor* hresize_cursor_ = nullptr;
    GLFWcursor* vresize_cursor_ = nullptr;
#ifdef _WIN32
    WNDPROC original_wnd_proc_ = nullptr;
#endif
    float progress_ = 28.0f;
    gUIkits::Element* progress_elem_ = nullptr;
    gUIkits::Element* status_elem_ = nullptr;
    gUIkits::LabelWidget* status_label_ = nullptr;
};

} // namespace

int main() {
    VulkanDemo app;
    if (!app.init()) {
        return 1;
    }
    app.run();
    return 0;
}
