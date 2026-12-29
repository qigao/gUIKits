#include <gUIkits/core/presentation.h>
#include <gUIkits/motion/drag_velocity.h>
#include <gUIkits/motion/fling.h>
#include "gallery.h"

#include <android/native_window_jni.h>
#include <android_fonts.h>
#include <lifecycle.h>
#include <array>
#include <android_presentation.h>
#include <android_style_backdrop.h>
#include <gUIkits/components/mobile_widgets.h>
#include <gUIkits/components/dropzone_widget.h>
#include <jni.h>
#include <stdexcept>

namespace {
using namespace gUIkits;

struct Host {
  mobile::AndroidPresentation presentation;
  mobile::AndroidStyleBackdrop backdrop{presentation};
  patterns::Gallery gallery;
  std::unique_ptr<DesktopApplication> app;
  mobile::Lifecycle lifecycle;
  jlong pressed_at = 0;
  bool trim_pending = false;
  std::optional<patterns::Gallery::SavedView> restored;
  UiHandle scroll_target;
  motion::DragVelocity velocity;
  motion::Fling fling;

  Element *scroll_viewport() {
    auto *viewport = app->box().resolve_handle(scroll_target);
    return viewport && viewport == gallery.scroll_viewport() ? viewport : nullptr;
  }

  float touch_ms(jlong now) const { return float(now - pressed_at) * 1e-6f; }

  bool system_dark = false;
  bool play_splash = true;
  bool browse = false;
  bool feedback = false;
  bool reduced = false;
  ~Host() {
    backdrop.shutdown();
    if (app) {
      app->request_close();
      app->shutdown();
    }
  }

  void set_system_dark(bool dark) {
    system_dark = dark;
    if (app) {
      auto media = app->box().media_environment();
      media.prefers_dark_scheme = dark;
      app->box().set_media_environment(media);
    }
  }

  void attach(ANativeWindow *window, float density) {
    const bool fresh = !presentation.has_context();
    auto &renderer = presentation.attach(window, density, false, true);
    if (fresh) {
      const bool first_mount = !app;
      mobile::register_system_font(
          renderer, "sans-serif",
          {"/system/fonts/Roboto-Regular.ttf", "/system/fonts/DroidSans.ttf"});
      mobile::register_system_font(
          renderer, "sans-serif-bold",
          {"/system/fonts/Roboto-Bold.ttf", "/system/fonts/Roboto-Regular.ttf"});
      const auto bundled_font = gallery.assets + "studio-ui-sc.otf";
      mobile::register_system_font(renderer, "cjk",
                                   {"/system/fonts/NotoSansCJK-Regular.ttc",
                                    "/product/fonts/NotoSansCJK-Regular.ttc",
                                    bundled_font.c_str()});
      if (app) {
        app->box().set_renderer(&renderer);
      } else {
        auto result = gallery.builder(&renderer).build();
        if (!result)
          throw std::runtime_error(result.error.message + " " + result.error.ui_error.message);
        app = std::move(result.application);
      }
      gallery.choose_file = [this] { browse = true; };
      gallery.selection_feedback = [this] { feedback = true; };
      gallery.sample_cover = [&renderer](const auto &source) {
        return graphics::gcanvas::image_palette(renderer, source);
      };
      gallery.upload_mesh = [&renderer](const auto &source,
                                        const patterns::Gallery::Mesh::Pixels &pixels) {
        using Mesh = patterns::Gallery::Mesh;
        graphics::gcanvas::update_rgba_image(renderer, source, Mesh::width, Mesh::height,
                                             pixels.data(), pixels.size());
      };
      app->box().set_backdrop_compositor(&backdrop);
      auto media = app->box().media_environment();
      media.prefers_dark_scheme = system_dark;
      media.hover_available = media.any_hover_available = false;
      media.pointer_precision = media.any_pointer_precision = PointerPrecision::Coarse;
      app->box().set_media_environment(media);
      if (first_mount) gallery.mount(app->box(), play_splash);
    }
    presentation.resize(app->box(), density);
  }

  void pause() {
    lifecycle.pause();
    fling.stop();
    scroll_target = {};
    feedback = false;
    if (app) gallery.cancel_drag();
  }

  void trim_if_hidden() {
    if (!trim_pending || presentation.attached() || !presentation.has_context()) return;
    gallery.release_graphics();
    presentation.release_suspended(app->box());
    trim_pending = false;
    __android_log_print(ANDROID_LOG_DEBUG, "PocketUI", "Suspended graphics released");
  }

  int advance(const mobile::Lifecycle::Frame &step) {
    const float visual_ms = step.motion_ms;
    if (step.resumed) {
      if (restored) {
        gallery.restore_view(*restored);
        __android_log_print(ANDROID_LOG_DEBUG, "PocketUI", "Restored saved view");
        restored.reset();
      }
      gallery.resume_after(step.elapsed_ms);
      app->box().invalidate();
    }
    if (fling.running()) {
      auto *viewport = scroll_viewport();
      if (viewport && !reduced)
        motion::advance_scroll(fling, *viewport, visual_ms);
      else
        fling.stop();
    }
    const float ms = step.waking && !step.resumed ? float(step.elapsed_ms) : visual_ms;
    int next = gallery.advance(ms, reduced, step.waking);
    if (fling.running()) next = 0;
    app->box().update_time(visual_ms);
    return next;
  }

  int draw(jlong time, jlong elapsed_ns, float hz, double elapsed, bool reduce_motion) {
    if (!lifecycle.running()) return -1;
    const auto step = lifecycle.begin_frame(time, elapsed_ns);
    const auto previous_frames = step.resumed ? presentation.frame_stats().samples : 0;
    if (step.resumed) elapsed = 0;
    // Deliver animation outcomes to Toad before entering the render scope.
    auto frame = app->frame(elapsed);
    if (!frame)
      throw std::runtime_error(frame.error.message);
    int wake = -1;
    presentation.render(hz, elapsed, [&] {
      auto &box = app->box();
      reduced = reduce_motion;
      motion::set_reduced_motion(box, reduced);
      wake = advance(step);
      const auto pixels =
          std::int64_t(presentation.framebuffer_width()) * presentation.framebuffer_height();
      gallery.use_styled_backdrops(pixels > 0 && pixels <= 4 * 1024 * 1024);
      const bool dirty = box.is_dirty();
      if (dirty)
        box.update();
      if (box.needs_animation_frame() || box.needs_widget_frame())
        wake = 0;
      return dirty;
    });
    if (step.resumed)
      __android_log_print(ANDROID_LOG_DEBUG, "PocketUI", "Resumed after %.0f ms, motion %.0f ms, prior frames=%zu",
                          step.elapsed_ms, double(step.motion_ms), previous_frames);
    if (wake != 0 || play_splash) lifecycle.idle();
    play_splash = false;
    return wake;
  }

  InputWidget *focused_input() {
    auto *el = app->box().focused_element();
    return el && gallery.editor() != 1 ? el->widget_as<InputWidget>() : nullptr;
  }

  void replace_text(std::string text) {
    if (auto *field = focused_input()) {
      // Android provides the complete EditText value on each commit.
      // Send the replacement through the usual desktop event bridge so
      // bind:value and on:change see the same filtered edit on both hosts.
      field->select_all();
      send(text.empty() ? Event::key_down(KeyCode::Backspace) : Event::text_input(std::move(text)));
    } else if (gallery.editor() == 1) {
      gallery.edit_search(std::move(text));
    }
  }

  void send(Event event) {
    auto result = app->dispatch_event(event);
    if (!result)
      throw std::runtime_error(result.error.message);
    // Return the newly focused field to the Java IME before the next draw.
    if (event.type == EventType::MouseUp)
      gallery.sync_overlay_focus();
  }
};

std::string string_from(JNIEnv *env, jbyteArray bytes) {
  std::string value(env->GetArrayLength(bytes), '\0');
  env->GetByteArrayRegion(bytes, 0, static_cast<jsize>(value.size()),
                          reinterpret_cast<jbyte *>(value.data()));
  return value;
}

Host &host(jlong handle) { return *reinterpret_cast<Host *>(handle); }

template <class F> auto checked(JNIEnv *env, F fn) -> decltype(fn()) {
  try {
    return fn();
  } catch (const std::exception &e) {
    if (!env->ExceptionCheck())
      env->ThrowNew(env->FindClass("java/lang/IllegalStateException"), e.what());
    return {};
  }
}
} // namespace

extern "C" JNIEXPORT jlong JNICALL
Java_org_guikits_patterns_PatternsActivity_create(JNIEnv *env, jclass, jbyteArray path, jboolean launch) {
  return checked(env, [&] {
    auto ui = std::make_unique<Host>();
    ui->play_splash = launch;
    ui->gallery.assets = string_from(env, path);
    return reinterpret_cast<jlong>(ui.release());
  });
}

extern "C" JNIEXPORT void JNICALL Java_org_guikits_patterns_PatternsActivity_visibility(
    JNIEnv *env, jclass, jlong handle, jboolean active, jboolean background) {
  checked(env, [&] {
    auto &ui = host(handle);
    if (active) {
      ui.trim_pending = false;
      ui.lifecycle.resume();
    } else if (background) {
      ui.lifecycle.background();
      ui.trim_if_hidden();
    } else {
      ui.pause();
      __android_log_print(ANDROID_LOG_DEBUG, "PocketUI", "Paused, frames=%zu",
                          ui.presentation.frame_stats().samples);
    }
    return true;
  });
}

extern "C" JNIEXPORT void JNICALL Java_org_guikits_patterns_PatternsActivity_trim(
    JNIEnv *env, jclass, jlong handle) {
  checked(env, [&] {
    auto &ui = host(handle);
    ui.trim_pending = true;
    ui.trim_if_hidden();
    return true;
  });
}

// Versioned in the Activity's saved-state Bundle. No text, credentials, file
// paths, native handles or bitmap data cross the process boundary.
using ViewData = std::array<jfloat, 15>;
extern "C" JNIEXPORT jfloatArray JNICALL Java_org_guikits_patterns_PatternsActivity_saveView(
    JNIEnv *env, jclass, jlong handle) {
  return checked(env, [&]() -> jfloatArray {
    const auto &ui = host(handle);
    if (!ui.app && !ui.restored) return nullptr;
    const auto s = ui.restored ? *ui.restored : ui.gallery.save_view();
    const ViewData values{s.scroll, s.clock_ms, float(s.slide), float(s.page), float(s.image),
                          float(s.pass), s.camera.zoom, s.camera.panX, s.camera.panY, float(s.seat),
                          float(s.flight_row), float(s.sort_column), float(s.confirmed),
                          float(s.descending), float(s.appearance)};
    auto result = env->NewFloatArray(values.size());
    if (result) env->SetFloatArrayRegion(result, 0, values.size(), values.data());
    return result;
  });
}

extern "C" JNIEXPORT void JNICALL Java_org_guikits_patterns_PatternsActivity_restoreView(
    JNIEnv *env, jclass, jlong handle, jfloatArray data, jlong away_ms) {
  ViewData values;
  if (env->GetArrayLength(data) != values.size()) return;
  env->GetFloatArrayRegion(data, 0, values.size(), values.data());
  const auto &[scroll, clock, slide, page, image, pass, zoom, pan_x, pan_y, seat,
               flight_row, sort_column, confirmed, descending, appearance] = values;
  host(handle).restored = patterns::Gallery::SavedView{
      scroll, std::min(8074000.f, clock + float(away_ms)), int(slide), patterns::Tile(int(page)),
      int(image), int(pass), {zoom, pan_x, pan_y}, int(seat), int(flight_row), int(sort_column),
      bool(confirmed), bool(descending), int(appearance)};
}

extern "C" JNIEXPORT void JNICALL Java_org_guikits_patterns_PatternsActivity_surface(
    JNIEnv *env, jclass, jlong handle, jobject surface, jfloat density, jint w, jint h) {
  checked(env, [&] {
    auto &ui = host(handle);
    if (!surface) {
      ui.lifecycle.surface(false);
      ui.fling.stop();
      ui.scroll_target = {};
      ui.gallery.cancel_drag();
      ui.backdrop.shutdown();
      ui.presentation.detach();
      ui.trim_if_hidden();
    } else {
      std::unique_ptr<ANativeWindow, decltype(&ANativeWindow_release)> window(
          ANativeWindow_fromSurface(env, surface), ANativeWindow_release);
      if (!window)
        throw std::runtime_error("Surface unavailable");
      if (!ui.presentation.attached())
        ui.attach(window.get(), density);
      else {
        if (w != ui.presentation.framebuffer_width() || h != ui.presentation.framebuffer_height())
          ui.backdrop.shutdown();
        ui.presentation.change(ui.app->box(), window.get(), density, w, h);
      }
      ui.lifecycle.surface(true);
    }
    return true;
  });
}

extern "C" JNIEXPORT void JNICALL Java_org_guikits_patterns_PatternsActivity_appearance(
    JNIEnv *, jclass, jlong handle, jboolean dark) {
  host(handle).set_system_dark(dark);
}

extern "C" JNIEXPORT jint JNICALL Java_org_guikits_patterns_PatternsActivity_draw(
    JNIEnv *env, jclass, jlong handle, jlong time, jlong elapsed_ns, jfloat hz, jdouble elapsed, jboolean reduced) {
  return checked(env, [&] { return host(handle).draw(time, elapsed_ns, hz, elapsed, reduced); });
}

extern "C" JNIEXPORT jint JNICALL Java_org_guikits_patterns_PatternsActivity_pointer(
    JNIEnv *env, jclass, jlong handle, jint action, jfloat x, jfloat y, jlong time) {
  return checked(env, [&] {
    auto &ui = host(handle);
    auto &box = ui.app->box();
    ui.gallery.sample_input(ui.lifecycle.since_display(time));
    switch (action) {
    case 0:
      if (!box.bindings().inputs().boolean("launch_hidden")) {
        ui.send(Event::mouse_down(x, y));
        ui.send(Event::mouse_up(-1, -1));
        ui.gallery.dismiss_splash(); // Also handles a press before the first layout.
        return 3; // Consume this entire touch stream.
      }
      ui.fling.stop();
      ui.pressed_at = time;
      ui.scroll_target = {};
      if (auto *viewport = ui.gallery.scroll_viewport()) {
        ui.scroll_target = box.handle_for(*viewport);
        ui.velocity.reset(viewport->scroll_y(), 0);
      }
      if (!ui.gallery.gestures_at(x, y))
        return 0;
      ui.send(Event::mouse_down(x, y));
      return ui.gallery.horizontal_drag() ? 2 : 1;
    case 1:
      ui.send(Event::mouse_move(x, y));
      break;
    case 2:
      ui.send(Event::mouse_up(x, y));
      break;
    case 3:
      ui.gallery.cancel_drag();
      ui.send(Event::mouse_up(-1, -1));
      break;
    case 4:
      ui.send(Event::mouse_move(x, y));
      ui.send(Event::mouse_down(x, y));
      ui.send(Event::mouse_up(x, y));
      break;
    case 5:
      if (auto *viewport = ui.scroll_viewport()) {
        viewport->scroll_by(0, y);
        ui.velocity.move(viewport->scroll_y(), ui.touch_ms(time));
      }
      break;
    case 9: // Only a completed vertical drag transfers momentum.
      if (!ui.reduced && ui.scroll_viewport()) {
        ui.fling.start(ui.velocity.release(ui.touch_ms(time)));
      }
      break;
    case 6: // Back key or a route without an interactive preview.
    case 10: // System Back supplies normalized progress and the starting edge.
      ui.fling.stop();
      ui.scroll_target = {};
      if (action == 6) return int(ui.gallery.back());
      if (!ui.gallery.begin_back_preview(y != 0)) return 0;
      ui.gallery.update_back_preview(x);
      return 1;
    case 11:
      ui.gallery.update_back_preview(x);
      break;
    case 12: // The system owns the decision even at very short distances.
    case 13:
      ui.gallery.finish_back_preview(action == 13);
      break;
    case 7:
      if (ui.focused_input()) {
        ui.send(Event::key_down(KeyCode::Enter));
        ui.gallery.sync_overlay_focus();
        return ui.gallery.editor() == 4 ? 4 : 0;
      }
      ui.gallery.submit();
      break;
    case 8: { // External document drag, with coordinates in logical pixels.
      const bool proof = ui.gallery.preparing();
      if (ui.gallery.showing_detail() && !proof)
        return 0;
      auto &zone = *box.get_by_id(proof ? "trip-proof" : "dropzone");
      const bool over = x >= zone.absolute_x() && x < zone.absolute_x() + zone.width() &&
                        y >= zone.absolute_y() && y < zone.absolute_y() + zone.height();
      zone.widget_as<DropzoneWidget>()->set_drag_over(over);
      return over ? 2 : 1;
    }
    }
    if (ui.browse) {
      ui.browse = false;
      return 3;
    }
    return ui.gallery.editor();
  });
}

extern "C" JNIEXPORT void JNICALL Java_org_guikits_patterns_PatternsActivity_pinch(
    JNIEnv *env, jclass, jlong handle, jfloat x, jfloat y, jfloat factor, jfloat dx, jfloat dy) {
  checked(env, [&] { return host(handle).gallery.pinch(x, y, factor, dx, dy); });
}

extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_patterns_PatternsActivity_feedback(JNIEnv *, jclass, jlong handle) {
  auto &ui = host(handle);
  const bool pending = ui.feedback;
  ui.feedback = false;
  return (pending ? 1 : 0) | (ui.gallery.dark_surface() ? 2 : 0) |
         (ui.gallery.can_go_back() ? 4 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_org_guikits_patterns_PatternsActivity_input(
    JNIEnv *env, jclass, jlong handle, jbyteArray data, jlong size) {
  checked(env, [&] {
    if (!host(handle).app)
      return false;
    auto &ui = host(handle);
    if (ui.gallery.preparing() || !ui.gallery.showing_detail()) {
      auto *zone = ui.app->box().get_by_id(ui.gallery.preparing() ? "trip-proof" : "dropzone");
      ui.send(Event::file_drop(*zone, string_from(env, data), size));
    }
    return true;
  });
}

extern "C" JNIEXPORT void JNICALL Java_org_guikits_patterns_PatternsActivity_edit(JNIEnv *env,
                                                                                  jclass,
                                                                                  jlong handle,
                                                                                  jbyteArray data) {
  checked(env, [&] {
    host(handle).replace_text(string_from(env, data));
    return true;
  });
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_org_guikits_patterns_PatternsActivity_value(JNIEnv *env, jclass, jlong handle) {
  return checked(env, [&] {
    auto data = host(handle).gallery.value();
    auto bytes = env->NewByteArray(static_cast<jsize>(data.size()));
    if (bytes)
      env->SetByteArrayRegion(bytes, 0, static_cast<jsize>(data.size()),
                              reinterpret_cast<const jbyte *>(data.data()));
    return bytes;
  });
}

extern "C" JNIEXPORT void JNICALL Java_org_guikits_patterns_PatternsActivity_destroy(JNIEnv *,
                                                                                     jclass,
                                                                                     jlong handle) {
  delete &host(handle);
}
