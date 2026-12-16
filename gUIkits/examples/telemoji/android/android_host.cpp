#include "app.h"

#include <android/log.h>
#include <android/native_window_jni.h>
#include <jni.h>

#include <graphics/gcanvas.h>
#include <gUIkits/text_util.h>
#include <gcanvas/platform/android_egl.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {

std::string utf8(JNIEnv *env, jbyteArray value) {
  std::string text(static_cast<std::size_t>(env->GetArrayLength(value)), '\0');
  env->GetByteArrayRegion(value, 0, static_cast<jsize>(text.size()),
                         reinterpret_cast<jbyte *>(text.data()));
  return text;
}

struct ReleaseWindow {
  void operator()(ANativeWindow *window) const { ANativeWindow_release(window); }
};

using Window = std::unique_ptr<ANativeWindow, ReleaseWindow>;

class AndroidHost {
public:
  AndroidHost(telemoji::Json data, std::string emoji_font, std::string preferences_file)
      : chat_(std::move(data), std::move(preferences_file)), emoji_font_(std::move(emoji_font)) {}

  ~AndroidHost() {
    if (application_) {
      application_->request_close();
      application_->shutdown();
    }
  }

  void attach(ANativeWindow *window, float density) {
    if (!surface_) {
      surface_ = gcanvas::android::AndroidEglHost::create(window);
      gcanvas::opengles::CreateInfo config;
      config.host = surface_->host_callbacks();
      config.metrics = metrics(density);
      canvas_ = gcanvas::opengles::create_context(config);
      renderer_ = stun::graphics::gcanvas::create_renderer(*canvas_);
      renderer_->register_font(gUIkits::get_emoji_font_name(), emoji_font_);
      auto result = chat_.builder().renderer(renderer_.get()).build();
      if (!result)
        throw std::runtime_error(result.error.message + " " + result.error.ui_error.message);
      application_ = std::move(result.application);
      chat_.attach(application_->box());
    } else {
      surface_->resume(*canvas_, window);
    }
    resize(density);
  }

  void detach() {
    if (surface_ && surface_->has_surface()) surface_->suspend(*canvas_);
    previous_ = {};
  }

  void surface_changed(ANativeWindow *window, float density, int width, int height) {
    if (!surface_ || !surface_->has_surface() || width <= 0 || height <= 0) return;
    if (width != surface_->framebuffer_width() || height != surface_->framebuffer_height()) {
      detach();
      surface_->resume(*canvas_, window);
    }
    resize(density);
  }

  void draw() {
    if (!application_ || !surface_->has_surface()) return;
    const auto now = telemoji::Clock::now();
    const double dt = previous_ == telemoji::Clock::time_point{} ? 0.0 :
        std::clamp(std::chrono::duration<double>(now - previous_).count(), 0.0, 0.1);
    previous_ = now;
    chat_.advance();
    auto &box = application_->box();
    box.update_time(static_cast<float>(dt * 1000.0));
    if (!box.is_dirty()) return;
    box.update();
    canvas_->present_frame();
    chat_.sync_fields();
  }

  void pointer(int phase, float x, float y) {
    if (phase == 0) dispatch(gUIkits::Event::mouse_down(x, y));
    if (phase == 1) dispatch(gUIkits::Event::mouse_move(x, y));
    if (phase == 2) dispatch(gUIkits::Event::mouse_up(x, y));
    // Move the release outside the canvas so an interrupted gesture cannot activate a control.
    if (phase == 3) dispatch(gUIkits::Event::mouse_up(-1, -1));
    chat_.sync_fields();
  }

  void submit() {
    dispatch(gUIkits::Event::key_down(gUIkits::KeyCode::Enter));
    chat_.sync_fields();
  }

  void edit(int field, std::string text, int cursor) {
    if (field >= 0 && chat_.focused_field() == field) {
      cursor = static_cast<int>(std::clamp<std::size_t>(
          static_cast<std::size_t>(std::max(0, cursor)), 0, text.size()));
      chat_.edit_field(static_cast<telemoji::Field>(field), std::move(text), cursor);
    }
  }

  bool back() { return chat_.back(); }

  jbyteArray snapshot(JNIEnv *env, bool force) {
    if (!application_) return nullptr;
    const int field = chat_.focused_field();
    const auto text = field < 0 ? std::string{} : chat_.field_text(static_cast<telemoji::Field>(field));
    if (!force && field == previous_field_ && text == previous_text_) return nullptr;
    previous_field_ = field;
    previous_text_ = text;
    const std::string snapshot = static_cast<char>(field + 1) + text;
    const auto size = static_cast<jsize>(snapshot.size());
    jbyteArray result = env->NewByteArray(size);
    if (result) env->SetByteArrayRegion(result, 0, size, reinterpret_cast<const jbyte *>(snapshot.data()));
    return result;
  }

private:
  gcanvas::CanvasMetrics metrics(float density) const {
    const int width = std::max(1, static_cast<int>(std::lround(surface_->framebuffer_width() / density)));
    const int height = std::max(1, static_cast<int>(std::lround(surface_->framebuffer_height() / density)));
    return {width, height, 1.0f, 1.0f, 0, 0, density};
  }

  void resize(float density) {
    const auto size = metrics(density);
    canvas_->resize_context(surface_->framebuffer_width(), surface_->framebuffer_height());
    canvas_->set_metrics(size);
    auto &box = application_->box();
    box.set_viewport(static_cast<float>(size.width), static_cast<float>(size.height));
    box.invalidate();
  }

  void dispatch(gUIkits::Event event) {
    auto result = application_->dispatch_event(event);
    if (!result) throw std::runtime_error(result.error.message);
  }

  telemoji::App chat_;
  std::string emoji_font_;
  std::unique_ptr<gcanvas::android::AndroidEglHost> surface_;
  std::unique_ptr<gcanvas::Context> canvas_;
  std::unique_ptr<stun::graphics::Renderer> renderer_;
  std::unique_ptr<gUIkits::DesktopApplication> application_;
  telemoji::Clock::time_point previous_{};
  int previous_field_ = -2;
  std::string previous_text_;
};

AndroidHost &host(jlong handle) { return *reinterpret_cast<AndroidHost *>(handle); }

template<class Fn>
auto invoke(JNIEnv *env, Fn fn) -> decltype(fn()) {
  try {
    return fn();
  } catch (const std::exception &error) {
    __android_log_write(ANDROID_LOG_ERROR, "gUIkitsTelemoji", error.what());
    env->ThrowNew(env->FindClass("java/lang/IllegalStateException"), error.what());
    return {};
  }
}

} // namespace

extern "C" JNIEXPORT jlong JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativeCreate(JNIEnv *env, jclass, jbyteArray data,
    jbyteArray emoji_font, jbyteArray preferences_file) {
  return invoke(env, [&] {
    return reinterpret_cast<jlong>(new AndroidHost(telemoji::Json::parse(utf8(env, data)),
                                                   utf8(env, emoji_font), utf8(env, preferences_file)));
  });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativeSurface(JNIEnv *env, jclass, jlong handle,
    jobject surface, jfloat density, jint width, jint height) {
  invoke(env, [&] {
    if (!surface) {
      host(handle).detach();
    } else {
      Window window(ANativeWindow_fromSurface(env, surface));
      if (!window) throw std::runtime_error("Android surface unavailable");
      if (width == 0)
        host(handle).attach(window.get(), density);
      else
        host(handle).surface_changed(window.get(), density, width, height);
    }
    return true;
  });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativeDraw(JNIEnv *env, jclass, jlong handle) {
  invoke(env, [&] { host(handle).draw(); return true; });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativePointer(JNIEnv *env, jclass, jlong handle,
    jint phase, jfloat x, jfloat y) {
  invoke(env, [&] { host(handle).pointer(phase, x, y); return true; });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativeSubmit(JNIEnv *env, jclass, jlong handle) {
  invoke(env, [&] { host(handle).submit(); return true; });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativeEdit(JNIEnv *env, jclass, jlong handle,
    jint field, jbyteArray text, jint cursor) {
  invoke(env, [&] { host(handle).edit(field, utf8(env, text), cursor); return true; });
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativeSnapshot(JNIEnv *env, jclass, jlong handle, jboolean force) {
  return invoke(env, [&] { return host(handle).snapshot(env, force); });
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativeBack(JNIEnv *env, jclass, jlong handle) {
  return invoke(env, [&] { return host(handle).back(); });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativeDestroy(JNIEnv *, jclass, jlong handle) {
  delete &host(handle);
}
