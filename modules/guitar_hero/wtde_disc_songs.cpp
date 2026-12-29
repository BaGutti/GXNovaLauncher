// World Tour: Definitive Edition's songs under the numbers of the game's disc: see wtde_disc_songs.h.

#include "wtde_disc_songs.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <unordered_set>
#include <utility>

#include "dlc.h"
#include "gh_formats.h"
#include "gh_qb_files.h"
#include "qb_script.h"
#include "song_import.h"

namespace launcher {

namespace {

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

constexpr char kListFile[] = "disc_numbers.txt";
constexpr const char* kBanks[] = {"1", "2", "3", "preview"};
// The disc's lists of songs; each has its songs' entries in <list>_props.
constexpr const char* kDiscLists[] = {"gh4_1_songlist", "gh4_songlist",   "gh4_2_songlist",    "gh4_3_songlist",    "gh4_dlc_songlist",
                                      "gh5_0_songlist", "gh5_1_songlist", "gh5_dlc_songlist", "download_songlist", "gh6_songlist"};

std::string U8(const fs::path& p) {
  const std::u8string s = p.u8string();
  return std::string(s.begin(), s.end());
}
fs::path PathOfU8(std::string_view s) { return fs::path(std::u8string(s.begin(), s.end())); }

fs::path SongsFolder(const fs::path& exe_dir) { return DlcFolder(exe_dir) / kWtdeDiscSongsFolder; }
std::string NameOf(int number) { return "dlc" + std::to_string(number); }
std::string ChartFile(int number) { return "b" + NameOf(number) + "_song.pak.xen"; }
std::string BankName(int number, const char* bank) { return NameOf(number) + "_" + bank; }
std::string BankFile(int number, const char* bank) { return "a" + BankName(number, bank) + ".fsb.xen"; }

std::vector<std::string> FilesOf(int number) {
  std::vector<std::string> files{ChartFile(number)};
  for (const char* bank : kBanks) files.push_back(BankFile(number, bank));
  return files;
}

// The number of a file named `head`dlc<N>`tail`, else 0.
int NumberIn(std::string_view file, std::string_view head, std::string_view tail) {
  if (file.size() <= head.size() + tail.size() || !file.starts_with(head) || !file.ends_with(tail)) return 0;
  return DlcNumberOf(file.substr(head.size(), file.size() - head.size() - tail.size()));
}

Bytes ReadFile(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  if (!in) throw std::runtime_error("not read: " + U8(p));
  return Bytes(std::istreambuf_iterator<char>(in), {});
}

void WriteFile(const fs::path& p, const void* data, size_t size) {
  std::ofstream out(p, std::ios::binary | std::ios::trunc);
  out.write(static_cast<const char*>(data), std::streamsize(size));
  out.close();
  if (!out) throw std::runtime_error("not written: " + U8(p));
}

uint8_t Reversed(uint8_t b) {
  uint8_t r = 0;
  for (int bit = 0; bit < 8; ++bit) r |= uint8_t((b >> bit & 1) << (7 - bit));
  return r;
}

// A bank encrypted with the key of the name `to`; `from`: the name it is encrypted with now, empty when it is not.
void Encrypt(Bytes& bank, const std::string& from, const std::string& to) {
  const Bytes before = from.empty() ? Bytes{} : SongBankKey(from), after = SongBankKey(to);
  if (after.empty() || (!from.empty() && before.empty())) throw std::runtime_error("a bank's key of no bytes");
  std::array<uint8_t, 256> reversed;
  for (size_t i = 0; i < reversed.size(); ++i) reversed[i] = Reversed(uint8_t(i));
  for (size_t i = 0; i < bank.size(); ++i) {
    const uint8_t plain = before.empty() ? bank[i] : uint8_t(reversed[bank[i]] ^ before[i % before.size()]);
    bank[i] = reversed[uint8_t(plain ^ after[i % after.size()])];
  }
}

}  // namespace

int DlcNumberOf(std::string_view checksum) {
  if (checksum.size() < 4 || checksum.size() > 8 || checksum[3] == '0') return 0;
  for (size_t i = 0; i < 3; ++i) {
    if (std::tolower(uint8_t(checksum[i])) != "dlc"[i]) return 0;
  }
  int number = 0;
  for (const char c : checksum.substr(3)) {
    if (!std::isdigit(uint8_t(c))) return 0;
    number = number * 10 + (c - '0');
  }
  return number;
}

std::vector<WtdeDiscSong> ReadWtdeDiscSongs(const fs::path& library) {
  std::vector<WtdeDiscSong> out;
  std::ifstream in(library / kListFile, std::ios::binary);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    std::array<std::string_view, 5> field;
    std::string_view rest = line;
    size_t n = 0;
    for (; n < 4; ++n) {
      const size_t tab = rest.find('\t');
      if (tab == std::string_view::npos) break;
      field[n] = rest.substr(0, tab);
      rest.remove_prefix(tab + 1);
    }
    field[4] = rest;
    WtdeDiscSong s;
    s.number = DlcNumberOf(field[0]);
    if (n < 4 || !s.number || field[4].empty()) continue;
    s.version = std::atoi(std::string(field[1]).c_str());
    s.hash = field[2];
    s.stamp = field[3];
    s.folder = PathOfU8(field[4]);
    out.push_back(std::move(s));
  }
  return out;
}

void WriteWtdeDiscSongs(const fs::path& library, const std::vector<WtdeDiscSong>& songs) {
  const fs::path file = library / kListFile;
  std::error_code ec;
  if (songs.empty()) {
    fs::remove(file, ec);
    return;
  }
  std::string text = "# World Tour: Definitive Edition's songs put under the number the game's disc lists them by.\n";
  for (const WtdeDiscSong& s : songs) {
    text += NameOf(s.number) + "\t" + std::to_string(s.version) + "\t" + s.hash + "\t" + s.stamp + "\t" + U8(s.folder) + "\n";
  }
  const fs::path part = library / (std::string(kListFile) + ".part");
  WriteFile(part, text.data(), text.size());
  fs::rename(part, file);
}

std::set<int> DiscSongNumbers(const fs::path& game_data) {
  const fs::path paks = game_data / "compressed" / "PAK";
  const ghqb::QbGlobals disc =
      ghqb::ReadQbPab(gh::Inflate(ReadFile(paks / "qb.pak.xen")), gh::Inflate(ReadFile(paks / "qb.pab.xen")));
  constexpr uint8_t kArray = 0x0C, kStruct = 0x0A;
  std::unordered_set<uint32_t> listed;
  for (const std::string list : kDiscLists) {
    const std::shared_ptr<qb::Value> songs = disc.FirstOfType(gh::Key(list), kArray);
    const std::shared_ptr<qb::Value> props = disc.FirstOfType(gh::Key(list + "_props"), kStruct);
    if (!songs || !props) continue;
    std::unordered_set<uint32_t> entries;
    for (const qb::Comp& c : props->comps) {
      if (c.type == kStruct) entries.insert(c.name);
    }
    for (const std::shared_ptr<qb::Value>& song : songs->elems) {
      if (song && entries.count(song->word)) listed.insert(song->word);
    }
  }
  std::set<int> numbers;
  for (int n = 1; n < 3000; ++n) {
    if (listed.count(gh::Key(NameOf(n)))) numbers.insert(n);
  }
  return numbers;
}

NumbersInContent ReadNumbersInContent(const fs::path& exe_dir) {
  std::set<int> music, charts;
  for (const fs::path& source : GameContentSources(exe_dir)) {
    std::vector<RootFile> none;
    ReadRootFiles(
        source,
        [&](const std::string& file) {
          if (const int n = NumberIn(file, "a", "_1.fsb.xen")) music.insert(n);
          if (const int n = NumberIn(file, "b", "_song.pak.xen")) charts.insert(n);
          return false;
        },
        0, none);
  }
  NumbersInContent out;
  std::set_union(music.begin(), music.end(), charts.begin(), charts.end(), std::inserter(out.any, out.any.end()));
  std::set_intersection(music.begin(), music.end(), charts.begin(), charts.end(), std::inserter(out.whole, out.whole.end()));
  return out;
}

bool HasWtdeDiscSong(const fs::path& exe_dir, int number) {
  const fs::path folder = SongsFolder(exe_dir);
  const std::vector<std::string> files = FilesOf(number);
  return std::all_of(files.begin(), files.end(), [&](const std::string& f) {
    std::error_code ec;
    return fs::is_regular_file(folder / f, ec);
  });
}

void MakeWtdeDiscSong(const fs::path& exe_dir, const WtSongConverter& converter, const WtdeSong& song,
                      std::span<const uint8_t> pak, int number) {
  const WtdeChart chart = MakeWtdeChart(converter, song, pak, NameOf(number));
  if (!chart.parts) throw std::runtime_error("a chart without notes");
  const fs::path folder = SongsFolder(exe_dir);
  fs::create_directories(folder);
  // Every file written aside first, then all put in place.
  const std::vector<std::string> files = FilesOf(number);
  auto part = [&](const std::string& file) { return folder / (file + ".part"); };
  try {
    WriteFile(part(ChartFile(number)), chart.pak.data(), chart.pak.size());
    for (const char* suffix : kBanks) {
      const auto from =
          std::find_if(song.banks.begin(), song.banks.end(), [&](const WtdeSong::Bank& b) { return b.suffix == suffix; });
      if (from == song.banks.end()) throw std::runtime_error(std::string("no bank ") + suffix);
      const WtdeBank is = ReadWtdeBank(from->file);
      Bytes bank = ReadFile(from->file);
      Encrypt(bank, is.encrypted, BankName(number, suffix));
      WriteFile(part(BankFile(number, suffix)), bank.data(), bank.size());
    }
    for (const std::string& f : files) fs::rename(part(f), folder / f);
  } catch (...) {
    std::error_code ec;
    for (const std::string& f : files) fs::remove(part(f), ec);
    throw;
  }
}

std::vector<int> SettleWtdeDiscSongs(const fs::path& exe_dir, const std::vector<WtdeDiscSong>& songs, const std::set<int>& whole) {
  const fs::path folder = SongsFolder(exe_dir);
  std::vector<int> yielded;
  std::error_code ec;
  if (!fs::is_directory(folder, ec)) return yielded;
  std::set<uint32_t> numbers;
  std::set<std::string> keep;
  for (const WtdeDiscSong& s : songs) {
    if (!HasWtdeDiscSong(exe_dir, s.number)) continue;
    if (whole.count(s.number)) {
      yielded.push_back(s.number);
      continue;
    }
    numbers.insert(uint32_t(s.number));
    for (std::string& f : FilesOf(s.number)) keep.insert(std::move(f));
  }
  if (numbers.empty()) {
    fs::remove_all(folder, ec);
    return yielded;
  }
  // The manifest first: it never names a song whose files are gone.
  const auto [name, manifest] = SongFolderManifest(kWtdeDiscSongsFolder, "cdl0", {numbers.begin(), numbers.end()});
  const fs::path part = folder / (name + ".part");
  WriteFile(part, manifest.data(), manifest.size());
  fs::rename(part, folder / name);
  keep.insert(name);
  std::vector<fs::path> stale;
  for (const auto& entry : fs::directory_iterator(folder, ec)) {
    if (!keep.count(U8(entry.path().filename()))) stale.push_back(entry.path());
  }
  for (const fs::path& p : stale) fs::remove(p, ec);
  return yielded;
}

std::vector<int> YieldWtdeDiscSongs(const fs::path& exe_dir, const fs::path& library) {
  std::error_code ec;
  if (!fs::is_directory(SongsFolder(exe_dir), ec)) return {};
  return SettleWtdeDiscSongs(exe_dir, ReadWtdeDiscSongs(library), ReadNumbersInContent(exe_dir).whole);
}

bool RemoveWtdeDiscSongs(const fs::path& exe_dir, const fs::path& library) {
  std::error_code ec, list;
  fs::remove_all(SongsFolder(exe_dir), ec);
  fs::remove(library / kListFile, list);
  return !ec && !list;
}

}  // namespace launcher
