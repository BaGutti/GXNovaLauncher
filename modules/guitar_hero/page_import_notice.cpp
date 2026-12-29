// PLAY's notice of what a newer importer converts better (import_versions.h; clonehero_import.h's versions): the games
// imported from their discs, GHWT:DE's characters and the player's own songs, each with what the new version brings.
// Convert now does what is ticked and then offers to play; Remind me later plays, and asks again the next time the
// launcher opens; Ignore plays, and does not ask again until another version. PLAY never waits for it: what is not known
// yet when PLAY is pressed is not asked about.

#include "guitar_hero.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "game.h"
#include "highway.h"
#include "highway_import.h"
#include "import_versions.h"
#include "install.h"
#include "launcher_log.h"
#include "ui/board.h"

namespace launcher {

namespace fs = std::filesystem;
using namespace ui;

namespace {

static_assert(std::size(GuitarHeroTexts{}.in_news) == size_t(ImportNews::kCount));

// The own songs' look waits this long after the launcher opens or the game ends, for neither to notice it.
constexpr auto kSongsLookDelay = std::chrono::seconds(3);
// Own songs that take longer than this are not ticked until the player does.
constexpr double kSongsByDefault = 600.0;

template <typename... Args>
std::string Text(const char* format, Args... args) {
  const int length = std::snprintf(nullptr, 0, format, args...);
  if (length <= 0) return {};
  std::string result(size_t(length), '\0');
  std::snprintf(result.data(), result.size() + 1, format, args...);
  return result;
}

fs::path PathOf(const std::string& utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }

std::string Eta(const GuitarHeroTexts& t, double seconds) {
  if (seconds < 60) return t.gen_under_min;
  if (seconds >= 3600) return Text(t.gen_hours, seconds / 3600);
  return Text(t.gen_minutes, std::max(1, int(std::lround(seconds / 60))));
}

const SourceGameInfo& InfoOf(SourceGame game) {
  for (const SourceGameInfo& g : SourceGames()) {
    if (g.game == game) return g;
  }
  return SourceGames().front();
}

constexpr ImportKind kKinds[] = {ImportKind::kCharacters, ImportKind::kInstruments, ImportKind::kVenues,
                                 ImportKind::kHighways, ImportKind::kSongs};

const char* KindText(const GuitarHeroTexts& t, ImportKind kind) {
  switch (kind) {
    case ImportKind::kCharacters: return t.import_kind_characters;
    case ImportKind::kInstruments: return t.import_kind_instruments;
    case ImportKind::kVenues: return t.import_kind_venues;
    case ImportKind::kHighways: return t.import_kind_highways;
    case ImportKind::kSongs: return t.import_kind_songs;
  }
  return "";
}

// What the player ignored, by its version: a later one asks again.
std::string IgnoredKey(SourceGame game, ImportKind kind) {
  return std::string(InfoOf(game).id) + "/" + ImportKindName(kind) + ":" + std::to_string(ImporterVersion(game, kind));
}
std::string IgnoredSongs() { return "own-songs:" + CloneHeroVersions(); }

bool Has(const std::vector<std::string>& list, const std::string& name) {
  return std::find(list.begin(), list.end(), name) != list.end();
}

// A song that only a newer version of the launcher's makes worth converting again.
bool Outdated(CloneHeroReason r) {
  return r == CloneHeroReason::kConverter || r == CloneHeroReason::kMeasure || r == CloneHeroReason::kLongChart;
}

}  // namespace

void GuitarHero::LookForOutdatedSongs() {
  if (own_.clonehero_folders.empty() || outdated_songs_looked_ || outdated_songs_job_ || app_.GameRunning() || app_.preparing_ ||
      app_.installing_ || songs_job_ || songs_rescan_job_ || songs_analysis_ || songs_changes_job_) {
    outdated_songs_at_ = std::chrono::steady_clock::now();
    return;
  }
  // Looked at once with these versions and nothing was behind, or the player does not want to hear of it.
  const std::string versions = CloneHeroVersions();
  if (own_.clonehero_checked == versions || Has(own_.import_ignored, IgnoredSongs())) {
    outdated_songs_looked_ = true;
    return;
  }
  if (std::chrono::steady_clock::now() - outdated_songs_at_ < kSongsLookDelay) return;
  std::vector<fs::path> roots;
  for (const std::string& f : own_.clonehero_folders) roots.push_back(PathOf(f));
  outdated_songs_job_ = std::make_unique<OutdatedSongsJob>();
  outdated_songs_job_->result =
      std::async(std::launch::async, [job = outdated_songs_job_.get(), roots, folder = CloneHeroFolder(exe_dir_)] {
        return SurveyCloneHero(roots, folder, job->cancel);
      });
}

void GuitarHero::PollImportNotice() {
  if (!game::kCharacterImport || !game::kHasModPacks) return;
  LookForOutdatedSongs();
  if (outdated_songs_job_ &&
      outdated_songs_job_->result.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    const bool cancelled = outdated_songs_job_->cancel;
    CloneHeroSurvey survey;
    try {
      survey = outdated_songs_job_->result.get();
    } catch (const std::exception& e) {
      survey.error = e.what();
    }
    outdated_songs_job_.reset();
    outdated_songs_at_ = std::chrono::steady_clock::now();
    if (!cancelled) {
      outdated_songs_looked_ = true;
      outdated_songs_.clear();
      for (CloneHeroPending& p : survey.pending) {
        if (Outdated(p.reason)) outdated_songs_.push_back(std::move(p));
      }
      Log("clone hero: %d of %d songs were converted by an older version (%s)", int(outdated_songs_.size()), survey.songs,
          survey.ok ? "compared" : survey.error.c_str());
      // Not looked at again until another version: only when every folder was there to be looked at.
      if (survey.ok && outdated_songs_.empty() && survey.missing.empty()) {
        own_.clonehero_checked = CloneHeroVersions();
        Changed();
      }
    }
  }
  // Convert now: one after another.
  ImportNotice& n = import_notice_;
  if (!n.working || character_import_ || songs_job_ || songs_rescan_ || dlc_index_job_.valid()) return;
  if (n.waiting) {
    // The one that ended (PollCharacters, PollCloneHero): what they say of it.
    ImportNotice::Row& row = n.rows[n.at];
    const bool songs = row.own_songs;
    row.done = true;
    row.ok = !n.cancelled && (songs ? !songs_notice_error_ : !characters_notice_error_);
    row.result = songs ? songs_notice_ : characters_notice_;
    n.waiting = false;
    ++n.at;
  }
  while (n.at < n.rows.size() && !n.cancelled) {
    ImportNotice::Row& row = n.rows[n.at];
    if (row.on && (row.own_songs || !row.source.empty())) {
      if (row.own_songs) {
        auto choice = std::make_shared<CloneHeroChoice>();
        for (const CloneHeroPending& p : outdated_songs_) choice->folders.insert(CloneHeroFolderKey(p.folder));
        outdated_songs_.clear();
        StartCloneHero(std::move(choice));
        n.waiting = songs_job_ || songs_rescan_;
      } else {
        const std::string pack = PackFolderName(row.game);
        n.pack_on = mod_packs_ && std::any_of(mod_packs_->packs.begin(), mod_packs_->packs.end(),
                                              [&](const ModPack& p) { return p.folder == pack && p.on; });
        StartCharacterImport(row.game, row.source, row.what);
        n.waiting = character_import_ != nullptr;
      }
      if (n.waiting) return;
    }
    ++n.at;
  }
  n.working = false;
  n.finished = true;
}

bool GuitarHero::AsksBeforePlay() {
  ImportNotice& n = import_notice_;
  if (n.wanted || n.open) return true;
  if (!game::kCharacterImport || !game::kHasModPacks || import_notice_answered_ || HoldsPlay() || songs_rescan_ ||
      !import_queue_.empty()) {
    return false;
  }
  std::vector<ImportNotice::Row> rows;
  for (const CharacterSource& s : character_sources_ ? *character_sources_ : std::vector<CharacterSource>{}) {
    ImportNotice::Row row;
    row.game = s.game;
    row.name = InfoOf(s.game).name;
    row.what.characters = row.what.instruments = row.what.venues = row.what.highways = row.what.songs = false;
    bool pack = false;
    for (const ImportKind kind : kKinds) {
      if (!Has(s.outdated, ImportKindName(kind)) || Has(own_.import_ignored, IgnoredKey(s.game, kind))) continue;
      row.kinds.push_back(kind);
      const auto from = s.outdated_from.find(ImportKindName(kind));
      for (const ImportNews news : NewsSince(s.game, kind, from == s.outdated_from.end() ? 1 : from->second)) {
        if (std::find(row.news.begin(), row.news.end(), news) == row.news.end()) row.news.push_back(news);
      }
      if (kind == ImportKind::kSongs) row.what.songs = true;
      else pack = true;
    }
    if (row.kinds.empty()) continue;
    if (pack) {
      // The pack is made whole again: every kind it has, not only those behind.
      row.what.characters = !s.looks.empty();
      row.what.instruments = !s.instruments.empty();
      row.what.venues = s.own_venues > 0;
      row.what.highways = s.own_highways > 0 && !own_.highway_folder.empty();
      if (row.what.highways) row.what.highway_folder = highway::PathFromUtf8(own_.highway_folder);
    }
    if (row.what.songs) row.what.songs_folder = DlcFolder(exe_dir_);
    if (!row.what.characters && !row.what.instruments && !row.what.venues && !row.what.highways && !row.what.songs) continue;
    row.source = !s.found.empty() ? s.found : s.last;
    row.on = !row.source.empty();
    rows.push_back(std::move(row));
  }
  if (!outdated_songs_.empty() && !Has(own_.import_ignored, IgnoredSongs())) {
    ImportNotice::Row row;
    row.own_songs = true;
    row.songs = int(outdated_songs_.size());
    for (const CloneHeroPending& p : outdated_songs_) {
      row.seconds += p.seconds;
      ++row.reasons[size_t(p.reason)];
      row.wtde_band = row.wtde_band || (p.wtde && p.reason == CloneHeroReason::kConverter);
    }
    row.on = row.seconds < kSongsByDefault;
    rows.push_back(std::move(row));
  }
  if (rows.empty()) return false;
  std::string what;
  for (const ImportNotice::Row& row : rows) {
    what += what.empty() ? "" : "; ";
    if (row.own_songs) {
      what += std::to_string(row.songs) + " own songs";
      continue;
    }
    what += row.name + ":";
    for (const ImportKind kind : row.kinds) what += std::string(" ") + ImportKindName(kind);
    what += " (" + std::to_string(row.news.size()) + " reasons)";
    if (row.source.empty()) what += " (its files are not known)";
  }
  Log("Play: a newer version converts these better: %s", what.c_str());
  n = ImportNotice{};
  n.rows = std::move(rows);
  n.wanted = true;
  return true;
}

void GuitarHero::IgnoreImportNotice() {
  for (const ImportNotice::Row& row : import_notice_.rows) {
    if (row.own_songs) {
      std::erase_if(own_.import_ignored, [](const std::string& key) { return key.starts_with("own-songs:"); });
      own_.import_ignored.push_back(IgnoredSongs());
      continue;
    }
    for (const ImportKind kind : row.kinds) {
      // An older version's goes.
      const std::string of = std::string(InfoOf(row.game).id) + "/" + ImportKindName(kind) + ":";
      std::erase_if(own_.import_ignored, [&](const std::string& key) { return key.starts_with(of); });
      own_.import_ignored.push_back(IgnoredKey(row.game, kind));
    }
  }
  Changed();
}

bool GuitarHero::TakeNoticeSource(SourceGame game, const std::filesystem::path& source) {
  ImportNotice& n = import_notice_;
  if (!n.open || n.working || n.finished) return false;
  for (ImportNotice::Row& row : n.rows) {
    if (row.own_songs || row.game != game) continue;
    row.source = source;
    row.on = true;
    return true;
  }
  return false;
}

void GuitarHero::DrawImportNotice() {
  ImportNotice& n = import_notice_;
  constexpr const char* kPopup = "##import_notice";
  if (!n.open) {
    if (!n.wanted || app_.GameRunning() || app_.confirm_.open || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
      n.wanted = false;
      return;
    }
    n.wanted = false;
    n.open = true;
    ImGui::OpenPopup(kPopup);
  }
  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(std::min(viewport->Size.x - Px(32), Px(900)),
                                  std::min(viewport->Size.y - Px(32), std::max(n.height, Px(210)))));
  ImGui::PushStyleColor(ImGuiCol_PopupBg, col::kCardRaised);
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, Hex(0x000000, 158));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, Px(18));
  if (ImGui::BeginPopupModal(kPopup, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings)) {
    constexpr Type kTitle{Font::kDisplayMedium, 28};
    constexpr Type kBody{Font::kUiRegular, 17};
    constexpr Type kSmall{Font::kUiRegular, 15};
    constexpr Type kName{Font::kUiSemiBold, 17};
    constexpr Type kCount{Font::kUiSemiBold, 15};
    constexpr ButtonSpec kGhost{ButtonKind::kGhost, {Font::kUiSemiBold, 16}, 42, 18, 10};
    constexpr ButtonSpec kPrimary{ButtonKind::kPrimary, {Font::kUiSemiBold, 16}, 42, 18, 10};
    const GuitarHeroTexts& t = gt();
    const ImVec2 origin = ImGui::GetWindowPos();
    const float left = origin.x + Px(26), width = ImGui::GetWindowWidth() - Px(52), right = left + width;
    float y = origin.y + Px(22);
    enum Step { kChoice, kWorking, kResult };
    const int step = n.working ? kWorking : n.finished ? kResult : kChoice;
    const bool changed = step != n.step;
    n.step = step;
    const bool b = n.opened && (ButtonPressed(PadButton::kB) || ImGui::IsKeyPressed(ImGuiKey_Escape, false));
    bool close = false, play = false;
    ImGuiID focus = 0;

    const char* title = step == kChoice ? t.in_title : step == kWorking ? t.in_working : n.cancelled ? t.in_cancelled : t.in_done;
    y += DrawParagraph(kTitle, ImVec2(left, y), width, 1.2f, col::kText, title) + Px(12);

    const auto name_of = [&](const ImportNotice::Row& row) { return row.own_songs ? std::string(t.gx_custom_songs) : row.name; };
    if (step == kChoice) {
      y += DrawParagraph(kBody, ImVec2(left, y), width, 1.4f, col::kText, t.in_text) + Px(16);
      // The list as tall as fits, the rest scrolled.
      const float foot = Px(16 + 22 * 2 + 18 + 42 + 24 + 16);
      const float room = std::max(Px(160), viewport->Pos.y + viewport->Size.y - Px(16) - foot - y);
      const float list_h = std::min(n.list_height > 0 ? n.list_height : room, room);
      BeginScroll("##notice_rows", ImRect(ImVec2(left, y), ImVec2(right + Px(12), y + list_h)));
      const ImVec2 top = ImGui::GetCursorScreenPos();
      float ry = top.y;
      std::optional<SourceGame> browse;
      int ticked = 0;
      double seconds = 0;
      bool discs = false;
      for (size_t i = 0; i < n.rows.size(); ++i) {
        ImportNotice::Row& row = n.rows[i];
        ImGui::PushID(int(i));
        const bool known = row.own_songs || !row.source.empty();
        // Its name and what is behind, what the new version brings, and where its files are.
        std::string name = name_of(row), brings;
        if (row.own_songs) {
          for (size_t r = 0; r < std::size(row.reasons); ++r) {
            if (!row.reasons[r]) continue;
            brings += (brings.empty() ? "" : "  \xC2\xB7  ") + std::string(t.rs_reason[r]);
            if (row.reasons[r] != row.songs) brings += " (" + CountText(t.n_songs, row.reasons[r]) + ")";
          }
          if (row.wtde_band) brings += (brings.empty() ? "" : "  \xC2\xB7  ") + std::string(t.in_wtde_band);
        } else {
          std::string kinds;
          for (const ImportKind kind : row.kinds) {
            kinds += (kinds.empty() ? "" : ", ") + std::string(KindText(t, kind));
          }
          for (const ImportNews news : row.news) brings += (brings.empty() ? "" : " ") + std::string(t.in_news[size_t(news)]);
          name += "  \xC2\xB7  " + kinds;
        }
        std::string where;
        if (!row.own_songs) {
          const std::string path = known ? highway::Utf8Of(row.source) : std::string();
          where = known ? Text(t.in_from, path.c_str()) : std::string(t.in_no_source);
        }
        std::string at_right;
        if (row.own_songs) {
          at_right = CountText(t.n_songs, row.songs);
          if (row.seconds >= 1) at_right += "  \xC2\xB7  " + Eta(t, row.seconds);
        }
        const char* choose = known ? t.in_other : t.in_choose;
        const float side = row.own_songs ? MeasureText(kCount, at_right).x : ButtonWidth(kGhost, choose);
        const float text_x = left + Px(14 + 32), text_w = right - Px(14 + 20) - side - text_x;
        const float brings_h = DrawParagraph(kSmall, ImVec2(0, 0), text_w, 1.35f, 0, brings, false);
        const float h = Px(12) + LineHeight(kName) + Px(4) + brings_h + (where.empty() ? 0.0f : Px(4) + LineHeight(kSmall)) + Px(12);
        const ImRect r(ImVec2(left, ry), ImVec2(right, ry + h));
        ImGui::SetNextItemAllowOverlap();
        const ItemState state = Item("##row", r);
        const ImGuiID id = ImGui::GetItemID();
        if (!focus) focus = id;
        if (state.pressed) {
          if (known) row.on = !row.on;
          else browse = row.game;
        }
        DrawChoice(r, 12.0f, row.on || state.focused ? 2.0f : 1.0f, row.on, state.hovered);
        if (state.focused) FocusRing(r, 12.0f);
        const float cy = r.GetCenter().y;
        if (row.on) {
          DrawIcon(Icon::kCheckCircle, ImVec2(left + Px(14), cy - Px(10)), 20.0f, col::kAccent, 1.9f);
        } else {
          ImGui::GetWindowDrawList()->AddCircle(ImVec2(left + Px(24), cy), Px(8.5f), col::kTextDim, 0, Px(1.6f));
        }
        float ty = r.Min.y + Px(12);
        DrawLabel(kName, ImVec2(text_x, ty), row.on ? col::kText : col::kTextMuted, Ellipsize(kName, name, text_w));
        ty += LineHeight(kName) + Px(4);
        ty += DrawParagraph(kSmall, ImVec2(text_x, ty), text_w, 1.35f, col::kTextMuted, brings);
        if (!where.empty()) {
          DrawLabel(kSmall, ImVec2(text_x, ty + Px(4)), known ? col::kTextDim : col::kAccent, Ellipsize(kSmall, where, text_w));
        }
        if (row.own_songs) {
          LabelMid(kCount, r.Max.x - Px(14) - side, cy, row.on ? col::kText : col::kTextMuted, at_right);
        } else if (Button("##files", ImVec2(r.Max.x - Px(14) - side, cy - Px(21)), kGhost, choose)) {
          browse = row.game;
        }
        ImGui::PopID();
        ry = r.Max.y + Px(8);
        if (row.on) {
          ++ticked;
          seconds += row.seconds;
          discs = discs || !row.own_songs;
        }
      }
      ImGui::SetCursorScreenPos(top);
      ImGui::Dummy(ImVec2(width, ry - top.y));
      EndScroll();
      n.list_height = ry - top.y;
      y += list_h + Px(8);
      DrawIcon(Icon::kInfo, ImVec2(left, y + Px(2)), 17.0f, col::kAccent, 1.9f);
      y += DrawParagraph(kSmall, ImVec2(left + Px(26), y), width - Px(26), 1.4f, col::kTextMuted,
                         discs ? std::string(t.in_note_discs) + " " + t.in_note : std::string(t.in_note)) + Px(18);

      const bool ignore = Button("##notice_ignore", ImVec2(left, y), kGhost, t.in_ignore);
      std::string convert = t.in_convert;
      if (ticked && !discs && seconds >= 1) convert += "  \xC2\xB7  " + Eta(t, seconds);
      float x = right - ButtonWidth(kPrimary, convert);
      const bool accepted = Button("##notice_convert", ImVec2(x, y), kPrimary, convert, ticked > 0);
      if (ticked) focus = ImGui::GetItemID();
      x -= Px(12) + ButtonWidth(kGhost, t.in_later);
      const bool later = Button("##notice_later", ImVec2(x, y), kGhost, t.in_later);
      if (browse) {
        BrowseCharacterSource(*browse);
      } else if (accepted) {
        Log("Play: converting %d of %d before playing", ticked, int(n.rows.size()));
        import_notice_answered_ = true;
        n.working = true;
        n.at = 0;
      } else if (ignore) {
        Log("Play: the notice ignored until another version");
        IgnoreImportNotice();
        import_notice_answered_ = close = play = true;
      } else if (later) {
        Log("Play: the notice left for the next time the launcher opens");
        import_notice_answered_ = close = play = true;
      } else if (b) {
        close = true;  // neither: PLAY asks again
      }
    } else if (step == kWorking) {
      // Which one, how far it is, and the ones that are done.
      int all = 0, before = 0;
      for (size_t i = 0; i < n.rows.size(); ++i) {
        const bool counts = n.rows[i].done || n.rows[i].on;
        all += counts;
        before += counts && i < n.at;
      }
      const ImportNotice::Row* row = n.at < n.rows.size() ? &n.rows[n.at] : nullptr;
      std::string status = row ? name_of(*row) : std::string();
      if (all > 1) status += "  \xC2\xB7  " + Text(t.in_step, std::min(before + 1, all), all);
      y += DrawParagraph(kName, ImVec2(left, y), width, 1.3f, col::kText, status) + Px(8);
      float fraction = -1.0f;
      std::string detail;
      if (songs_job_) {
        const int total = songs_job_->total, done = songs_job_->done;
        const double seconds_left = songs_job_->seconds_left;
        if (songs_job_->phase == 2 && total) {
          fraction = float(done) / float(total);
          detail = Text(t.songs_converting, done, total);
          if (done < total && seconds_left >= 0) detail += "  \xC2\xB7  " + Text(t.rs_left, Eta(t, seconds_left).c_str());
        } else {
          detail = t.songs_searching;
        }
      } else if (character_import_ && character_import_->total > 0) {
        fraction = float(character_import_->done) / float(character_import_->total);
      }
      if (!detail.empty()) y += DrawParagraph(kSmall, ImVec2(left, y), width, 1.4f, col::kTextMuted, detail) + Px(8);
      Progress(ImRect(ImVec2(left, y), ImVec2(right, y + Px(5))),
               fraction >= 0 ? fraction : float(0.5 + 0.4 * std::sin(ImGui::GetTime() * 3)), col::kChip, col::kAccent);
      y += Px(24);
      const bool cancel = Button("##notice_cancel", ImVec2(left, y), kGhost, t_.cancel, !n.cancelled) || b;
      focus = ImGui::GetItemID();
      if (cancel && !n.cancelled) {
        Log("Play: the conversion cancelled");
        n.cancelled = true;
        if (character_import_) character_import_->cancel = true;
        if (songs_job_) songs_job_->cancel = true;
      }
    } else {
      for (const ImportNotice::Row& row : n.rows) {
        if (!row.done) continue;
        DrawIcon(row.ok ? Icon::kCheckCircle : Icon::kAlert, ImVec2(left, y), 20.0f, col::kAccent, 1.9f);
        DrawLabel(kName, ImVec2(left + Px(32), y), col::kText, Ellipsize(kName, name_of(row), width - Px(32)));
        y += LineHeight(kName) + Px(3);
        y += DrawParagraph(kSmall, ImVec2(left + Px(32), y), width - Px(32), 1.4f, col::kTextMuted, row.result) + Px(12);
      }
      y += Px(8);
      close = Button("##notice_close", ImVec2(left, y), kGhost, t_.close) || b;
      const float x = right - ButtonWidth(kPrimary, t_.nav_play);
      if (Button("##notice_play", ImVec2(x, y), kPrimary, t_.nav_play)) close = play = true;
      focus = ImGui::GetItemID();
    }
    y += Px(42 + 24);
    n.height = y - origin.y;
    if ((changed || !n.opened) && focus) RequestFocus(focus, true);
    n.opened = true;
    if (close) {
      ImGui::CloseCurrentPopup();
      n = ImportNotice{};
      if (play) app_.result_ = App::Result::kPlay;
    }
    ImGui::EndPopup();
  } else if (!n.working) {
    n = ImportNotice{};  // closed by something else
  }
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(2);
}

}  // namespace launcher
