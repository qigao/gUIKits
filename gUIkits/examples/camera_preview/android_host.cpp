#include <gUIkits/mobile/camera_output.h>
#include <gUIkits/mobile/preview_layout.h>
#include <gUIkits/mobile/bayer16.h>
#include <gUIkits/mobile/android_hdr_surface.h>
#include <gUIkits/mobile/video_capture.h>
#include <gUIkits/mobile/video_surface.h>
#include <gcanvas/platform/android_egl.hpp>
#include <android/native_window_jni.h>
#include <jni.h>

namespace {
using namespace gUIkits::mobile;
// Control and render run on separate serial owners. The only shared
// payload is the bounded frame queue. Never hold this lock during I/O.
MediaSession session;
struct Capture {
  VideoCapture camera;
  MediaSession::Id id = 0;
};
std::unique_ptr<Capture> device;
std::mutex frames_lock;
std::shared_ptr<VideoFrames> published;
MediaSession::Id published_id = 0;

struct Preview {
  std::shared_ptr<VideoFrames> frames;
  MediaSession::Id id = 0;
  std::unique_ptr<gcanvas::android::AndroidEglHost> host;
  std::unique_ptr<gcanvas::Context> canvas;
  std::unique_ptr<VideoSurface> view;
  int rotation;
};

VideoPlane plane(JNIEnv *env, jobject bytes, int stride) {
  if (!bytes) return {};
  const auto length = env->GetDirectBufferCapacity(bytes);
  if (length <= 0) return {};
  return {static_cast<const uint8_t *>(env->GetDirectBufferAddress(bytes)),
          static_cast<size_t>(length), stride};
}
} // namespace

extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_preview_PreviewActivity_requirements(JNIEnv *, jclass, jint mode, jboolean attachment) {
  return CameraScreen::requirements(mode, attachment);
}

extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_preview_PreviewActivity_photoNext(JNIEnv *, jclass, jint state, jint event) {
  return PhotoScreen::next(state, event);
}

extern "C" JNIEXPORT jstring JNICALL
Java_org_guikits_preview_PhotoPanel_label(JNIEnv *env, jclass, jint state, jint part) {
  const char *text = PhotoLayout::style(state, part).text;
  return text ? env->NewStringUTF(text) : nullptr;
}

namespace {
// Layout is delivered only when the viewport or UI state changes. The
// arrays belong to the view and have no connection to frame delivery.
template <int count, class Style>
void write_styles(JNIEnv *env, jintArray array, Style get) {
  jint values[count * 4 + 1] = {};
  for (int i = 0; i < count; ++i) {
    const auto style = get(i);
    values[i * 4] = static_cast<jint>(style.foreground);
    values[i * 4 + 1] = static_cast<jint>(style.background);
    values[i * 4 + 2] = style.size;
    values[i * 4 + 3] = style.enabled;
  }
  values[count * 4] = static_cast<jint>(PhotoLayout::canvas);
  env->SetIntArrayRegion(array, 0, count * 4 + 1, values);
}

template <class Layout>
void write_frames(JNIEnv *env, jintArray array, const Layout &layout) {
  jint values[Layout::Count * 4];
  for (int i = 0; i < Layout::Count; ++i) {
    const auto frame = layout.frames[i];
    values[i * 4] = frame.x;
    values[i * 4 + 1] = frame.y;
    values[i * 4 + 2] = frame.width;
    values[i * 4 + 3] = frame.height;
  }
  env->SetIntArrayRegion(array, 0, Layout::Count * 4, values);
}
} // namespace

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_preview_PhotoPanel_styles(JNIEnv *env, jclass, jint state, jintArray array) {
  write_styles<PhotoLayout::Count>(env, array, [state](int i) { return PhotoLayout::style(state, i); });
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_preview_PhotoPanel_frames(JNIEnv *env, jclass, jint state, jint width,
                                         jint height, jint scale, jintArray array) {
  write_frames(env, array, PhotoLayout::measure(state, width, height, scale));
}

extern "C" JNIEXPORT jstring JNICALL
Java_org_guikits_preview_PreviewPanel_label(JNIEnv *env, jclass, jint part) {
  const char *text = PreviewLayout::label(part);
  return text ? env->NewStringUTF(text) : nullptr;
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_preview_PreviewPanel_styles(JNIEnv *env, jclass, jintArray array) {
  write_styles<PreviewLayout::Count>(env, array, PreviewLayout::style);
}

extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_preview_PreviewPanel_frames(JNIEnv *env, jclass, jint width, jint height,
                                           jint scale, jintArray array) {
  const auto layout = PreviewLayout::measure(width, height, scale);
  write_frames(env, array, layout);
  return layout.content_height;
}

extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_preview_PreviewActivity_selectSize(JNIEnv *env, jclass, jint mode, jintArray sizes) {
  if (!sizes) return -1;
  const auto count = env->GetArrayLength(sizes);
  auto *values = env->GetIntArrayElements(sizes, nullptr);
  if (!values) return -1;
  int index = CameraScreen::select(mode, values, count);
  env->ReleaseIntArrayElements(sizes, values, JNI_ABORT);
  return index;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_guikits_preview_PreviewActivity_checkDng(JNIEnv *env, jclass, jobject file,
                                                  jint w, jint h, jlong us) {
  CameraOutput photo{CameraEncoding::Dng, w, h, static_cast<uint64_t>(us), plane(env, file, 0)};
  return photo.packed_size() != 0;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_guikits_preview_RawThumbnail_sample(JNIEnv *env, jclass, jobject pixels,
    jint stride, jint w, jint h, jint red, jint white, jintArray black, jfloatArray gains,
    jint step, jobject output) {
  if (!black || !gains || env->GetArrayLength(black) != 4 || env->GetArrayLength(gains) != 3)
    return false;
  Bayer16 raw{plane(env, pixels, stride), w, h, red, white, {}, {}};
  env->GetIntArrayRegion(black, 0, 4, raw.black);
  env->GetFloatArrayRegion(gains, 0, 3, raw.gains);
  const auto capacity = env->GetDirectBufferCapacity(output);
  return capacity > 0 && raw.linear_preview(
      static_cast<std::uint8_t *>(env->GetDirectBufferAddress(output)), capacity, step);
}

namespace {
RawPreview raw_source(JNIEnv *env, jobject rgb, jint w, jint h, jfloatArray gains, jfloatArray matrix) {
  if (!gains || !matrix || env->GetArrayLength(gains) != 3 || env->GetArrayLength(matrix) != 9)
    return {};
  const auto input = plane(env, rgb, 0);
  RawPreview source{input.data, input.bytes, w, h, {}};
  env->GetFloatArrayRegion(gains, 0, 3, source.gains);
  env->GetFloatArrayRegion(matrix, 0, 9, source.matrix);
  return source;
}
} // namespace

extern "C" JNIEXPORT jboolean JNICALL
Java_org_guikits_preview_RawThumbnail_render(JNIEnv *env, jclass, jobject rgb, jint w, jint h,
    jfloatArray gains, jfloatArray matrix, jfloat ev, jfloat warmth, jfloat high, jfloat low,
    jobject output) {
  const auto source = raw_source(env, rgb, w, h, gains, matrix);
  const auto capacity = env->GetDirectBufferCapacity(output);
  return capacity > 0 && source.render(
      static_cast<std::uint8_t *>(env->GetDirectBufferAddress(output)), capacity, {ev, warmth, high, low});
}

extern "C" JNIEXPORT jlong JNICALL
Java_org_guikits_preview_RawThumbnail_open(JNIEnv *env, jclass, jobject surface, jobject rgb,
    jint w, jint h, jfloatArray gains, jfloatArray matrix, jboolean hlg) {
  try {
    const auto source = raw_source(env, rgb, w, h, gains, matrix);
    std::unique_ptr<ANativeWindow, decltype(&ANativeWindow_release)> window(
        ANativeWindow_fromSurface(env, surface), ANativeWindow_release);
    auto result = AndroidHdrSurface::create_raw(window.get(), source, hlg);
    return reinterpret_cast<jlong>(result.release());
  } catch (...) { return 0; }
}

extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_preview_RawThumbnail_adjust(JNIEnv *, jclass, jlong handle, jint rotation,
    jfloat ev, jfloat warmth, jfloat high, jfloat low) {
  auto *surface = reinterpret_cast<AndroidHdrSurface *>(handle);
  if (!surface || !surface->present_raw({ev, warmth, high, low}, rotation)) return 0;
  return surface->output() == AndroidHdrSurface::Output::Hlg ? 2 : 1;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_guikits_preview_RawNegative_develop(JNIEnv *env, jclass, jobject pixels, jint w, jint h,
    jint red, jint white, jintArray black, jfloatArray gains, jfloatArray correction,
    jint angle, jfloatArray edits, jint first, jint rows, jobject output) {
  if (!black || !gains || !correction || !edits || env->GetArrayLength(black) != 4 ||
      env->GetArrayLength(gains) != 3 || env->GetArrayLength(correction) != 9 ||
      env->GetArrayLength(edits) != 4 || w < 2 || w > 16384) return false;
  Bayer16 sensor{plane(env, pixels, w * 2), w, h, red, white, {}, {}};
  float matrix[9], settings[4];
  env->GetIntArrayRegion(black, 0, 4, sensor.black);
  env->GetFloatArrayRegion(gains, 0, 3, sensor.gains);
  env->GetFloatArrayRegion(correction, 0, 9, matrix);
  env->GetFloatArrayRegion(edits, 0, 4, settings);
  const auto capacity = env->GetDirectBufferCapacity(output);
  return capacity > 0 && sensor.develop_rows(
      static_cast<std::uint8_t *>(env->GetDirectBufferAddress(output)), capacity, first, rows,
      angle, matrix, {settings[0], settings[1], settings[2], settings[3]});
}

// The Java owner keeps the packed copy only while the still is visible.
// Camera2 releases the borrowed planes as soon as this callback returns.
extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_preview_PreviewActivity_copyStill(JNIEnv *env, jclass, jboolean jpeg,
    jint w, jint h, jlong us, jobject y, jint ys, jobject u, jint uss, jobject v, jint vs,
    jobject destination, jboolean check_precision) {
  CameraOutput frame{jpeg ? CameraEncoding::Jpeg : CameraEncoding::P010Hlg, w, h,
                     static_cast<uint64_t>(us), plane(env, y, ys),
                     plane(env, u, uss), plane(env, v, vs)};
  auto *bytes = static_cast<uint8_t *>(env->GetDirectBufferAddress(destination));
  const auto capacity = env->GetDirectBufferCapacity(destination);
  const auto size = frame.packed_size();
  if (!size || capacity != static_cast<jlong>(size) || !frame.copy_to(bytes, size)) return 0;
  if (!jpeg && check_precision) {
    bool precision = false;
    for (size_t i = 0; i < size; i += 2) {
      if (bytes[i] & 63) return 0;
      precision |= (bytes[i] & 192) != 0;
    }
    if (!precision) return -static_cast<jint>(size);
  }
  return static_cast<jint>(size);
}

extern "C" JNIEXPORT jlong JNICALL
Java_org_guikits_preview_PreviewActivity_beginSession(JNIEnv *, jclass, jboolean live) {
  return session.begin(live ? MediaSession::Mode::Preview : MediaSession::Mode::Still);
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_preview_PreviewActivity_retireSession(JNIEnv *, jclass, jlong id) {
  session.retire(id);
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_preview_PreviewActivity_releaseSession(JNIEnv *, jclass, jlong id) {
  session.retire(id);
  session.released(id);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_guikits_preview_PreviewActivity_acceptInput(JNIEnv *, jclass, jlong id) {
  return session.input(id);
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_preview_PreviewActivity_markSubmitted(JNIEnv *, jclass, jlong id) {
  session.submitted(id);
}

extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_preview_PreviewActivity_expireSession(JNIEnv *, jclass, jlong id) {
  switch (session.expire(id)) {
  case MediaSession::Fault::FirstFrameTimeout: return 1;
  case MediaSession::Fault::InputStalled: return 2;
  case MediaSession::Fault::PresentationStalled: return 3;
  default: return 0;
  }
}

// Camera control owner only. Camera callbacks can arrive during start.
extern "C" JNIEXPORT jboolean JNICALL
Java_org_guikits_preview_PreviewActivity_startCamera(JNIEnv *env, jclass, jstring name, jlong id) {
  try {
    if (device) return false;
    auto source = std::make_unique<Capture>();
    source->id = id;
    auto release = [=](const char *s) { env->ReleaseStringUTFChars(name, s); };
    std::unique_ptr<const char, decltype(release)> camera(env->GetStringUTFChars(name, nullptr), release);
    if (!camera) return false;
    auto status = source->camera.start_preview(MediaPermission::Granted, camera.get(), session, id);
    if (status != MediaStatus::Connecting && status != MediaStatus::Active) return false;
    std::lock_guard<std::mutex> guard(frames_lock);
    published = source->camera.share_frames();
    published_id = source->id;
    device = std::move(source);
    return true;
  } catch (...) { return false; }
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_preview_PreviewActivity_stopCamera(JNIEnv *, jclass, jlong id) {
  if (!device || device->id != static_cast<MediaSession::Id>(id)) return;
  {
    std::lock_guard<std::mutex> guard(frames_lock);
    published.reset();
    published_id = 0;
  }
  device.reset();
  session.released(id);
}

// Render owner only. The queue remains valid after camera shutdown.
extern "C" JNIEXPORT jlong JNICALL
Java_org_guikits_preview_PreviewActivity_openPreview(JNIEnv *env, jclass, jobject surface,
                                                    jlong id, jint rotation) {
  try {
    auto preview = std::make_unique<Preview>();
    preview->id = id;
    {
      std::lock_guard<std::mutex> guard(frames_lock);
      if (!published || preview->id != published_id) return 0;
      preview->frames = published;
    }
    std::unique_ptr<ANativeWindow, decltype(&ANativeWindow_release)> window(
        ANativeWindow_fromSurface(env, surface), ANativeWindow_release);
    if (!window) return 0;
    preview->host = gcanvas::android::AndroidEglHost::create(window.get());
    if (!preview->host) return 0;
    gcanvas::opengles::CreateInfo info{};
    info.metrics = {preview->host->framebuffer_width(), preview->host->framebuffer_height()};
    info.host = preview->host->host_callbacks();
    preview->canvas = gcanvas::opengles::create_context(info);
    if (!preview->canvas) return 0;
    preview->canvas->set_clear_color(gcanvas::color(0, 0, 0, 255));
    preview->view = std::make_unique<VideoSurface>(*preview->canvas);
    preview->rotation = rotation;
    return reinterpret_cast<jlong>(preview.release());
  } catch (...) { return 0; }
}

extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_preview_PreviewActivity_present(JNIEnv *, jclass, jlong handle) {
  try {
    auto &p = *reinterpret_cast<Preview *>(handle);
    if (!p.view->upload(*p.frames)) return 0;
    auto metrics = p.canvas->metrics();
    if (!p.view->draw(0, 0, metrics.width, metrics.height, p.rotation)) return -1;
    p.canvas->draw_frame();
    p.canvas->present_frame();
    session.submitted(p.id);
    return 1;
  } catch (...) { return -1; }
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_preview_PreviewActivity_closePreview(JNIEnv *, jclass, jlong handle) {
  delete reinterpret_cast<Preview *>(handle);
}

extern "C" JNIEXPORT jlong JNICALL
Java_org_guikits_preview_PreviewActivity_openHdr(JNIEnv *env, jclass, jobject surface,
                                                jboolean pq, jboolean allow) {
  try {
    std::unique_ptr<ANativeWindow, decltype(&ANativeWindow_release)> window(
        ANativeWindow_fromSurface(env, surface), ANativeWindow_release);
    auto presenter = AndroidHdrSurface::create(window.get(),
        pq ? CameraEncoding::P010Pq : CameraEncoding::P010Hlg, allow);
    return reinterpret_cast<jlong>(presenter.release());
  } catch (...) { return 0; }
}

extern "C" JNIEXPORT void JNICALL
Java_org_guikits_preview_PreviewActivity_closeHdr(JNIEnv *, jclass, jlong handle) {
  delete reinterpret_cast<AndroidHdrSurface *>(handle);
}

namespace {
int show(jlong handle, const CameraOutput &frame, int rotation) {
  auto *presenter = reinterpret_cast<AndroidHdrSurface *>(handle);
  if (!presenter || !presenter->present(frame, rotation)) return 0;
  switch (presenter->output()) {
  case AndroidHdrSurface::Output::Hlg: return 2;
  case AndroidHdrSurface::Output::Pq: return 3;
  default: return 1;
  }
}
} // namespace

extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_preview_PreviewActivity_showHlg(JNIEnv *env, jclass, jlong handle,
    jint rotation, jint w, jint h, jlong us, jobject y, jint ys, jobject u, jint uss,
    jobject v, jint vs) {
  try {
    return show(handle, {CameraEncoding::P010Hlg, w, h, static_cast<uint64_t>(us),
                         plane(env, y, ys), plane(env, u, uss), plane(env, v, vs)}, rotation);
  } catch (...) { return 0; }
}

extern "C" JNIEXPORT jint JNICALL
Java_org_guikits_preview_PreviewActivity_showChart(JNIEnv *, jclass, jlong handle, jboolean pq) {
  try {
    // Grayscale ramp, BT.2020 color bars, and steps at 0/10/50/100/203/400/600/1000 nits.
    constexpr int w = 1024, h = 768;
    constexpr unsigned bars[] = {7, 6, 3, 2, 5, 4, 1, 0};
    constexpr int hlgCodes[] = {64, 287, 499, 616, 721, 816, 871, 940};
    constexpr int pqCodes[] = {64, 327, 450, 509, 573, 636, 674, 723};
    std::vector<uint16_t> pixels(w * h * 3 / 2);
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        const int i = x * 8 / w;
        int luma = 64 + (pq ? 659 : 876) * x / (w - 1);
        int u = 512, v = 512;
        if (y >= 256 && y < 576) {
          const float code = pq ? 0.58f : 0.75f;
          const float r = (bars[i] & 4) ? code : 0;
          const float g = (bars[i] & 2) ? code : 0;
          const float b = (bars[i] & 1) ? code : 0;
          const float l = 0.2627f * r + 0.678f * g + 0.0593f * b;
          luma = int(64.5f + 876 * l);
          u = int(512.5f + 896 * (b - l) / 1.8814f);
          v = int(512.5f + 896 * (r - l) / 1.4746f);
        } else if (y >= 576) {
          luma = pq ? pqCodes[i] : hlgCodes[i];
        }
        pixels[y * w + x] = luma << 6;
        if (!(y & 1)) pixels[w * h + y / 2 * w + x] = (x & 1 ? v : u) << 6;
      }
    }
    const auto *bytes = reinterpret_cast<const uint8_t *>(pixels.data());
    return show(handle, {pq ? CameraEncoding::P010Pq : CameraEncoding::P010Hlg, w, h, 0,
                         {bytes, w * h * 2, w * 2}, {bytes + w * h * 2, w * h, w * 2}}, 0);
  } catch (...) { return 0; }
}
