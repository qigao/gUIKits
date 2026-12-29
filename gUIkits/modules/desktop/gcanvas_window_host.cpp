#include "gUIkits/gcanvas_window_host.h"
#include "gUIkits/detail/adaptive_frame_schedule.h"

#include "gUIkits/host_bridge.h"
#include "graphics/gcanvas.h"

#if __has_include(<gcanvas/backends/vulkan.hpp>) && __has_include(<vulkan/vulkan.h>)
#include <gcanvas/backends/vulkan.hpp>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <limits>
#include <optional>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace gUIkits {
namespace {

constexpr double kMillisecondsPerSecond = 1000.0;
constexpr std::size_t kNativeListenerCount = 9;

void wake_gcanvas_event_loop(void *) noexcept {
  gcanvas::Window::trigger_events();
}

GCanvasWindowHostError fail(GCanvasWindowHostErrorCode code,
                            GCanvasWindowHostStage stage,
                            std::string message) {
  return {code, stage, std::move(message)};
}

GCanvasWindowHostError validate_config(const GCanvasWindowHostConfig &config) {
  if (config.window.title == nullptr) {
    return fail(GCanvasWindowHostErrorCode::InvalidConfiguration,
                GCanvasWindowHostStage::Configuration,
                "gCanvas window title pointer must not be null");
  }
  if (config.window.width <= 0 || config.window.height <= 0) {
    return fail(GCanvasWindowHostErrorCode::InvalidConfiguration,
                GCanvasWindowHostStage::Configuration,
                "gCanvas window dimensions must be positive");
  }
  if (!std::isfinite(config.window.x_scale) ||
      !std::isfinite(config.window.y_scale) || config.window.x_scale <= 0.0F ||
      config.window.y_scale <= 0.0F) {
    return fail(GCanvasWindowHostErrorCode::InvalidConfiguration,
                GCanvasWindowHostStage::Configuration,
                "gCanvas window scales must be finite and positive");
  }
  bool supported = config.window.backend == gcanvas::Backend::Vulkan;
#if defined(__APPLE__) && __has_include(<gcanvas/backends/metal.hpp>)
  supported = supported || config.window.backend == gcanvas::Backend::Metal;
#endif
  if (!supported) {
    return fail(GCanvasWindowHostErrorCode::InvalidConfiguration,
                GCanvasWindowHostStage::Configuration,
                "unsupported desktop gCanvas backend");
  }
  if (!std::isfinite(config.continuous_interval_seconds) ||
      config.continuous_interval_seconds < 0.0 ||
      config.continuous_interval_seconds >
          static_cast<double>((std::numeric_limits<float>::max)())) {
    return fail(GCanvasWindowHostErrorCode::InvalidConfiguration,
                GCanvasWindowHostStage::Configuration,
                "continuous frame interval must be finite, nonnegative, and fit in float");
  }
  if (!std::isfinite(config.adaptive_idle_interval_seconds) ||
      config.adaptive_idle_interval_seconds < 0.0 ||
      config.adaptive_idle_interval_seconds > config.max_frame_delta_seconds) {
    return fail(GCanvasWindowHostErrorCode::InvalidConfiguration,
                GCanvasWindowHostStage::Configuration,
                "adaptive idle interval must be finite, nonnegative and within the frame delta limit");
  }
  constexpr double kMaximumFloatDeltaSeconds =
      static_cast<double>((std::numeric_limits<float>::max)()) /
      kMillisecondsPerSecond;
  if (!std::isfinite(config.max_frame_delta_seconds) ||
      config.max_frame_delta_seconds <= 0.0 ||
      config.max_frame_delta_seconds > kMaximumFloatDeltaSeconds) {
    return fail(GCanvasWindowHostErrorCode::InvalidConfiguration,
                GCanvasWindowHostStage::Configuration,
                "maximum frame delta must be finite, positive, and convertible to milliseconds");
  }
  if (config.max_service_completions_per_pump == 0 ||
      config.max_service_completions_per_pump >
          GCanvasWindowHostConfig::kMaximumServiceCompletionsPerPump) {
    return fail(GCanvasWindowHostErrorCode::InvalidConfiguration,
                GCanvasWindowHostStage::Configuration,
                "service completions per pump must be within the supported range");
  }
  if (config.max_service_requests_per_pump == 0 ||
      config.max_service_requests_per_pump >
          GCanvasWindowHostConfig::kMaximumServiceRequestsPerPump) {
    return fail(GCanvasWindowHostErrorCode::InvalidConfiguration,
                GCanvasWindowHostStage::Configuration,
                "service requests per pump must be within the supported range");
  }
  return {};
}

GCanvasWindowHostError application_failure(GCanvasWindowHostErrorCode code,
                                            GCanvasWindowHostStage stage,
                                            DesktopApplicationError error,
                                            std::string message) {
  auto host_error = fail(code, stage, std::move(message));
  host_error.application_error = std::move(error);
  return host_error;
}

GCanvasWindowHostError input_failure(GCanvasApplicationInputError error) {
  auto host_error = fail(GCanvasWindowHostErrorCode::InputFailed,
                         GCanvasWindowHostStage::NativeEvent,
                         "gCanvas native input routing failed");
  host_error.input_error = std::move(error);
  return host_error;
}

GCanvasWindowHostError dispatcher_failure(
    ApplicationServiceDispatcherError error) {
  auto host_error = fail(GCanvasWindowHostErrorCode::ServiceDispatchFailed,
                         GCanvasWindowHostStage::ServiceDispatch,
                         "desktop application service request dispatch failed");
  host_error.service_dispatcher_error = std::move(error);
  return host_error;
}

} // namespace

struct GCanvasWindowHost::Impl {
  explicit Impl(GCanvasWindowHostConfig value)
      : config(std::move(value)), owner_thread(std::this_thread::get_id()) {}
  ~Impl() { teardown_noexcept(); }

  GCanvasWindowHostConfig config;
  FrameTiming timing;
  detail::AdaptiveFrameSchedule schedule;
  std::uint64_t serviced_publications = 0;
  double period = 1.0 / 60.0;
  FrameTiming::Clock::time_point refresh_at{}, last_paint{};
  FrameTiming::Clock::time_point wake_at = FrameTiming::Clock::time_point::max();

  void refresh_period(FrameTiming::Clock::time_point now) {
    if (now < refresh_at) return;
    period = FrameTiming::interval(window->refresh_rate_hz(), config.continuous_interval_seconds);
    refresh_at = now + std::chrono::seconds(1);
  }
  std::thread::id owner_thread;
  std::unique_ptr<gcanvas::Window> window;
  gcanvas::Context *context = nullptr;
  std::unique_ptr<gUIkits::graphics::Renderer> renderer;
  std::unique_ptr<DesktopApplication> application;
  std::unique_ptr<ApplicationServiceDispatcher> service_dispatcher;
  std::unique_ptr<GCanvasApplicationInputRouter> input;
  std::vector<gcanvas::WindowListenerSubscription> subscriptions;
  std::optional<GCanvasWindowHostError> pending_error;
  bool running = false;

  bool is_owner_thread() const noexcept {
    return std::this_thread::get_id() == owner_thread;
  }

  void release_capture_and_focus() noexcept {
    if (application != nullptr) {
      host::clear_focus_and_capture(&application->box());
    }
    if (window != nullptr && window->has_pointer_capture()) {
      try {
        window->set_pointer_capture(false);
      } catch (...) {
      }
    }
  }

  void request_close_after_failure() noexcept {
    release_capture_and_focus();
    if (application != nullptr && application->state() == DesktopApplicationState::Ready) {
      static_cast<void>(application->request_close());
    }
    if (window != nullptr) {
      try {
        window->close();
      } catch (...) {
      }
    }
  }

  void record_failure(GCanvasWindowHostError error) noexcept {
    if (!pending_error.has_value()) {
      pending_error = std::move(error);
    }
    request_close_after_failure();
  }

  GCanvasWindowHostResult sync_pointer_capture() {
    try {
      host::sync_mouse_capture(
          &application->box(), window->has_pointer_capture(),
          [this] { window->set_pointer_capture(true); },
          [this] { window->set_pointer_capture(false); });
      return {};
    } catch (const std::exception &exception) {
      return {fail(GCanvasWindowHostErrorCode::PointerCaptureFailed,
                   GCanvasWindowHostStage::PointerCapture,
                   std::string("gCanvas pointer capture synchronization failed: ") +
                       exception.what())};
    } catch (...) {
      return {fail(GCanvasWindowHostErrorCode::PointerCaptureFailed,
                   GCanvasWindowHostStage::PointerCapture,
                   "gCanvas pointer capture synchronization failed with an unknown exception")};
    }
  }

  void receive_input(GCanvasApplicationInputResult result,
                     bool synchronize_capture = false) {
    if (!result) {
      record_failure(input_failure(std::move(result.error)));
      return;
    }
    if (synchronize_capture &&
        application->state() == DesktopApplicationState::Ready) {
      auto synchronized = sync_pointer_capture();
      if (!synchronized) {
        record_failure(std::move(synchronized.error));
        return;
      }
    }
    if (application->state() == DesktopApplicationState::Ready) {
      window->synchronize_text_input(input->composition_target());
    }
  }

  template <typename Callback>
  void native_callback(Callback &&callback) noexcept {
    if (application->state() != DesktopApplicationState::Ready ||
        pending_error.has_value()) {
      return;
    }
    try {
      std::forward<Callback>(callback)();
    } catch (const std::exception &exception) {
      record_failure(fail(
          GCanvasWindowHostErrorCode::NativeEventFailed,
          GCanvasWindowHostStage::NativeEvent,
          std::string("gCanvas native event callback failed: ") + exception.what()));
    } catch (...) {
      record_failure(fail(
          GCanvasWindowHostErrorCode::NativeEventFailed,
          GCanvasWindowHostStage::NativeEvent,
          "gCanvas native event callback failed with an unknown exception"));
    }
  }

  void register_listeners() {
    subscriptions.reserve(kNativeListenerCount);
    subscriptions.emplace_back(window->subscribe_resize_listener(
        [this](gcanvas::resize_event event) {
          native_callback([&] { receive_input(input->resize(event)); });
        }));
    subscriptions.emplace_back(window->subscribe_mouse_move_listener(
        [this](gcanvas::mouse_move_event event) {
          native_callback(
              [&] { receive_input(input->mouse_move(event), true); });
        }));
    subscriptions.emplace_back(window->subscribe_mouse_click_listener(
        [this](gcanvas::mouse_button_event event) {
          native_callback(
              [&] { receive_input(input->mouse_button(event), true); });
        }));
    subscriptions.emplace_back(window->subscribe_key_listener(
        [this](gcanvas::key_event event) {
          native_callback([&] { receive_input(input->key(event)); });
        }));
    subscriptions.emplace_back(window->subscribe_key_input_complete_listener(
        [this](gcanvas::key_input_complete_event event) {
          native_callback([&] { receive_input(input->key_input_complete(event)); });
        }));
    subscriptions.emplace_back(window->subscribe_text_listener(
        [this](gcanvas::text_input_event event) {
          native_callback([&] { receive_input(input->text(event)); });
        }));
    subscriptions.emplace_back(window->subscribe_scroll_listener(
        [this](gcanvas::scroll_event event) {
          native_callback([&] { receive_input(input->scroll(event)); });
        }));
    subscriptions.emplace_back(window->subscribe_focus_listener(
        [this](gcanvas::focus_event event) {
          native_callback([&] {
            receive_input(input->focus(event));
            if (!event.focused && window->has_pointer_capture()) {
              window->set_pointer_capture(false);
            }
          });
        }));
    subscriptions.emplace_back(window->subscribe_close_listener(
        [this](gcanvas::close_event) {
          native_callback([&] {
            release_capture_and_focus();
            auto closed = application->request_close();
            if (!closed) {
              record_failure(application_failure(
                  GCanvasWindowHostErrorCode::InvalidState,
                  GCanvasWindowHostStage::Shutdown,
                  std::move(closed.error),
                  "desktop application rejected the native close request"));
            }
          });
        }));
  }

  GCanvasWindowHostResult finish_shutdown() {
    if (application->state() == DesktopApplicationState::Shutdown) {
      return {};
    }
    if (application->state() != DesktopApplicationState::CloseRequested) {
      return {fail(GCanvasWindowHostErrorCode::InvalidState,
                   GCanvasWindowHostStage::Shutdown,
                   "gCanvas host shutdown requires a close request")};
    }
    release_capture_and_focus();
    auto shutdown = application->shutdown();
    if (!shutdown) {
      return {application_failure(GCanvasWindowHostErrorCode::ShutdownFailed,
                                  GCanvasWindowHostStage::Shutdown,
                                  std::move(shutdown.error),
                                  "desktop application shutdown failed")};
    }
    return {};
  }

  GCanvasWindowHostResult finish_pending_error() {
    GCanvasWindowHostError primary = std::move(*pending_error);
    pending_error.reset();
    auto shutdown = finish_shutdown();
    if (!shutdown) {
      primary.message += "; shutdown also failed: " + shutdown.error.message;
    }
    return {std::move(primary)};
  }

  GCanvasWindowHostResult drain_service_completions() {
    // When there is no scripted completion export the caller may own the
    // raw mailbox consumer; preserve that existing ownership contract.
    ScriptController *active_controller = application->controller();
    if (active_controller == nullptr ||
        !active_controller->has_service_completion_handler()) {
      return {};
    }

    std::size_t consumed = 0;
    while (consumed < config.max_service_completions_per_pump) {
      auto dispatched = application->try_dispatch_service_completion();
      if (dispatched.error) {
        return {application_failure(
            GCanvasWindowHostErrorCode::ServiceCompletionFailed,
            GCanvasWindowHostStage::ServiceCompletion,
            std::move(dispatched.error),
            "desktop application service completion dispatch failed")};
      }
      if (dispatched.status == ApplicationServicePollStatus::Empty) {
        return {};
      }
      if (dispatched.status == ApplicationServicePollStatus::Closed) {
        return {fail(GCanvasWindowHostErrorCode::InvalidState,
                     GCanvasWindowHostStage::ServiceCompletion,
                     "ready desktop application exposed a closed completion mailbox")};
      }
      if (dispatched.status == ApplicationServicePollStatus::Suppressed) {
        // A real worker finished, but its quiesced scope is no longer allowed
        // to receive callbacks. Count the consumed record and continue so a
        // following active-scope completion is not stranded behind it.
        ++consumed;
        continue;
      }
      if (dispatched.status != ApplicationServicePollStatus::Ready ||
          !dispatched.completion.has_value() || !dispatched.dispatched) {
        return {fail(GCanvasWindowHostErrorCode::InvalidState,
                     GCanvasWindowHostStage::ServiceCompletion,
                     "service completion dispatch violated its ready-state contract")};
      }
      ++consumed;
      if (application->state() != DesktopApplicationState::Ready) {
        return {};
      }
    }

    // The mailbox may still contain records. A redundant empty event is safe
    // and prevents the bounded owner-thread loop from sleeping indefinitely.
    gcanvas::Window::trigger_events();
    return {};
  }

  GCanvasWindowHostResult dispatch_service_requests() {
    auto dispatched = service_dispatcher->pump();
    if (!dispatched) {
      return {dispatcher_failure(std::move(dispatched.error))};
    }
    if (dispatched.status == ApplicationServiceDispatchStatus::Closed &&
        application->state() == DesktopApplicationState::Ready) {
      return {fail(GCanvasWindowHostErrorCode::InvalidState,
                   GCanvasWindowHostStage::ServiceDispatch,
                   "ready desktop application exposed a closed service dispatcher")};
    }
    if (dispatched.status == ApplicationServiceDispatchStatus::Blocked ||
        dispatched.submitted + dispatched.failed >=
            config.max_service_requests_per_pump) {
      // Retry bounded work on the next event-loop turn. An empty event is safe
      // even when a synchronous endpoint already issued a completion wakeup.
      gcanvas::Window::trigger_events();
    }
    return {};
  }

  GCanvasWindowHostResult drive_frame(double delta_seconds, double wall_seconds = -1,
                                     bool waking_from_idle = false) {
    if (pending_error.has_value()) {
      return finish_pending_error();
    }
    if (application->state() == DesktopApplicationState::Shutdown) {
      return {};
    }
    if (application->state() == DesktopApplicationState::CloseRequested) {
      return finish_shutdown();
    }
    if (!window->is_running()) {
      auto closed = application->request_close();
      if (!closed) {
        return {application_failure(GCanvasWindowHostErrorCode::InvalidState,
                                    GCanvasWindowHostStage::Shutdown,
                                    std::move(closed.error),
                                    "desktop application rejected window closure")};
      }
      return finish_shutdown();
    }

    const auto started = FrameTiming::Clock::now();
    refresh_period(started);
    auto drained = drain_service_completions();
    if (!drained) {
      record_failure(std::move(drained.error));
      return finish_pending_error();
    }
    if (application->state() != DesktopApplicationState::Ready) {
      return drive_frame(0.0);
    }

    const bool adaptive = config.frame_mode == GCanvasWindowHostFrameMode::Adaptive;
    if (adaptive) serviced_publications = application->service_statistics().published;
    auto dispatched = dispatch_service_requests();
    if (!dispatched) {
      record_failure(std::move(dispatched.error));
      return finish_pending_error();
    }
    if (application->state() != DesktopApplicationState::Ready) return drive_frame(0.0);

    auto frame = application->frame(delta_seconds);
    if (!frame) {
      auto error = application_failure(
          GCanvasWindowHostErrorCode::FrameFailed,
          GCanvasWindowHostStage::Frame, std::move(frame.error),
          "desktop application frame callback failed");
      record_failure(std::move(error));
      return finish_pending_error();
    }
    if (application->state() != DesktopApplicationState::Ready) {
      return drive_frame(0.0);
    }

    try {
      auto& box = application->box();
      const bool suspended = adaptive && window->is_minimized();
      const auto slot = schedule.advance(wall_seconds < 0 ? delta_seconds : wall_seconds,
                                         period, suspended);
      if (slot.restored) box.invalidate();
      // Input callbacks run inside wait_events. An interaction started there
      // must not inherit the time spent waiting on a stationary screen.
      if (!suspended) {
        const double ui_delta = slot.restored || waking_from_idle ? 0.0 : delta_seconds;
        box.update_time(static_cast<float>(ui_delta * kMillisecondsPerSecond));
      }
      const auto view = box.update_view(!adaptive || slot.allow_paint);
      window->synchronize_text_input(input->composition_target());
      if (view.rendered || config.frame_mode == GCanvasWindowHostFrameMode::Continuous) {
        timing.present(started, period, [&] { context->present_frame(); });
        timing.collect_gpu(*context);
        last_paint = started;
        schedule.painted();
      }
    } catch (const std::exception &exception) {
      record_failure(fail(GCanvasWindowHostErrorCode::FrameFailed,
                          GCanvasWindowHostStage::Frame,
                          std::string("gUIkits GPU frame failed: ") + exception.what()));
      return finish_pending_error();
    } catch (...) {
      record_failure(fail(
          GCanvasWindowHostErrorCode::FrameFailed,
          GCanvasWindowHostStage::Frame,
          "gUIkits GPU frame failed with an unknown exception"));
      return finish_pending_error();
    }

    auto synchronized = sync_pointer_capture();
    if (!synchronized) {
      record_failure(std::move(synchronized.error));
      return finish_pending_error();
    }
    return {};
  }

  void teardown_noexcept() noexcept {
    subscriptions.clear();
    if (!is_owner_thread()) {
      return;
    }
    release_capture_and_focus();
    if (application != nullptr &&
        application->state() == DesktopApplicationState::Ready) {
      static_cast<void>(application->request_close());
    }
    if (application != nullptr &&
        application->state() == DesktopApplicationState::CloseRequested) {
      static_cast<void>(application->shutdown());
    }
  }
};

GCanvasWindowHost::GCanvasWindowHost(std::unique_ptr<Impl> impl) noexcept
    : impl_(std::move(impl)) {}

GCanvasWindowHost::~GCanvasWindowHost() = default;

GCanvasWindowHostBuildResult
GCanvasWindowHost::create(GCanvasWindowHostConfig config,
                          DesktopApplicationBuilder builder) {
  if (auto error = validate_config(config); error) {
    return {{}, std::move(error)};
  }

  std::unique_ptr<Impl> impl;
  try {
    impl = std::make_unique<Impl>(std::move(config));
    impl->window = gcanvas::Window::create(impl->config.window);
    if (impl->window == nullptr) {
      return {{}, fail(GCanvasWindowHostErrorCode::WindowCreationFailed,
                       GCanvasWindowHostStage::WindowCreation,
                       "gCanvas returned a null window")};
    }
  } catch (const std::exception &exception) {
    return {{}, fail(GCanvasWindowHostErrorCode::WindowCreationFailed,
                     GCanvasWindowHostStage::WindowCreation,
                     std::string("gCanvas window creation failed: ") +
                         exception.what())};
  } catch (...) {
    return {{}, fail(GCanvasWindowHostErrorCode::WindowCreationFailed,
                     GCanvasWindowHostStage::WindowCreation,
                     "gCanvas window creation failed with an unknown exception")};
  }

  try {
    impl->context = &impl->window->create_context();
  } catch (const std::exception &exception) {
    return {{}, fail(GCanvasWindowHostErrorCode::ContextCreationFailed,
                     GCanvasWindowHostStage::ContextCreation,
                     std::string("gCanvas context creation failed: ") +
                         exception.what())};
  } catch (...) {
    return {{}, fail(GCanvasWindowHostErrorCode::ContextCreationFailed,
                     GCanvasWindowHostStage::ContextCreation,
                     "gCanvas context creation failed with an unknown exception")};
  }

  try {
    impl->renderer =
        gUIkits::graphics::gcanvas::create_renderer(*impl->context);
    if (impl->renderer == nullptr) {
      return {{}, fail(GCanvasWindowHostErrorCode::RendererCreationFailed,
                       GCanvasWindowHostStage::RendererCreation,
                       "gCanvas adapter returned a null renderer")};
    }
  } catch (const std::exception &exception) {
    return {{}, fail(GCanvasWindowHostErrorCode::RendererCreationFailed,
                     GCanvasWindowHostStage::RendererCreation,
                     std::string("Flex gCanvas renderer creation failed: ") +
                         exception.what())};
  } catch (...) {
    return {{}, fail(GCanvasWindowHostErrorCode::RendererCreationFailed,
                     GCanvasWindowHostStage::RendererCreation,
                     "Flex gCanvas renderer creation failed with an unknown exception")};
  }

  clipboard::Port clipboard_port;
  if (impl->window->supports_clipboard()) {
    clipboard_port = {impl->window.get(),
      [](void* context, std::size_t maximum) {
        return static_cast<gcanvas::Window*>(context)->read_clipboard_text(maximum);
      },
      [](void* context, std::string_view text, std::size_t maximum) {
        static_cast<gcanvas::Window*>(context)->write_clipboard_text(text, maximum);
      }};
  }
  auto built = builder.renderer(impl->renderer.get())
                   .clipboard_port(clipboard_port)
                   .completion_wakeup(
                       {&wake_gcanvas_event_loop, nullptr})
                   .build();
  if (!built) {
    return {{}, application_failure(
                    GCanvasWindowHostErrorCode::ApplicationBuildFailed,
                    GCanvasWindowHostStage::ApplicationBuild,
                    std::move(built.error),
                    "gUIkits desktop application build failed")};
  }
  impl->application = std::move(built.application);

  auto dispatcher = ApplicationServiceDispatcher::create(
      *impl->application,
      {impl->config.max_service_requests_per_pump});
  if (!dispatcher) {
    return {{}, dispatcher_failure(std::move(dispatcher.error))};
  }
  impl->service_dispatcher = std::move(dispatcher.dispatcher);

  try {
    impl->input = std::make_unique<GCanvasApplicationInputRouter>(
        *impl->application);
    auto resized = impl->input->resize(
        {impl->window->get_width(), impl->window->get_height()});
    if (!resized) {
      return {{}, input_failure(std::move(resized.error))};
    }
    impl->register_listeners();
  } catch (const std::exception &exception) {
    return {{}, fail(GCanvasWindowHostErrorCode::ListenerRegistrationFailed,
                     GCanvasWindowHostStage::ListenerRegistration,
                     std::string("gCanvas listener registration failed: ") +
                         exception.what())};
  } catch (...) {
    return {{}, fail(GCanvasWindowHostErrorCode::ListenerRegistrationFailed,
                     GCanvasWindowHostStage::ListenerRegistration,
                     "gCanvas listener registration failed with an unknown exception")};
  }

  try {
    return {std::unique_ptr<GCanvasWindowHost>(
                new GCanvasWindowHost(std::move(impl))),
            {}};
  } catch (const std::exception &exception) {
    return {{}, fail(GCanvasWindowHostErrorCode::ApplicationBuildFailed,
                     GCanvasWindowHostStage::ApplicationBuild,
                     std::string("gCanvas window host allocation failed: ") +
                         exception.what())};
  }
}

DesktopApplication &GCanvasWindowHost::application() noexcept {
  return *impl_->application;
}

const DesktopApplication &GCanvasWindowHost::application() const noexcept {
  return *impl_->application;
}

bool GCanvasWindowHost::is_owner_thread() const noexcept {
  return impl_->is_owner_thread();
}

std::shared_ptr<gcanvas::vulkan::DeviceLease> GCanvasWindowHost::retain_vulkan_device() const {
  if (!is_owner_thread() || backend() != gcanvas::Backend::Vulkan) {
    throw std::logic_error("A Vulkan host on its owner thread is required");
  }
  return gcanvas::vulkan::retain_device();
}

void GCanvasWindowHost::request_wake_at(std::chrono::steady_clock::time_point deadline) {
  if (!is_owner_thread()) throw std::logic_error("request_wake_at requires the window owner");
  impl_->wake_at = (std::min)(impl_->wake_at, deadline);
}

std::chrono::steady_clock::time_point GCanvasWindowHost::next_visual_wake() const {
  using Clock = FrameTiming::Clock;
  if (!is_owner_thread()) throw std::logic_error("next_visual_wake requires the window owner");
  if (impl_->schedule.minimized()) return Clock::time_point::max();
  auto& box = impl_->application->box();
  if (box.is_dirty() || box.needs_animation_frame() || box.needs_widget_frame())
    return impl_->last_paint + std::chrono::ceil<Clock::duration>(std::chrono::duration<double>(impl_->period));
  auto* focus = box.focused_element();
  if (focus && focus->widget && focus->widget->wants_text_input())
    return Clock::now() + std::chrono::milliseconds(250);
  return Clock::time_point::max();
}

FrameStats GCanvasWindowHost::frame_stats() const {
  if (!is_owner_thread()) throw std::logic_error("frame_stats requires the window owner");
  return impl_->timing.stats();
}

gcanvas::Backend GCanvasWindowHost::backend() const noexcept {
  return impl_->window->get_backend();
}

bool GCanvasWindowHost::has_native_pointer_capture() const noexcept {
  return impl_->window->has_pointer_capture();
}

std::array<graphics::Color, 9> GCanvasWindowHost::image_palette(const std::string& source) {
  if (!is_owner_thread() || impl_->application->state() != DesktopApplicationState::Ready) {
    throw std::logic_error("Image sampling requires a ready gCanvas window on its owner thread");
  }
  return graphics::gcanvas::image_palette(*impl_->renderer, source);
}

void GCanvasWindowHost::update_rgba_image(const std::string& source, int width, int height,
                                         const std::uint8_t* pixels, std::size_t bytes) {
  if (!is_owner_thread() || impl_->application->state() != DesktopApplicationState::Ready) {
    throw std::logic_error("RGBA images require a ready gCanvas window on its owner thread");
  }
  gUIkits::graphics::gcanvas::update_rgba_image(*impl_->renderer, source, width, height, pixels, bytes);
  impl_->application->box().invalidate();
}

GCanvasWindowHostResult GCanvasWindowHost::pump_once(double delta_seconds) {
  if (!is_owner_thread()) {
    return {fail(GCanvasWindowHostErrorCode::WrongThread,
                 GCanvasWindowHostStage::Frame,
                 "gCanvas window host pump must run on its owner thread")};
  }
  if (!std::isfinite(delta_seconds) || delta_seconds < 0.0 ||
      delta_seconds > impl_->config.max_frame_delta_seconds) {
    return {fail(GCanvasWindowHostErrorCode::InvalidConfiguration,
                 GCanvasWindowHostStage::Frame,
                 "frame delta must be finite, non-negative, and within the configured maximum")};
  }
  if (impl_->application->state() != DesktopApplicationState::Ready) {
    return impl_->drive_frame(delta_seconds);
  }

  try {
    impl_->window->synchronize_text_input(impl_->input->composition_target());
    impl_->window->poll_events();
  } catch (const std::exception &exception) {
    impl_->record_failure(fail(
        GCanvasWindowHostErrorCode::NativeEventFailed,
        GCanvasWindowHostStage::NativeEvent,
        std::string("gCanvas event polling failed: ") + exception.what()));
  } catch (...) {
    impl_->record_failure(fail(
        GCanvasWindowHostErrorCode::NativeEventFailed,
        GCanvasWindowHostStage::NativeEvent,
        "gCanvas event polling failed with an unknown exception"));
  }
  return impl_->drive_frame(delta_seconds);
}

GCanvasWindowHostResult GCanvasWindowHost::run() {
  return run(GCanvasWindowHostFrameHooks{});
}

GCanvasWindowHostResult GCanvasWindowHost::run(
    GCanvasWindowHostFrameHooks hooks) {
  if (!is_owner_thread()) {
    return {fail(GCanvasWindowHostErrorCode::WrongThread,
                 GCanvasWindowHostStage::Frame,
                 "gCanvas window host loop must run on its owner thread")};
  }
  if (impl_->running) {
    return {fail(GCanvasWindowHostErrorCode::InvalidState,
                 GCanvasWindowHostStage::Frame,
                 "gCanvas window host loop cannot be re-entered")};
  }
  if (impl_->application->state() != DesktopApplicationState::Ready) {
    return impl_->drive_frame(0.0);
  }

  struct RunningScope final {
    explicit RunningScope(bool &running) : running_(running) { running_ = true; }
    ~RunningScope() { running_ = false; }
    bool &running_;
  } running_scope(impl_->running);

  const auto run_before_hook =
      [&](std::chrono::steady_clock::time_point now,
          double delta_seconds) -> GCanvasWindowHostResult {
    if (!hooks.before_frame) {
      return {};
    }
    try {
      hooks.before_frame(now, delta_seconds);
      return {};
    } catch (const std::exception &exception) {
      impl_->record_failure(fail(GCanvasWindowHostErrorCode::FrameFailed,
                                 GCanvasWindowHostStage::Frame,
                                 std::string("frame hook failed: ") + exception.what()));
      return impl_->finish_shutdown();
    } catch (...) {
      impl_->record_failure(fail(GCanvasWindowHostErrorCode::FrameFailed,
                                 GCanvasWindowHostStage::Frame,
                                 "frame hook failed with an unknown exception"));
      return impl_->finish_shutdown();
    }
  };
  const auto run_after_hook = [&]() -> GCanvasWindowHostResult {
    if (!hooks.after_frame) {
      return {};
    }
    try {
      hooks.after_frame();
      return {};
    } catch (const std::exception &exception) {
      impl_->record_failure(fail(GCanvasWindowHostErrorCode::FrameFailed,
                                 GCanvasWindowHostStage::Frame,
                                 std::string("post-frame hook failed: ") + exception.what()));
      return impl_->finish_shutdown();
    } catch (...) {
      impl_->record_failure(fail(GCanvasWindowHostErrorCode::FrameFailed,
                                 GCanvasWindowHostStage::Frame,
                                 "post-frame hook failed with an unknown exception"));
      return impl_->finish_shutdown();
    }
  };

  auto previous = std::chrono::steady_clock::now();
  if (auto hook_result = run_before_hook(previous, 0.0); !hook_result) {
    return hook_result;
  }
  auto initial = pump_once(0.0);
  if (!initial || impl_->application->state() != DesktopApplicationState::Ready) {
    return initial;
  }
  if (auto hook_result = run_after_hook(); !hook_result) {
    return hook_result;
  }

  const bool adaptive = impl_->config.frame_mode == GCanvasWindowHostFrameMode::Adaptive;
  bool pending_wake = false;
  bool waking_from_idle = false;
  bool scheduled_visual = false;
  while (impl_->application->state() == DesktopApplicationState::Ready &&
         impl_->window->is_running()) {
    try {
      impl_->window->synchronize_text_input(impl_->input->composition_target());
      if (impl_->config.frame_mode == GCanvasWindowHostFrameMode::EventDriven) {
        impl_->window->wait_events();
      } else {
        const auto now = FrameTiming::Clock::now();
        impl_->refresh_period(now);
        const double elapsed = std::chrono::duration<double>(now - previous).count();
        double remaining = FrameTiming::remaining(impl_->period, elapsed);
        if (adaptive) {
          auto& box = impl_->application->box();
          const bool suspended = impl_->schedule.minimized();
          const bool visual = !suspended &&
              (box.is_dirty() || box.needs_animation_frame() || box.needs_widget_frame());
          auto* focus = box.focused_element();
          double timer = impl_->config.adaptive_idle_interval_seconds;
          // A controller or post-frame hook may have published work after
          // dispatch. Wake once to submit it, then rely on completion events.
          if (impl_->application->service_statistics().published != impl_->serviced_publications)
            timer = timer > 0 ? (std::min)(timer, impl_->period) : impl_->period;
          const bool caret_active = !suspended && focus && focus->widget && focus->widget->wants_text_input();
          if (caret_active) {
            // Advance the caret without running the entire app at display rate.
            const double caret = (std::min)(0.25, impl_->config.max_frame_delta_seconds);
            timer = timer > 0 ? (std::min)(timer, caret) : caret;
          }
          if (!pending_wake) {
            scheduled_visual = visual;
            waking_from_idle = !visual && !caret_active;
          }
          remaining = detail::AdaptiveFrameSchedule::wait_seconds(
              impl_->period, elapsed, visual || pending_wake, suspended, timer);
          if (impl_->wake_at != FrameTiming::Clock::time_point::max() && !pending_wake) {
            const auto delay = std::chrono::duration<double>(impl_->wake_at - now).count();
            if (remaining < 0 || delay < remaining) remaining = (std::max)(0.0, delay);
          }
        }
        if (remaining < 0) impl_->window->wait_events();
        else if (remaining > 0) impl_->window->wait_events(static_cast<float>(remaining));
        else impl_->window->poll_events();
      }
    } catch (const std::exception &exception) {
      impl_->record_failure(fail(
          GCanvasWindowHostErrorCode::NativeEventFailed,
          GCanvasWindowHostStage::NativeEvent,
          std::string("gCanvas event wait failed: ") + exception.what()));
    } catch (...) {
      impl_->record_failure(fail(
          GCanvasWindowHostErrorCode::NativeEventFailed,
          GCanvasWindowHostStage::NativeEvent,
          "gCanvas event wait failed with an unknown exception"));
    }

    const auto now = std::chrono::steady_clock::now();
    const double raw_elapsed = std::chrono::duration<double>(now - previous).count();
    // wait_events dispatches every input in order, including clamped wheel
    // reversals. Retain just one pending pump when input outruns the display.
    if (adaptive && !impl_->pending_error && impl_->window->is_running() &&
        impl_->application->state() == DesktopApplicationState::Ready &&
        !impl_->schedule.minimized() && raw_elapsed + 1e-9 < impl_->period) {
      pending_wake = true;
      continue;
    }
    pending_wake = false;
    const double elapsed =
        std::isfinite(raw_elapsed) && raw_elapsed > 0.0
            ? (std::min)(raw_elapsed, impl_->config.max_frame_delta_seconds)
            : 0.0;
    if ((impl_->config.frame_mode == GCanvasWindowHostFrameMode::Continuous ||
         (adaptive && scheduled_visual)) &&
        impl_->window->is_running())
      impl_->timing.record_cadence(raw_elapsed, impl_->period);
    previous = now;
    if (now >= impl_->wake_at) impl_->wake_at = FrameTiming::Clock::time_point::max();
    if (auto hook_result = run_before_hook(now, elapsed); !hook_result) {
      return hook_result;
    }
    auto framed = impl_->drive_frame(elapsed, raw_elapsed, waking_from_idle);
    if (!framed) {
      return framed;
    }
    if (impl_->application->state() == DesktopApplicationState::Ready) {
      if (auto hook_result = run_after_hook(); !hook_result) {
        return hook_result;
      }
    }
  }

  if (impl_->application->state() == DesktopApplicationState::Ready) {
    auto closed = request_close();
    if (!closed) {
      return closed;
    }
  }
  return impl_->drive_frame(0.0);
}

GCanvasWindowHostResult GCanvasWindowHost::request_close() {
  if (!is_owner_thread()) {
    return {fail(GCanvasWindowHostErrorCode::WrongThread,
                 GCanvasWindowHostStage::Shutdown,
                 "gCanvas window host close request must run on its owner thread")};
  }
  if (impl_->application->state() == DesktopApplicationState::Shutdown) {
    return {};
  }

  impl_->release_capture_and_focus();
  auto closed = impl_->application->request_close();
  if (!closed) {
    return {application_failure(GCanvasWindowHostErrorCode::InvalidState,
                                GCanvasWindowHostStage::Shutdown,
                                std::move(closed.error),
                                "desktop application rejected the close request")};
  }
  try {
    impl_->window->close();
  } catch (const std::exception &exception) {
    return {fail(GCanvasWindowHostErrorCode::NativeEventFailed,
                 GCanvasWindowHostStage::Shutdown,
                 std::string("gCanvas window close failed: ") + exception.what())};
  } catch (...) {
    return {fail(GCanvasWindowHostErrorCode::NativeEventFailed,
                 GCanvasWindowHostStage::Shutdown,
                 "gCanvas window close failed with an unknown exception")};
  }
  return {};
}

namespace {

template <typename Fn>
GCanvasWindowHostResult forward_window_call(bool owner_thread,
                                            DesktopApplicationState state,
                                            const char *op_name, Fn &&fn) {
  if (!owner_thread) {
    return {fail(GCanvasWindowHostErrorCode::WrongThread,
                 GCanvasWindowHostStage::NativeEvent,
                 std::string("gCanvas window ") + op_name +
                     " must run on its owner thread")};
  }
  if (state != DesktopApplicationState::Ready) {
    return {fail(GCanvasWindowHostErrorCode::InvalidState,
                 GCanvasWindowHostStage::NativeEvent,
                 std::string("gCanvas window ") + op_name +
                     " requires a Ready application")};
  }
  try {
    std::forward<Fn>(fn)();
  } catch (const std::exception &exception) {
    return {fail(GCanvasWindowHostErrorCode::NativeEventFailed,
                 GCanvasWindowHostStage::NativeEvent,
                 std::string("gCanvas window ") + op_name +
                     " failed: " + exception.what())};
  } catch (...) {
    return {fail(GCanvasWindowHostErrorCode::NativeEventFailed,
                 GCanvasWindowHostStage::NativeEvent,
                 std::string("gCanvas window ") + op_name +
                     " failed with an unknown exception")};
  }
  return {};
}

} // namespace

GCanvasWindowHostResult GCanvasWindowHost::minimize() {
  return forward_window_call(is_owner_thread(), impl_->application->state(),
                             "minimize", [this] { impl_->window->minimize(); });
}

GCanvasWindowHostResult GCanvasWindowHost::maximize() {
  return forward_window_call(is_owner_thread(), impl_->application->state(),
                             "maximize", [this] { impl_->window->maximize(); });
}

GCanvasWindowHostResult GCanvasWindowHost::restore() {
  return forward_window_call(is_owner_thread(), impl_->application->state(),
                             "restore", [this] { impl_->window->restore(); });
}

bool GCanvasWindowHost::is_minimized() const noexcept {
  if (!is_owner_thread() || !impl_ || !impl_->window) {
    return false;
  }
  return impl_->window->is_minimized();
}

GCanvasWindowHostResult GCanvasWindowHost::set_title(const std::string &title) {
  return forward_window_call(is_owner_thread(), impl_->application->state(),
                             "set_title",
                             [this, &title] { impl_->window->set_title(title); });
}

GCanvasWindowHostResult GCanvasWindowHost::set_position(int x, int y) {
  return forward_window_call(
      is_owner_thread(), impl_->application->state(), "set_position",
      [this, x, y] { impl_->window->set_position(x, y); });
}

GCanvasWindowHostResult GCanvasWindowHost::set_size(int width, int height) {
  if (!is_owner_thread()) {
    return {fail(GCanvasWindowHostErrorCode::WrongThread,
                 GCanvasWindowHostStage::NativeEvent,
                 "gCanvas window set_size must run on its owner thread")};
  }
  if (width <= 0 || height <= 0) {
    return {fail(GCanvasWindowHostErrorCode::InvalidConfiguration,
                 GCanvasWindowHostStage::Configuration,
                 "gCanvas window size must be positive")};
  }
  return forward_window_call(
      true, impl_->application->state(), "set_size",
      [this, width, height] { impl_->window->set_size(width, height); });
}

void GCanvasWindowHost::wake() noexcept { gcanvas::Window::trigger_events(); }

} // namespace gUIkits
