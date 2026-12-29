#include "diagram_preview.h"

#include <gantt/gantt_ast.h>
#include <graphics/svg_path_format.h>
#include <journey/journey_ast.h>
#include <kanban/kanban_ast.h>
#include <sequence/sequence_ast.h>
#include <timeline/timeline_ast.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <sstream>
#include <unordered_map>

extern "C" {
GanttDiagram *gantt_parse(const char *);
void gantt_diagram_free(GanttDiagram *);
JourneyDiagram *journey_parse(const char *);
KanbanDiagram *kanban_parse(const char *);
SequenceDiagram *sequence_parse(const char *);
void sequence_diagram_free(SequenceDiagram *);
TimelineDiagram *timeline_parse(const char *);
}

namespace gChart::diagrams {
namespace {

using namespace gUIkits;
const char *value(const char *text) { return text ? text : ""; }

DiagramScene kanban(const Box *box, const Source &sample,
                    const charts::ui::ChartThemeTokens &theme) {
  const auto diagram = parse_mermaid<kanban_parse, kanban_free_diagram>(sample);
  if (!diagram->root || !diagram->root->children) throw std::runtime_error("Kanban has no columns");
  constexpr float gutter = 16;
  float x = 22;
  std::size_t count = 0;
  std::size_t max_cards = 0;
  for (auto *column = diagram->root->children; column; column = column->next) {
    ++count;
    std::size_t cards = 0;
    for (auto *card = column->children; card; card = card->next) ++cards;
    max_cards = (std::max)(max_cards, cards);
  }
  const float w = (std::max)(190.0f, (diagram_width - 44 - gutter * (count - 1)) / count);
  Diagram view(box, theme, 44 + count * w + (count - 1) * gutter,
               (std::max)(280.0f, 116.0f + max_cards * 57));
  std::size_t index = 0;
  for (auto *column = diagram->root->children; column; column = column->next, ++index, x += w + gutter) {
    const std::string col_label = value(column->label);
    view.rect(x, 22, w, view.height - 44, view.surface());
    view.rect(x, 22, w, 40, view.series(index));
    view.text(col_label, x + 12, 34, 14, view.on_accent(), true);
    float y = 76;
    std::size_t cidx = 0;
    for (auto *card = column->children; card; card = card->next, y += 57, ++cidx) {
      const std::string label = value(card->label);
      const std::string cid = (card->id && *card->id) ? std::string(card->id) : label;
      view.rect(x + 9, y, w - 18, 44, view.card(), view.rule());
      view.center(label, x + w / 2, y + 22, 14, view.ink());
      view.hit_box(cid, col_label, label, x + 9, y, w - 18, 44, static_cast<double>(cidx));
    }
  }
  return view.finish();
}

DiagramScene timeline(const Box *box, const Source &sample,
                      const charts::ui::ChartThemeTokens &theme) {
  const auto diagram = parse_mermaid<timeline_parse, timeline_free_diagram>(sample);
  struct Period { const TimelinePeriod *period; std::size_t section; };
  std::vector<Period> periods;
  std::vector<const char *> sections;
  std::size_t max_events = 0;
  for (auto *section = diagram->sections; section; section = section->next) {
    const std::size_t index = sections.size();
    sections.push_back(value(section->title));
    for (auto *period = section->periods; period; period = period->next) {
      periods.push_back({period, index});
      std::size_t events = 0;
      for (auto *event = period->events; event; event = event->next) ++events;
      max_events = (std::max)(events, max_events);
    }
  }
  if (periods.empty()) throw std::runtime_error("Timeline has no dates");
  const float band = (std::max)(170.0f, (diagram_width - 40) / periods.size());
  Diagram view(box, theme, 40 + periods.size() * band, (std::max)(270.0f, 144.0f + max_events * 42));
  view.center(value(diagram->title), view.width / 2, 30, 18, view.ink(), true);
  view.line(26, 100, view.width - 26, 100, view.rule(), 2);
  std::size_t previous = sections.size();
  for (std::size_t i = 0; i < periods.size(); ++i) {
    const auto &entry = periods[i];
    const float x = 20 + band * (i + 0.5f);
    const auto color = view.series(entry.section);
    if (entry.section != previous)
      view.text(sections[entry.section], x - band / 2 + 12, 52, 13, color, true);
    previous = entry.section;
    const std::string ptitle = value(entry.period->title);
    view.center(ptitle, x, 80, 14, view.ink(), true);
    view.commands.draw_circle(x, 100, 5, Paint::solid(color), Paint::none(), 0);
    float y = 120;
    std::size_t eidx = 0;
    for (auto *event = entry.period->events; event; event = event->next, y += 42, ++eidx) {
      const std::string etext = value(event->text);
      view.rect(x - band / 2 + 9, y, band - 18, 36, view.surface(), view.rule());
      view.center(etext, x, y + 18, 13, view.ink());
      view.hit_box(ptitle + ":" + std::to_string(eidx), ptitle, etext,
                   x - band / 2 + 9, y, band - 18, 36, static_cast<double>(i));
    }
  }
  return view.finish();
}

DiagramScene journey(const Box *box, const Source &sample,
                     const charts::ui::ChartThemeTokens &theme) {
  const auto diagram = parse_mermaid<journey_parse, journey_free_diagram>(sample);
  std::vector<std::pair<const JourneyTask *, std::size_t>> tasks;
  std::vector<const char *> sections;
  for (auto *section = diagram->sections; section; section = section->next) {
    const auto index = sections.size();
    sections.push_back(value(section->title));
    for (auto *task = section->tasks; task; task = task->next) tasks.emplace_back(task, index);
  }
  if (tasks.empty()) throw std::runtime_error("Journey has no tasks");
  const float band = (std::max)(116.0f, (diagram_width - 72) / tasks.size());
  Diagram view(box, theme, 72 + tasks.size() * band, 340);
  view.center(value(diagram->title), view.width / 2, 28, 18, view.ink(), true);
  for (int score = 1; score <= 5; ++score) {
    const float y = 248 - score * 28;
    view.center(std::to_string(score), 22, y, 12, view.muted());
    view.line(36, y, view.width - 36, y);
  }
  std::size_t previous = sections.size();
  float prior_x = 0, prior_y = 0;
  for (std::size_t i = 0; i < tasks.size(); ++i) {
    const auto [task, section] = tasks[i];
    const auto color = view.series(section);
    const float x = 36 + (i + 0.5f) * band;
    const float y = 248 - std::clamp(task->score, 1, 5) * 28;
    if (section != previous) view.text(sections[section], x - band / 2 + 8, 56, 14, color, true);
    previous = section;
    if (i > 0) view.line(prior_x, prior_y, x, y, view.muted(), 1.5f);
    prior_x = x;
    prior_y = y;
    view.commands.draw_circle(x, y, 6, Paint::solid(color), Paint::solid(view.card()), 1);
    view.rect(x - band / 2 + 5, 252, band - 10, 64, view.surface(), view.rule());
    const std::string title = value(task->title);
    view.center(title, x, 270, 13, view.ink(), true);
    std::string actors;
    for (int a = 0; a < task->actor_count; ++a) {
      if (a) actors += ", ";
      actors += value(task->actors[a]);
    }
    view.center(actors, x, 293, 12, view.muted());
    view.hit_box(title, sections[section], title, x - band / 2 + 5, 252, band - 10, 64,
                 static_cast<double>(task->score));
  }
  return view.finish();
}

void ordered_messages(const SequenceStatement *first, std::vector<const SequenceStatement *> &rows) {
  for (auto *stmt = first; stmt; stmt = stmt->next) {
    if (stmt->type == SequenceStatement::SEQ_STMT_SIGNAL || stmt->type == SequenceStatement::SEQ_STMT_NOTE ||
        stmt->type == SequenceStatement::SEQ_STMT_BLOCK)
      rows.push_back(stmt);
    if (stmt->type == SequenceStatement::SEQ_STMT_BLOCK) {
      ordered_messages(stmt->data.block.body, rows);
      ordered_messages(stmt->data.block.alternate_body, rows);
    }
  }
}

DiagramScene sequence(const Box *box, const Source &sample,
                      const charts::ui::ChartThemeTokens &theme) {
  const auto diagram = parse_mermaid<sequence_parse, sequence_diagram_free>(sample);
  std::vector<const SequenceParticipant *> participants;
  for (auto *p = diagram->participants; p; p = p->next) participants.push_back(p);
  if (participants.empty()) throw std::runtime_error("Sequence has no participants");
  std::reverse(participants.begin(), participants.end());
  std::vector<const SequenceStatement *> rows;
  ordered_messages(diagram->statements, rows);
  constexpr float row_height = 51;
  const float band = (std::max)(160.0f, (diagram_width - 50) / participants.size());
  Diagram view(box, theme, 50 + participants.size() * band, (std::max)(260.0f, 104.0f + rows.size() * row_height));
  std::unordered_map<std::string, float> positions;
  for (std::size_t i = 0; i < participants.size(); ++i) {
    const auto *participant = participants[i];
    const float x = 25 + (i + 0.5f) * band;
    const std::string pid = value(participant->id);
    const std::string plabel = participant->label ? participant->label : pid;
    positions.emplace(pid, x);
    view.line(x, 64, x, view.height - 25);
    view.rect(x - 60, 22, 120, 42, view.surface(), view.rule());
    view.center(plabel, x, 43, 14, view.ink(), true);
    view.hit_box(pid, "participant", plabel, x - 60, 22, 120, 42, static_cast<double>(i));
  }
  float y = 92;
  std::size_t step_idx = 0;
  for (const auto *stmt : rows) {
    if (stmt->type == SequenceStatement::SEQ_STMT_BLOCK) {
      const auto &block = stmt->data.block;
      view.rect(16, y - 12, view.width - 32, 25, view.surface());
      view.center(value(block.text), view.width / 2, y, 12, view.muted());
    } else if (stmt->type == SequenceStatement::SEQ_STMT_NOTE) {
      const auto &note = stmt->data.note;
      const auto center = positions.at(value(note.actor));
      const auto width = view.measure(value(note.text)).width + 18;
      const Color note_fill = view.is_dark() ? Color::from_hex("#3b2f1a") : Color::from_hex("#fff0d6");
      view.rect(center - width / 2, y - 10, width, 28, note_fill, view.rule());
      view.center(value(note.text), center, y + 4, 13, view.ink());
      view.hit_box("note-" + std::to_string(step_idx), "note", value(note.text),
                   center - width / 2, y - 10, width, 28, static_cast<double>(step_idx));
    } else {
      const auto &signal = stmt->data.signal;
      const float from = positions.at(value(signal.from)), to = positions.at(value(signal.to));
      const auto type = signal.signal_type;
      const bool dashed = type == SEQ_SIGNAL_DOTTED || type == SEQ_SIGNAL_DOTTED_OPEN ||
          type == SEQ_SIGNAL_DOTTED_CROSS || type == SEQ_SIGNAL_DOTTED_POINT || type == SEQ_SIGNAL_BIDIR_DOTTED;
      if (from == to) {
        view.line(from, y, from + 27, y, view.accent(), 1.5f);
        view.line(from + 27, y, from + 27, y + 16, view.accent(), 1.5f);
        view.arrow(from + 27, y + 16, from, y + 16);
      } else {
        view.arrow(from, y + 4, to, y + 4, view.accent(), dashed);
        if (type == SEQ_SIGNAL_BIDIR_SOLID || type == SEQ_SIGNAL_BIDIR_DOTTED)
          view.arrow(to, y + 10, from, y + 10, view.accent(), dashed);
      }
      const std::string msg = value(signal.message);
      view.center(msg, (from + to) / 2, y - 11, 13, view.ink());
      const float bx = (std::min)(from, to);
      const float bw = (std::max)(40.0f, std::abs(to - from));
      view.hit_box("msg-" + std::to_string(step_idx),
                   std::string(value(signal.from)) + "->" + value(signal.to),
                   msg, bx, y - 22, bw, 32, static_cast<double>(step_idx));
    }
    ++step_idx;
    y += row_height;
  }
  return view.finish();
}

double civil_day(std::string_view date) {
  auto number = [](std::string_view digits) {
    int result = 0;
    const auto conversion = std::from_chars(digits.data(), digits.data() + digits.size(), result);
    if (conversion.ec != std::errc{} || conversion.ptr != digits.data() + digits.size())
      throw std::runtime_error("Invalid Gantt date");
    return result;
  };
  if (date.size() != 10 || date[4] != '-' || date[7] != '-')
    throw std::runtime_error("Gantt dates require YYYY-MM-DD");
  const int year = number(date.substr(0, 4));
  const int month = number(date.substr(5, 2));
  const int day = number(date.substr(8, 2));
  if (year < 1 || month < 1 || month > 12)
    throw std::runtime_error("Invalid Gantt date");
  constexpr int days_before_month[]{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
  const int leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
  if (day < 1 || day > days_before_month[month] - days_before_month[month - 1] + (month == 2 && leap))
    throw std::runtime_error("Invalid Gantt date");
  const int years = year - 1;
  return years * 365 + years / 4 - years / 100 + years / 400 +
         days_before_month[month - 1] + (month > 2 && leap) + day - 1;
}

double task_end(std::string_view end, double start) {
  if (end.empty()) throw std::runtime_error("Gantt task has no end date or duration");
  int duration = 0;
  const auto parsed = std::from_chars(end.data(), end.data() + end.size(), duration);
  if (parsed.ec == std::errc{}) {
    const std::string_view unit(parsed.ptr, end.data() + end.size() - parsed.ptr);
    if (unit == "d") return start + duration;
    if (unit == "w") return start + 7.0 * duration;
    if (unit == "h") return start + duration / 24.0;
  }
  return civil_day(end);
}

DiagramScene gantt(const Box *box, const Source &sample,
                   const charts::ui::ChartThemeTokens &theme) {
  const auto diagram = parse_mermaid<gantt_parse, gantt_diagram_free>(sample);
  struct Task { const GanttTask *value; const char *section; double start, end; };
  std::vector<Task> tasks;
  std::unordered_map<std::string, double> end_dates;
  std::string initial_date;
  std::size_t headings = 0;
  double first = std::numeric_limits<double>::infinity(), last = -first;
  for (auto *section = diagram->sections; section; section = section->next) {
    for (auto *task = section->tasks; task; task = task->next) {
      const std::string_view spec = value(task->start);
      double start = 0;
      if (spec.substr(0, 6) == "after ") {
        std::istringstream ids(std::string(spec.substr(6)));
        std::string id;
        start = -std::numeric_limits<double>::infinity();
        while (ids >> id) {
          const auto dependency = end_dates.find(id);
          if (dependency == end_dates.end()) throw std::runtime_error("Unknown Gantt dependency " + id);
          start = (std::max)(start, dependency->second);
        }
        if (!std::isfinite(start)) throw std::runtime_error("Gantt task has no dependency");
      } else if (spec.empty() && !tasks.empty()) {
        start = tasks.back().end;
      } else {
        start = civil_day(spec);
        if (start < first) initial_date = spec;
      }
      const double end = task_end(value(task->end), start);
      if (end < start) throw std::runtime_error("Gantt task ends before it starts");
      const auto heading = task == section->tasks ? value(section->name) : "";
      headings += *heading != '\0';
      tasks.push_back({task, heading, start, end});
      if (task->id) end_dates[task->id] = end;
      first = (std::min)(first, start);
      last = (std::max)(last, end);
    }
  }
  if (tasks.empty()) throw std::runtime_error("Gantt has no tasks");
  constexpr float chart_x = 164, row_height = 36, heading_height = 26;
  Diagram view(box, theme, diagram_width, (std::max)(275.0f,
      106.0f + tasks.size() * row_height + headings * heading_height));
  view.center(value(diagram->title), view.width / 2, 30, 18, view.ink(), true);
  const float span = view.width - chart_x - 32;
  const double duration = (std::max)(1.0, last - first);
  const auto x = [&](double day) { return chart_x + span * static_cast<float>((day - first) / duration); };
  const double tick = (std::max)(1.0, std::ceil(duration / 5));
  for (double day = first; day <= last; day += tick) {
    const float px = x(day);
    view.line(px, 75, px, view.height - 26);
    view.center(day == first && !initial_date.empty() ? initial_date : "+" + std::to_string(int(day - first)) + "d",
                px, 65, 12, view.muted());
  }
  float y = 94;
  std::string current_section;
  for (const auto &task : tasks) {
    if (*task.section) {
      current_section = task.section;
      view.rect(12, y - 4, view.width - 24, 20, view.surface());
      view.text(task.section, 22, y - 3, 13, view.muted(), true);
      y += heading_height;
    }
    const std::string tname = value(task.value->name);
    const std::string tid = (task.value->id && *task.value->id) ? std::string(task.value->id) : tname;
    view.text(tname, 28, y, 14, view.ink());
    const auto color = task.value->status & GANTT_STATUS_CRIT ? view.series(2)
                      : task.value->status & GANTT_STATUS_DONE ? view.series(1)
                      : task.value->status & GANTT_STATUS_ACTIVE ? view.accent() : view.muted();
    if (task.value->status & GANTT_STATUS_MILESTONE) {
      const float px = x(task.end), py = y + 8;
      char path[96];
      gUIkits::graphics::format_svg_path(path, sizeof(path), "M %.3f %.3f l 7 7 l -7 7 l -7 -7 Z", px, py - 7);
      view.commands.fill_path(path, Paint::solid(color));
      view.hit_box(tid, current_section, tname, px - 10, py - 10, 20, 20, task.end - task.start);
    } else {
      const float bx = x(task.start);
      const float bw = (std::max)(3.0f, x(task.end) - bx);
      view.rect(bx, y - 2, bw, 22, color);
      view.hit_box(tid, current_section, tname, bx, y - 2, bw, 22, task.end - task.start);
    }
    y += row_height;
  }
  return view.finish();
}

} // namespace

DiagramScene build_mermaid_story_scene(const Box *box, const Source &sample,
                                       const charts::ui::ChartThemeTokens &theme) {
  switch (sample.kind) {
  case Kind::Gantt: return gantt(box, sample, theme);
  case Kind::Journey: return journey(box, sample, theme);
  case Kind::Kanban: return kanban(box, sample, theme);
  case Kind::Sequence: return sequence(box, sample, theme);
  case Kind::Timeline: return timeline(box, sample, theme);
  default: throw std::logic_error("Unknown Mermaid sequence or schedule");
  }
}

} // namespace gChart::diagrams
