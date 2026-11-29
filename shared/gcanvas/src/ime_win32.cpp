#include "ime_win32.hpp"
#include "native_callback_error_state.hpp"
#include "window_listener_state.hpp"

#include <imm.h>

#include <exception>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace gcanvas::detail
{
    namespace
    {
        constexpr UINT_PTR subclass_id = 1;

        class ImmContext final
        {
        public:
            explicit ImmContext(HWND window) : window_(window), context_(ImmGetContext(window))
            {
                if (!context_)
                    throw std::runtime_error("ImmGetContext failed");
            }
            ~ImmContext() noexcept
            {
                if (context_ && !ImmReleaseContext(window_, context_))
                    std::terminate();
            }
            ImmContext(const ImmContext&) = delete;
            ImmContext& operator=(const ImmContext&) = delete;
            HIMC get() const noexcept { return context_; }
            void release()
            {
                const HIMC context = std::exchange(context_, nullptr);
                if (!ImmReleaseContext(window_, context))
                    throw std::runtime_error("ImmReleaseContext failed");
            }
        private:
            HWND window_;
            HIMC context_;
        };

        std::string to_utf8(std::wstring_view text)
        {
            if (text.empty())
                return {};
            if (text.size() > maximum_text_input_bytes / sizeof(wchar_t))
                throw std::length_error("IMM text exceeds the UTF-16 byte limit");
            if (text.find(L'\0') != std::wstring_view::npos)
                throw std::invalid_argument("IMM text contains NUL");
            const int units = static_cast<int>(text.size());
            const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(),
                                                units, nullptr, 0, nullptr, nullptr);
            if (size <= 0)
                throw std::runtime_error("IMM UTF-16 conversion failed");
            if (static_cast<std::size_t>(size) > maximum_text_input_bytes)
                throw std::length_error("IMM text exceeds the UTF-8 byte limit");
            std::string result(static_cast<std::size_t>(size), '\0');
            if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), units,
                                    result.data(), size, nullptr, nullptr) != size)
                throw std::runtime_error("IMM UTF-8 conversion failed");
            return result;
        }

        std::wstring read_composition(HIMC context, DWORD index)
        {
            const LONG bytes = ImmGetCompositionStringW(context, index, nullptr, 0);
            if (bytes < 0)
                throw std::runtime_error("ImmGetCompositionStringW size failed: " +
                                         std::to_string(bytes));
            if (bytes % sizeof(wchar_t) != 0)
                throw std::runtime_error("invalid IMM UTF-16 byte count");
            if (static_cast<std::size_t>(bytes) > maximum_text_input_bytes)
                throw std::length_error("IMM composition exceeds the byte limit");
            if (bytes == 0)
                return {};
            std::wstring text(static_cast<std::size_t>(bytes) / sizeof(wchar_t), L'\0');
            const LONG read = ImmGetCompositionStringW(context, index, text.data(),
                                                       static_cast<DWORD>(bytes));
            if (read != bytes)
                throw std::runtime_error("ImmGetCompositionStringW read failed: " +
                                         std::to_string(read));
            return text;
        }

        std::optional<std::size_t> read_caret(HIMC context, std::wstring_view preedit)
        {
            const LONG position = ImmGetCompositionStringW(context, GCS_CURSORPOS, nullptr, 0);
            if (position == IMM_ERROR_NODATA)
                return std::nullopt;
            if (position < 0)
                throw std::runtime_error("IMM cursor query failed: " + std::to_string(position));
            if (static_cast<std::size_t>(position) > preedit.size())
                throw std::runtime_error("IMM cursor outside composition");
            // IMM reports a Unicode code-unit offset. Strict conversion also
            // rejects a cursor splitting a surrogate pair.
            return to_utf8(preedit.substr(0, static_cast<std::size_t>(position))).size();
        }
    }

    Win32Ime::Win32Ime(HWND window, WindowListenerState& listeners,
                       NativeCallbackErrorState& errors)
        : window_(window), listeners_(listeners), errors_(errors)
    {
        if (!SetWindowSubclass(window_, procedure, subclass_id, reinterpret_cast<DWORD_PTR>(this)))
            throw std::runtime_error("SetWindowSubclass for IMM failed");
    }

    Win32Ime::~Win32Ime() noexcept
    {
        if (window_ && !RemoveWindowSubclass(window_, procedure, subclass_id))
            std::terminate();
    }

    void Win32Ime::synchronize(std::uint64_t owner, POINT caret)
    {
        if (!active_ || cancel_requested_)
            return;
        if (owner != active_)
        {
            // Retain the native session ID until the actual END message.
            // ImmNotifyIME may synchronously enter our subclass again.
            ImmContext context(window_);
            cancel_requested_ = true;
            high_surrogate_ = 0;
            if (!ImmNotifyIME(context.get(), NI_COMPOSITIONSTR, CPS_CANCEL, 0))
                throw std::runtime_error("ImmNotifyIME CPS_CANCEL failed");
            context.release();
            return;
        }
        if (candidate_position_ && candidate_position_->x == caret.x &&
            candidate_position_->y == caret.y)
            return;

        ImmContext context(window_);
        CANDIDATEFORM candidate{};
        candidate.dwIndex = 0;
        candidate.dwStyle = CFS_CANDIDATEPOS;
        candidate.ptCurrentPos = caret;
        if (!ImmSetCandidateWindow(context.get(), &candidate))
            throw std::runtime_error("ImmSetCandidateWindow failed");
        context.release();
        candidate_position_ = caret;
    }

    void Win32Ime::publish(text_input_kind kind, std::string_view text,
                           std::optional<std::size_t> caret)
    {
        listeners_.publish(text_input_event{kind, active_, text, caret});
    }

    void Win32Ime::begin()
    {
        if (active_)
            throw std::logic_error("IMM started an already active composition");
        if (!next_)
            throw std::overflow_error("IMM composition ID space exhausted");
        active_ = next_++;
        candidate_position_.reset();
        publish(text_input_kind::CompositionStart);
    }

    void Win32Ime::finish()
    {
        if (high_surrogate_)
            throw std::runtime_error("incomplete IMM surrogate pair");
        if (!active_)
            return;
        const auto id = std::exchange(active_, 0);
        cancel_requested_ = false;
        candidate_position_.reset();
        listeners_.publish(text_input_event{text_input_kind::CompositionEnd, id, {}});
    }

    void Win32Ime::composition(LPARAM flags)
    {
        if (cancel_requested_)
            return;
        const bool has_result = (flags & GCS_RESULTSTR) != 0;
        // A cursor-only notification still describes the current preedit.
        const bool has_preedit = (flags & (GCS_COMPSTR | GCS_CURSORPOS)) != 0;
        if (!has_result && !has_preedit)
        {
            // With no GCS flags the IME canceled its current preedit.
            if (active_ && flags == 0)
                publish(text_input_kind::CompositionUpdate);
            return;
        }

        if (has_preedit && !active_)
            throw std::logic_error("IMM preedit arrived without a composition start");
        ImmContext context(window_);
        std::string result;
        std::string preedit;
        std::optional<std::size_t> caret;
        if (has_result)
            result = to_utf8(read_composition(context.get(), GCS_RESULTSTR));
        if (has_preedit)
        {
            const auto wide = read_composition(context.get(), GCS_COMPSTR);
            preedit = to_utf8(wide);
            caret = read_caret(context.get(), wide);
        }
        context.release();

        // Consume this message ourselves. Never send a handled GCS_RESULTSTR
        // through the default IME window, which can generate WM_CHAR again.
        if (!result.empty())
            publish(text_input_kind::Commit, result);
        if (has_preedit)
            publish(text_input_kind::CompositionUpdate, preedit, caret);
    }

    void Win32Ime::ime_char(WPARAM value)
    {
        if (cancel_requested_)
            return;
        // Some Unicode IMEs deliver the conversion result as WM_IME_CHAR
        // instead of GCS_RESULTSTR. Consume that message directly as well.
        if (value > 0xffffU || value == 0)
            throw std::invalid_argument("invalid Unicode WM_IME_CHAR value");
        const auto unit = static_cast<wchar_t>(value);
        if (unit >= 0xd800 && unit <= 0xdbff)
        {
            if (high_surrogate_)
                throw std::invalid_argument("unexpected IMM high surrogate");
            high_surrogate_ = unit;
            surrogate_owner_ = active_;
            return;
        }
        if (high_surrogate_)
        {
            if (unit < 0xdc00 || unit > 0xdfff || surrogate_owner_ != active_)
                throw std::invalid_argument("invalid IMM surrogate pair");
            const wchar_t pair[] = {std::exchange(high_surrogate_, 0), unit};
            const auto text = to_utf8(std::wstring_view(pair, 2));
            publish(text_input_kind::Commit, text);
            return;
        }
        const auto text = to_utf8(std::wstring_view(&unit, 1));
        publish(text_input_kind::Commit, text);
    }

    LRESULT CALLBACK Win32Ime::procedure(HWND window, UINT message, WPARAM wp, LPARAM lp,
                                         UINT_PTR id, DWORD_PTR data) noexcept
    {
        auto& self = *reinterpret_cast<Win32Ime*>(data);
        if (message == WM_NCDESTROY)
        {
            if (!RemoveWindowSubclass(window, procedure, id))
                std::terminate();
            self.window_ = nullptr;
            return DefSubclassProc(window, message, wp, lp);
        }
        if (message == WM_IME_SETCONTEXT)
        {
            // The application draws preedit; leave the native candidate UI enabled.
            return DefSubclassProc(window, message, wp,
                lp & ~static_cast<LPARAM>(ISC_SHOWUICOMPOSITIONWINDOW));
        }
        switch (message)
        {
        case WM_IME_STARTCOMPOSITION:
        case WM_IME_COMPOSITION:
        case WM_IME_ENDCOMPOSITION:
        case WM_IME_CHAR:
            if (!self.errors_.pending())
            {
                try
                {
                    switch (message)
                    {
                    case WM_IME_STARTCOMPOSITION: self.begin(); break;
                    case WM_IME_COMPOSITION: self.composition(lp); break;
                    case WM_IME_ENDCOMPOSITION: self.finish(); break;
                    case WM_IME_CHAR: self.ime_char(wp); break;
                    }
                }
                catch (...)
                {
                    self.errors_.capture_current();
                }
            }
            return 0;
        default:
            return DefSubclassProc(window, message, wp, lp);
        }
    }
}
