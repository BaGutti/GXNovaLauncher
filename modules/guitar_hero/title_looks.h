// The song titles' looks of the imported songs' games: at a song's start the game writes its title and artist with the
// fonts of the game the song comes from, when it finds that game's pak (GHWoRRecomp's src/song_title_look.cpp;
// docs/technical/song-title-looks.md there). The paks are made from the player's own copy, each in a mod pack of its
// own, imported-<game id>-titles, when its songs are imported. GH III's songs are not imported from its disc (World
// Tour: Definitive Edition's players have them), so its pak is made with its characters.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "character_import.h"

namespace launcher {

// The mod pack's folder name.
std::string TitlePackFolderName(SourceGame game);

// ghwor_title_<id>.pak.xen: the fonts of the game's song title, "by" and artist, renamed ghwor_<id>_title, _small and
// _artist, and World Tour's picture behind them (ghwor_ghwt_emblem). Throws std::runtime_error when `files` lacks one.
std::vector<uint8_t> TitlePak(SourceGame game, const SourceFiles& files);

// The game's pack written into `mods`, or the one there removed when the import brought no songs (`songs` false; GH III
// has it written with its characters). A failure is a note: the songs show Warriors of Rock's title.
void WriteTitlePack(SourceGame game, const SourceFiles& files, const std::filesystem::path& mods, bool songs,
                    ImportResult& result);

}  // namespace launcher
