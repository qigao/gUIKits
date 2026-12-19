#include <gUIkits/mobile/attachments.h>

#include <iostream>
#include <stdexcept>

using gUIkits::mobile::AttachmentRequest;
using gUIkits::mobile::AttachmentResult;
using gUIkits::mobile::Attachments;

namespace {
void check(bool ok, const char *message) {
  if (!ok) throw std::runtime_error(message);
}
} // namespace

// A renderer-independent consumer. Simulate the host on the same UI thread.
int main() {
  try {
    Attachments files;
    int calls = 0;
    const auto accept = [&](const AttachmentRequest &, const AttachmentResult &) {
      ++calls;
      return true;
    };
    check(!files.pick(AttachmentRequest::None, accept) &&
              !files.pick(AttachmentRequest::Share, accept) &&
              !files.pick(AttachmentRequest::Photo, {}) && !files.share(0, accept),
          "Invalid request started");
    check(files.pick(AttachmentRequest::Photo, accept) && files.busy(), "Missing photo request");
    check(!files.finish({1, "early.png"}) && !files.pick(AttachmentRequest::Camera, accept),
          "Undispatched request completed or was overwritten");
    const auto stale = files.take_request();
    check(stale.id && !files.take_request().id, "Host could dispatch a request twice");
    files.cancel();
    check(files.pick(AttachmentRequest::Camera, accept), "Cancelled request blocked the camera");
    const auto camera = files.take_request();
    check(!files.finish({stale.id, "late.png"}) && files.busy() && !calls,
          "Stale result reached the new callback");
    check(!files.finish({camera.id}) && !files.busy() && calls == 1,
          "Picker cancellation retained a file");
    check(files.pick(AttachmentRequest::Document, accept), "Document request failed");
    const auto doc = files.take_request();
    check(!files.finish({doc.id, {}, {}, "Read failed"}) && calls == 2,
          "Failed import retained a file");

    int file_id = 0;
    const auto import = [&](const AttachmentRequest &request, const AttachmentResult &result) {
      check(!files.busy() && result.bytes == 12 && result.path == "/cache/report.txt",
            "Import did not deliver its private copy");
      file_id = request.file_id;
      return true;
    };
    check(files.pick(AttachmentRequest::Document, import), "Could not request a file");
    const auto file = files.take_request();
    const AttachmentResult result{file.id, "report.txt", {}, {}, 12, "/cache/report.txt"};
    check(files.finish(result) && !files.finish(result), "Replayed completion was accepted");
    check(files.share(file_id, accept), "File could not be shared");
    const auto first = files.take_request();
    check(first.kind == AttachmentRequest::Share && first.file_id == file_id && first.id != file.id &&
              !files.finish(result) && files.finish({first.id}), "Share and file IDs collided");
    check(files.share(file_id, accept), "Could not share a second time");
    const auto second = files.take_request();
    check(second.file_id == file_id && !files.finish({first.id}) &&
              files.finish({second.id}) && calls == 4, "Repeated share reused an operation ID");

    check(files.pick(AttachmentRequest::Photo, [&](const auto &, const auto &) {
      check(files.pick(AttachmentRequest::Camera, accept), "Reentrant request blocked");
      return false;
    }), "Could not queue photo");
    const auto rejected = files.take_request();
    check(!files.finish({rejected.id, "ignore.png"}) &&
              files.take_request().kind == AttachmentRequest::Camera, "Lost nested operation");
    files.cancel();
    check(!files.busy(), "Session remained busy");
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
