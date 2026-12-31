#include "title_looks.h"

#include <array>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <system_error>

#include "gh_formats.h"
#include "gh_qb_files.h"

namespace launcher {

namespace {

using ghqb::Bytes;

// Each game's fonts as its uidesc_song_intro names them: the title's, "by"'s and the artist's. World Tour, Smash Hits
// and Van Halen have some under a key with no known name. GH III writes the three with one font.
struct Look {
  SourceGame game;
  uint32_t title, small, artist;
  uint32_t emblem;  // the picture behind the title, 0 none (GH Metallica and Van Halen keep theirs hidden)
};
const Look* LookOf(SourceGame game) {
  static const uint32_t kTitle = gh::Key("fontgrid_title_a1"), kText1 = gh::Key("fontgrid_text_a1"),
                        kText3 = gh::Key("fontgrid_text_a3");
  static const uint32_t kText10 = gh::Key("text_a10");  // GH III's one font, by the script intro_song_info
  static const std::array<Look, 7> kLooks{{
      {SourceGame::kGh3, kText10, kText10, kText10, 0},
      {SourceGame::kGh5, kTitle, kText1, kText3, 0},
      {SourceGame::kBh, kTitle, kText1, kText3, 0},
      {SourceGame::kGhwt, 0xCC23983A, 0x442022F4, 0xCC23983A, 0xA73337E6},
      {SourceGame::kGhm, kTitle, kTitle, kTitle, 0},
      {SourceGame::kGhsh, 0x2463FE67, 0x2463FE67, 0x2463FE67, 0},
      {SourceGame::kGhvh, kTitle, 0x05B633D5, 0x05B633D5, 0},
  }};
  for (const Look& look : kLooks)
    if (look.game == game) return &look;
  return nullptr;
}

const SourceGameInfo& InfoFor(SourceGame game) {
  for (const SourceGameInfo& info : SourceGames())
    if (info.game == game) return info;
  throw std::runtime_error("not a source game");
}

// A pak of the disc with its .pab's files after it (the entries' offsets reach into them); empty when it has none.
Bytes DiscPak(const SourceFiles& files, const std::string& stem) {
  const auto index = files.Read(stem + ".pak.xen");
  if (!index) return {};
  Bytes out = gh::Inflate(*index);
  if (const auto pab = files.Read(stem + ".pab.xen")) {
    const Bytes data = gh::Inflate(*pab);
    out.insert(out.end(), data.begin(), data.end());
  }
  return out;
}

// A font starts with its version at 0x14.
bool IsFont(const Bytes& pak, size_t at) {
  static constexpr uint8_t kVersion[4] = {0x00, 0x02, 0x00, 0xA8};
  return at + 0x18 <= pak.size() && std::memcmp(pak.data() + at + 0x14, kVersion, sizeof kVersion) == 0;
}

// GH III's fonts have a head 4 bytes shorter: without the number at 0xC, 1.0 in the fonts World Tour kept from it
// (text_a1), so the character table is at 0x14 and the glyphs at 0x200A4. After the glyphs come zeros up to the texture,
// whose offset is the word before them.
constexpr size_t kGh3Glyphs = 0x200A4;
bool IsGh3Font(const Bytes& pak, size_t at, size_t size) {
  static constexpr uint8_t kVersion[4] = {0x00, 0x02, 0x00, 0xA4};
  return at + size <= pak.size() && size > kGh3Glyphs &&
         std::memcmp(pak.data() + at + 0x10, kVersion, sizeof kVersion) == 0;
}

// Such a font with the later games' head, its texture where it was.
Bytes FromGh3Font(const Bytes& pak, size_t at, size_t size) {
  const uint8_t* font = pak.data() + at;
  const auto word = [font](size_t i) {
    return size_t(font[i]) << 24 | size_t(font[i + 1]) << 16 | size_t(font[i + 2]) << 8 | size_t(font[i + 3]);
  };
  const size_t texture = word(kGh3Glyphs - 4);
  if (texture < kGh3Glyphs + 4 || texture > size || word(texture - 4) != 0) {
    throw std::runtime_error("a font of an unknown layout");
  }
  static constexpr uint8_t kOne[4] = {0x3F, 0x80, 0x00, 0x00}, kVersion[4] = {0x00, 0x02, 0x00, 0xA8};
  Bytes out(font, font + 0xC);
  out.insert(out.end(), kOne, kOne + 4);
  out.insert(out.end(), font + 0xC, font + 0x10);
  out.insert(out.end(), kVersion, kVersion + 4);
  out.insert(out.end(), font + 0x14, font + texture - 4);
  out.insert(out.end(), font + texture, font + size);
  return out;
}

ghqb::Entry Named(uint32_t kind, const std::string& name, const Bytes& pak, size_t at, size_t size) {
  ghqb::Entry e;
  e.kind = kind;
  e.full = e.name = gh::Key(name);
  e.data.assign(pak.begin() + at, pak.begin() + at + size);
  return e;
}

void WriteBytes(const std::filesystem::path& path, const void* data, size_t size) {
  std::ofstream f(path, std::ios::binary);
  f.write(static_cast<const char*>(data), std::streamsize(size));
  f.close();
  if (!f) throw std::runtime_error("cannot write " + path.filename().string());
}

}  // namespace

std::string TitlePackFolderName(SourceGame game) { return PackFolderName(game) + "-titles"; }

std::vector<uint8_t> TitlePak(SourceGame game, const SourceFiles& files) {
  const Look* look = LookOf(game);
  if (!look) throw std::runtime_error("the game has no title look");
  const std::string id = InfoFor(game).id;
  const uint32_t kFont = gh::Key(".fnt");
  const uint32_t wanted[3] = {look->title, look->small, look->artist};
  static constexpr const char* kParts[3] = {"title", "small", "artist"};

  // ui_shared's fonts, else global's, where the font starts 0x6000 past its entry's offset.
  const Bytes shared = DiscPak(files, "DATA/COMPRESSED/PAK/ui_shared");
  Bytes global;
  const std::vector<gh::PakEntry> shared_entries = gh::PakEntries(shared);
  std::vector<ghqb::Entry> out;
  for (int part = 0; part < 3; ++part) {
    const std::string name = "ghwor_" + id + "_" + kParts[part];
    bool found = false;
    for (const gh::PakEntry& e : shared_entries) {
      if (e.kind != kFont || e.name != wanted[part] || !IsFont(shared, e.at)) continue;
      out.push_back(Named(kFont, name, shared, e.at, e.size));
      found = true;
      break;
    }
    if (found) continue;
    if (global.empty()) global = DiscPak(files, "DATA/COMPRESSED/ZONES/global");
    for (const gh::PakEntry& e : gh::PakEntries(global)) {
      if (game == SourceGame::kGh3) {
        // GH III's: by its path's key, at the entry's own offset, with a head of its own.
        if (e.kind != kFont || e.full != wanted[part] || !IsGh3Font(global, e.at, e.size)) continue;
        ghqb::Entry font;
        font.kind = kFont;
        font.full = font.name = gh::Key(name);
        font.data = FromGh3Font(global, e.at, e.size);
        out.push_back(std::move(font));
        found = true;
        break;
      }
      const size_t at = e.at + 0x6000;
      if (e.kind != kFont || e.name != wanted[part] || !IsFont(global, at) || at + e.size > global.size()) continue;
      out.push_back(Named(kFont, name, global, at, e.size));
      found = true;
      break;
    }
    if (!found) throw std::runtime_error(std::string("the font of the song's ") + kParts[part] + " not found");
  }
  if (look->emblem) {
    bool found = false;
    for (const gh::PakEntry& e : shared_entries) {
      if (e.name != look->emblem) continue;
      out.push_back(Named(e.kind, "ghwor_" + id + "_emblem", shared, e.at, e.size));
      found = true;
      break;
    }
    if (!found) throw std::runtime_error("the picture behind the song's title not found");
  }
  // Each font at 0x1000, as in ui_shared (its texture sits at +0x22000).
  return ghqb::WritePak(out, kFont);
}

void WriteTitlePack(SourceGame game, const SourceFiles& files, const std::filesystem::path& mods, bool songs,
                    ImportResult& result) {
  const std::string folder = TitlePackFolderName(game);
  const std::filesystem::path pack = mods / folder, work = mods / (".importing " + folder),
                              old = mods / (".removing " + folder);
  std::error_code ec;
  try {
    Bytes pak;
    if (songs) pak = TitlePak(game, files);
    std::filesystem::remove_all(work, ec);
    if (songs) {
      const SourceGameInfo& info = InfoFor(game);
      const std::filesystem::path dir = work / "files" / "data" / "pak";
      std::filesystem::create_directories(dir);
      WriteBytes(dir / (std::string("ghwor_title_") + info.id + ".pak.xen"), pak.data(), pak.size());
      const std::string toml = std::string("format = 1\nid = \"imported-") + info.id + "-titles\"\nname = \"" +
                               info.name + ": song titles\"\nversion = \"1\"\nauthor = \"RecompLauncher\"\n"
                               "description = \"Song titles imported from the player's own copy of " + info.name +
                               ".\"\ntitle_id = \"41560883\"\n";
      WriteBytes(work / "mod.toml", toml.data(), toml.size());
    }
    // The old pack out of the way first (renamed, as mod_packs.cpp removes one), then the new one in its place.
    const bool there = std::filesystem::exists(pack);
    if (there) {
      std::filesystem::remove_all(old, ec);
      std::filesystem::rename(pack, old);
      std::filesystem::remove_all(old, ec);
    }
    if (songs) {
      std::filesystem::rename(work, pack);
      result.title_pack_added = !there;
    }
  } catch (const std::exception& e) {
    std::filesystem::remove_all(work, ec);
    result.notes.push_back(std::string("song titles not imported: ") + e.what());
  }
}

}  // namespace launcher
