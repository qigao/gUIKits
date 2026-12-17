#include <android/log.h>
#include <android/native_window_jni.h>
#include <jni.h>

#include <graphics/gcanvas.h>
#include <gUIkits/application_toad.h>
#include <gUIkits/daisyui.h>
#include <gcanvas/platform/android_egl.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>

namespace {

std::string utf8(JNIEnv *env, jbyteArray bytes) {
  std::string value(static_cast<std::size_t>(env->GetArrayLength(bytes)), '\0');
  env->GetByteArrayRegion(bytes, 0, static_cast<jsize>(value.size()),
                          reinterpret_cast<jbyte *>(value.data()));
  return value;
}

struct WindowRelease {
  void operator()(ANativeWindow *window) const { ANativeWindow_release(window); }
};

class NotesHost {
public:
  NotesHost(std::string xml, std::string styles, std::string toad, std::string note)
      : xml_(std::move(xml)), styles_(std::move(styles)), toad_(std::move(toad)),
        note_(std::move(note)) {}

  ~NotesHost() {
    if (app_) {
      app_->request_close();
      app_->shutdown();
    }
  }

  void attach(ANativeWindow *window, float density) {
    if (surface_) {
      surface_->resume(*canvas_, window);
      resize(density);
      return;
    }

    surface_ = gcanvas::android::AndroidEglHost::create(window);
    gcanvas::opengles::CreateInfo config;
    config.host = surface_->host_callbacks();
    config.metrics = metrics(density);
    canvas_ = gcanvas::opengles::create_context(config);
    renderer_ = stun::graphics::gcanvas::create_renderer(*canvas_);
    gUIkits::ToadControllerOptions toad_options;
    toad_options.execution_mode = gUIkits::ToadExecutionMode::Interpreter;
    auto result = gUIkits::DesktopApplicationBuilder(renderer_.get())
                      .widget_registry(gUIkits::WidgetRegistry::builtins())
                      .xml_entry(xml_)
                      .native_styles(gUIkits::daisyui_styles()).native_styles(styles_)
                      .script(toad_, gUIkits::make_toad_desktop_module_factory(toad_options), "pocket-notes")
                      .binding_input_string("note", note_)
                      .binding_input_string("status", note_.empty() ? "" : "Loaded saved note.")
                      .binding_input_string("theme", "light")
                      .binding_input_number("saves", 0)
                      .build();
    if (!result) throw std::runtime_error("gUIkits application build: " + result.error.message);
    app_ = std::move(result.application);
    auto &box = app_->box();
    box.bindings().targets().bind_attribute(*box.get_by_id("page"), "data-theme", "theme");
    box.register_font("sans-serif", "/system/fonts/Roboto-Regular.ttf");
    box.register_font("note-font", "/system/fonts/NotoSansCJK-Regular.ttc");
    resize(density);
    __android_log_print(ANDROID_LOG_INFO, "gUIkitsPocketNotes", "gUIkits mounted at %d x %d",
                        canvas_->metrics().width, canvas_->metrics().height);
  }

  void detach() {
    if (surface_ && surface_->has_surface()) surface_->suspend(*canvas_);
  }

  void surface_changed(ANativeWindow *window, float density, int width, int height) {
    if (!surface_ || !surface_->has_surface() || width <= 0 || height <= 0) return;
    if (width != surface_->framebuffer_width() || height != surface_->framebuffer_height()) {
      detach();
      surface_->resume(*canvas_, window);
    }
    resize(density);
  }

  void resize(float density) {
    if (!app_ || !surface_->has_surface()) return;
    const auto size = metrics(density);
    canvas_->resize_context(surface_->framebuffer_width(), surface_->framebuffer_height());
    canvas_->set_metrics(size);
    auto &box = app_->box();
    box.set_viewport(static_cast<float>(size.width), static_cast<float>(size.height));
    box.invalidate();
  }

  void draw() {
    if (!app_ || !surface_->has_surface() || !app_->box().is_dirty()) return;
    app_->box().update();
    canvas_->present_frame();
    if (!presented_) {
      presented_ = true;
      const auto *page = app_->box().get_by_id("page");
      __android_log_print(ANDROID_LOG_INFO, "gUIkitsPocketNotes", "Presented first frame, page %.0f x %.0f",
                          page->width(), page->height());
      for (const auto *id : {"scroll", "theme", "note", "save"}) {
        const auto *element = app_->box().get_by_id(id);
        __android_log_print(ANDROID_LOG_INFO, "gUIkitsPocketNotes", "%s x=%.0f y=%.0f w=%.0f h=%.0f",
                            id, element->absolute_x(), element->absolute_y(),
                            element->width(), element->height());
      }
    }
  }

  int tap(float x, float y) {
    if (!app_) return 0;
    auto &box = app_->box();
    const auto saves_before = box.bindings().inputs().number("saves");
    dispatch(gUIkits::Event::mouse_move(x, y));
    dispatch(gUIkits::Event::mouse_down(x, y));
    dispatch(gUIkits::Event::mouse_up(x, y));
    const bool editing = box.focused_element() == box.get_by_id("note");
    const bool saved = box.bindings().inputs().number("saves") != saves_before;
    if (saved) __android_log_write(ANDROID_LOG_INFO, "gUIkitsPocketNotes", "Toad handled Save");
    return (editing ? 1 : 0) | (saved ? 2 : 0);
  }

  void scroll(float distance) {
    if (!app_) return;
    if (auto *scroll = app_->box().get_by_id("scroll"); scroll && scroll->scroll_by(0.0f, distance)) {
      app_->box().invalidate();
    }
  }

  void edit(std::string text) {
    if (app_) app_->box().bindings().inputs().set_string("note", std::move(text));
  }

private:
  gcanvas::CanvasMetrics metrics(float density) const {
    const auto width = static_cast<float>(surface_->framebuffer_width());
    const auto height = static_cast<float>(surface_->framebuffer_height());
    const int w = std::max(1, static_cast<int>(std::lround(width / density)));
    const int h = std::max(1, static_cast<int>(std::lround(height / density)));
    return {w, h, 1.0f, 1.0f, 0, 0, density};
  }

  void dispatch(gUIkits::Event event) {
    const auto result = app_->dispatch_event(event);
    if (!result) throw std::runtime_error(result.error.message);
  }

  std::string xml_, styles_, toad_, note_;
  std::unique_ptr<gcanvas::android::AndroidEglHost> surface_;
  std::unique_ptr<gcanvas::Context> canvas_;
  std::unique_ptr<stun::graphics::Renderer> renderer_;
  std::unique_ptr<gUIkits::DesktopApplication> app_;
  bool presented_ = false;
};

NotesHost &host(jlong handle) { return *reinterpret_cast<NotesHost *>(handle); }

template<class Fn>
auto jni_call(JNIEnv *env, Fn fn) -> decltype(fn()) {
  try {
    return fn();
  } catch (const std::exception &error) {
    env->ThrowNew(env->FindClass("java/lang/IllegalStateException"), error.what());
    return {};
  }
}

} // namespace

extern "C" JNIEXPORT jlong JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeCreate(JNIEnv *env, jclass, jbyteArray xml,
    jbyteArray styles, jbyteArray script, jbyteArray note) {
  return jni_call(env, [&] {
    return reinterpret_cast<jlong>(new NotesHost(utf8(env, xml), utf8(env, styles), utf8(env, script), utf8(env, note)));
  });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeAttach(JNIEnv *env, jclass, jlong handle,
    jobject surface, jfloat density) {
  jni_call(env, [&] {
    std::unique_ptr<ANativeWindow, WindowRelease> window(ANativeWindow_fromSurface(env, surface));
    if (!window) throw std::runtime_error("Android surface unavailable");
    host(handle).attach(window.get(), density);
    return true;
  });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeDetach(JNIEnv *env, jclass, jlong handle) {
  jni_call(env, [&] { host(handle).detach(); return true; });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeResize(JNIEnv *env, jclass, jlong handle,
    jobject surface, jfloat density, jint width, jint height) {
  jni_call(env, [&] {
    std::unique_ptr<ANativeWindow, WindowRelease> window(ANativeWindow_fromSurface(env, surface));
    if (window) host(handle).surface_changed(window.get(), density, width, height);
    return true;
  });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeDraw(JNIEnv *env, jclass, jlong handle) {
  jni_call(env, [&] { host(handle).draw(); return true; });
}

extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeTap(JNIEnv *env, jclass, jlong handle, jfloat x, jfloat y) {
  return jni_call(env, [&] { return host(handle).tap(x, y); });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeScroll(JNIEnv *env, jclass, jlong handle, jfloat distance) {
  jni_call(env, [&] { host(handle).scroll(distance); return true; });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeEdit(JNIEnv *env, jclass, jlong handle, jbyteArray text) {
  jni_call(env, [&] { host(handle).edit(utf8(env, text)); return true; });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeDestroy(JNIEnv *, jclass, jlong handle) {
  delete &host(handle);
}
