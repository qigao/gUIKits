#include "gUIkits/gcanvas_application_input.h"

#include "gUIkits/host_bridge.h"

#include <stdexcept>
#include <utility>

namespace gUIkits {
namespace {

GCanvasApplicationInputResult wrong_thread_result() {
  DesktopApplicationError application_error;
  application_error.code = DesktopApplicationErrorCode::WrongThread;
  application_error.stage = DesktopApplicationStage::ControllerEvent;
  application_error.message = "gCanvas application input routing must run on its owner thread";
  return {false,
          {GCanvasApplicationInputErrorCode::ApplicationFailed, {}, std::move(application_error)}};
}

GCanvasApplicationInputResult normalization_error(GCanvasInputError error) {
  return {false, {GCanvasApplicationInputErrorCode::NormalizationFailed, std::move(error), {}}};
}

GCanvasApplicationInputResult application_error(DesktopApplicationError error) {
  return {false, {GCanvasApplicationInputErrorCode::ApplicationFailed, {}, std::move(error)}};
}

} // namespace

GCanvasApplicationInputRouter::GCanvasApplicationInputRouter(
    DesktopApplication &application) noexcept
    : application_(application) {}

bool GCanvasApplicationInputRouter::is_owner_thread() const noexcept {
  return application_.is_owner_thread();
}

GCanvasApplicationInputResult
GCanvasApplicationInputRouter::dispatch(GCanvasInputResult normalized) {
  if (!normalized) {
    return normalization_error(std::move(normalized.error));
  }

  auto dispatched = application_.dispatch_event(*normalized.event);
  if (!dispatched) {
    return application_error(std::move(dispatched.error));
  }
  return {true, {}};
}

GCanvasApplicationInputResult
GCanvasApplicationInputRouter::mouse_move(const gcanvas::mouse_move_event &native) {
  if (!is_owner_thread()) {
    return wrong_thread_result();
  }
  return dispatch(normalizer_.mouse_move(native));
}

GCanvasApplicationInputResult
GCanvasApplicationInputRouter::mouse_button(const gcanvas::mouse_button_event &native) {
  if (!is_owner_thread()) {
    return wrong_thread_result();
  }
  auto normalized = normalizer_.mouse_button(native);
  if (normalized)
    modifiers_ = normalized.event->mods;
  return dispatch(std::move(normalized));
}

GCanvasApplicationInputResult GCanvasApplicationInputRouter::key(const gcanvas::key_event &native) {
  if (!is_owner_thread()) {
    return wrong_thread_result();
  }
  auto normalized = normalizer_.key(native);
  if (!normalized) {
    return normalization_error(std::move(normalized.error));
  }
  if (native.key_input_id) {
    if (native.key_input_id <= last_key_input_id_) {
      return normalization_error({GCanvasInputErrorCode::InvalidTextPhase,
                                  "native key input ID is not increasing"});
    }
    constexpr std::size_t maximum_key_input_depth = 64;
    if (key_inputs_.size() == maximum_key_input_depth) {
      return normalization_error({GCanvasInputErrorCode::TextCapacityExceeded,
                                  "native key input nesting limit exceeded"});
    }
    key_inputs_.push_back({native.key_input_id, application_.generation(),
                           application_.box().focus_revision(), false});
    last_key_input_id_ = native.key_input_id;
  }
  modifiers_ = normalized.event->mods;
  return dispatch(std::move(normalized));
}

bool GCanvasApplicationInputRouter::key_input_is_current(const KeyInputOwner &owner) const noexcept {
  return !owner.retired && owner.application_generation == application_.generation() &&
         owner.focus_revision == application_.box().focus_revision();
}

GCanvasApplicationInputResult GCanvasApplicationInputRouter::key_input_complete(
    const gcanvas::key_input_complete_event &native) {
  if (!is_owner_thread()) {
    return wrong_thread_result();
  }
  if (!native.key_input_id || key_inputs_.empty() ||
      key_inputs_.back().id != native.key_input_id) {
    return normalization_error({GCanvasInputErrorCode::InvalidTextPhase,
                                "native key completion does not match active scope"});
  }
  const auto owner = key_inputs_.back();
  key_inputs_.pop_back();
  if (!key_input_is_current(owner) || !application_.box().focused_element()) {
    return {}; // The original focus incarnation is gone; never notify its successor.
  }
  return dispatch({Event::key_input_complete(native.key_input_id,
                                             native.composition_observed), {}});
}

GCanvasApplicationInputResult
GCanvasApplicationInputRouter::text(const gcanvas::text_input_event &native) {
  if (!is_owner_thread()) {
    return wrong_thread_result();
  }

  auto normalized = normalizer_.text(native);
  if (!normalized) {
    return normalization_error(std::move(normalized.error));
  }

  auto &box = application_.box();
  if (native.key_input_id) {
    if (key_inputs_.empty() || key_inputs_.back().id != native.key_input_id) {
      return normalization_error({GCanvasInputErrorCode::InvalidTextPhase,
                                  "associated text does not match active key scope"});
    }
    if (!key_input_is_current(key_inputs_.back())) {
      return {}; // A native commit cannot be moved to a different focus owner.
    }
  }
  const auto generation = application_.generation();
  const auto revision = box.focus_revision();
  // A preedit belongs to the original focus incarnation, not merely the
  // current widget ID or pointer. Moving away and back retires it too.
  if (composition_ &&
      (!composition_is_current() || !host::box_wants_text_input(&box))) {
    composition_.reset();
  }

  using Kind = gcanvas::text_input_kind;
  if (native.kind == Kind::CompositionStart) {
    if (composition_) {
      return normalization_error({GCanvasInputErrorCode::InvalidTextPhase,
                                  "native composition already active"});
    }
    if (!host::box_wants_text_input(&box)) {
      return {};
    }
    composition_ = CompositionOwner{native.composition_id, generation, revision};
  } else if (native.composition_id != 0) {
    if (!composition_ || composition_->id != native.composition_id) {
      return {}; // Retired native session; never deliver to a new owner.
    }
    if (native.kind == Kind::CompositionEnd) {
      composition_.reset();
    }
  } else if (!host::box_wants_text_input(&box)) {
    return {};
  }

  return dispatch(std::move(normalized));
}

bool GCanvasApplicationInputRouter::composition_is_current() const noexcept {
  return composition_ &&
         composition_->application_generation == application_.generation() &&
         composition_->focus_revision == application_.box().focus_revision();
}

gcanvas::text_input_target GCanvasApplicationInputRouter::composition_target() const {
  if (!is_owner_thread()) {
    throw std::logic_error("composition target requires the application owner thread");
  }
  if (!composition_is_current()) {
    return {};
  }
  float x = 0.0F, y = 0.0F;
  if (!host::focused_text_input_caret_anchor(&application_.box(), x, y)) {
    return {};
  }
  return {composition_->id, x, y};
}

GCanvasApplicationInputResult
GCanvasApplicationInputRouter::scroll(const gcanvas::scroll_event &native) {
  if (!is_owner_thread()) {
    return wrong_thread_result();
  }
  auto normalized = normalizer_.scroll(native);
  if (normalized)
    normalized.event->mods = modifiers_;
  return dispatch(std::move(normalized));
}

GCanvasApplicationInputResult
GCanvasApplicationInputRouter::resize(const gcanvas::resize_event &native) {
  if (!is_owner_thread()) {
    return wrong_thread_result();
  }

  auto normalized = normalizer_.resize(native);
  if (!normalized) {
    return normalization_error(std::move(normalized.error));
  }

  application_.box().set_viewport(static_cast<float>(normalized.metrics->width),
                                  static_cast<float>(normalized.metrics->height));
  application_.box().invalidate();
  return {true, {}};
}

GCanvasApplicationInputResult
GCanvasApplicationInputRouter::focus(const gcanvas::focus_event &native) {
  if (!is_owner_thread()) {
    return wrong_thread_result();
  }
  if (native.focused) {
    return {false, {}};
  }
  modifiers_ = 0;
  composition_.reset();
  for (auto &owner : key_inputs_) owner.retired = true;
  return {host::clear_focus_and_capture(&application_.box()), {}};
}

} // namespace gUIkits
