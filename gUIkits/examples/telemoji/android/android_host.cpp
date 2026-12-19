#include "app.h"

#include <android/log.h>
#include <android/native_window_jni.h>
#include <jni.h>

#include <android_attachments.h>
#include <android_presentation.h>
#include <android_slide_layer.h>
#include <gUIkits/text_util.h>

#include <algorithm>
#include <cmath>
#include <chrono>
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
    slide_.shutdown();
    backdrop_.shutdown();
    if (application_) {
      application_->request_close();
      application_->shutdown();
    }
  }

  void attach(ANativeWindow *window, float density, bool profile) {
    profiling_ = profile;
    auto &renderer = presentation_.attach(window, density, profile, true);
    if (!application_) {
      renderer.register_font(gUIkits::get_emoji_font_name(), emoji_font_);
      auto result = chat_.builder().renderer(&renderer).build();
      if (!result)
        throw std::runtime_error(result.error.message + " " + result.error.ui_error.message);
      application_ = std::move(result.application);
      application_->box().set_clear_color({0, 0, 0, 0});
      auto layer = [this](gUIkits::mobile::AndroidSlideLayer &cache, bool background) {
        return [this, &cache, background](const auto &commands, float progress, bool fresh) {
          const auto start = profiling_ ? now_ns() : 0;
          long long paint_start = 0, paint_end = 0;
          const bool used = cache.request(presentation_.framebuffer_width(), presentation_.framebuffer_height(),
                                          progress, background, commands, fresh, [&] {
            if (profiling_) paint_start = now_ns();
            presentation_.draw_snapshot(commands.commands());
            if (profiling_) paint_end = now_ns();
          });
          if (paint_start) {
            const auto end = now_ns();
            __android_log_print(ANDROID_LOG_DEBUG, "gUIkitsFrames",
                "snapshot page=%s start=%lld prepare=%lld paint=%lld resolve=%lld ns",
                background ? "list" : "thread", start, paint_start - start, paint_end - paint_start,
                end - paint_end);
          }
          if (profiling_ && (fresh || trace_gesture_)) {
            auto &pass = background ? list_pass_ : thread_pass_;
            pass = {start, now_ns(), fresh};
          }
          return used;
        };
      };
      chat_.attach(application_->box(), layer(slide_, false), layer(backdrop_, true));
    }
    presentation_.resize(application_->box(), density);
  }

  void detach() {
    chat_.discard_pages();
    expiry_ = {};
    slide_.shutdown();
    backdrop_.shutdown();
    presentation_.detach();
  }

  void surface_changed(ANativeWindow *window, float density, int width, int height) {
    release_layers();
    if (application_) presentation_.change(application_->box(), window, density, width, height);
  }

  int draw(float hz, double elapsed, double timestamp, bool resumed, bool reduced) {
    if (!application_ || !presentation_.attached()) return -1;
    auto &box = application_->box();
    if (expiry_ != Clock::time_point{} && Clock::now() >= expiry_) {
      if (profiling_)
        __android_log_print(ANDROID_LOG_DEBUG, "gUIkitsFrames", "expired at=%lld", now_ns());
      release_layers();
    }
    const auto start = profiling_ ? now_ns() : 0;
    long long submitted = 0;
    list_pass_ = thread_pass_ = {};
    presentation_.render(hz, elapsed, [&] {
      chat_.advance(box, timestamp, resumed, reduced);
      if (!box.is_dirty()) return false;
      box.update();
      const bool used = slide_.requested() || backdrop_.requested();
      const bool retain = !reduced && chat_.can_preview_back();
      slide_.finish_over(backdrop_, retain);
      // Keep a just-opened or cancelled conversation warm for a quick Back.
      // Caret blinks and unrelated paints must not extend the deadline.
      if (used) {
        expiry_ = {};
      } else if (!retain || (!slide_.resident() && !backdrop_.resident())) {
        chat_.discard_pages();
        expiry_ = {};
      } else if (expiry_ == Clock::time_point{}) {
        expiry_ = Clock::now() + std::chrono::seconds(2);
      }
      if (profiling_) submitted = now_ns();
      return true;
    });
    if (submitted) {
      const auto end = now_ns();
      if (trace_gesture_ && (list_pass_.begin || thread_pass_.begin)) {
        __android_log_print(ANDROID_LOG_DEBUG, "gUIkitsFrames",
            "gesture start=%lld recordedList=%d recordedThread=%d",
            start, list_pass_.recorded, thread_pass_.recorded);
        trace_gesture_ = false;
      }
      if (list_pass_.begin || thread_pass_.begin || end - start > 16000000) {
        __android_log_print(ANDROID_LOG_DEBUG, "gUIkitsFrames",
            "frame start=%lld list=%lld,%lld thread=%lld,%lld submitted=%lld swapped=%lld",
            start, list_pass_.begin, list_pass_.end, thread_pass_.begin, thread_pass_.end, submitted, end);
      }
    }
    chat_.sync_fields();
    const int wake = chat_.next_wake_ms(box);
    if (expiry_ == Clock::time_point{}) return wake;
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(expiry_ - Clock::now());
    const int cleanup = std::max(0, static_cast<int>(left.count()));
    return wake < 0 ? cleanup : std::min(wake, cleanup);
  }

  bool pointer(int phase, float x, float y, float elapsed_ms) {
    dispatch(telemoji::pointer_event(phase, x, y, elapsed_ms));
    chat_.sync_fields();
    return chat_.take_swipe_feedback();
  }

  bool long_press() { return chat_.long_press(); }

  int audio(int token, bool granted) {
    if (token) chat_.audio_access(token, granted);
    return chat_.audio_token();
  }

  jbyteArray take_copy(JNIEnv *env) {
    const auto text = chat_.take_copy();
    if (text.empty()) return nullptr;
    auto result = env->NewByteArray(static_cast<jsize>(text.size()));
    if (result) env->SetByteArrayRegion(result, 0, static_cast<jsize>(text.size()),
                                        reinterpret_cast<const jbyte *>(text.data()));
    return result;
  }

  jlong attachment_session() {
    return gUIkits::mobile::android_attachment_session(chat_.attachments());
  }

  bool poll_has_next() const { return chat_.poll_has_next(); }

  void submit() {
    if (!chat_.poll_return()) dispatch(gUIkits::Event::key_down(gUIkits::KeyCode::Enter));
    chat_.sync_fields();
  }

  void edit(int field, std::string text, int cursor) {
    if (field >= 0 && chat_.focused_field() == field) {
      cursor = static_cast<int>(std::clamp<std::size_t>(
          static_cast<std::size_t>(std::max(0, cursor)), 0, text.size()));
      chat_.edit_field(static_cast<telemoji::Field>(field), std::move(text), cursor);
    }
  }

  bool back(int phase, float progress) {
    // Phases 1..4 match org.guikits.mobile.BackGesture.
    switch (phase) {
    case 0: return chat_.can_back();
    case 1:
      if (!chat_.begin_back()) return false;
      trace_gesture_ = profiling_;
      chat_.update_back(progress);
      return true;
    case 2:
      chat_.update_back(progress);
      return true;
    case 3: return chat_.release_back(false);
    case 4: return chat_.back();
    case 5:
      chat_.suspend_input();
      release_layers();
      return false;
    case 6:
      release_layers();
      return false;
    default: return false;
    }
  }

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
  using Clock = std::chrono::steady_clock;
  Clock::time_point expiry_{};

  void release_layers() {
    chat_.discard_pages();
    expiry_ = {};
    slide_.reset();
    backdrop_.reset();
  }

  // Android steady_clock and System.nanoTime use the same monotonic time base.
  static long long now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
  }
  struct PassTiming { long long begin = 0, end = 0; bool recorded = false; };
  bool trace_gesture_ = false;
  PassTiming list_pass_, thread_pass_;
  bool profiling_ = false;

  void dispatch(gUIkits::Event event) {
    auto result = application_->dispatch_event(event);
    if (!result) throw std::runtime_error(result.error.message);
  }

  telemoji::App chat_;
  std::string emoji_font_;
  gUIkits::mobile::AndroidPresentation presentation_;
  gUIkits::mobile::AndroidSlideLayer slide_, backdrop_;
  std::unique_ptr<gUIkits::DesktopApplication> application_;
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
    jobject surface, jfloat density, jint width, jint height, jboolean profile) {
  invoke(env, [&] {
    if (!surface) {
      host(handle).detach();
    } else {
      Window window(ANativeWindow_fromSurface(env, surface));
      if (!window) throw std::runtime_error("Android surface unavailable");
      if (width == 0)
        host(handle).attach(window.get(), density, profile);
      else
        host(handle).surface_changed(window.get(), density, width, height);
    }
    return true;
  });
}

extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativeDraw(JNIEnv *env, jclass, jlong handle,
    jfloat hz, jdouble elapsed, jlong time, jboolean resumed, jboolean reduced) {
  return invoke(env, [&] { return host(handle).draw(hz, elapsed, time * 1e-9, resumed, reduced); });
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativeLongPress(JNIEnv *env, jclass, jlong handle) {
  return invoke(env, [&] { return host(handle).long_press(); });
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativePointer(JNIEnv *env, jclass, jlong handle,
    jint phase, jfloat x, jfloat y, jfloat elapsed_ms) {
  return invoke(env, [&] { return host(handle).pointer(phase, x, y, elapsed_ms); });
}

extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativeAudio(JNIEnv *env, jclass, jlong handle,
                                                     jint token, jboolean allowed) {
  return invoke(env, [&] { return host(handle).audio(token, allowed); });
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativeCopy(JNIEnv *env, jclass, jlong handle) {
  return invoke(env, [&] { return host(handle).take_copy(env); });
}

extern "C" JNIEXPORT jlong JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativeAttachmentSession(JNIEnv *env, jclass, jlong handle) {
  return invoke(env, [&] { return host(handle).attachment_session(); });
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativePollHasNext(JNIEnv *env, jclass, jlong handle) {
  return invoke(env, [&] { return host(handle).poll_has_next(); });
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
Java_org_guikits_telemoji_TelemojiActivity_nativeBack(JNIEnv *env, jclass, jlong handle,
                                                   jint phase, jfloat progress) {
  return invoke(env, [&] { return host(handle).back(phase, progress); });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_telemoji_TelemojiActivity_nativeDestroy(JNIEnv *, jclass, jlong handle) {
  delete &host(handle);
}
