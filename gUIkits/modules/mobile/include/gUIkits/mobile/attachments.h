#pragma once

#include <functional>
#include <limits>
#include <string>
#include <utility>

namespace gUIkits::mobile {

// One session per host, used on the UI thread. The IDs never cross sessions.
struct AttachmentRequest {
  enum Kind { None = 0, Photo = 1, Camera = 2, Document = 3, Share = 4 };
  Kind kind = None;
  int id = 0;      // Identifies this operation, including each share attempt.
  int file_id = 0; // Identifies an imported file in the native cache.
};

struct AttachmentResult {
  int id = 0;
  std::string name, preview, error;
  int bytes = 0;
  std::string path; // App-private copy. Copy elsewhere for durable storage.
};

class Attachments {
public:
  // Return true to retain an import for sharing. An empty name without an
  // error means the picker was cancelled. Sharing reports chooser launch.
  using Completion = std::function<bool(const AttachmentRequest &, const AttachmentResult &)>;

  Attachments() = default;
  Attachments(const Attachments &) = delete;
  Attachments &operator=(const Attachments &) = delete;

  bool pick(AttachmentRequest::Kind kind, Completion complete) {
    if (kind != AttachmentRequest::Photo && kind != AttachmentRequest::Camera &&
        kind != AttachmentRequest::Document) return false;
    return begin(kind, 0, std::move(complete));
  }

  bool share(int file_id, Completion complete) {
    if (file_id <= 0 || file_id > last_id_) return false;
    return begin(AttachmentRequest::Share, file_id, std::move(complete));
  }

  bool busy() const { return pending_.id != 0; }

  // Invalidate an operation when its owner leaves. The native picker may
  // still return, but its file will be discarded without calling the owner.
  void cancel() {
    pending_ = {};
    dispatched_ = false;
    completion_ = {};
  }

  // Host adapter API. Dispatch each request once. Clear pending state before
  // calling user code so a completion can request another operation.
  AttachmentRequest take_request() {
    if (!busy() || dispatched_) return {};
    dispatched_ = true;
    return pending_;
  }

  bool finish(const AttachmentResult &result) {
    if (!dispatched_ || result.id != pending_.id) return false;
    const auto request = pending_;
    auto complete = std::move(completion_);
    cancel();
    const bool accepted = complete(request, result);
    return accepted && result.error.empty() &&
           (request.kind == AttachmentRequest::Share || !result.name.empty());
  }

private:
  bool begin(AttachmentRequest::Kind kind, int file_id, Completion complete) {
    if (busy() || !complete || last_id_ == (std::numeric_limits<int>::max)()) return false;
    ++last_id_;
    pending_ = {kind, last_id_, file_id ? file_id : last_id_};
    completion_ = std::move(complete);
    return true;
  }

  int last_id_ = 0;
  bool dispatched_ = false;
  AttachmentRequest pending_;
  Completion completion_;
};

} // namespace gUIkits::mobile
