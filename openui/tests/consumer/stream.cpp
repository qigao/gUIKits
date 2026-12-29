// A model-only application needs one public header and one direct dependency.
#include <openui/openui.h>
#include <iostream>
#include <stdexcept>

namespace {
using namespace openui;

void check(bool ok, const char* reason) {
  if (!ok) throw std::runtime_error(reason);
}

void feed(Stream& response, std::string_view chunk) {
  check(response.append(chunk) == AgentAppend::Accepted && response.flush(), "append and flush");
}

void document() {
  Stream response;
  check(!response.preview() && !response.snapshot(), "no desktop required");
  check(!response.set_scroll_viewport(nullptr), "a model-only stream does not manage scrolling");
  check(!response.set_scroll_options({16,32,true}), "configure the window for a model-only stream");
  response.after_layout();
  check(response.session().openui_library() == OpenUILibrary::ReactUI &&
        !response.session().use_standard_openui_library(), "explicit immutable registration");
  const auto prompt = response.system_prompt();
  check(prompt.find("```openui") != prompt.npos && prompt.find("```gcharts") != prompt.npos &&
        prompt.find("Chart(option: object)") != prompt.npos && prompt.find("No Markdown") == prompt.npos &&
        prompt.find("Query(") == prompt.npos && prompt.find("Button(") == prompt.npos,
        "prompt advertises fenced display content");
  feed(response, "# Status 🇸🇬\n\n~~~openui\nroot = Stack([meter,table,chart])\n"
       "meter = Progress(@Avg(rows.value),\"Mean\")\n"
       "table = Table([Col(\"Region\",rows.name),Col(\"Score\",rows.value,\"number\")])\n"
       "chart = Chart({geo:{map:\"world\"},series:[{type:\"scatter\",coordinateSystem:\"geo\",data:rows}]})\n"
       "rows = [{name:\"Singapore\",value:40},");
  const auto first = response.snapshot();
  check(first && first->document && first->blocks.size() == 1 && first->blocks.front().state == AgentBlockState::Preview &&
        first->find("meter") && first->find("meter")->value == 40 && first->find("table") &&
        first->find("table")->rows.size() == 1 && first->find("chart") &&
        first->find("chart")->kind == AgentKind::Chart, "project a row before the fence closes");
  const auto offset = response.session().source().size();
  check(response.append(offset - 1,",") == AgentAppend::Duplicate &&
        response.append(offset - 1,"x") == AgentAppend::Conflict &&
        response.append(offset + 1,"x") == AgentAppend::Gap && response.snapshot() == first, "offset retry");
  const std::string tail = "{name:\"Japan\",value:80}]\n~~~\n\nSecond 👩🏽‍💻\n\n"
      "```openui-lang\nroot = Stack([state])\nstate = Badge(\"Done 🇯🇵\",\"green\")\n```";
  for (const char c : tail) {
    check(response.append(std::string_view(&c,1)) == AgentAppend::Accepted, "single byte");
    check(response.flush(), "a split code point is valid while streaming");
  }
  check(response.finish() && response.finish(), "finalize the last line once");
  const auto last = response.snapshot();
  check(last->closed() && !last->cancelled() && last->diagnostics.empty() && last->requests.empty() &&
        last->blocks.size() == 2 && last->blocks.back().state == AgentBlockState::Committed &&
        last->find("state") && last->find("state")->text == "Done 🇯🇵" &&
        last->find("meter") && last->find("meter")->value == 60 &&
        last->find("table") && last->find("table")->rows.size() == 2 && first->find("table")->rows.size() == 1,
        "independent roots, shared rows and immutable history");
  check(response.append("extra") == AgentAppend::Closed, "reject bytes after finish");
}

void split_text() {
  Stream text;
  feed(text,"\xf0");
  feed(text,"\x9f\x98\x80 Intro ");
  for (const std::string_view scalar : {"é", "站", "🇸", "🇬", "👩", "🏽", "\xe2\x80\x8d", "💻",
                                        "\xe0\xa0\x80", "\xed\x9f\xbf", "\xf0\x90\x80\x80", "\xf4\x8f\xbf\xbf"}) {
    const auto previous = text.snapshot();
    const auto offset = text.session().source().size();
    for (size_t i = 0; i + 1 < scalar.size(); ++i) {
      feed(text,scalar.substr(i,1));
      check(text.snapshot() == previous && text.session().source().size() == offset + i + 1 &&
            text.append(offset,scalar.substr(0,i+1)) == AgentAppend::Duplicate, "buffer incomplete UTF-8 including retries");
    }
    feed(text,scalar.substr(scalar.size()-1));
    check(text.snapshot()->revision() == previous->revision()+1, "publish only a complete scalar");
  }
  check(text.finish(), "finish multilingual text");

  Stream fence;
  feed(fence,"~~~openui\nroot = Stack([x])\nx = TextContent(\"已发布\xf0\x9f");
  const auto prefix = fence.snapshot();
  check(prefix->find("x") && prefix->find("x")->text == "已发布", "render complete data before a partial scalar");
  feed(fence,"\x98");
  check(fence.snapshot() == prefix, "no partial emoji replacement");
  feed(fence,"\x80\")\n~~~\n");
  check(fence.finish() && fence.snapshot()->find("x") && fence.snapshot()->find("x")->text == "已发布😀",
        "resume inside an OpenUI string");

  for (const auto* bad : {"\x80", "\xc0", "\xe0\x80", "\xed\xa0", "\xf0\x80", "\xf4\x90", "\xf5", "\xf0("}) {
    Stream invalid;
    feed(invalid,"OK");
    const auto safe = invalid.snapshot();
    check(invalid.append(bad) == AgentAppend::Accepted && !invalid.flush() && !invalid.finish() &&
          invalid.snapshot() == safe, "malformed UTF-8 keeps the last usable snapshot");
  }
  Stream cut;
  feed(cut,"OK");
  const auto safe = cut.snapshot();
  feed(cut,"\xf0\x9f");
  check(!cut.finish() && cut.snapshot() == safe && cut.append("more") == AgentAppend::Closed,
        "reject truncated UTF-8 at EOF");
}

void diagrams() {
  Stream report;
  const auto prompt = report.system_prompt();
  check(prompt.find("```mermaid") != prompt.npos && prompt.find("Mermaid(source: string)") != prompt.npos &&
        prompt.find("Graphviz(source: string)") != prompt.npos &&
        prompt.find("Infographic(source: string)") != prompt.npos, "diagram signatures and standalone fences");
  feed(report,"# Delivery\n\n~~~openui\nroot = Stack([label,flow,network])\nlabel = Badge(\"Draft\")\n"
              "flow = Mermaid(\"flowchart LR\\nA --");
  check(report.snapshot()->find("label") && !report.snapshot()->find("flow"), "do not parse partial diagram source");
  feed(report,"> B\"");
  check(!report.snapshot()->find("flow"), "wait for closing parenthesis after source");
  feed(report,")");
  const auto draft = report.snapshot();
  auto* flow = draft->find("flow");
  check(flow && flow->kind == AgentKind::Diagram && flow->diagram_language == "mermaid" &&
        flow->text == "flowchart LR\nA --> B" && !draft->closed(), "diagram before the next assignment");
  feed(report,"\nnetwork = Graphviz(\"digraph G { A -> B; }\")\n~~~\n");
  check(report.finish() && report.snapshot()->find("network") &&
        report.snapshot()->find("network")->diagram_language == "dot" &&
        report.snapshot()->diagnostics.empty() && !draft->find("network"), "commit diagrams and preserve earlier frames");

  AgentStreamSession native(AgentProtocol::OpenUIMarkdown);
  check(native.append(0,"~~~openui\nroot = Stack([x])\nx = Mermaid(\"graph LR\\nA --> B\")\n~~~\n")
        == AgentAppend::Accepted && native.finish() && native.snapshot()->find("x"), "Native display diagram");
  Stream message(StreamFormat::OpenUIMessage);
  feed(message,"]]>openui:content\nroot = Stack([x])\nx = Infographic(\"infographic list-grid-badge-card"
               "\\ndata\\n  items\\n    - label Success\\n      value 3\")\n]]>openui:end\n");
  check(message.finish() && message.snapshot()->find("x") &&
        message.snapshot()->find("x")->diagram_language == "infographic", "message diagram");

  Stream typed;
  feed(typed,"~~~openui\nroot = Stack([Mermaid(12),ok])\nok = Badge(\"Still here\")\n~~~\n");
  check(typed.finish() && !typed.snapshot()->openui_diagnostics.empty() && typed.snapshot()->find("ok"),
        "reject invalid source types without losing siblings");
}

void diagram_lines() {
  for (auto format : {StreamFormat::OpenUI,StreamFormat::OpenUIMessage,StreamFormat::Markdown}) {
    Stream stream(format);
    if (format == StreamFormat::Markdown) feed(stream,"~~~openui\n");
    if (format == StreamFormat::OpenUIMessage) feed(stream,"]]>openui:content\n");
    feed(stream,"root = Stack([flow])\nflow = Mermaid(\"flowchart TD\\nA[构建] --> B[测试]\\\\n");
    check(!stream.snapshot()->find("flow"), "a literal backslash-n is not a line ending");
    feed(stream,"\\nB --> C[");
    auto first = stream.snapshot();
    auto* flow = first->find("flow");
    check(flow && flow->diagram_draft && flow->text == "flowchart TD\nA[构建] --> B[测试]\\n\n" &&
          first->requests.empty(), "preview only complete diagram lines");
    const std::string more = "发布]\\u000a";
    for (const char& c : more) feed(stream,std::string_view(&c,1));
    const auto next = stream.snapshot();
    check(next->find("flow") && next->find("flow")->text == flow->text + "B --> C[发布]\n" &&
          next->find("flow")->diagram_draft && !first->closed(), "split Unicode and escaped newline");
    feed(stream,"\")\n");
    if (format == StreamFormat::Markdown) feed(stream,"~~~\n");
    if (format == StreamFormat::OpenUIMessage) feed(stream,"]]>openui:end\n");
    check(stream.finish() && stream.snapshot()->find("flow") && !stream.snapshot()->find("flow")->diagram_draft &&
          stream.snapshot()->find("flow")->text == next->find("flow")->text && flow->diagram_draft,
          "same diagram source commits without mutating the draft snapshot");
  }
  AgentStreamSession alias(AgentProtocol::OpenUI);
  check(alias.set_openui_library(OpenUILibrary::ReactUI) &&
        alias.register_openui_native_component("Graphviz","Network"), "register diagram alias");
  check(alias.append(0,"root = Stack([g])\ng = Network(\"digraph G {\\nA -> B;\\nB ->") == AgentAppend::Accepted &&
        alias.flush() && alias.snapshot()->find("g") && alias.snapshot()->find("g")->diagram_draft &&
        alias.snapshot()->find("g")->text == "digraph G {\nA -> B;\n", "preview DOT without inventing source");
  alias.cancel();
  check(alias.snapshot()->cancelled() && !alias.snapshot()->find("g"), "cancel withdraws the diagram prefix");
  Stream nested(StreamFormat::OpenUI);
  feed(nested,"root = Stack([Infographic(\"infographic list-grid-badge-card\\ndata\\n  items\\n"
              "    - label Build\\n      value 10\\n    - lab");
  check(nested.snapshot()->controls.size() == 2 && nested.snapshot()->controls.back()->diagram_draft &&
        nested.snapshot()->controls.back()->text == "infographic list-grid-badge-card\ndata\n  items\n"
                                                   "    - label Build\n      value 10\n",
        "nested diagram component keeps the first item");
  const auto partial = nested.snapshot();
  feed(nested,"el " + std::string(4096,'x'));
  check(nested.snapshot() == partial, "an unfinished long line must not publish more snapshots");
  feed(nested,"\\u000A");
  check(nested.snapshot() != partial && nested.snapshot()->controls.back()->diagram_draft &&
        nested.snapshot()->controls.back()->text.size() > 4096, "a newline bypasses long-string batching");
  feed(nested,"\"");
  feed(nested,")");
  check(!nested.snapshot()->controls.back()->diagram_draft, "finish the diagram before its parent");
  feed(nested,"])");
  check(nested.finish(), "finish nested diagram");

  AgentStreamSession native(AgentProtocol::OpenUIMarkdown);
  check(native.append(0,"~~~openui\nroot = Stack([g])\ng = Mermaid(\"graph LR\\nA --> B\\n") ==
        AgentAppend::Accepted && native.flush() && native.snapshot()->find("g") &&
        native.snapshot()->find("g")->diagram_draft, "Native Markdown previews a diagram line");
  check(native.append(native.source().size(),"B --> C\")\n~~~\n") == AgentAppend::Accepted &&
        native.finish() && native.snapshot()->find("g") && !native.snapshot()->find("g")->diagram_draft,
        "Native Markdown closes the diagram");
}

void isolation() {
  Stream response;
  feed(response,"~~~openui\nroot = Stack([ok])\nok = Badge(\"Ready\")\n~~~\n\n"
                "~~~openui\nroot = Stack([live])\nlive = Progress(50)\n");
  check(response.snapshot()->find("live"), "provisional control");
  response.cancel();
  check(response.snapshot()->cancelled() && response.snapshot()->find("ok") && !response.snapshot()->find("live") &&
        response.append("~~~") == AgentAppend::Closed, "cancel rolls back only provisional content");
  Stream invalid;
  feed(invalid,"~~~openui\nroot = Stack([Button(\"Send\",@ToAssistant(\"test\"))])\n~~~\n\n"
               "~~~openui\nroot = Stack([note])\nnote = TextContent(\"still visible\")\n~~~\n");
  check(invalid.finish() && invalid.snapshot()->blocks.front().state == AgentBlockState::Error &&
        invalid.snapshot()->find("note") && invalid.snapshot()->requests.empty() &&
        !invalid.snapshot()->pending_effect, "interactive fence cannot affect the next block");
  AgentStreamSession legacy;
  check(!legacy.use_standard_openui_library() && legacy.openui_library() == OpenUILibrary::Native,
        "standard mode requires an OpenUI-capable protocol");
  AgentStreamSession custom(AgentProtocol::OpenUI);
  check(custom.set_openui_library(OpenUILibrary::ReactUI) && custom.register_openui_native_component("Tree") &&
        !custom.use_standard_openui_library() && custom.openui_library_schema().find("\"Progress\"") == std::string::npos,
        "do not replace a custom registry");
}

void program(StreamFormat format) {
  Stream response(format);
  const bool envelope = format == StreamFormat::OpenUIMessage;
  const auto prompt = response.system_prompt();
  check((prompt.find("]]>openui:content") != prompt.npos) == envelope && prompt.find("```") == prompt.npos &&
        prompt.find("Checkbox(") != prompt.npos, "prompt matches wire format");
  if (envelope) feed(response,"]]>openui:content\n");
  feed(response,"root = Stack([flag,status,plot])\n$ready = false\nflag = Checkbox(\"Ready\",$ready)\n"
                "status = Badge($ready ? \"yes\" : \"no\")\nplot = Chart({series:{type:\"line\",data:[1,");
  check(response.snapshot()->find("plot"), "inline series preview");
  check(response.append(envelope ? "2]}})\n]]>openui:end\n" : "2]}})") == AgentAppend::Accepted &&
        response.finish(), "raw or enveloped finish");
  const auto before = response.snapshot();
  check(before->openui() && before->closed() && before->find("flag") && !before->find("flag")->checked &&
        response.session().edit_openui_fields(*before, {{"flag",true}}) && response.snapshot()->find("status") &&
        response.snapshot()->find("status")->text == "yes", "regular local OpenUI interactions");
}
} // namespace

int main() try {
  document();
  split_text();
  diagrams();
  diagram_lines();
  isolation();
  program(openui::StreamFormat::OpenUI);
  program(openui::StreamFormat::OpenUIMessage);
  std::cout << "Streaming Markdown and OpenUI passed\n";
} catch (const std::exception& e) {
  std::cerr << e.what() << '\n';
  return 1;
}
