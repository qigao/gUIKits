#include "notes_screen.h"

#include <android/asset_manager_jni.h>
#include <android/native_window_jni.h>
#include <android_fonts.h>
#include <gUIkits/text_util.h>
#include <android_presentation.h>
#include <android_runnable.h>
#include <jni.h>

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
  NotesHost(std::string xml, std::string css, std::string toad, std::string note,
            std::function<void()> wake)
      : xml_(std::move(xml)), css_(std::move(css)), toad_(std::move(toad)),
        note_(std::move(note)), wake_(std::move(wake)) {}

  void attach(ANativeWindow *window, float density, AAssetManager *assets, bool profile) {
    auto &renderer = presentation_.attach(window, density, profile);
    if (!screen_) {
      using gUIkits::mobile::register_asset_font;
      using gUIkits::mobile::register_system_font;
      register_system_font(renderer, gUIkits::get_emoji_font_name(),
                           {"/system/fonts/NotoColorEmoji.ttf"});
      register_system_font(renderer, "sans-serif", {"/system/fonts/Roboto-Regular.ttf", "/system/fonts/DroidSans.ttf"});
      register_system_font(renderer, "sans-serif-bold", {"/system/fonts/Roboto-Bold.ttf", "/system/fonts/DroidSans-Bold.ttf"});
      register_system_font(renderer, "monospace", {"/system/fonts/DroidSansMono.ttf", "/system/fonts/RobotoMono-Regular.ttf"});
      register_asset_font(renderer, "note-font", assets, "studio-ui-sc.otf");
      register_asset_font(renderer, "note-code", assets, "studio-code-sc.otf");
      register_system_font(renderer, "cjk", {"/system/fonts/NotoSansCJK-Regular.ttc",
                                              "/product/fonts/NotoSansCJK-Regular.ttc",
                                              "/system/fonts/DroidSansFallback.ttf"});
      screen_ = std::make_unique<pocket_notes::Screen>(&renderer, xml_, css_, toad_, note_, wake_);
    }
    screen_->set_active(active_);
    presentation_.resize(screen_->box(), density);
  }

  void set_active(bool active) {
    active_ = active;
    if (screen_) screen_->set_active(active && presentation_.attached());
  }

  void detach() {
    if (screen_) screen_->set_active(false);
    presentation_.detach();
  }

  void surface_changed(ANativeWindow *window, float density, int width, int height) {
    if (screen_) presentation_.change(screen_->box(), window, density, width, height);
  }

  int draw(float hz, double elapsed, double timestamp, bool reduced) {
    if (!screen_ || !presentation_.attached()) return -1;
    presentation_.render(hz, elapsed, [&] { return screen_->draw(timestamp, reduced); });
    return screen_->next_wake_ms();
  }

  void fling(float speed) {
    if (screen_) screen_->fling(speed);
  }

  int tap(float x, float y) { return static_cast<int>(screen_->tap(x, y)); }
  void scroll(float distance) { screen_->scroll(distance); }
  void status(std::string message) {
    if (screen_) screen_->status(std::move(message));
  }

  void edit(std::string text) {
    if (screen_) screen_->edit(std::move(text));
    else note_ = std::move(text);
  }

private:
  std::string xml_, css_, toad_, note_;
  std::function<void()> wake_;
  bool active_ = false;
  gUIkits::mobile::AndroidPresentation presentation_;
  std::unique_ptr<pocket_notes::Screen> screen_;
};

NotesHost &host(jlong handle) { return *reinterpret_cast<NotesHost *>(handle); }

template<class Fn>
auto jni_call(JNIEnv *env, Fn fn) -> decltype(fn()) {
  try {
    return fn();
  } catch (const std::exception &error) {
    if (!env->ExceptionCheck()) env->ThrowNew(env->FindClass("java/lang/IllegalStateException"), error.what());
    return {};
  }
}

} // namespace

extern "C" JNIEXPORT jlong JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeCreate(JNIEnv *env, jclass, jbyteArray xml,
    jbyteArray css, jbyteArray script, jbyteArray note, jobject wake) {
  return jni_call(env, [&] {
    return reinterpret_cast<jlong>(new NotesHost(utf8(env, xml), utf8(env, css), utf8(env, script),
                                                  utf8(env, note), gUIkits::mobile::android_runnable(env, wake)));
  });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeAttach(JNIEnv *env, jclass, jlong handle,
    jobject surface, jfloat density, jobject assets, jboolean profile) {
  jni_call(env, [&] {
    std::unique_ptr<ANativeWindow, WindowRelease> window(ANativeWindow_fromSurface(env, surface));
    if (!window) throw std::runtime_error("Android surface unavailable");
    host(handle).attach(window.get(), density, AAssetManager_fromJava(env, assets), profile);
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

extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeDraw(JNIEnv *env, jclass, jlong handle,
    jfloat hz, jdouble elapsed, jlong timestamp, jboolean reduced) {
  return jni_call(env, [&] { return host(handle).draw(hz, elapsed, timestamp * 1e-9, reduced); });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeFling(JNIEnv *env, jclass, jlong handle, jfloat speed) {
  jni_call(env, [&] { host(handle).fling(speed); return true; });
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
Java_org_guikits_pocketnotes_NotesActivity_nativeStatus(JNIEnv *env, jclass, jlong handle, jbyteArray text) {
  jni_call(env, [&] { host(handle).status(utf8(env, text)); return true; });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeActive(JNIEnv *env, jclass, jlong handle, jboolean active) {
  jni_call(env, [&] { host(handle).set_active(active); return true; });
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_guikits_pocketnotes_NotesRuntime_nativeWrite(JNIEnv *env, jclass, jobject runnable) {
  return jni_call(env, [&] {
    auto &io = gUIkits::runtime::serial_io_executor();
    return io.try_post(gUIkits::mobile::android_runnable(env, runnable)) == gUIkits::runtime::Admission::Accepted;
  });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_pocketnotes_NotesActivity_nativeDestroy(JNIEnv *, jclass, jlong handle) {
  delete &host(handle);
}
