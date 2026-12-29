#include "gallery.h"
#include "../../../gUIkits/examples/fonts/emoji_font.h"

#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/label_widget.h>
#include <gUIkits/components/registry.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/stream_scroll_follow.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <stdexcept>

namespace agent_demo {
using namespace gUIkits;
using namespace openui;
namespace {
constexpr auto ui = R"(
<ui name="OpenUI gallery">
  <main id="library">
    <section id="menu">
      <label id="title" text="OpenUI gallery"/>
      <div id="actions">
        <select id="pages" aria-label="Program"/>
        <button id="latest" text="Jump to latest" aria-controls="sample"/>
        <button id="replay" text="Replay"/>
      </div>
    </section>
    <section id="paper">
      <div id="sample" role="region" aria-label="Program output" tabindex="0"/>
    </section>
    <label id="status" aria-live="polite"/>
  </main>
</ui>)";

constexpr auto mark = R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 160 80">
  <rect width="160" height="80" rx="12" fill="#e6efff"/>
  <path fill="#1d4ed8" d="M47 60V38H63V60ZM72 60V20H88V60ZM97 60V30H113V60Z"/>
</svg>)";

void require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}
} // namespace

std::vector<Gallery::Program> Gallery::programs(const std::filesystem::path& path, Mode mode) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file) throw std::runtime_error("Cannot open " + path.string());
  auto size = file.tellg();
  if (size < 1 || size > 1024 * 1024) throw std::runtime_error("Choose a file up to 1 MiB");
  std::string source(static_cast<size_t>(size),'\0');
  if (!file.seekg(0).read(source.data(),static_cast<std::streamsize>(size)))
    throw std::runtime_error("Cannot read " + path.string());
  if (source.rfind("\xef\xbb\xbf",0) == 0) source.erase(0,3);
  std::vector<Program> pages;
  if (mode == Mode::Markdown) {
    if (source.empty() || source.size() >= MarkdownWidget::kMaxMarkdownBytes)
      throw std::runtime_error("Choose a non-empty Markdown file smaller than 1 MiB");
    pages.push_back({std::move(source), OpenUILibrary::ReactUI});
    return pages;
  }
  if (path.extension() == ".md") {
    auto doc = MarkdownWidget::prepare(std::move(source));
    if (!doc) throw std::runtime_error("Cannot read Markdown");
    for (auto& fence : MarkdownWidget::top_level_fences(doc,true)) {
      if (fence.info == "openui" || fence.info == "openui-lang")
        pages.push_back({std::move(fence.body), OpenUILibrary::ReactUI});
      else if (fence.info == "openui-native")
        pages.push_back({std::move(fence.body), OpenUILibrary::Native});
    }
  } else {
    const bool native = path.extension() == ".openui" && path.stem().extension() == ".native";
    pages.push_back({std::move(source), native ? OpenUILibrary::Native : OpenUILibrary::ReactUI});
  }
  if (pages.empty() || pages.size() > 128) throw std::runtime_error("Expected 1 to 128 OpenUI programs");
  for (const auto& page : pages)
    if (page.source.empty() || page.source.size() > 65536) throw std::runtime_error("Expected 1 to 65536 bytes per program");
  return pages;
}

// The host owns the data and reviews each proposed request. This example
// has no path from an agent-supplied name to a network or filesystem call.
struct Gallery::TaskList {
  struct Task { std::string id, title, stage; };
  std::vector<Task> items{{"1","核对发布清单","done"}, {"2","检查图表","todo"}};
  unsigned next_id = 3;

  static bool list_request(const OpenUIRequest& request) {
    return request.kind == OpenUIRequest::Kind::Query && request.name == "tasks" &&
           request.tool == "demo_tasks" && request.arguments == "{}" && request.refresh_seconds == 0;
  }

  std::string rows() const {
    auto data = JsonValue::array();
    for (const auto& item : items)
      data.push_back(JsonValue::Object{{"id",item.id},{"title",item.title},{"stage",item.stage}});
    return JsonValue(JsonValue::Object{{"rows",std::move(data)}}).dump();
  }

  static bool allows(const AgentControl& button) {
    using K = OpenUIAction::Kind;
    const auto& a = button.actions;
    if (a.size() != 3 || a[0].kind != K::Run || a[1].kind != K::Run || a[1].target != "tasks") return false;
    if (button.id == "create")
      return a[0].target == "add" && a[2].kind == K::Reset && a[2].target == "$title";
    return a[2].kind == K::Set && a[2].target == "$open" &&
           ((button.id == "save" && a[0].target == "change") || (button.id == "erase" && a[0].target == "drop"));
  }

  // Stage a change on a copy, then claim and complete exactly one mutation.
  std::string edit(const OpenUIRequest& request) {
    const auto args = JsonValue::parse(request.arguments);
    auto text = [&](const char* key) {
      return args.contains(key) && args.at(key).is_string() ? args.at(key).get<std::string>() : "";
    };
    const auto title = text("title"), id = text("id"), stage = text("stage");
    const bool adding = request.name == "add";
    auto found = std::find_if(items.begin(),items.end(),[&](const Task& task) { return task.id == id; });
    if (adding) {
      if (args.size() != 1 || items.size() >= 6) return "最多保留 6 项";
    } else {
      if (found == items.end()) return "没有找到这条记录";
      if (request.name == "drop" && args.size() == 1) {
        items.erase(found);
        return {};
      }
      if (request.name != "change" || args.size() != 3 || (stage != "todo" && stage != "done"))
        return "状态无效";
    }
    if (title.find_first_not_of(" \t\r\n") == title.npos || title.size() > 160 ||
        title.find_first_of("\r\n\0",0,3) != title.npos) return "请输入有效名称";
    for (const auto& task : items)
      if (task.id != id && task.title == title) return "该事项已存在";
    if (adding) items.push_back({std::to_string(next_id++),title,"todo"});
    else *found = {id,title,stage};
    return {};
  }

  bool submit(AgentStreamSession& stream) {
    auto before = stream.snapshot();
    const auto& request = *before->pending_effect->request;
    if (request.kind != OpenUIRequest::Kind::Mutation || request.tool != "demo_" + request.name ||
        (request.name != "add" && request.name != "change" && request.name != "drop")) {
      stream.resume_openui_action(*before,false);
      return false;
    }
    auto next = *this;
    auto error = next.edit(request);
    require(stream.start_openui_mutation(*before),"Cannot start sample mutation");
    require(stream.complete_openui_mutation(*stream.snapshot(),error.empty(),error.empty() ? "{}" : error),
            "Cannot complete sample mutation");
    if (!error.empty()) return false;
    const auto refresh = stream.snapshot();
    if (!refresh->pending_effect || !refresh->pending_effect->request ||
        !list_request(*refresh->pending_effect->request) ||
        !stream.resume_openui_action(*refresh,true,next.rows())) {
      if (refresh->pending_effect) stream.resume_openui_action(*refresh,false);
      return false;
    }
    *this = std::move(next);
    return true;
  }
};

bool load_fonts(Box& box, const std::filesystem::path& assets) {
  auto load = [&](const char* name, const std::filesystem::path& path) {
    std::error_code error;
    return std::filesystem::is_regular_file(path,error) && box.register_font(name,path.string());
  };
  bool cjk = false;
#ifdef _WIN32
  if (auto* windows = std::getenv("WINDIR")) {
    const auto fonts = std::filesystem::path(windows) / "Fonts";
    load("sans-serif",fonts / "segoeui.ttf");
    load("sans-serif-bold",fonts / "segoeuib.ttf");
    cjk = load("cjk",fonts / "msyh.ttc");
    load("cjk-bold",fonts / "msyhbd.ttc");
  }
#elif defined(__APPLE__)
  cjk = load("cjk","/System/Library/Fonts/PingFang.ttc");
#else
  cjk = load("cjk","/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc");
#endif
  if (!cjk) load("cjk",assets / "studio-ui-sc.otf");
  return example_fonts::load_emoji(box,assets);
}

DesktopApplicationBuilder gallery_builder() {
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  layer.rule({id("library")}).apply("flex flex-col w-full h-full box-border p-[22px] gap-[14px] bg-[#edf2f7] text-[#14233e] text-[15px]");
  layer.rule({id("menu")}).apply("flex w-full items-center shrink-0 gap-[12px]");
  layer.rule({id("title")}).apply("text-[22px] h-[34px]").set({{"flex","1"},{"font-weight","700"}});
  layer.rule({id("actions")}).apply("flex gap-[10px] w-[430px] h-[40px] shrink-0");
  layer.rule({id("pages")}).apply("min-w-[0] bg-white rounded-[7px] h-[40px]").set("flex","1");
  layer.rule({id("latest")}).apply("box-border w-[138px] h-[40px] rounded-[7px] bg-white text-[#194297]")
      .set("border","1px solid #b3c5de");
  layer.rule({id("latest").state("hover")}).apply("bg-[#e1ecff]");
  layer.rule({id("replay")}).apply("w-[90px] h-[40px] bg-[#1d4ed8] text-white rounded-[7px]");
  layer.rule({id("paper")}).apply("flex flex-col min-h-[0] rounded-[12px] p-[20px] bg-white").set("flex","1");
  layer.rule({id("sample")}).apply("min-h-[0]").set("flex","1");
  layer.rule({id("sample"),cls("agent-row").attr("data-justify","between"),child_cls("agent-action")})
      .set("flex","0 1 132px");
  layer.rule({id("status")}).apply("min-h-[22px] max-h-[44px] overflow-hidden text-[14px] text-[#365274] shrink-0");
  layer.rule({id("status").attr("data-error","true")}).apply("text-[#9f1239]");
  for (auto name : {"pages","latest","replay","sample"})
    layer.rule({id(name).state("focus-visible")}).set("outline","2px solid #1d4ed8");
  layer.rule({id("library")}).max_width(650).apply("p-[12px] gap-[10px]");
  layer.rule({id("menu")}).max_width(650).apply("flex-col items-start");
  layer.rule({id("title")}).max_width(650).set("flex","0 0 34px");
  layer.rule({id("paper")}).max_width(650).apply("p-[12px]");
  layer.rule({id("actions")}).max_width(650).apply("w-full");
  layer.rule({id("actions").attr("data-document","true")}).apply("w-[238px] justify-end");
  layer.rule({id("actions").attr("data-document","true")}).max_width(650).apply("w-full");
  DesktopApplicationBuilder result;
  result.widget_registry(components::standard_registry()).xml_entry(ui)
        .style_layer(agent_preview_styles()).style_layer(std::move(layer));
  return result;
}

Gallery::Gallery(Box& box, const std::filesystem::path& path, bool bundled, Mode mode)
    : box_(box), view_(box,*box.get_by_id("sample"),1), mode_(mode), pages_(programs(path,mode)), bundled_(bundled) {
  static const char* const titles[] = {
    "Status", "Live metrics", "Comparisons", "Resources", "Ticket form", "Controls",
    "Editable table", "Navigation", "Markdown and media", "Cards", "Lists and details", "Edit a ticket",
    "Task list", "Region explorer", "Regional map", "Rollout dashboard", "Release diagrams", "Site trends"
  };
  std::vector<std::string> options;
  for (size_t i = 0; i < count(); ++i) {
    const auto* title = bundled_ && i < std::size(titles) ? titles[i] : "Program";
    options.push_back(std::to_string(i + 1) + "   " + title);
  }
  auto* select = box.get_by_id("pages")->widget_as<SelectWidget>();
  auto* latest = box.get_by_id("latest");
  latest->set_attribute("hidden");
  if (mode_ == Mode::Markdown) {
    latest->on_click([this] { jump_latest_ = true; });
    box.get_by_id("pages")->set_attribute("hidden");
    box.get_by_id("actions")->set_attribute("data-document","true");
    box.get_by_id("title")->widget_as<LabelWidget>()->set_text("Streaming Markdown");
    box.get_by_id("sample")->set_attribute("aria-label","Markdown response");
  }
  select->set_options(options);
  select->reset_selection(0);
  select->set_change_callback([this](int i, const std::string&) {
    if (i >= 0) { current_ = static_cast<size_t>(i); restart_ = true; }
  });
  box.get_by_id("replay")->on_click([this] {
    if (!next_) { restart_ = true; return; }
    paused_ = !paused_;
    if (!paused_) next_ = Clock::time_point{};
    playback();
  });
}

Gallery::~Gallery() {
  box_.get_by_id("pages")->widget_as<SelectWidget>()->set_change_callback({});
  box_.get_by_id("latest")->on_click({});
  box_.get_by_id("replay")->on_click({});
}

void Gallery::select(size_t index) {
  require(index < count(),"Missing sample");
  current_ = index;
  restart_ = true;
  box_.get_by_id("pages")->widget_as<SelectWidget>()->reset_selection(static_cast<int>(index));
}

void Gallery::status(const std::string& text, bool error) {
  auto* label = box_.get_by_id("status");
  label->widget_as<LabelWidget>()->set_text(text);
  label->set_attribute("data-error",error ? "true" : "false");
}

void Gallery::playback() {
  auto* host = box_.get_by_id("replay");
  const char* label = !next_ ? "Replay" : paused_ ? "Resume" : "Pause";
  host->set_text(label);
  host->widget_as<ButtonWidget>()->project_text(label);
  if (next_) {
    const std::string state = paused_ ? "Paused" : mode_ == Mode::Markdown ? "Receiving Markdown" : "Receiving program";
    status(state + "   ·   " + std::to_string(session_->source().size()) + " / " +
           std::to_string(pages_.at(current_).source.size()) + " bytes");
  }
}

void Gallery::display(bool first) {
  const auto& model = page();
  require(view_.show({session_->snapshot()}),"Cannot show program");
  if (bundled_ && first && mode_ == Mode::Programs)
    require(view_.set_images(session_->generation(), {{"logo",{{},mark,160,80}}}),"Cannot register gallery image");
  if (!model.closed()) return;
  if (!model.diagnostics.empty()) return status(model.diagnostics.front(),true);
  if (mode_ == Mode::Markdown) {
    for (const auto& block : model.blocks)
      if (block.state == AgentBlockState::Error) return status(block.error,true);
    return;
  }
  if (!model.blocks.front().creates) return status(model.blocks.front().error,true);
  for (const auto& control : model.controls) {
    if (control->kind != AgentKind::Button || control->actions.empty()) continue;
    if ((tasks_ && TaskList::allows(*control)) ||
        std::all_of(control->actions.begin(),control->actions.end(),[](const auto& action) {
          using K = OpenUIAction::Kind;
          return action.kind == K::Set || action.kind == K::Reset || action.kind == K::ToAssistant;
        })) view_.authorize({model.generation(),control->id,"preview",{}});
  }
}

void Gallery::tick(Clock::time_point now, bool fast) {
  const bool first = restart_;
  const bool document = mode_ == Mode::Markdown;
  if (first) {
    restart_ = false;
    jump_latest_ = false;
    paused_ = false;
    tasks_.reset();
    session_ = std::make_unique<AgentStreamSession>(document ? AgentProtocol::OpenUIMarkdown : AgentProtocol::OpenUI);
    if (pages_.at(current_).library == OpenUILibrary::ReactUI)
      require(session_->use_standard_openui_library(),"Cannot configure the standard OpenUI library");
    next_ = now;
    scroll_top_ = true;
  }
  if (paused_) return;
  if (next_) {
    if (now < *next_) return;
    const auto& source = pages_.at(current_).source;
    auto offset = session_->source().size();
    // Bundled samples put one record, option or chart point on each line.
    // Pause after each of those lines so the intermediate UI is visible.
    const bool metrics = !fast && bundled_ && current_ == 1;
    const bool choices = !fast && bundled_ && current_ == 5;
    const bool regions = !fast && bundled_ && current_ == 13;
    const bool map = !fast && bundled_ && (current_ == 14 || current_ == 15);
    const bool diagrams = !fast && bundled_ && current_ == 16;
    const bool trends = !fast && bundled_ && current_ == 17;
    const bool by_line = metrics || choices || regions || map || diagrams || trends || (document && bundled_ && !fast);
    size_t batch = fast || by_line ? 512 : 48;
    if (document) batch = std::max(batch,source.size() / (fast ? 16u : 180u));
    auto bytes = std::string_view(source).substr(offset,batch);
    if (by_line) {
      auto end = bytes.find('\n');
      if (end != bytes.npos) bytes = bytes.substr(0,end + 1);
      if (diagrams || document) {
        // The bundled graph calls put one edge per escaped line. Keep each
        // infographic label with its value so the count arrives with the title.
        const auto value = bytes.find("value ");
        const auto cut = bytes.find("\\n", value == bytes.npos ? 0 : value);
        if (cut != bytes.npos) bytes = bytes.substr(0,cut + 2);
      }
    }
    require(session_->append(offset,bytes) == AgentAppend::Accepted,"Cannot append program");
    if (session_->source().size() == source.size()) {
      require(session_->finish(),"Cannot finish program");
      next_.reset();
      status("Local preview   ·   Messages and tool calls stay on this device");
      if (bundled_ && !document) {
        for (const auto& read : session_->poll_openui_queries(now)) {
          if (TaskList::list_request(read.request)) {
            tasks_ = std::make_unique<TaskList>();
            require(session_->complete_openui_query(read,tasks_->rows()),"Cannot load sample tasks");
            status("In-memory tasks   ·   Replay resets the list");
          } else session_->complete_openui_query(read,std::nullopt);
        }
      }
      // Start completed examples at their title only during automatic playback.
      // Let the transcript restore a reader who scrolled up during the stream.
      if (!document && StreamScrollFollow::before_content_update(*box_.get_by_id("sample")).was_at_tail)
        scroll_top_ = true;
    } else {
      require(session_->flush(),"Cannot stream program");
      const auto* flow = (diagrams || (document && bundled_)) ? page().find("flow") : nullptr;
      const bool sample = (metrics && page().find("table")) ||
                          (flow && (diagrams || flow->diagram_draft)) ||
                          (document && bundled_ && bytes.substr(0,4) == "    ") ||
                          ((choices || trends) && bytes.substr(0,4) == "    ") ||
                          (map && bytes.substr(0,4) == "    " && (page().find("world") || page().find("regions"))) ||
                          (regions && page().find("trend") && bytes.substr(0,4) == "    ");
      const auto delay = fast ? 1 : sample ? 350 : 55;
      next_ = now + std::chrono::milliseconds(delay);
    }
    playback();
    display(first);
    return;
  }
  if (document) return;
  auto before = session_->snapshot();
  if (!view_.sync_openui_fields(*session_)) return status("Check the current field values",true);
  if (auto click = view_.take_event(session_->generation())) {
    if (click->revision == page().revision() && click->action == "preview" &&
        session_->begin_openui_action(page(),click->control_id)) {
      if (tasks_ && page().pending_effect && page().pending_effect->request) {
        if (tasks_->submit(*session_)) status("Saved locally   ·   Replay resets the list");
        else status("No changes saved   ·   Check the form and try again",true);
      } else if (auto effect = page().pending_effect) {
        // Decline delivery after showing the human-friendly summary. No
        // implicit form projection or continuation after an external step.
        status("Message preview   ·   " + effect->message);
        require(session_->resume_openui_action(page(),false),"Cannot close preview");
      } else status("Updated locally");
    }
  }
  if (before != session_->snapshot()) display(false);
}

void Gallery::after_layout() {
  view_.after_layout();
  auto* sample = box_.get_by_id("sample");
  if (scroll_top_ || jump_latest_) {
    // Apply explicit navigation to the final layout, including any records
    // published with the click. Remember it before the next resize can
    // clamp both the old and the requested position to zero.
    const bool moved = jump_latest_
        ? sample->set_scroll_offset(sample->scroll_x(),sample->max_scroll_y())
        : sample->set_scroll_offset(0,0);
    scroll_top_ = false;
    jump_latest_ = false;
    if (moved) view_.after_layout();
  }
  if (mode_ != Mode::Markdown) return;
  auto* latest = box_.get_by_id("latest");
  const bool show = sample->can_scroll_y() && !StreamScrollFollow::before_content_update(*sample).was_at_tail;
  if (show && latest->has_attribute("hidden")) latest->remove_attribute("hidden");
  if (!show && !latest->has_attribute("hidden")) {
    if (box_.focused_element() == latest) box_.set_focus(sample);
    latest->set_attribute("hidden");
  }
}
} // namespace agent_demo
