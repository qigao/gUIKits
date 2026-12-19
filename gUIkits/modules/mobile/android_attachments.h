#pragma once

#include <gUIkits/mobile/attachments.h>
#include <jni.h>

namespace gUIkits::mobile {

// Pass the returned handle to org.guikits.mobile.Attachments. Close the
// Java adapter on the UI thread before destroying its native session.
jlong android_attachment_session(Attachments &session);

} // namespace gUIkits::mobile
