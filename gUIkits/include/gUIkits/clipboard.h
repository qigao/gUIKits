#ifndef GUIKITS_CLIPBOARD_H
#define GUIKITS_CLIPBOARD_H

#include <gUIkits/export.h>
#include <cstddef>
#include <string>
#include <string_view>

namespace gUIkits::clipboard {
inline constexpr std::size_t kMaximumTextBytes = 1024U * 1024U;

/// Borrowed owner-thread host capability. Context and callbacks outlive all
/// Box/application generations. No implicit process clipboard.
/// Empty read is success. Errors throw and propagate; write returns only
/// after native success. The provider enforces UTF-8/NUL and byte limits,
/// bounds allocation before publication, and never retains input or reenters.
struct GUIKITS_API Port {
  void* context = nullptr;
  std::string (*read)(void*, std::size_t) = nullptr;
  void (*write)(void*, std::string_view, std::size_t) = nullptr;

  bool available() const noexcept { return read != nullptr && write != nullptr; }
  std::string read_text(std::size_t maximum = kMaximumTextBytes) const;
  void write_text(std::string_view text, std::size_t maximum = kMaximumTextBytes) const;
};

} // namespace gUIkits::clipboard
#endif
