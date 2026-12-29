// Optional CPU benchmark. Each timed sample creates and finishes one session.
// Excludes program generation, native layout and GPU rendering.
#include <openui/streaming.h>
#include <string>
#include <string_view>
#include <utility>
#include <tinytest.hpp>

namespace {
using namespace openui;

enum class Delivery { Complete, Record, Byte };
enum class Content { Count, ReactUI, Mixed };

struct Report {
  size_t count;
  Content content;
  std::string source;
  StreamFormat format;
};

Report report(size_t count, Content content, StreamFormat format = StreamFormat::OpenUI) {
  std::string text;
  if (content == Content::Count) text = "root = Stack([total])\n";
  else {
    text = "root = Stack([total,trend,table])\n";
    text += content == Content::Mixed ?
        "trend = Chart({xAxis:{type:\"category\",data:data.site},yAxis:{type:\"value\"},"
        "series:[{type:\"line\",name:\"P95\",data:data.ms}]})\n" :
        "trend = LineChart(data.site,[Series(\"P95\",data.ms)])\n";
    text += "table = Table([Col(\"Site\",data.site),Col(\"P95\",data.ms,\"number\")])\n";
  }
  text += content == Content::Mixed ? "total = Badge(" : "total = TextContent(";
  text += "\"Rows \" + @Count(data))\ndata = [\n";
  for (size_t i = 0; i < count; ++i) {
    text += "{site:\"新加坡 🇸🇬 " + std::to_string(i) + "\",ms:" + std::to_string(20 + i % 60) + "}";
    text += i + 1 == count ? "]\n" : ",\n";
  }
  if (!count) text += "]\n";
  if (format == StreamFormat::Markdown)
    text = "## 站点巡检 🇸🇬\n\n~~~openui\n" + text + "~~~\n\n检测结束。\n";
  return {count,content,std::move(text),format};
}

struct Result {
  size_t records = 0;
  std::shared_ptr<const AgentSnapshot> model;
};

Result replay(const Report& input, Delivery delivery) {
  std::string_view source = input.source;
  Stream stream(input.format);
  Result result;
  uint64_t revision = 0;
  std::string previous;
  while (!source.empty()) {
    auto size = source.size();
    if (delivery == Delivery::Byte) size = 1;
    if (delivery == Delivery::Record) {
      const auto end = source.find('\n');
      if (end != source.npos) size = end + 1;
    }
    if (stream.append(source.substr(0,size)) != AgentAppend::Accepted || !stream.flush()) return {};
    source.remove_prefix(size);
    const auto current = stream.snapshot();
    if (current->revision() == revision) continue;
    revision = current->revision();
    const auto* total = current->find("total");
    // The streaming text literal "Rows " appears before its expression.
    // Only count a frame once it actually contains a number.
    if (total && total->text.size() > 5 && total->text != previous) {
      ++result.records;
      if (input.content == Content::Mixed) {
        const auto* table = current->find("table");
        if (!table || !current->find("trend") || total->text != "Rows " + std::to_string(table->rows.size()) ||
            (delivery != Delivery::Complete && table->rows.size() != result.records)) return {};
      }
      previous = total->text;
    }
  }
  if (!stream.finish()) return {};
  result.model = stream.snapshot();
  return result;
}

bool complete(const Result& result, const Report& input) {
  if (!result.model || !result.model->closed() || !result.model->diagnostics.empty()) return false;
  if (input.format == StreamFormat::Markdown &&
      (!result.model->document || result.model->blocks.size() != 1 ||
       result.model->blocks.front().state != AgentBlockState::Committed)) return false;
  auto* total = result.model->find("total");
  if (!total || total->text != "Rows " + std::to_string(input.count)) return false;
  if (input.content == Content::Count) return true;
  if (input.content == Content::Mixed && total->kind != AgentKind::Badge) return false;
  auto* table = result.model->find("table");
  return table && table->rows.size() == input.count && result.model->find("trend");
}
} // namespace

suite("OpenUI streaming") {
  it("keeps one visible update per record for both delivery patterns") {
    for (size_t n : {0u,1u,16u}) {
      const auto input = report(n,Content::Count);
      for (auto delivery : {Delivery::Record,Delivery::Byte}) {
        const auto result = replay(input,delivery);
        check_true(complete(result,input));
        check_equal(result.records, n ? n : size_t(1));
      }
    }
  }
  it("measures parsing and projection with a shared source array") {
    const auto small = report(32,Content::ReactUI);
    const auto large = report(512,Content::ReactUI);
    const auto counter = report(512,Content::Count);
    const auto mixed = report(512,Content::Mixed);
    const auto document = report(512,Content::Mixed,StreamFormat::Markdown);
    const auto short_document = report(32,Content::Mixed,StreamFormat::Markdown);
    Result result;
    benchmark_io("32 chart+table / byte", 5, small.count, small.source.size()) {
      result = replay(small,Delivery::Byte);
    }
    check_true(complete(result,small));
    check_equal(result.records,small.count);
    benchmark_io("512 chart+table / whole", 5, large.count, large.source.size()) {
      result = replay(large,Delivery::Complete);
    }
    check_true(complete(result,large));
    benchmark_io("512 count / record", 3, counter.count, counter.source.size()) {
      result = replay(counter,Delivery::Record);
    }
    check_true(complete(result,counter));
    check_equal(result.records,counter.count);
    benchmark_io("512 chart+table / record", 3, large.count, large.source.size()) {
      result = replay(large,Delivery::Record);
    }
    check_true(complete(result,large));
    check_equal(result.records,large.count);
    benchmark_io("512 chart+table / byte", 3, large.count, large.source.size()) {
      result = replay(large,Delivery::Byte);
    }
    check_true(complete(result,large));
    check_equal(result.records,large.count);
    benchmark_io("512 mixed chart+table / byte", 3, mixed.count, mixed.source.size()) {
      result = replay(mixed,Delivery::Byte);
    }
    check_true(complete(result,mixed));
    check_equal(result.records,mixed.count);
    benchmark_io("512 mixed chart+table / record", 3, mixed.count, mixed.source.size()) {
      result = replay(mixed,Delivery::Record);
    }
    check_true(complete(result,mixed));
    check_equal(result.records,mixed.count);
    benchmark_io("512 Markdown mixed chart+table / record", 3, document.count, document.source.size()) {
      result = replay(document,Delivery::Record);
    }
    check_true(complete(result,document));
    check_equal(result.records,document.count);
    benchmark_io("32 Markdown mixed chart+table / byte", 3, short_document.count, short_document.source.size()) {
      result = replay(short_document,Delivery::Byte);
    }
    check_true(complete(result,short_document));
    check_equal(result.records,short_document.count);
  }
}
