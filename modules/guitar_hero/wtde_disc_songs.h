// World Tour: Definitive Edition's songs that Warriors of Rock already lists by number.
//
// The game's disc has the entries (title, artist, year, place) of the older games' songs, downloads included, and plays
// one when some content has its two files: a<song>_1.fsb (its music, with _2, _3 and _preview) and b<song>_song.pak (its
// chart). A WT:DE song whose Checksum is one of those numbers (its DLC1113 is Guitar Hero 5's own Free Bird) is that very
// song. When nothing the player has gives any of the two files, it is put there under its number, and the game lists it
// where it belongs, instead of as one of the player's own songs:
//   gxnova-dlc-songs\adlc<N>_1/_2/_3/_preview.fsb.xen  its banks (MP3 as they are), with the keys of these names
//   gxnova-dlc-songs\bdlc<N>_song.pak.xen              its chart converted, its own show kept (wtde_song.h)
//   gxnova-dlc-songs\cmanifest_<key>.pak.xen           the folder's manifest, its songs
// and in the player's songs' folder (clonehero), beside library.txt:
//   disc_numbers.txt  each one's number, the converter's version, its chart's hash, its files' stamp and its folder
//
// Only songs new to the library are put there: one that is in it keeps its id, its name and its scores. A package or an
// import with both files of a number wins: ours are deleted, and the line in disc_numbers.txt stays, so that the song is
// not offered again as one of the player's own.

#pragma once

#include <filesystem>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "wtde_song.h"

namespace launcher {

inline constexpr char kWtdeDiscSongsFolder[] = "gxnova-dlc-songs";
// Raised when these songs come out otherwise: the next scan offers to make them again.
inline constexpr int kWtdeDiscSongsVersion = 1;

struct WtdeDiscSong {
  int number = 0;
  int version = 0;
  std::string hash;   // its chart's
  std::string stamp;  // its files' sizes and times
  std::filesystem::path folder;
};
// `library`: the player's songs' folder (CloneHeroFolder).
std::vector<WtdeDiscSong> ReadWtdeDiscSongs(const std::filesystem::path& library);
void WriteWtdeDiscSongs(const std::filesystem::path& library, const std::vector<WtdeDiscSong>& songs);

// The number of a song's name ("DLC1113": 1113); 0 when it is no such name.
int DlcNumberOf(std::string_view checksum);

// The numbers the disc's song lists have an entry for (`game_data`: the game's data folder). Throws std::runtime_error.
std::set<int> DiscSongNumbers(const std::filesystem::path& game_data);

// The numbers what the game reads (GameContentSources) has files of.
struct NumbersInContent {
  std::set<int> any;    // the music or the chart
  std::set<int> whole;  // both
};
NumbersInContent ReadNumbersInContent(const std::filesystem::path& exe_dir);

// Whether the five files of a number are in our folder.
bool HasWtdeDiscSong(const std::filesystem::path& exe_dir, int number);
// Makes them. Throws std::runtime_error, with nothing of the song's changed. Several threads may each make one.
void MakeWtdeDiscSong(const std::filesystem::path& exe_dir, const WtSongConverter& converter, const WtdeSong& song,
                      std::span<const uint8_t> pak, int number);
// The folder made to hold `songs` and nothing else, without those of `whole`, and its manifest; gone when none is left.
// The numbers deleted because the player has them otherwise.
std::vector<int> SettleWtdeDiscSongs(const std::filesystem::path& exe_dir, const std::vector<WtdeDiscSong>& songs,
                                     const std::set<int>& whole);
// Before the game starts: ours out where a package or an import has the number now. Reads nothing when there are none.
std::vector<int> YieldWtdeDiscSongs(const std::filesystem::path& exe_dir, const std::filesystem::path& library);
// Everything of ours deleted, the list too. False when a file could not be (the game running).
bool RemoveWtdeDiscSongs(const std::filesystem::path& exe_dir, const std::filesystem::path& library);

}  // namespace launcher
