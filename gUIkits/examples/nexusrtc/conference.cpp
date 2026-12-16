#include "conference.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <tuple>

namespace nexusrtc {
namespace {

constexpr std::array names{
    "Sarah Chen",     "Marcus Vance",   "Elena Rostova",  "David Kim",      "Priya Patel",
    "Liam O’Connor",  "Sofia Martinez", "Noah Takahashi", "Amara Okafor",   "Lucas Weber",
    "Hannah Abbott",  "Mateo Silva",    "Chloe Dubois",   "Ethan Brooks",   "Zara Al-Mansoor",
    "Julianna Costa", "Owen Lindqvist", "Maya Lin",       "Caleb Wright",   "Nadia Ivanova",
    "Gabriel Santos", "Freya Lindholm", "Tariq Hassan",   "Olivia Bennett", "Kenji Sato",
    "Isabella Rossi", "Samuel Mensah",  "Eva Novak",      "Daniel Park",    "Aisha Bello",
    "Victor Moreau",  "Grace Hopper",   "Leo Kowalski",   "Clara Jensen",   "Ryan Malhotra",
    "Mei-Ling Zhou",  "Oscar Delgado",  "Ruby Gallagher"};

constexpr Caption caption_lines[]{
    {"Sarah Chen", "With 36 attendees in the room, our WebRTC SFU only forwards video for the 12 "
                   "tiles visible on your current page."},
    {"Elena Rostova (Mobile Dial-In)", "Joining via cellular PSTN dial-in keeps my voice crisp "
                                       "even with 35 other people on the bridge."},
    {"Marcus Vance", "You can collapse all audio-only and PSTN callers into the compact top strip "
                     "so video presenters stay large."}};

std::string lower(std::string text) {
  for (auto &c : text)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return text;
}

bool fits(const Participant &p, Filter filter) {
  switch (filter) {
  case Filter::Unmuted:
    return !p.muted;
  case Filter::Hands:
    return p.hand;
  case Filter::Mobile:
    return p.join != Join::WebRtc;
  case Filter::Muted:
    return p.muted;
  case Filter::All:
    return true;
  }
  return false;
}

} // namespace

std::string trim(std::string text) {
  const auto visible = [](unsigned char ch) { return !std::isspace(ch); };
  const auto first = std::find_if(text.begin(), text.end(), visible);
  if (first == text.end())
    return {};
  return {first, std::find_if(text.rbegin(), text.rend(), visible).base()};
}

std::string initials(std::string_view name) {
  std::string letters;
  bool start = true;
  for (const unsigned char c : name) {
    if (std::isspace(c))
      start = true;
    else if (start && std::isalpha(c)) {
      letters += static_cast<char>(std::toupper(c));
      if (letters.size() == 2)
        break;
      start = false;
    }
  }
  return letters;
}

std::string call_time(int seconds) {
  char buffer[24];
  std::snprintf(buffer, sizeof(buffer), "%02d:%02d", seconds / 60, seconds % 60);
  return buffer;
}

Conference::Conference() {
  chat = {{"Sarah Chen", "10:01 AM",
           "Try switching between 4, 8, and 36 attendees in the top bar to test pagination and "
           "roster filtering!"},
          {"SFU Controller", "10:02 AM",
           "⚡ Viewport Last-N enabled: off-page video tracks pause automatically to save mobile & "
           "desktop bandwidth.",
           false, true}};
  load(8);
  density = 12;
}

void Conference::load(int amount) {
  const bool mic = people.empty() || !local().muted;
  const bool camera = people.empty() || local().video;
  const bool hand = !people.empty() && local().hand;
  density = amount <= 8 ? 9 : 12;
  page = 0;
  filter = Filter::All;
  people.clear();
  people.push_back({0, "You (Host)", "Host • WebRTC App", "You", "WebRTC App", "VP9-SVC",
                    Join::WebRtc, !mic, camera, hand, false, 162});
  for (int i = 0; i < amount - 1; ++i) {
    const std::string person = names[i % names.size()];
    const int mod = i % 9;
    const auto join = mod == 2 || mod == 6 ? Join::Pstn : mod == 8 ? Join::Sip : Join::WebRtc;
    const auto phone = "+1 (" + std::to_string(202 + (i * 37) % 780) + ") 555-" +
                       std::to_string(1100 + (i * 293) % 8800);
    const bool pstn = join == Join::Pstn, sip = join == Join::Sip;
    people.push_back({next_id_++, pstn ? phone : person,
                      pstn         ? person + " (Mobile Dial-In)"
                      : sip        ? person + " • SIP Room"
                      : i % 2 == 0 ? "iOS / Android App"
                                   : "Desktop WebRTC",
                      person,
                      pstn  ? "PSTN Cellular"
                      : sip ? "SIP TLS"
                            : "WebRTC",
                      pstn  ? "PSTN→Opus"
                      : sip ? "G.722→Opus"
                            : "VP9-SVC",
                      join, i >= 2, join == Join::WebRtc && i % 5 != 4,
                      amount >= 8 && (i == 3 || (amount >= 20 && i == 11)), false,
                      (i * 43 + 195) % 360});
  }
}

Participant *Conference::find(int id) {
  const auto it =
      std::find_if(people.begin(), people.end(), [id](const Participant &p) { return p.id == id; });
  return it == people.end() ? nullptr : &*it;
}

const Participant &Conference::local() const { return people.front(); }

void Conference::toggle_mute(int id) {
  if (auto *p = find(id))
    p->muted = !p->muted;
}

void Conference::toggle_pin(int id) {
  if (auto *p = find(id)) {
    p->pinned = !p->pinned;
    page = 0;
    notify(p->pinned ? "Pinned " + p->name : "Unpinned " + p->name);
  }
}

void Conference::remove(int id) {
  if (id == 0)
    return;
  if (const auto *p = find(id))
    notify("Removed " + p->name + " from conference");
  people.erase(std::remove_if(people.begin(), people.end(),
                              [id](const Participant &p) { return p.id == id; }),
               people.end());
}

void Conference::mute_all() {
  for (auto &p : people)
    if (!p.local())
      p.muted = true;
  notify("All remote participants muted");
}

void Conference::lower_hands() {
  for (auto &p : people)
    p.hand = false;
  notify("Lowered all raised hands");
}

void Conference::set_in_call(bool active) {
  in_call = active;
  if (!active) {
    pending.reset();
    sharing = false;
    reactions.clear();
  }
}

void Conference::add_mobile() {
  const int i = static_cast<int>((people.size() + caller_seed_++) % names.size());
  const std::string person = names[i];
  const auto phone = "+1 (650) 555-" + std::to_string(1200 + (i * 173) % 8500);
  people.push_back({next_id_++, phone, person + " (Mobile Dial-In)", person, "PSTN Cellular",
                    "PSTN→Opus", Join::Pstn, false, false, false, false, (i * 47) % 360});
  notify("📲 Mobile Caller Joined: " + phone + " (" + person + ")");
}

bool Conference::dial(std::string number, std::string label) {
  number = trim(std::move(number));
  if (!in_call || number.empty())
    return false;
  label = trim(std::move(label));
  if (label.empty())
    label = "Outbound Mobile Guest";
  pending = PendingDial{std::move(number), std::move(label), Clock::now() + 1900ms};
  return true;
}

void Conference::cancel_dial() { pending.reset(); }

bool Conference::send_chat(std::string text) {
  text = trim(std::move(text));
  if (text.empty() || !in_call)
    return false;
  chat.push_back({"You", "Now", std::move(text), true, false});
  return true;
}

void Conference::react(std::string emoji) {
  if (in_call)
    reactions.push_back({std::move(emoji), Clock::now()});
}

void Conference::notify(std::string text) {
  toast = std::move(text);
  toast_until_ = Clock::now() + 2800ms;
}

bool Conference::tick(Clock::time_point now) {
  now_ = now;
  bool changed = false;
  const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now - second_);
  if (seconds.count() > 0) {
    second_ += seconds;
    if (in_call)
      elapsed += static_cast<int>(seconds.count());
    changed = in_call;
  }
  if (pending && now >= pending->ready) {
    const auto sip = lower(pending->destination).compare(0, 4, "sip:") == 0;
    people.push_back({next_id_++, pending->destination, pending->label, pending->label,
                      sip ? "SIP Outbound" : "PSTN Dial-Out", "Opus Bridge",
                      sip ? Join::Sip : Join::Pstn, false, false, false, false, 42});
    notify("Connected: " + pending->destination + " bridged into conference");
    pending.reset();
    tab = Tab::People;
    changed = true;
  }
  if (captions && now - caption_at_ >= 5200ms) {
    caption_at_ = now;
    caption = (caption + 1) % static_cast<int>(std::size(caption_lines));
    changed = true;
  }
  if (!toast.empty() && now >= toast_until_) {
    toast.clear();
    changed = true;
  }
  const auto old = reactions.size();
  reactions.erase(std::remove_if(reactions.begin(), reactions.end(),
                                 [now](const Reaction &r) { return now - r.start > 2400ms; }),
                  reactions.end());
  return changed || old != reactions.size();
}

double Conference::audio_level(const Participant &p) const {
  if (p.muted || !in_call)
    return 0;
  const auto t = animation_time();
  return std::clamp(std::sin(t * (4.2 + (p.id % 7) * .55) + p.id) * .42 +
                        std::cos(t * 6.5 + p.id) * .24 + .45,
                    .04, .95);
}

float Conference::animation_time() const {
  return std::chrono::duration<float>(now_ - started_).count();
}

Caption Conference::current_caption() const { return caption_lines[caption]; }

Gallery Conference::gallery(bool compact) const {
  Gallery g;
  if (!in_call)
    return g;
  std::vector<const Participant *> stage;
  for (const auto &p : people) {
    if (ribbon && !p.local() && !p.pinned && (!p.video || p.join != Join::WebRtc))
      g.audio.push_back(&p);
    else
      stage.push_back(&p);
  }
  std::stable_sort(stage.begin(), stage.end(), [&](const Participant *a, const Participant *b) {
    const auto rank = [&](const Participant &p) {
      return std::tuple(!p.local(), !p.pinned, priority && !p.hand, priority && p.muted,
                        priority && !p.video);
    };
    return rank(*a) < rank(*b);
  });
  g.share = sharing;
  if (speaker && !sharing && stage.size() > 1) {
    const auto it = std::find_if(stage.begin(), stage.end(), [](const Participant *p) {
      return p->pinned || (!p->local() && !p->muted);
    });
    const auto pinned =
        std::find_if(stage.begin(), stage.end(), [](const Participant *p) { return p->pinned; });
    const auto selected = pinned != stage.end() ? pinned : it == stage.end() ? stage.begin() : it;
    g.spotlight = *selected;
    stage.erase(selected);
  }
  const bool spotlight = g.spotlight || g.share;
  const int capacity = spotlight ? (compact ? 3 : 6) : (compact ? 6 : density);
  g.total = static_cast<int>(stage.size());
  g.pages = std::max(1, (g.total + capacity - 1) / capacity);
  g.page = std::clamp(page, 0, g.pages - 1);
  const int offset = g.page * capacity;
  g.first = g.total ? offset + 1 : 0;
  g.tiles.assign(stage.begin() + offset, stage.begin() + std::min(g.total, offset + capacity));
  const auto video = [](const Participant *p) { return p->video && p->join == Join::WebRtc; };
  const int shown = static_cast<int>(g.tiles.size()) + static_cast<int>(spotlight);
  const int video_total = static_cast<int>(std::count_if(people.begin(), people.end(),
                                                         [](const Participant &p) {
                                                           return p.video && p.join == Join::WebRtc;
                                                         })) +
                          g.share;
  g.subscribed = low_data ? 0
                          : static_cast<int>(std::count_if(g.tiles.begin(), g.tiles.end(), video)) +
                                (g.spotlight && video(g.spotlight)) + g.share;
  g.paused = video_total - g.subscribed;
  g.layer = low_data      ? "Audio-Only (0p)"
            : shown >= 10 ? "L0 • 180p15"
            : shown >= 5  ? "L1 • 360p30"
                          : "L2 • 720p30";
  return g;
}

std::vector<const Participant *> Conference::roster(std::string_view query) const {
  const auto needle = lower(trim(std::string(query)));
  std::vector<const Participant *> rows;
  for (const auto &p : people) {
    if (!fits(p, filter))
      continue;
    if (!needle.empty() &&
        lower(p.name + " " + p.subtitle + " " + p.role + " " + p.codec).find(needle) ==
            std::string::npos)
      continue;
    rows.push_back(&p);
  }
  std::stable_sort(rows.begin(), rows.end(), [](const Participant *a, const Participant *b) {
    return std::tuple(!a->local(), !a->hand, !a->pinned, a->muted) <
           std::tuple(!b->local(), !b->hand, !b->pinned, b->muted);
  });
  return rows;
}

int Conference::count(Filter selected) const {
  return static_cast<int>(std::count_if(people.begin(), people.end(),
                                        [&](const auto &p) { return fits(p, selected); }));
}

} // namespace nexusrtc
