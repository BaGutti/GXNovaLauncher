// import_versions.h

#include "import_versions.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace launcher {

namespace {

// Each change that needs a new import: the game, the kind and the version it brought. Version 1 is every importer as
// GXNova 4.0.0 shipped it (GHWoR: Ultimate Edition 2.0.0).
struct Bump {
  SourceGame game;
  ImportKind kind;
  int version;
  ImportNews news;
};
constexpr Bump kBumps[] = {
    // Eddie's drill in Intruder / (Oh) Pretty Woman as a microphone part for whoever plays guitar, its [song_prop].
    {SourceGame::kGhvh, ImportKind::kInstruments, 2, ImportNews::kDrill},
    // The hair no longer hangs from bones that some singers' animations throw off the head (Ozzy's in Crazy Train, a
    // singer's in Tuesday's Gone), and a beard (Zakk Wylde's) or a dreadlock (Rob Trujillo's) is held where it touches
    // the face. World Tour's 2 and 3 were steps on the way, never released. GH Metallica's 5: Lemmy without his bass in
    // Overkill too.
    {SourceGame::kGhwt, ImportKind::kCharacters, 4, ImportNews::kHair},
    {SourceGame::kGhm, ImportKind::kCharacters, 3, ImportNews::kHair},
    // GH III's own bones for hair, pendants and cords move: they came in still.
    {SourceGame::kGh3, ImportKind::kCharacters, 2, ImportNews::kHair},
    {SourceGame::kGha, ImportKind::kCharacters, 2, ImportNews::kHair},
    // The cord at Izzy's hand and what hangs from Eddie's forearm move.
    {SourceGame::kGh5, ImportKind::kCharacters, 2, ImportNews::kHair},
    {SourceGame::kBh, ImportKind::kCharacters, 2, ImportNews::kHair},
    // Hair, clothes and cords bend in a curve, not in straight links.
    {SourceGame::kGh3, ImportKind::kCharacters, 3, ImportNews::kHair},
    {SourceGame::kGha, ImportKind::kCharacters, 3, ImportNews::kHair},
    {SourceGame::kGhwt, ImportKind::kCharacters, 5, ImportNews::kHair},
    {SourceGame::kGhm, ImportKind::kCharacters, 5, ImportNews::kHair},
    {SourceGame::kGh5, ImportKind::kCharacters, 3, ImportNews::kHair},
    {SourceGame::kBh, ImportKind::kCharacters, 3, ImportNews::kHair},
    {SourceGame::kGhvh, ImportKind::kCharacters, 2, ImportNews::kHair},
    {SourceGame::kGhsh, ImportKind::kCharacters, 2, ImportNews::kHair},
    // The mouth's textures of the discs' own, with the teeth, where Warriors of Rock's of the same name have none (Jimi
    // Hendrix, Ozzy, Rob Trujillo).
    {SourceGame::kGhwt, ImportKind::kCharacters, 6, ImportNews::kTeeth},
    {SourceGame::kGhm, ImportKind::kCharacters, 6, ImportNews::kTeeth},
    {SourceGame::kGhvh, ImportKind::kCharacters, 3, ImportNews::kTeeth},
    {SourceGame::kGhsh, ImportKind::kCharacters, 3, ImportNews::kTeeth},
    // GHWT:DE's custom characters at the size their mod gives them (character.ini's Scale=) and on its heels, or none
    // (DiffAnim=): they had the heels of the character they are based on. 3: their long hair moves (hair_find.h). 4: the eyes
    // of those with a cube map of their own, white before.
    {SourceGame::kGhwtde, ImportKind::kCharacters, 2, ImportNews::kModSize},
    {SourceGame::kGhwtde, ImportKind::kCharacters, 3, ImportNews::kLongHair},
    {SourceGame::kGhwtde, ImportKind::kCharacters, 4, ImportNews::kEyes},
    // 5: ponytails close behind the neck, hair on bones of its own and ribbons in the hair move too (hair_find.h).
    {SourceGame::kGhwtde, ImportKind::kCharacters, 5, ImportNews::kLongHair},
    // The 20 outfits Warriors of Rock has too, as they looked in GH5: they were left out.
    {SourceGame::kGh5, ImportKind::kCharacters, 4, ImportNews::kGh5Outfits},
    // The stage's spotlights and the band's shadows, which the venues of World Tour's era were imported without (2); the
    // spotlights with no range, which lit the whole stage (The Forum's white floor), and the patterned beams (3); the
    // spotlights' strength on a light-colored floor (4).
    {SourceGame::kGhwt, ImportKind::kVenues, 4, ImportNews::kStageLights},
    {SourceGame::kGhm, ImportKind::kVenues, 4, ImportNews::kStageLights},
    {SourceGame::kGhvh, ImportKind::kVenues, 4, ImportNews::kStageLights},
    {SourceGame::kGhsh, ImportKind::kVenues, 4, ImportNews::kStageLights},
    // The songs' band animations as on their disc: every guest's clips and cameras, the drummers' captures that came as
    // an event of their own, and each game's body loops under names of their own instead of WoR's of the same name. GH
    // Metallica's 3: the round stage's own cameras in its six songs in the round, whose close-ups fell on the member.
    {SourceGame::kGhwt, ImportKind::kSongs, 2, ImportNews::kGuestShows},
    {SourceGame::kGhm, ImportKind::kSongs, 3, ImportNews::kRoundCameras},
    {SourceGame::kGhsh, ImportKind::kSongs, 2, ImportNews::kGuestShows},
    {SourceGame::kGhvh, ImportKind::kSongs, 2, ImportNews::kGuestShows},
    {SourceGame::kGh5, ImportKind::kSongs, 2, ImportNews::kGuestShows},
    {SourceGame::kBh, ImportKind::kSongs, 2, ImportNews::kGuestShows},
    // The songs' screen filters (black and white, sepia, tints), left out before: the three games that have them. Smash
    // Hits' vocals on the voice too, late before in 27 songs.
    {SourceGame::kGhm, ImportKind::kSongs, 4, ImportNews::kScreenFilters},
    {SourceGame::kGhsh, ImportKind::kSongs, 3, ImportNews::kScreenFilters},
    {SourceGame::kGhsh, ImportKind::kSongs, 3, ImportNews::kLateVocals},
    {SourceGame::kGhvh, ImportKind::kSongs, 3, ImportNews::kScreenFilters},
    // Each game's song title at the song's start: its fonts, from the player's disc (title_looks.h).
    {SourceGame::kGhwt, ImportKind::kSongs, 3, ImportNews::kTitleLooks},
    {SourceGame::kGhm, ImportKind::kSongs, 5, ImportNews::kTitleLooks},
    {SourceGame::kGhsh, ImportKind::kSongs, 4, ImportNews::kTitleLooks},
    {SourceGame::kGhvh, ImportKind::kSongs, 4, ImportNews::kTitleLooks},
    {SourceGame::kGh5, ImportKind::kSongs, 3, ImportNews::kTitleLooks},
    {SourceGame::kBh, ImportKind::kSongs, 3, ImportNews::kTitleLooks},
    // GH III's, for its songs of World Tour: Definitive Edition.
    {SourceGame::kGh3, ImportKind::kCharacters, 4, ImportNews::kTitleLooks},
    // Casey's hair stays behind her neck when she bows her head. GH III's 4 was the title looks' above.
    {SourceGame::kGh3, ImportKind::kCharacters, 5, ImportNews::kHair},
    {SourceGame::kGha, ImportKind::kCharacters, 4, ImportNews::kHair},
};

}  // namespace

const char* ImportKindName(ImportKind kind) {
  switch (kind) {
    case ImportKind::kCharacters: return "characters";
    case ImportKind::kInstruments: return "instruments";
    case ImportKind::kVenues: return "venues";
    case ImportKind::kHighways: return "highways";
    case ImportKind::kSongs: return "songs";
  }
  return "";
}

int ImporterVersion(SourceGame game, ImportKind kind) {
  int version = 1;
  for (const Bump& b : kBumps) {
    if (b.game == game && b.kind == kind) version = std::max(version, b.version);
  }
  return version;
}

std::vector<ImportNews> NewsSince(SourceGame game, ImportKind kind, int version) {
  std::vector<Bump> later;
  for (const Bump& b : kBumps) {
    if (b.game == game && b.kind == kind && b.version > version && b.news != ImportNews::kNone) later.push_back(b);
  }
  std::stable_sort(later.begin(), later.end(), [](const Bump& a, const Bump& b) { return a.version < b.version; });
  std::vector<ImportNews> news;
  for (const Bump& b : later) {
    if (std::find(news.begin(), news.end(), b.news) == news.end()) news.push_back(b.news);
  }
  return news;
}

void WriteImportVersions(const std::filesystem::path& folder, SourceGame game, std::span<const ImportKind> kinds) {
  if (kinds.empty()) return;
  std::ofstream f(folder / kImportVersionsFile, std::ios::binary | std::ios::trunc);
  f << "# What this launcher's importers' versions were when it was imported (GXNova; DLC > Import says when a newer one\n"
       "# has something for it).\n";
  for (ImportKind kind : kinds) f << ImportKindName(kind) << "=" << ImporterVersion(game, kind) << "\n";
}

std::map<std::string, int> ReadImportVersions(const std::filesystem::path& folder) {
  std::map<std::string, int> out;
  std::ifstream f(folder / kImportVersionsFile, std::ios::binary);
  if (!f) return out;
  std::string line;
  while (std::getline(f, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t eq = line.find('=');
    if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
    const int version = std::atoi(line.c_str() + eq + 1);
    if (version > 0) out[line.substr(0, eq)] = version;
  }
  return out;
}

int RecordedVersion(const std::map<std::string, int>& recorded, ImportKind kind) {
  const auto it = recorded.find(ImportKindName(kind));
  return it == recorded.end() ? 1 : it->second;
}

bool ImportOutdated(const std::map<std::string, int>& recorded, SourceGame game, ImportKind kind) {
  return RecordedVersion(recorded, kind) < ImporterVersion(game, kind);
}

}  // namespace launcher
