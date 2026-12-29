#pragma once

#include <gUIkits/export.h>

#include <gUIkits/application/application.h>
#include "gUIkits/frame_timing.h"
#include "gUIkits/application_service_dispatcher.h"
#include "gUIkits/gcanvas_application_input.h"

#include <gcanvas/window.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace gcanvas::vulkan { class DeviceLease; }

namespace gUIkits {

enum class GCanvasWindowHostFrameMode {
  EventDriven,
  Continuous,
  Adaptive,
};

struct GCanvasWindowHostConfig {
  static constexpr std::size_t kDefaultMaxServiceCompletionsPerPump = 64;
  static constexpr std::size_t kMaximumServiceCompletionsPerPump = 4096;
  static constexpr std::size_t kDefaultMaxServiceRequestsPerPump =
      ApplicationServiceDispatcherLimits::kDefaultRequestsPerPump;
  static constexpr std::size_t kMaximumServiceRequestsPerPump =
      ApplicationServiceDispatcherLimits::kMaximumRequestsPerPump;

  gcanvas::WindowConfig window;
  GCanvasWindowHostFrameMode frame_mode = GCanvasWindowHostFrameMode::Adaptive;
  // Continuous and Adaptive follow the display when zero. A positive value
  // overrides the frame period (seconds).
  double continuous_interval_seconds = 0.0;
  double max_frame_delta_seconds = 0.25;
  std::size_t max_service_completions_per_pump =
      kDefaultMaxServiceCompletionsPerPump;
  std::size_t max_service_requests_per_pump =
      kDefaultMaxServiceRequestsPerPump;
  // Optional timer for on_frame and host hooks during idle or minimization.
  // Zero sleeps until input, a completion wake or visual work.
  double adaptive_idle_interval_seconds = 0.0;
};

enum class GCanvasWindowHostStage {
  None,
  Configuration,
  WindowCreation,
  ContextCreation,
  RendererCreation,
  ApplicationBuild,
  ListenerRegistration,
  NativeEvent,
  Frame,
  PointerCapture,
  Shutdown,
  ServiceCompletion,
  ServiceDispatch,
};

enum class GCanvasWindowHostErrorCode {
  None,
  InvalidConfiguration,
  WrongThread,
  InvalidState,
  WindowCreationFailed,
  ContextCreationFailed,
  RendererCreationFailed,
  ApplicationBuildFailed,
  ListenerRegistrationFailed,
  InputFailed,
  FrameFailed,
  PointerCaptureFailed,
  ShutdownFailed,
  NativeEventFailed,
  ServiceCompletionFailed,
  ServiceDispatchFailed,
};

struct GCanvasWindowHostError {
  GCanvasWindowHostErrorCode code = GCanvasWindowHostErrorCode::None;
  GCanvasWindowHostStage stage = GCanvasWindowHostStage::None;
  std::string message;
  DesktopApplicationError application_error;
  GCanvasApplicationInputError input_error;
  ApplicationServiceDispatcherError service_dispatcher_error;

  explicit operator bool() const noexcept {
    return code != GCanvasWindowHostErrorCode::None;
  }
};

struct GCanvasWindowHostResult {
  GCanvasWindowHostError error;

  explicit operator bool() const noexcept {
    return !static_cast<bool>(error);
  }
};

/// Optional owner-thread callbacks executed around each frame in run().
/// Exceptions thrown by either callback are caught and returned as FrameFailed.
struct GCanvasWindowHostFrameHooks {
  std::function<void(std::chrono::steady_clock::time_point now,
                     double delta_seconds)>
      before_frame;
  std::function<void()> after_frame;
};

class GUIKITS_HOST_API GCanvasWindowHost;

struct GCanvasWindowHostBuildResult {
  std::unique_ptr<GCanvasWindowHost> host;
  GCanvasWindowHostError error;

  explicit operator bool() const noexcept {
    return host != nullptr && !static_cast<bool>(error);
  }
};

/// Owner-thread desktop adapter for one gCanvas window and one gUIkits app.
///
/// The host owns its native window, GPU context, Flex renderer, application,
/// input router, and listener subscriptions. It must be destroyed on the
/// thread that called create(). Core gUIkits remains independent of GLFW.
class GUIKITS_HOST_API GCanvasWindowHost final {
public:
  static GCanvasWindowHostBuildResult create(GCanvasWindowHostConfig config,
                                              DesktopApplicationBuilder builder);

  ~GCanvasWindowHost();

  GCanvasWindowHost(const GCanvasWindowHost &) = delete;
  GCanvasWindowHost &operator=(const GCanvasWindowHost &) = delete;
  GCanvasWindowHost(GCanvasWindowHost &&) = delete;
  GCanvasWindowHost &operator=(GCanvasWindowHost &&) = delete;

  DesktopApplication &application() noexcept;
  const DesktopApplication &application() const noexcept;
  bool is_owner_thread() const noexcept;
  gcanvas::Backend backend() const noexcept;
  bool has_native_pointer_capture() const noexcept;
  /// Owner-thread snapshot of recent submitted frames.
  FrameStats frame_stats() const;

  /// Schedule a one-shot owner-thread pump in Adaptive mode without invalidating
  /// the view. The earliest request wins. Input and service wakes remain live.
  void request_wake_at(std::chrono::steady_clock::time_point deadline);

  /// For a secondary window driven with pump_once(). Returns max() while
  /// minimized or visually idle. The caller also schedules its own timers.
  std::chrono::steady_clock::time_point next_visual_wake() const;

  /// Keep one owned Vulkan device across successive window lifetimes. Acquire
  /// on the first host and release the last copy on its owner thread. Throws
  /// for other backends or calls outside the owner thread.
  [[nodiscard]] std::shared_ptr<gcanvas::vulkan::DeviceLease> retain_vulkan_device() const;

  /// Read a 3 by 3 palette from a cached image on the owner thread before rendering.
  std::array<graphics::Color, 9> image_palette(const std::string& source);

  /// Copy RGBA pixels into an owner-thread image source and request a redraw.
  /// Reuse the same source and dimensions for successive frames.
  void update_rgba_image(const std::string& source, int width, int height,
                         const std::uint8_t* pixels, std::size_t bytes);

  /// Polls pending native events, advances one bounded frame, submits dirty UI,
  /// and presents it. A close request is finalized as application shutdown.
  GCanvasWindowHostResult pump_once(double delta_seconds);

  /// Runs the selected owner-thread loop until close. Adaptive dispatches
  /// input in order and coalesces paints at the display cadence.
  /// Elapsed time is capped by max_frame_delta_seconds before frame dispatch.
  GCanvasWindowHostResult run();
  GCanvasWindowHostResult run(GCanvasWindowHostFrameHooks hooks);

  /// Requests close and closes the native window. pump_once()/run() performs
  /// the subsequent controller shutdown; repeated calls are idempotent.
  GCanvasWindowHostResult request_close();

  /// Window lifecycle and geometry controls forwarded to the owned gCanvas window.
  /// Must be called on the owner thread while the host application is Ready.
  GCanvasWindowHostResult minimize();
  GCanvasWindowHostResult maximize();
  GCanvasWindowHostResult restore();
  bool is_minimized() const noexcept;
  GCanvasWindowHostResult set_title(const std::string &title);
  GCanvasWindowHostResult set_position(int x, int y);
  GCanvasWindowHostResult set_size(int width, int height);

  /// Thread-safe wakeup for an EventDriven run() loop waiting for native events.
  static void wake() noexcept;

private:
  struct Impl;
  explicit GCanvasWindowHost(std::unique_ptr<Impl> impl) noexcept;
  std::unique_ptr<Impl> impl_;
};

} // namespace gUIkits
