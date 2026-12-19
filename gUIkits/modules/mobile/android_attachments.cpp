#include "android_attachments.h"

#include <exception>

namespace gUIkits::mobile {

jlong android_attachment_session(Attachments &session) {
  return reinterpret_cast<jlong>(&session);
}

namespace {
std::string utf8(JNIEnv *env, jbyteArray bytes) {
  const auto size = env->GetArrayLength(bytes);
  std::string text(static_cast<std::size_t>(size), '\0');
  if (size) env->GetByteArrayRegion(bytes, 0, size, reinterpret_cast<jbyte *>(text.data()));
  return text;
}
} // namespace

extern "C" JNIEXPORT jintArray JNICALL
Java_org_guikits_mobile_Attachments_nativeTake(JNIEnv *env, jclass, jlong session) {
  const auto request = reinterpret_cast<Attachments *>(session)->take_request();
  if (!request.id) return nullptr;
  const jint data[] = {request.kind, request.id, request.file_id};
  auto result = env->NewIntArray(3);
  if (result) env->SetIntArrayRegion(result, 0, 3, data);
  return result;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_guikits_mobile_Attachments_nativeFinish(JNIEnv *env, jclass, jlong session, jint id,
    jbyteArray name, jbyteArray preview, jbyteArray error, jint bytes, jbyteArray path) {
  try {
    return reinterpret_cast<Attachments *>(session)->finish(
        {id, utf8(env, name), utf8(env, preview), utf8(env, error), bytes, utf8(env, path)});
  } catch (const std::exception &e) {
    env->ThrowNew(env->FindClass("java/lang/IllegalStateException"), e.what());
    return JNI_FALSE;
  }
}

} // namespace gUIkits::mobile
