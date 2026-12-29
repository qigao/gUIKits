#include <graphics/svg_path_format.h>

#include <cstdarg>
#include <cstdio>
#include <locale.h>
#if defined(__APPLE__)
#include <xlocale.h>
#endif

namespace gUIkits::graphics {
namespace {

struct SvgNumericLocale {
#if defined(_WIN32)
    _locale_t value = _create_locale(LC_NUMERIC, "C");
    ~SvgNumericLocale() {
        if (value) _free_locale(value);
    }
#else
    locale_t value = newlocale(LC_NUMERIC_MASK, "C", nullptr);
    ~SvgNumericLocale() {
        if (value) freelocale(value);
    }
#endif
};

} // namespace

void format_svg_path(char* buffer, std::size_t capacity, const char* pattern, ...) {
    if (!buffer || capacity == 0) return;
    buffer[0] = '\0';
    if (!pattern) return;

    static const SvgNumericLocale locale;
    if (!locale.value) return;

#if !defined(_WIN32)
    const locale_t previous = uselocale(locale.value);
    if (!previous) return;
#endif

    va_list args;
    va_start(args, pattern);
#if defined(_WIN32)
    const int written = _vsnprintf_l(buffer, capacity, pattern, locale.value, args);
#else
    const int written = std::vsnprintf(buffer, capacity, pattern, args);
    uselocale(previous);
#endif
    va_end(args);

    if (written < 0 || static_cast<std::size_t>(written) >= capacity) buffer[0] = '\0';
}

} // namespace gUIkits::graphics
