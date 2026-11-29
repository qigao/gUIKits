#include "ime_macos.hpp"
#include "native_callback_error_state.hpp"
#include "window_listener_state.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3native.h>
#import <AppKit/AppKit.h>
#import <objc/runtime.h>

#include <cmath>
#include <cstdio>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
    using Kind = gcanvas::text_input_kind;
    struct Record
    {
        Kind kind;
        std::uint64_t id;
        std::string text;
        std::optional<std::size_t> caret;
    };
    void require(bool condition, const char* message)
    {
        if (!condition) throw std::runtime_error(message);
    }
    struct Glfw
    {
        Glfw() { require(glfwInit() == GLFW_TRUE, "glfwInit failed"); }
        ~Glfw() { glfwTerminate(); }
    };
    using Window = std::unique_ptr<GLFWwindow, decltype(&glfwDestroyWindow)>;
    Window make_window()
    {
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        Window window(glfwCreateWindow(200, 120, "Cocoa IME", nullptr, nullptr), glfwDestroyWindow);
        require(bool(window), "native Cocoa window creation failed");
        return window;
    }
    void run()
    {
        Glfw glfw;
        auto first = make_window();
        auto second = make_window();
        NSWindow* native = glfwGetCocoaWindow(first.get());
        NSWindow* sibling = glfwGetCocoaWindow(second.get());
        NSView* view = native.contentView;
        Class original = object_getClass(view);
        auto listeners = std::make_shared<gcanvas::detail::WindowListenerState>();
        gcanvas::detail::NativeCallbackErrorState errors;
        std::vector<Record> records;
        auto subscription = listeners->subscribe_text([&](gcanvas::text_input_event event) {
            records.push_back({event.kind, event.composition_id, std::string(event.text), event.composition_caret});
        });
        const NSRange absent = NSMakeRange(NSNotFound, 0);
        {
            gcanvas::detail::MacIme ime(first.get(), *listeners, errors);
            id<NSTextInputClient> client = (id<NSTextInputClient>)view;
            require(object_getClass(view) != original && object_getClass(sibling.contentView) == original,
                    "adapter must be per view");
            [client setMarkedText:@"中文🙂" selectedRange:NSMakeRange(2, 0) replacementRange:absent];
            errors.rethrow_pending();
            const auto id = ime.active_id();
            require(id && records.size() == 2 && records[0].kind == Kind::CompositionStart &&
                    records[1].kind == Kind::CompositionUpdate && records[1].id == id &&
                    records[1].text == "中文🙂" && records[1].caret == 6,
                    "marked UTF-16 to UTF-8 session failed");
            require([client hasMarkedText] && NSEqualRanges([client markedRange], NSMakeRange(0, 4)) &&
                    NSEqualRanges([client selectedRange], NSMakeRange(2, 0)), "native ranges mismatch");
            ime.synchronize(id, 12, 24);
            NSRange actual = absent;
            NSRect screen = [client firstRectForCharacterRange:NSMakeRange(2, 0) actualRange:&actual];
            const NSRect bounds = view.bounds;
            const NSRect local = NSMakeRect(NSMinX(bounds) + 12,
                view.isFlipped ? NSMinY(bounds) + 24 : NSMaxY(bounds) - 24, 1, 1);
            const NSRect expected = [native convertRectToScreen:[view convertRect:local toView:nil]];
            require(NSEqualRanges(actual, NSMakeRange(2, 0)) &&
                    std::abs(screen.origin.x - expected.origin.x) < 0.001 &&
                    std::abs(screen.origin.y - expected.origin.y) < 0.001, "candidate anchor mismatch");
            [client insertText:@"中文🙂" replacementRange:absent];
            errors.rethrow_pending();
            require(records.size() == 4 && records[2].kind == Kind::Commit &&
                    records[2].text == "中文🙂" && records[2].id == id &&
                    records[3].kind == Kind::CompositionEnd && records[3].id == id &&
                    !ime.active_id() && ![client hasMarkedText], "commit must end exactly once");
            [client unmarkText];
            require(records.size() == 4, "unmark duplicated commit");
            [client setMarkedText:@"文" selectedRange:NSMakeRange(1, 0) replacementRange:absent];
            errors.rethrow_pending();
            const auto cancelled = ime.active_id();
            require(cancelled > id, "native session ID reused");
            ime.synchronize(0, 0, 0);
            errors.rethrow_pending();
            require(records.size() == 7 && records.back().kind == Kind::CompositionEnd &&
                    records.back().id == cancelled && ![client hasMarkedText], "owner cancellation committed text");
            [client insertText:@"🙂" replacementRange:absent];
            errors.rethrow_pending();
            require(records.size() == 8 && records.back().kind == Kind::Commit &&
                    records.back().id == 0 && records.back().text == "🙂", "ordinary Unicode commit failed");
            [client setMarkedText:@"ok" selectedRange:NSMakeRange(2, 0) replacementRange:absent];
            errors.rethrow_pending();
            [client unmarkText];
            errors.rethrow_pending();
            require(records.size() == 12 && records[10].kind == Kind::Commit &&
                    records[10].text == "ok" && records[11].kind == Kind::CompositionEnd,
                    "unmark did not commit once");
        }
        require(object_getClass(view) == original && object_getClass(sibling.contentView) == original,
                "original view class not restored");
    }
}

int main()
{
    @autoreleasepool
    {
        try { run(); }
        catch (const std::exception& error) { std::fprintf(stderr, "%s\n", error.what()); return 1; }
    }
    return 0;
}
