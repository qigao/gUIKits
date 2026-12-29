#pragma once

#include <gUIkits/export.h>

#include <gUIkits/application/application.h>
#include "gUIkits/gcanvas_input.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace gUIkits {

enum class GCanvasApplicationInputErrorCode {
  None,
  NormalizationFailed,
  ApplicationFailed,
};

struct GCanvasApplicationInputError {
  GCanvasApplicationInputErrorCode code = GCanvasApplicationInputErrorCode::None;
  GCanvasInputError input_error;
  DesktopApplicationError application_error;

  explicit operator bool() const noexcept { return code != GCanvasApplicationInputErrorCode::None; }
};

struct GCanvasApplicationInputResult {
  /// True only when a normalized event or viewport update reached the application.
  bool processed = false;
  GCanvasApplicationInputError error;

  explicit operator bool() const noexcept { return !static_cast<bool>(error); }
};

/// Routes validated gCanvas callback values into one DesktopApplication.
///
/// The application is borrowed and must outlive this router. Every operation
/// must run on the thread that built the application. A wrong-thread call is
/// rejected before native input normalization, so it cannot change cached
/// pointer state. Text input may report `processed == false` if no editable
/// widget owns focus or the native composition's owner has been retired.
class GUIKITS_HOST_API GCanvasApplicationInputRouter final {
public:
  /// @param application Borrowed application and owner-thread authority.
  explicit GCanvasApplicationInputRouter(DesktopApplication &application) noexcept;

  GCanvasApplicationInputRouter(const GCanvasApplicationInputRouter &) = delete;
  GCanvasApplicationInputRouter &operator=(const GCanvasApplicationInputRouter &) = delete;
  GCanvasApplicationInputRouter(GCanvasApplicationInputRouter &&) = delete;
  GCanvasApplicationInputRouter &operator=(GCanvasApplicationInputRouter &&) = delete;

  /// @return Application dispatch status, or a thread/normalization error.
  GCanvasApplicationInputResult mouse_move(const gcanvas::mouse_move_event &native);

  /// @return Application dispatch status, or a thread/normalization error.
  GCanvasApplicationInputResult mouse_button(const gcanvas::mouse_button_event &native);

  /// @return Application dispatch status, or a thread/normalization error.
  GCanvasApplicationInputResult key(const gcanvas::key_event &native);
  GCanvasApplicationInputResult key_input_complete(const gcanvas::key_input_complete_event &native);

  /// @return Success with `processed == false` when focused text input is absent.
  GCanvasApplicationInputResult text(const gcanvas::text_input_event &native);

  /// Current composition owner and caret, or ID zero for a retired/no owner.
  /// Queried after dispatch and after layout, on the application owner thread.
  gcanvas::text_input_target composition_target() const;

  /// Carries the current keyboard modifiers to the wheel event.
  /// @return Application dispatch status, or a thread/normalization error.
  GCanvasApplicationInputResult scroll(const gcanvas::scroll_event &native);

  /// Applies positive logical dimensions and invalidates the application Box.
  /// @return Viewport update status, or a thread/normalization error.
  GCanvasApplicationInputResult resize(const gcanvas::resize_event &native);

  /// Leaves focus gain inert and clears gUIkits focus/capture on focus loss.
  GCanvasApplicationInputResult focus(const gcanvas::focus_event &native);

private:
  GCanvasApplicationInputResult dispatch(GCanvasInputResult normalized);
  bool is_owner_thread() const noexcept;
  bool composition_is_current() const noexcept;

  DesktopApplication &application_;
  GCanvasInputNormalizer normalizer_;
  int modifiers_ = 0;
  struct CompositionOwner {
    std::uint64_t id;
    std::uint64_t application_generation;
    std::uint64_t focus_revision;
  };
  std::optional<CompositionOwner> composition_;
  // Native synchronous scopes may nest. Their ownership is fixed at key
  // dispatch, before application callbacks can change focus.
  struct KeyInputOwner {
    std::uint64_t id;
    std::uint64_t application_generation;
    std::uint64_t focus_revision;
    bool retired;
  };
  std::vector<KeyInputOwner> key_inputs_;
  std::uint64_t last_key_input_id_ = 0;
  bool key_input_is_current(const KeyInputOwner &owner) const noexcept;
};

} // namespace gUIkits
