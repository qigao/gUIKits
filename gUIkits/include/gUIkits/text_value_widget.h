#pragma once

#include <gUIkits/export.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace gUIkits {

using TextValueObserverId = std::uint64_t;

/**
 * Narrow adapter for widgets whose editable value is text.
 *
 * Programmatic set_text_value() does not emit edit notifications. Observers
 * receive only user-originated edits and must unregister before destruction.
 */
class GUIKITS_API TextValueWidget {
 public:
  using EditObserver = std::function<void(const std::string&)>;

  virtual ~TextValueWidget() = default;
  virtual const std::string& text_value() const = 0;
  virtual void set_text_value(const std::string& value) = 0;
  virtual TextValueObserverId add_edit_observer(EditObserver observer) = 0;
  // Unknown observer storage must prevent a teardown safety claim.
  virtual bool inspect_edit_observers(std::size_t&, bool&) const noexcept { return false; }
  virtual bool remove_edit_observer(TextValueObserverId id) = 0;
};

namespace detail {

class TextEditNotificationScope {
 public:
  explicit TextEditNotificationScope(std::size_t& depth) noexcept : depth_(depth) {
    ++depth_;
  }
  ~TextEditNotificationScope() { --depth_; }
  TextEditNotificationScope(const TextEditNotificationScope&) = delete;
  TextEditNotificationScope& operator=(const TextEditNotificationScope&) = delete;

 private:
  std::size_t& depth_;
};

}  // namespace detail

}  // namespace gUIkits
