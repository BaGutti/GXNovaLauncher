// stage_file.h.

#include "stage_file.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>

namespace launcher {
namespace {

struct Bad : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// The game's notes (LightShow_NoteMapping; stage_show.cpp has the made show's).
constexpr uint32_t kPicture = 58, kFirstMood = 71, kLastMood = 84, kStrobeMood = 81, kFlareMood = 82, kBlackout = 83,
                   kColorOff = 61, kLastColor = 69, kFirstSpot = 90, kLastSpot = 105, kFirstFire = 19, kLastFire = 37;
constexpr uint32_t kLongShot = 28;
// Far more than a show has: past them a file is a mistake, and its notes would only fill the song's pak.
constexpr size_t kMostOrders = 4000, kMostRemarks = 50;
constexpr uint32_t kLongestCut = 60000;  // a cut's length has 16 bits
constexpr const char* kLoopScript = "band_playloop";
constexpr const char* kZoomScript = "CameraCutsEffect_FOVPulse";
// The layer of black, tint and flash. Only with this name does the game take it away with the song (kill_gem_scroller):
// with one of our own it stayed on after a retry, and over the next song.
constexpr const char* kFadeScript = "fadetoblack";
constexpr const char* kFadeId = "#82166564";
// The game takes a layer away a frame after its "off"; a color that comes before that gets the old one's. Two frames of a
// slow PC (15 a second).
constexpr uint32_t kFadeGap = 133;
constexpr uint32_t kBlackFade = 250;  // the time a black takes to come when none is said
constexpr uint32_t kCutUnderBlack = 250;  // a cut is seen up to 13 frames late: that much before a black opens
constexpr uint32_t kFlashHold = 66;   // a flash at its full colour
// GH Metallica's screen filters (the game's src/song_filters.cpp, which also takes them off when a song is left), those
// that look alike in a bright venue and in a dark one.
constexpr const char* kFilterScript = "imported_screen_filter";
constexpr std::pair<const char*, const char*> kFilters[] = {
    {"bw", "#98B32091"},     {"bw_hard", "#E3D194CD"}, {"bw_contrast", "#93454D95"}, {"bw_dark", "#4F474172"},
    {"bw_soft", "#DC2B84D6"}, {"grey", "#ECE2EE92"},    {"violet", "#A35589A9"},      {"cyan", "#9048CC2B"},
    {"ice", "#2BF027B8"},    {"sepia", "#512C7CBC"}};
constexpr uint32_t kShortestFilter = 500;
constexpr uint32_t kShortestFade = 100, kMostFades = kMostChanges;

using Names = std::map<std::string, uint32_t, std::less<>>;
const Names kMoods = {{"silhouette", 71}, {"resolution", 73}, {"falling", 74}, {"climax", 75}, {"tension", 76},
                      {"rising", 77},     {"exposition", 78}, {"prelude", 79}, {"wash", 80},   {"strobe", 81},
                      {"flare", 82},      {"blackout", 83},   {"intro", 84}};
// From the note of "white" up; the spots' colours go the same way from theirs.
constexpr const char* kColors[] = {"white", "magenta", "purple", "blue", "green", "yellow", "orange", "red"};
constexpr uint32_t kWhite = 62, kWhiteSpot = 98;
constexpr uint32_t kLayerColors[][3] = {{255, 255, 255}, {200, 0, 110}, {110, 20, 200}, {20, 60, 220},
                                        {10, 170, 40},   {240, 200, 20}, {255, 120, 20}, {210, 0, 12}};
const Names kSpots = {{"singer", 97}, {"guitarist", 95}, {"bassist", 93}, {"drummer", 91}};  // on; off is one below
const Names kFires = [] {
  Names n{{"generic", 37}, {"special", 19}};
  constexpr std::pair<const char*, uint32_t> kRows[] = {{"front_", 35}, {"top_", 31}, {"mid_", 27}, {"back_", 23}};
  for (const auto& [row, first] : kRows) {
    for (uint32_t i = 0; i < 4; ++i) n[row + std::to_string(i + 1)] = first - i;
  }
  return n;
}();
const Names kCrowd = {{"cheer", 82}, {"end", 84}, {"whistle", 85}, {"surge", 87}, {"swell", 88}, {"long", 89}};
// The shots (CameraCuts_NoteMapping): a member's own five, and the stage's.
const Names kMemberShots = {{"close", 0}, {"back", 1}, {"moving", 2}, {"moving2", 3}};
const Names kMembers = {{"guitarist", 8}, {"singer", 13}, {"bassist", 18}, {"drummer", 23}};
const Names kSolos = {{"guitarist", 33}, {"singer", 34}, {"drummer", 35}, {"bassist", 36}};
const Names kStageShots = {{"long", kLongShot}, {"mid", 29},      {"venue", 30},    {"back", 31},
                           {"zoom_in", 45},     {"zoom_out", 46}, {"spotlight", 48}};
const std::set<uint32_t> kShots = {8,  9,  10, 11, 13, 14, 15, 16, 18, 19, 20, 21, 23, 24, 25, 26,
                                   28, 29, 30, 31, 33, 34, 35, 36, 43, 45, 46, 48, 60, 61, 69};
const std::set<uint32_t> kFromTheBack = {9, 11, 14, 19, 24, 31};
const std::set<std::string, std::less<>> kKinds = {"cameras", "zooms", "lights", "colors",
                                                   "spots",   "fires", "crowd",  "loops"};

std::string Lower(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = char(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

std::vector<std::string> Words(std::string_view line) {
  std::vector<std::string> out;
  for (size_t i = 0; i < line.size();) {
    if (std::isspace(static_cast<unsigned char>(line[i]))) {
      ++i;
      continue;
    }
    size_t stop = i;
    while (stop < line.size() && !std::isspace(static_cast<unsigned char>(line[stop]))) ++stop;
    if (line[i] == '#') break;
    out.push_back(Lower(line.substr(i, stop - i)));
    i = stop;
  }
  return out;
}

// A whole text as a number, whatever the system's language.
std::optional<double> Number(std::string_view s) {
  double v = 0;
  const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), v);
  if (s.empty() || error != std::errc() || end != s.data() + s.size() || !std::isfinite(v)) return std::nullopt;
  return v;
}
std::optional<int> Whole(std::string_view s) {
  int v = 0;
  const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), v);
  if (s.empty() || error != std::errc() || end != s.data() + s.size()) return std::nullopt;
  return v;
}

uint32_t Find(const Names& names, const std::string& word, const char* what) {
  const auto it = names.find(word);
  if (it == names.end()) throw Bad("no " + std::string(what) + " is called \"" + word + "\"");
  return it->second;
}
uint32_t ColorAt(const std::string& word, uint32_t white) {
  for (uint32_t i = 0; i < std::size(kColors); ++i) {
    if (word == kColors[i]) return white + i;
  }
  throw Bad("no color is called \"" + word + "\"");
}

using Loop = std::pair<std::string, std::string>;  // a man's and a woman's

// One order of a kind whose last one stays until the next: a shot, a mood, a colour, a loop.
template <typename T>
struct Stay {
  uint32_t t = 0;
  std::optional<uint32_t> until;
  T value{};
  int line = 0;
};
template <typename T>
using Stays = std::vector<Stay<T>>;
template <typename T>
using Timed = std::vector<std::pair<uint32_t, T>>;

// The file's orders over the made ones: each stands until its "until", or else the next of either, and what was made
// for then comes back (`rest` where there is nothing made). A made one shorter than `least` before an order goes.
template <typename T>
Timed<T> Over(const Timed<T>& made, const Stays<T>& orders, uint32_t end, std::optional<T> rest, uint32_t least = 0) {
  Timed<T> out = made;
  for (size_t i = 0; i < orders.size(); ++i) {
    const Stay<T>& o = orders[i];
    const auto after = std::find_if(made.begin(), made.end(), [&](const auto& m) { return m.first > o.t; });
    uint32_t stop = o.until ? *o.until : after != made.end() ? after->first : end;
    const bool cut = i + 1 < orders.size() && orders[i + 1].t <= stop;
    if (cut) stop = orders[i + 1].t;
    std::erase_if(out, [&](const auto& m) {
      return (m.first >= o.t && m.first < stop) || (m.first > 0 && m.first < o.t && o.t - m.first < least);
    });
    out.emplace_back(o.t, o.value);
    // Not for an instant: a made one that is about to come takes over from the order's.
    const auto close_by = [&](const auto& m) { return m.first >= stop && m.first - stop < std::max(least, 1u); };
    if (o.until && !cut && stop < end && std::none_of(made.begin(), made.end(), close_by)) {
      std::optional<T> back = rest;
      for (const auto& [t, v] : made) {
        if (t < stop) back = v;
      }
      if (back) out.emplace_back(stop, *back);
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  }
  return out;
}

class Staging {
 public:
  Staging(const ShowSong& song, StageShow& show)
      : song_(song), show_(show), end_(song.beats.empty() ? 0 : song.beats.back()) {
    for (const auto& [t, name] : song.sections) sections_.emplace_back(t, Lower(name));
  }

  std::vector<std::string> Run(std::string_view text) {
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    std::vector<std::pair<int, std::vector<std::string>>> lines;
    for (int n = 1; !text.empty(); ++n) {
      const size_t stop = std::min(text.find('\n'), text.size());
      if (auto words = Words(text.substr(0, stop)); !words.empty()) lines.emplace_back(n, std::move(words));
      text.remove_prefix(std::min(stop + 1, text.size()));
    }
    // The names first: a line may use one that is given below it.
    for (const bool names : {true, false}) {
      for (const auto& [n, words] : lines) {
        line_ = n;
        if ((words[0] == "show" || words[0] == "section" || words[0] == "replace") != names) continue;
        try {
          names ? Head(words) : Order(words);
          if (!names) ++orders_;
        } catch (const Bad& e) {
          Say(e.what());
        }
        if (other_format_) return Remarks();
        if (full_) break;
      }
      std::stable_sort(sections_.begin(), sections_.end(),
                       [](const auto& a, const auto& b) { return a.first < b.first; });
    }
    Write();
    return Remarks();
  }

 private:
  void Say(const std::string& what) { Remark("line " + std::to_string(line_) + ": " + what); }
  void Remark(std::string what) {
    if (++remarks_ <= kMostRemarks) notes_.push_back(std::move(what));
  }
  std::vector<std::string> Remarks() {
    if (remarks_ > kMostRemarks) notes_.push_back("and " + std::to_string(remarks_ - kMostRemarks) + " more");
    return std::move(notes_);
  }
  // Whether `n` more orders fit; the first that do not are said, and nothing is read after them.
  bool Fits(size_t n) {
    if (orders_ + n <= kMostOrders) return true;
    full_ = true;
    // Said even after fifty other remarks.
    notes_.push_back("line " + std::to_string(line_) + ": more than " + std::to_string(kMostOrders) +
                     " orders: this one and those after it are not used");
    return false;
  }

  void Head(const std::vector<std::string>& w) {
    if (w[0] == "show") {
      if (w.size() != 2 || w[1] != "1") {
        other_format_ = true;
        throw Bad("only the format \"show 1\" is known; the file is not used");
      }
    } else if (w[0] == "section") {
      if (w.size() < 3) throw Bad("a section has a time and a name");
      std::string name = w[2];
      for (size_t i = 3; i < w.size(); ++i) name += " " + w[i];
      sections_.emplace_back(double(Time(w[1])), name);
    } else {
      if (w.size() < 2) throw Bad("nothing to replace is named");
      for (size_t i = 1; i < w.size(); ++i) {
        if (!kKinds.count(w[i]))
          Say("nothing to replace is called \"" + w[i] + "\"");
        else
          replace_.insert(w[i]);
      }
    }
  }

  // Bars and beats from a bar (0 the first) and a beat of it, both counted from 0.
  double At(size_t bar, int beat, const std::string& word) const {
    if (bar + 1 >= song_.bars.size()) throw Bad("\"" + word + "\" is after the song's end");
    const ShowSong::Bar& b = song_.bars[bar];
    if (beat < 0 || beat >= b.beats) throw Bad("\"" + word + "\": that bar has " + std::to_string(b.beats) + " beats");
    return b.t + (song_.bars[bar + 1].t - b.t) * beat / b.beats;
  }
  static std::pair<int, int> BarAndBeat(std::string_view s, const std::string& word) {
    const size_t dot = s.find('.');
    const auto bar = Whole(s.substr(0, dot));
    const auto beat = dot == std::string_view::npos ? std::optional<int>() : Whole(s.substr(dot + 1));
    constexpr int kMost = 100000;
    if (!bar || *bar > kMost || beat.value_or(0) > kMost || beat.value_or(0) < 0 ||
        (dot != std::string_view::npos && !beat))
      throw Bad("\"" + word + "\" is not a time");
    return {*bar, beat.value_or(-1)};
  }

  uint32_t Time(const std::string& word) const {
    double t = 0;
    if (word[0] == '@') {
      std::string_view name = std::string_view(word).substr(1), plus;
      if (const size_t at = name.rfind('+'); at != std::string_view::npos)
        plus = name.substr(at + 1), name = name.substr(0, at);
      int nth = 1;
      if (const size_t at = name.rfind('#'); at != std::string_view::npos) {
        nth = Whole(name.substr(at + 1)).value_or(0);
        name = name.substr(0, at);
      }
      // A name of several words is written with "_".
      const double* start = nullptr;
      int seen = 0;
      for (const auto& [s, n] : sections_) {
        std::string plain = n;
        std::replace(plain.begin(), plain.end(), ' ', '_');
        if (plain == name && ++seen == nth) start = &s;
      }
      if (!start) throw Bad("no section \"" + word + "\"");
      t = *start;
      if (!plus.empty()) {
        const auto [bars, beats] = BarAndBeat(plus, word);
        size_t bar = 0;
        while (bar + 1 < song_.bars.size() && song_.bars[bar + 1].t <= t + 20) ++bar;
        if (bar >= song_.bars.size() || bars < 0) throw Bad("\"" + word + "\" is not a time");
        // From the section's own place in its bar.
        const ShowSong::Bar& b = song_.bars[bar];
        const double length = bar + 1 < song_.bars.size() ? song_.bars[bar + 1].t - b.t : 1;
        const int beat = int(std::lround((t - b.t) / length * b.beats)) + std::max(beats, 0);
        size_t to = bar + size_t(bars);
        int left = beat;
        while (to < song_.bars.size() && left >= song_.bars[to].beats) left -= song_.bars[to++].beats;
        t = At(to, left, word);
      }
    } else if (word.back() == 's') {
      const auto v = Number(std::string_view(word).substr(0, word.size() - 1));
      if (!v || *v < 0) throw Bad("\"" + word + "\" is not a time");
      t = *v * 1000;
    } else {
      const auto [bar, beat] = BarAndBeat(word, word);
      if (bar < 1 || beat == 0) throw Bad("\"" + word + "\": bars and beats are counted from 1");
      t = At(size_t(bar) - 1, std::max(beat, 1) - 1, word);
    }
    if (t >= end_) throw Bad("\"" + word + "\" is after the song's end");
    // A chart may begin before its audio: its first bar is not in the song then.
    if (std::llround(t) < 0) throw Bad("\"" + word + "\" is before the song's start (0s)");
    return uint32_t(std::llround(t));
  }

  void Order(std::vector<std::string> w) {
    const uint32_t t = Time(w[0]);
    if (!Fits(1)) return;
    std::optional<uint32_t> until;
    std::optional<std::string> fade;
    if (w.size() > 3 && w[1] == "black" && w[w.size() - 2] == "fade") {
      fade = w.back();
      w.resize(w.size() - 2);
    }
    if (w.size() > 3 && w[w.size() - 2] == "until") {
      until = Time(w.back());
      if (*until <= t) throw Bad("\"until\" is not after the start");
      w.resize(w.size() - 2);
    }
    if (w.size() > 1 && (w[1] == "black" || w[1] == "tint" || w[1] == "flash")) {
      AddFade(w, t, until, fade);
      return;
    }
    if (w.size() < 3) throw Bad(w.size() < 2 ? "a time with nothing to do" : "\"" + w[1] + "\" of what?");
    const std::string& what = w[1];
    const auto most = [&](size_t n) {
      if (w.size() > n) throw Bad("\"" + w[n] + "\" is not understood here");
    };
    const auto at_once = [&] {
      if (until) throw Bad("\"" + what + "\" takes no \"until\"");
    };
    if (what == "camera") {
      Camera(w, t, until);
    } else if (what == "zoom") {
      at_once();
      Zoom(w, t);
    } else if (what == "light") {
      most(3);
      if (w[2] == "next") {
        at_once();
        lights_.push_back({t, kPicture, 60, line_});
      } else {
        moods_.push_back({t, until, Find(kMoods, w[2], "light"), line_});
      }
    } else if (what == "filter") {
      most(3);
      const auto it =
          std::find_if(std::begin(kFilters), std::end(kFilters), [&](const auto& f) { return w[2] == f.first; });
      if (it == std::end(kFilters)) throw Bad("no filter is called \"" + w[2] + "\"");
      if (!until) throw Bad("a filter must have an \"until\"");
      if (*until - t < kShortestFilter) throw Bad("a filter of less than 0.5s would be a flash");
      filters_.push_back({t, *until, it->second, line_});
    } else if (what == "color") {
      most(3);
      colors_.push_back({t, until, w[2] == "off" ? kColorOff : ColorAt(w[2], kWhite)});
    } else if (what == "spot") {
      most(4);
      if (w[2] == "color") {
        at_once();
        if (w.size() < 4) throw Bad("a spot's color is not said");
        spots_.push_back({t, ColorAt(w[3], kWhiteSpot), 100});
      } else {
        const uint32_t on = Find(kSpots, w[2], "member");
        const std::string how = w.size() > 3 ? w[3] : "on";
        if (how != "on" && how != "off") throw Bad("a spot is \"on\" or \"off\"");
        if (how == "off") at_once();
        spots_.push_back({t, how == "on" ? on : on - 1, 100});
        if (until) spots_.push_back({*until, on - 1, 100});
      }
    } else if (what == "fire") {
      at_once();
      std::vector<Light> all;
      for (size_t i = 2; i < w.size(); ++i) all.push_back({t, Find(kFires, w[i], "fire"), 100});
      if (!Fits(all.size())) return;
      orders_ += all.size() - 1;
      fires_.insert(fires_.end(), all.begin(), all.end());
    } else if (what == "crowd") {
      at_once();
      most(3);
      crowd_.push_back({t, Find(kCrowd, w[2], "sound of the crowd"), 100});
    } else if (what == "loop") {
      most(4);
      const size_t who = w[2] == "guitarist" ? 0 : w[2] == "bassist" ? 1 : w[2] == "singer" ? 2 : 3;
      if (who == 3) throw Bad("\"" + w[2] + "\" has no loops: guitarist, bassist or singer");
      if (w.size() < 4) throw Bad("which loop is not said");
      loops_[who].push_back({t, until, LoopOf(who, w[3])});
    } else {
      throw Bad("\"" + what + "\" is not understood");
    }
  }

  void Camera(const std::vector<std::string>& w, uint32_t t, std::optional<uint32_t> until) {
    if (w.size() > 4) throw Bad("\"" + w[4] + "\" is not understood here");
    uint32_t shot = 0;
    if (w[2] == "shot") {
      const auto n = w.size() > 3 ? Whole(w[3]) : std::nullopt;
      if (!n || !kShots.count(uint32_t(*n))) throw Bad("that number is no shot a song without clips can use");
      shot = uint32_t(*n);
    } else if (w[2] == "crowd") {
      if (w.size() > 3) throw Bad("\"" + w[3] + "\" is not understood here");
      shot = 43;
    } else if (w[2] == "stage") {
      shot = w.size() > 3 ? Find(kStageShots, w[3], "shot of the stage") : kLongShot;
    } else if (w.size() > 3 && w[3] == "solo") {
      shot = Find(kSolos, w[2], "member");
    } else {
      shot = Find(kMembers, w[2], "camera") + (w.size() > 3 ? Find(kMemberShots, w[3], "shot of a member") : 0);
    }
    if (kFromTheBack.count(shot)) Say("this shot looks from the back of the stage");
    shots_.push_back({t, until, shot});
    shot_lines_.emplace_back(t, line_);
  }

  void Zoom(const std::vector<std::string>& w, uint32_t t) {
    if (w[2] != "in" && w[2] != "out") throw Bad("a zoom is \"in\" or \"out\"");
    bool slow = false;
    float frames = 0;
    for (size_t i = 3; i < w.size(); ++i) {
      std::string_view s = w[i];
      if (s == "quick" || s == "slow") {
        slow = s == "slow";
        continue;
      }
      const auto v = s.back() == 's' ? Number(s.substr(0, s.size() - 1)) : std::nullopt;
      if (!v || *v <= 0 || *v > 10) throw Bad("\"" + w[i] + "\" is not a zoom's length (0.1s to 10s)");
      frames = float(*v * 30);
    }
    ShowEvent e;
    e.t = t;
    e.script = kZoomScript;
    e.params = {{"type", "zoom_" + w[2] + (slow ? "_slow_large" : "_quick_small"), 0},
                {"time", "",
                 frames > 0 ? frames
                 : slow     ? 50.0f
                            : 10.0f}};
    zooms_.push_back(std::move(e));
  }

  enum class Layer { kTint, kFlash, kBlack };  // the later one over the earlier
  struct Fade {
    uint32_t t = 0, hold = 0, end = 0;  // on, begins to go, and gone
    Layer layer = Layer::kTint;
    float alpha = 1, out = 0;  // the seconds it takes to go
    uint32_t full = 0;         // a black's: when it has come
    int line = 0;
    bool timed = false;        // says how long it takes to come
    uint32_t color = 0;        // of kLayerColors
  };

  void AddFade(const std::vector<std::string>& w, uint32_t t, std::optional<uint32_t> until,
               const std::optional<std::string>& fade) {
    Fade f;
    f.t = f.full = t;
    f.line = line_;
    size_t i = 2;
    if (w[1] == "black") {
      f.layer = Layer::kBlack;
    } else {
      if (w.size() < 3) throw Bad("the color of this " + w[1] + " is not said");
      f.color = ColorAt(w[i++], 0);
    }
    if (w[1] == "flash") {
      if (until) throw Bad("a flash takes a length (0.1s to 1s), no \"until\"");
      f.layer = Layer::kFlash;
      f.alpha = 0.9f;
      f.out = 0.35f;
      if (i < w.size()) {
        const auto v = w[i].back() == 's' ? Number(std::string_view(w[i]).substr(0, w[i].size() - 1)) : std::nullopt;
        if (!v || *v < 0.1 || *v > 1) throw Bad("\"" + w[i] + "\" is not a flash's length (0.1s to 1s)");
        f.out = float(*v);
        ++i;
      }
      f.hold = t + kFlashHold;
      f.end = f.hold + uint32_t(std::lround(f.out * 1000));
      if (f.end >= end_) throw Bad("this flash ends after the song's end");
    } else {
      if (!until) throw Bad("a " + w[1] + " must have an \"until\"");
      if (*until - t < kShortestFade) throw Bad("a " + w[1] + " of less than 0.1s would be a flash");
      if (f.layer == Layer::kBlack) {
        f.hold = f.end = *until;
        const uint32_t length = *until - t;
        if (fade) {
          const std::string_view number = std::string_view(*fade).substr(0, fade->size() - 1);
          const auto v = fade->back() == 's' ? Number(number) : std::nullopt;
          if (!v || *v < 0 || *v > 5) throw Bad("\"" + *fade + "\" is not a black's fade (0s to 5s)");
          const uint32_t ms = uint32_t(std::lround(*v * 1000));
          if (ms > 0 && ms + kShortestFade > length) throw Bad("this black's fade leaves less than 0.1s of black");
          f.full += ms;
          f.timed = true;
        } else if (length > kCutUnderBlack) {
          f.full += std::min(kBlackFade, length - kCutUnderBlack);
        }
      } else {
        f.hold = *until;
        f.end = *until + 100;
        f.alpha = 0.3f;
        f.out = 0.1f;
        if (i < w.size()) {
          const auto v = w[i].back() == '%' ? Number(std::string_view(w[i]).substr(0, w[i].size() - 1)) : std::nullopt;
          if (!v || *v < 5 || *v > 60) throw Bad("\"" + w[i] + "\" is not a tint's strength (5% to 60%)");
          f.alpha = float(*v / 100);
          ++i;
        }
      }
    }
    if (i < w.size()) throw Bad("\"" + w[i] + "\" is not understood here");
    // Any second with this one in it.
    std::vector<uint32_t> times{t};
    for (const Fade& o : fades_) times.push_back(o.t);
    std::sort(times.begin(), times.end());
    for (size_t k = 0; k + kMostFades < times.size(); ++k) {
      const uint32_t first = times[k], last = times[k + kMostFades];
      if (last - first < 1000 && t >= first && t <= last)
        throw Bad("more than three of black, tint and flash start within a second: flashing harms some eyes");
    }
    fades_.push_back(f);
  }

  ShowEvent FadeOn(uint32_t t, const Fade& f, float seconds) const {
    ShowEvent e;
    e.t = t;
    e.script = kFadeScript;
    e.params = {{"", "on"}, {"id", kFadeId}, {"time", "", seconds}, {"alpha", "", f.alpha}, {"z_priority", "", -5, false, true}};
    if (f.layer != Layer::kBlack) {
      const uint32_t(&c)[3] = kLayerColors[f.color];
      e.params.push_back({"texture", "white"});
      e.params.push_back({"rgba", "", 0, false, false, {c[0], c[1], c[2], 255}});
    }
    return e;
  }
  static ShowEvent FadeOff(uint32_t t, float seconds) {
    ShowEvent e;
    e.t = t;
    e.script = kFadeScript;
    e.params = {{"", "off"}, {"id", kFadeId}, {"time", "", seconds}};
    return e;
  }

  struct Filter {
    uint32_t t = 0, until = 0;
    std::string value;
    int line = 0;
  };
  // A sudden change of the whole picture: the layer comes on, also when it comes back, or another filter or mood does.
  struct Change {
    uint32_t t = 0;
    int line = 0;
  };

  // One layer for all: what shows at each moment, and the orders that change it. `changes`: each time it comes on.
  std::vector<ShowEvent> Layers(std::vector<Fade> fades, std::vector<Change>& changes) const {
    std::vector<ShowEvent> out;
    if (fades.empty()) return out;
    // Two of the same look that meet are one: the stage must not show between them.
    std::stable_sort(fades.begin(), fades.end(), [](const Fade& a, const Fade& b) { return a.t < b.t; });
    for (size_t i = 0; i < fades.size(); ++i) {
      Fade& f = fades[i];
      for (size_t k = i + 1; k < fades.size() && f.layer != Layer::kFlash;) {
        const Fade& o = fades[k];
        if (o.layer != f.layer || o.color != f.color || o.alpha != f.alpha || o.t > f.end) {
          ++k;
          continue;
        }
        if (o.end > f.end) f.hold = o.hold, f.end = o.end;
        f.full = std::min(f.full, o.full);
        fades.erase(fades.begin() + std::ptrdiff_t(k));
        k = i + 1;
      }
    }
    std::set<uint32_t> times;
    for (const Fade& f : fades) times.insert({f.t, f.end});
    struct Shown {
      uint32_t t, end;
      const Fade* f;
      bool lit = false;
    };
    std::vector<Shown> shown;
    for (auto it = times.begin(); std::next(it) != times.end(); ++it) {
      const Fade* top = nullptr;
      for (const Fade& f : fades) {
        if (f.t > *it || f.end <= *it) continue;
        if (!top || f.layer > top->layer || (f.layer == top->layer && f.t >= top->t)) top = &f;
      }
      if (!top) continue;
      if (!shown.empty() && shown.back().f == top && shown.back().end == *it)
        shown.back().end = *std::next(it);
      else
        shown.push_back({*it, *std::next(it), top});
    }
    // What is left of a flash is no flash.
    std::erase_if(shown, [](const Shown& s) { return s.f->layer == Layer::kFlash && s.f->t != s.t; });
    // One that was over another, or that ends as another starts, has its whole time: the later one waits until it is gone.
    const auto waits = [&](size_t k) {
      return k > 0 && k < shown.size() && shown[k - 1].end == shown[k].t &&
             (shown[k].f->t != shown[k].t || shown[k - 1].f->layer > shown[k].f->layer);
    };
    // A tint that would come back after a flash or a tint, just before something else, is never drawn.
    for (size_t k = 1; k + 1 < shown.size(); ++k) {
      if (shown[k].f->layer != Layer::kTint || shown[k - 1].f->layer == Layer::kBlack || !waits(k)) continue;
      if (!waits(k + 1) && shown[k + 1].t - shown[k].t < kFadeGap)
        shown.erase(shown.begin() + std::ptrdiff_t(k));
    }
    uint32_t free = 0;  // when the layer can take a color again
    for (size_t i = 0; i < shown.size(); ++i) {
      const Fade& f = *shown[i].f;
      const uint32_t on = std::max(shown[i].t + (waits(i) ? kFadeGap : 0), free);
      const uint32_t hold = f.layer == Layer::kFlash ? on + kFlashHold : f.hold;
      // A flash that had to wait has its length all the same.
      const uint32_t end = f.layer == Layer::kFlash && f.end == shown[i].end
                               ? std::max(f.end, hold + uint32_t(std::lround(f.out * 1000)))
                               : shown[i].end;
      const Shown* next = i + 1 < shown.size() ? &shown[i + 1] : nullptr;
      // Another takes the layer from this one, which goes just before; also for one that starts too soon after its end,
      // but a black has its whole time.
      const bool taken = next && (next->t == shown[i].end ? !waits(i + 1)
                                                          : f.layer != Layer::kBlack && next->t < end + kFadeGap);
      const uint32_t gone = taken ? next->t - std::min(kFadeGap, next->t) : end;
      changes.push_back({on, f.line});
      if (gone <= on || hold <= on) continue;
      // Of a tint or a flash that would show only for an instant between others, nothing; it counts all the same.
      if (f.layer != Layer::kBlack && gone - on < kShortestFade) continue;
      // The layer has one colour: over a tint, or a flash that is not gone yet, a black comes at once.
      const auto still = [&](const Shown& was) {
        const uint32_t end = was.f->layer == Layer::kFlash ? was.f->end : was.f->hold;
        return was.lit && was.end == shown[i].t && end > shown[i].t;
      };
      const bool over = i > 0 && still(shown[i - 1]);
      const float in = f.layer == Layer::kBlack && f.full > on && !over ? float(f.full - on) / 1000 : 0;
      shown[i].lit = true;
      free = gone + kFadeGap;
      out.push_back(FadeOn(on, f, in));
      if (hold < gone || (hold == gone && !taken)) out.push_back(FadeOff(hold, f.out));
      if (f.end > gone || taken) out.push_back(FadeOff(gone, 0));
    }
    return out;
  }

  // The moods as they follow one another: `made` with the file's over them.
  Timed<uint32_t> Moods(const Timed<uint32_t>& made) const {
    Stays<uint32_t> orders = moods_;
    Sort(orders);
    // Two moods may share the start (the wait's, then dark): the file's orders go after them.
    for (Stay<uint32_t>& m : orders) m.t = std::max(m.t, 2u);
    return Over<uint32_t>(made, orders, end_, std::nullopt);
  }
  // Those the file asks for or gives back, and each "next". Not the made show's own, nor a mood's pictures on the beat.
  void MoodChanges(std::vector<Change>& changes) const {
    Timed<uint32_t> made;
    for (size_t i = 0; i + 1 < show_.lights.size(); i += 2) {
      const uint32_t t = show_.lights[i], note = NoteOf(show_.lights[i + 1]);
      if (IsMood(note) && (t <= 1 || !Replaced("lights"))) made.emplace_back(t, note);
    }
    for (const auto& now : Moods(made)) {
      int line = 0;
      for (const Stay<uint32_t>& m : moods_) {
        if (std::max(m.t, 2u) == now.first || m.until == now.first) line = std::max(line, m.line);
      }
      if (line) changes.push_back({now.first, line});
    }
    for (const Light& l : lights_) {
      if (l.note == kPicture && l.line) changes.push_back({l.t, l.line});
    }
  }

  // All that is counted, a strobe's own steps apart, in the order of time.
  std::vector<Change> Changes() const {
    std::vector<Change> all;
    Layers(fades_, all);
    FilterEvents(all);
    MoodChanges(all);
    std::stable_sort(all.begin(), all.end(), [](const Change& a, const Change& b) { return a.t < b.t; });
    return all;
  }

  // No more than three sudden changes may start within a second as they are seen: a tint that comes back after a flash
  // is one too, though no order starts there. Of those in a second with more, the order last in the file is refused.
  // A strobe's steps are never the reason: they go where there is room (StrobeSteps).
  void LimitChanges() {
    for (;;) {
      const std::vector<Change> all = Changes();
      std::set<int> refused;
      for (size_t k = 0; k + kMostFades < all.size();) {
        if (all[k + kMostFades].t - all[k].t >= 1000) {
          ++k;
          continue;
        }
        int last = 0;
        for (size_t i = k; i <= k + kMostFades; ++i) last = std::max(last, all[i].line);
        refused.insert(last);
        k += kMostFades + 1;
      }
      if (refused.empty()) return;
      std::erase_if(fades_, [&](const Fade& f) { return refused.count(f.line) != 0; });
      std::erase_if(filters_, [&](const Filter& f) { return refused.count(f.line) != 0; });
      std::erase_if(moods_, [&](const auto& m) { return refused.count(m.line) != 0; });
      std::erase_if(lights_, [&](const Light& l) { return refused.count(l.line) != 0; });
      for (const int line : refused) {
        line_ = line;
        Say("more than three sudden changes of the picture (black, tint, flash, filter, light, or one that comes "
            "back) would come within a second: flashing harms some eyes");
      }
    }
  }

  void WriteFades() {
    std::vector<Change> changes;
    const auto events = Layers(fades_, changes);
    show_.events.insert(show_.events.end(), events.begin(), events.end());
    for (const Fade& f : fades_) {
      if (!f.timed || f.full == f.t) continue;
      const bool at_once = std::any_of(events.begin(), events.end(), [&](const ShowEvent& e) {
        return e.t == f.t && e.params[0].name == "on" && e.params[2].number == 0;
      });
      if (!at_once) continue;
      line_ = f.line;
      Say("over a tint or a flash a black comes at once, without its fade");
    }
  }

  // Of two filters on at once, the one that started last; then the other again.
  std::vector<ShowEvent> FilterEvents(std::vector<Change>& changes) const {
    std::vector<ShowEvent> out;
    std::set<uint32_t> times;
    for (const Filter& f : filters_) times.insert({f.t, f.until});
    std::string now = "default";
    for (const uint32_t t : times) {
      const Filter* on = nullptr;
      for (const Filter& f : filters_) {
        if (f.t <= t && f.until > t && (!on || f.t >= on->t)) on = &f;
      }
      const std::string name = on ? on->value : "default";
      if (name == now) continue;
      now = name;
      if (on) changes.push_back({t, on->line});
      ShowEvent e;
      e.t = t;
      e.script = kFilterScript;
      e.params = {{"look", "ghm"}, {"filter", name}};
      out.push_back(std::move(e));
    }
    return out;
  }
  void WriteFilters() {
    std::vector<Change> changes;
    const auto events = FilterEvents(changes);
    show_.events.insert(show_.events.end(), events.begin(), events.end());
  }

  // The members get different ones of those that fit.
  Loop LoopOf(size_t who, const std::string& word) const {
    if (word == "wait" && who < 2) return WaitingLoop(who == 1);
    if (word == "calm" || word == "lively" || word == "wait") {
      const double bpm = song_.beats.size() > 1 ? 60000.0 * double(song_.beats.size() - 1) /
                                                      std::max(1.0, double(song_.beats.back()) - song_.beats.front())
                                                : 120.0;
      const LoopKind kind = who < 2 ? LoopKind::kGuitar : word == "wait" ? LoopKind::kSilent : LoopKind::kSings;
      const auto fit = LoopsFor(kind, song_.genre, bpm, word == "lively");
      if (!fit.empty()) return fit[who % fit.size()];
    }
    // Only those that bring their cameras: a song that lists another never loads.
    if (const auto loop = KnownLoop(word, who == 2)) return *loop;
    throw Bad("no loop of that member is called \"" + word + "\"");
  }

  bool Replaced(const char* kind) const { return replace_.count(kind) != 0; }

  double BeatMs(double t) const {
    const auto it =
        std::upper_bound(song_.beats.begin(), song_.beats.end(), t, [](double x, uint32_t b) { return x < b; });
    if (it == song_.beats.begin() || it == song_.beats.end()) return 500;
    return std::clamp(double(*it) - *(it - 1), 120.0, 4000.0);
  }

  template <typename T>
  static void Sort(Stays<T>& orders) {
    std::stable_sort(orders.begin(), orders.end(), [](const auto& a, const auto& b) { return a.t < b.t; });
  }

  // The shot given for a black's end is cut to while it is still black: at the end itself the shot before was seen.
  void CutUnderBlacks() {
    for (Stay<uint32_t>& s : shots_) {
      for (const Fade& f : fades_) {
        if (f.layer != Layer::kBlack || f.end != s.t || f.end - f.full < kCutUnderBlack) continue;
        for (auto& [t, line] : shot_lines_) {
          if (t == s.t) t -= kCutUnderBlack;
        }
        s.t -= kCutUnderBlack;
        break;
      }
    }
  }

  void Write() {
    LimitChanges();
    SlowMadeStrobes();
    CutUnderBlacks();
    WriteCameras();
    WriteLights();
    WriteCrowd();
    WriteLoops();
    WriteFades();
    WriteFilters();
    std::stable_sort(show_.events.begin(), show_.events.end(),
                     [](const ShowEvent& a, const ShowEvent& b) { return a.t < b.t; });
  }

  void WriteCameras() {
    const auto zoom = [](const ShowEvent& e) { return e.script == kZoomScript; };
    if (Replaced("zooms")) std::erase_if(show_.events, zoom);
    if (!shots_.empty() || Replaced("cameras")) {
      Sort(shots_);
      Timed<uint32_t> made;
      if (Replaced("cameras")) {
        made.emplace_back(0, kLongShot);
        std::erase_if(show_.events, zoom);  // they were for the cuts that go
      } else {
        for (const StageShow::Cut& c : show_.cuts) made.emplace_back(c.t, c.shot);
      }
      // A made shot of less than this is a flash.
      const Timed<uint32_t> cuts = Over<uint32_t>(made, shots_, end_, std::nullopt, 450);
      const auto line = [&](uint32_t t) {
        const auto it =
            std::find_if(shot_lines_.begin(), shot_lines_.end(), [&](const auto& s) { return s.first == t; });
        return it == shot_lines_.end() ? 0 : it->second;
      };
      show_.cuts.clear();
      for (size_t i = 0; i < cuts.size(); ++i) {
        const uint32_t stop = i + 1 < cuts.size() ? cuts[i + 1].first : end_;
        if (stop <= cuts[i].first) continue;
        const uint32_t length = stop - cuts[i].first;
        // In equal parts: none is a flash.
        const uint32_t parts = (length + kLongestCut - 1) / kLongestCut;
        for (uint32_t p = 0; p < parts; ++p) {
          const uint32_t from = uint32_t(uint64_t(length) * p / parts);
          const uint32_t to = uint32_t(uint64_t(length) * (p + 1) / parts);
          show_.cuts.push_back({cuts[i].first + from, to - from, cuts[i].second});
        }
        if (length <= 10000) continue;
        if ((line_ = line(cuts[i].first))) {
          Say("this shot stays on for over ten seconds");
        } else if (Replaced("cameras")) {
          Remark("no camera is given from " + std::to_string(cuts[i].first / 1000) + "s to " +
                 std::to_string(stop / 1000) + "s: one shot stays on for over ten seconds");
        }
      }
      // A made zoom is its cut's: gone where a shot of the file is on.
      std::erase_if(show_.events, [&](const ShowEvent& e) {
        if (!zoom(e)) return false;
        const auto on =
            std::upper_bound(cuts.begin(), cuts.end(), e.t, [](uint32_t t, const auto& c) { return t < c.first; });
        return on != cuts.begin() && line((on - 1)->first) != 0;
      });
    }
    show_.events.insert(show_.events.end(), zooms_.begin(), zooms_.end());
  }

  struct Light {
    uint32_t t = 0, note = 0;
    double length = 100;
    int line = 0;  // of a "next"
  };
  static uint32_t Word(const Light& l) {
    return 100u << 24 | l.note << 16 | uint32_t(std::clamp(l.length, 1.0, 65535.0));
  }
  static uint32_t NoteOf(uint32_t word) { return word >> 16 & 0xFF; }
  static bool IsMood(uint32_t note) { return note >= kFirstMood && note <= kLastMood; }

  // The pictures of a mood, by the rules of the made show's (stage_show.cpp): on the beat, a calm mood's every other
  // one. A strobe's are StrobeSteps.
  void Pictures(uint32_t from, uint32_t to, uint32_t mood) {
    if (mood == kFlareMood || mood == kBlackout) return;
    const double beat = BeatMs(from);
    const bool calm = mood == 71 || mood == 73 || mood == 74 || mood == 79;
    const size_t every = (beat < 340 ? 2u : 1u) * (calm ? 2u : 1u);
    size_t k = 0;
    for (auto b = std::lower_bound(song_.beats.begin(), song_.beats.end(), from); b != song_.beats.end() && *b < to;
         ++b, ++k) {
      if (k % every == 0) lights_.push_back({*b, kPicture, beat * (calm ? 0.9 : 0.12)});
    }
  }

  // The made show's strobes keep to the limit by themselves: a step that breaks it with the file's changes goes.
  void SlowMadeStrobes() {
    const std::vector<Change> changes = Changes();
    if (changes.empty()) return;
    std::vector<uint32_t>& notes = show_.lights;
    std::vector<bool> step(notes.size());  // a picture under the strobe's mood
    uint32_t mood = 0;
    for (size_t i = 0; i + 1 < notes.size(); i += 2) {
      const uint32_t note = NoteOf(notes[i + 1]);
      if (IsMood(note)) mood = note;
      step[i] = note == kPicture && mood == kStrobeMood;
    }
    std::vector<uint32_t> seen;
    for (const Change& c : changes) seen.push_back(c.t);
    for (size_t i = 0; i + 1 < notes.size(); i += 2) {
      if (IsMood(NoteOf(notes[i + 1])) || (NoteOf(notes[i + 1]) == kPicture && !step[i])) seen.push_back(notes[i]);
    }
    std::sort(seen.begin(), seen.end());
    seen.erase(std::unique(seen.begin(), seen.end()), seen.end());
    std::vector<uint32_t> kept;
    for (size_t i = 0; i + 1 < notes.size(); i += 2) {
      if (!step[i] || AddChange(seen, notes[i])) kept.insert(kept.end(), {notes[i], notes[i + 1]});
    }
    notes = std::move(kept);
  }

  void WriteLights() {
    std::vector<uint32_t>& notes = show_.lights;
    if (moods_.empty() && colors_.empty() && lights_.empty() && spots_.empty() && fires_.empty() &&
        !Replaced("lights") && !Replaced("colors") && !Replaced("spots") && !Replaced("fires")) {
      return;
    }
    std::vector<uint32_t> seen;  // the times a strobe's steps give way to
    for (const Change& c : Changes()) seen.push_back(c.t);
    Sort(colors_);
    Timed<uint32_t> all, moods, colors;  // the words, the moods' and the colours' notes
    for (size_t i = 0; i + 1 < notes.size(); i += 2) {
      const uint32_t t = notes[i], note = NoteOf(notes[i + 1]);
      const bool start = t <= 1;  // how every song begins: the mood of the wait, then dark
      if (IsMood(note) || note == kPicture) {
        if (Replaced("lights") && !start) continue;
        if (IsMood(note)) {
          moods.emplace_back(t, note);
          continue;
        }
      } else if (note >= kColorOff && note <= kLastColor) {
        if (!Replaced("colors")) colors.emplace_back(t, note);
        continue;
      } else if ((note >= kFirstSpot && note <= kLastSpot && Replaced("spots")) ||
                 (note >= kFirstFire && note <= kLastFire && Replaced("fires"))) {
        continue;
      }
      all.emplace_back(t, notes[i + 1]);
    }
    const Timed<uint32_t> now = Moods(moods);
    std::vector<std::pair<uint32_t, uint32_t>> strobes;
    for (size_t i = 0; i < now.size(); ++i) {
      const uint32_t t = now[i].first, stop = i + 1 < now.size() ? now[i + 1].first : end_;
      seen.push_back(t);
      const bool ours = std::any_of(moods_.begin(), moods_.end(), [&](const auto& m) { return std::max(m.t, 2u) == t; });
      if (!ours) continue;
      // The made show's pictures go on under a mood of the file, but not in a strobe; without them they are made here.
      if (now[i].second == kStrobeMood) {
        std::erase_if(all, [&](const auto& a) { return a.first >= t && a.first < stop && NoteOf(a.second) == kPicture; });
        strobes.emplace_back(t, stop);
      } else if (Replaced("lights")) {
        Pictures(t, stop, now[i].second);
      }
    }
    for (const auto& [t, word] : all) {
      if (NoteOf(word) == kPicture) seen.push_back(t);
    }
    for (const Light& l : lights_) {
      if (l.note == kPicture) seen.push_back(l.t);
    }
    std::sort(seen.begin(), seen.end());
    seen.erase(std::unique(seen.begin(), seen.end()), seen.end());
    for (const auto& [from, to] : strobes) {
      for (const uint32_t t : StrobeSteps(from, to, BeatMs(from), seen)) lights_.push_back({t, kPicture, kStepLength});
    }
    for (const auto& [t, note] : Over<uint32_t>(colors, colors_, end_, kColorOff)) lights_.push_back({t, note, 100});
    lights_.insert(lights_.end(), spots_.begin(), spots_.end());
    lights_.insert(lights_.end(), fires_.begin(), fires_.end());
    for (const Light& l : lights_) all.emplace_back(l.t, Word(l));
    for (const auto& [t, note] : now) all.emplace_back(t, Word({t, note, 100}));
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) {
      return a.first != b.first ? a.first < b.first : IsMood(NoteOf(a.second)) > IsMood(NoteOf(b.second));
    });
    notes.clear();
    for (const auto& [t, word] : all) notes.push_back(t), notes.push_back(word);
  }

  void WriteCrowd() {
    if (crowd_.empty() && !Replaced("crowd")) return;
    Timed<uint32_t> all;
    for (size_t i = 0; i + 1 < show_.crowd.size() && !Replaced("crowd"); i += 2)
      all.emplace_back(show_.crowd[i], show_.crowd[i + 1]);
    for (const Light& c : crowd_) all.emplace_back(c.t, Word(c));
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    show_.crowd.clear();
    for (const auto& [t, word] : all) show_.crowd.push_back(t), show_.crowd.push_back(word);
  }

  void WriteLoops() {
    static constexpr const char* kNames[] = {"guitarist", "bassist", "vocalist"};
    const auto param = [](const ShowEvent& e, std::string_view key) {
      for (const ShowEvent::Param& p : e.params) {
        if (p.key == key) return p.name;
      }
      return std::string();
    };
    for (size_t who = 0; who < 3; ++who) {
      if (loops_[who].empty() && !Replaced("loops")) continue;
      Sort(loops_[who]);
      Timed<Loop> made;
      std::erase_if(show_.events, [&](const ShowEvent& e) {
        if (e.script != kLoopScript || param(e, "name") != kNames[who]) return false;
        // The first stays: a member has one from the start.
        if (made.empty() || !Replaced("loops")) made.emplace_back(e.t, Loop{param(e, "male"), param(e, "female")});
        return true;
      });
      show_.loops[who] = {};
      for (const auto& [t, loop] : Over<Loop>(made, loops_[who], end_, std::nullopt)) {
        ShowEvent e;
        e.t = t;
        e.script = kLoopScript;
        e.params = {{"name", kNames[who], 0}, {"male", loop.first, 0}, {"female", loop.second, 0}};
        show_.events.push_back(std::move(e));
        for (size_t sex = 0; sex < 2; ++sex) {
          std::vector<std::string>& list = show_.loops[who][sex];
          const std::string& name = sex ? loop.second : loop.first;
          if (std::find(list.begin(), list.end(), name) == list.end()) list.push_back(name);
        }
      }
    }
  }

  const ShowSong& song_;
  StageShow& show_;
  const uint32_t end_;
  int line_ = 0;
  size_t orders_ = 0, remarks_ = 0;
  bool other_format_ = false, full_ = false;
  std::vector<std::string> notes_;
  std::vector<std::pair<double, std::string>> sections_;
  std::set<std::string, std::less<>> replace_;
  Stays<uint32_t> shots_, moods_, colors_;
  std::vector<std::pair<uint32_t, int>> shot_lines_;
  std::array<Stays<Loop>, 3> loops_;
  std::vector<Light> lights_, spots_, fires_, crowd_;
  std::vector<ShowEvent> zooms_;
  std::vector<Fade> fades_;
  std::vector<Filter> filters_;
};

}  // namespace

std::vector<std::string> ApplyStaging(std::string_view text, const ShowSong& song, StageShow& show) {
  if (song.beats.size() < 8 || show.cuts.empty()) return {"the song is too short to stage"};
  return Staging(song, show).Run(text);
}

}  // namespace launcher
