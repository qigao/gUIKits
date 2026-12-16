#include <gUIkits/clipboard.h>
#include <stdexcept>

namespace gUIkits::clipboard {
std::string Port::read_text(std::size_t maximum) const {
  if (!available()) throw std::logic_error("native clipboard service is unavailable");
  if (maximum == 0U || maximum > kMaximumTextBytes)
    throw std::invalid_argument("invalid clipboard text limit");
  return read(context, maximum);
}

void Port::write_text(std::string_view text, std::size_t maximum) const {
  if (!available()) throw std::logic_error("native clipboard service is unavailable");
  if (maximum == 0U || maximum > kMaximumTextBytes)
    throw std::invalid_argument("invalid clipboard text limit");
  if (text.size() > maximum) throw std::length_error("clipboard text exceeds limit");
  write(context, text, maximum);
}
} // namespace gUIkits::clipboard
