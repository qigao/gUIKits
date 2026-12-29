#include <openui/streaming.h>
#include <stdexcept>

namespace openui {
namespace {
AgentProtocol protocol(StreamFormat format) {
  switch (format) {
    case StreamFormat::Markdown: return AgentProtocol::OpenUIMarkdown;
    case StreamFormat::OpenUI: return AgentProtocol::OpenUI;
    case StreamFormat::OpenUIMessage: return AgentProtocol::OpenUIMessage;
  }
  throw std::invalid_argument("Unknown stream format");
}

void configure(AgentStreamSession& stream) {
  if (!stream.use_standard_openui_library())
    throw std::logic_error("Cannot configure the standard OpenUI library");
}
} // namespace

bool AgentStreamSession::use_standard_openui_library() {
  const auto previous = library_;
  if (!set_openui_library(OpenUILibrary::ReactUI)) return false;
  // set_openui_library accepts only sessions with an empty registry.
  for (const auto* name : {"Chart", "Mermaid", "Graphviz", "Infographic", "Progress", "Badge", "Checkbox"}) {
    if (protocol_ == AgentProtocol::OpenUIMarkdown && std::string_view(name) == "Checkbox") continue;
    if (register_openui_native_component(name)) continue;
    components_.clear();
    library_ = previous;
    return false;
  }
  return true;
}

Stream::Stream(StreamFormat format)
    : model_(std::make_unique<AgentStreamSession>(protocol(format))) {
  configure(*model_);
}

Stream::Stream(gUIkits::Box& box, gUIkits::Element& host, StreamFormat format)
    : view_(std::make_unique<AgentPreview>(box, host, protocol(format))) {
  configure(view_->stream());
}

Stream::~Stream() = default;

AgentStreamSession& Stream::session() { return model_ ? *model_ : view_->stream(); }
const AgentStreamSession& Stream::session() const { return model_ ? *model_ : view_->stream(); }

AgentAppend Stream::append(std::string_view bytes) { return append(session().source().size(), bytes); }
AgentAppend Stream::append(std::size_t offset, std::string_view bytes) { return session().append(offset, bytes); }
bool Stream::flush() { return view_ ? view_->flush() : model_->flush(); }
bool Stream::finish() { return session().finish() && (!view_ || view_->flush()); }
void Stream::cancel() {
  if (session().closed()) return;
  session().cancel();
  if (view_ && session().snapshot()) view_->flush();
}

std::shared_ptr<const AgentSnapshot> Stream::snapshot() const { return session().snapshot(); }
bool Stream::set_scroll_viewport(gUIkits::Element* viewport) {
  return view_ && view_->set_scroll_viewport(viewport);
}
bool Stream::set_scroll_options(ScrollOptions options) {
  return view_ && view_->set_scroll_options(options);
}
void Stream::after_layout() {
  if (view_) view_->after_layout();
}
std::string Stream::system_prompt() const { return session().openui_system_prompt(); }
std::string Stream::schema() const { return session().openui_library_schema(); }

} // namespace openui
