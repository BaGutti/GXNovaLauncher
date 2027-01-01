// The sets of faces a song's Band_ChangeFacialAnims asks for (fa_type: "_happy", "_rocking"). The game puts the text after
// its own set's name (facial_anims_male_rocker_happy) and, with no data of that name, ends the script that moves the face.
#pragma once

#include <cctype>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "qb_script.h"

// The set to ask for in the place of `face`: itself when the game has it (`has`, by key) for men and women, GHWT:
// Definitive Edition's copies of the other games' ("_happy_GH5") as the game's own ("_happy"), a hard rock face it lacks
// ("_hrock", "_hrock3") as the set with all of them. Empty: none, and the member keeps the usual face.
inline std::string KnownFace(std::string_view face, const std::function<bool(uint32_t)>& has) {
  const auto there = [&](std::string_view f) {
    return !f.empty() && has(qb::Key("facial_anims_male_rocker" + std::string(f))) &&
           has(qb::Key("facial_anims_female_rocker" + std::string(f)));
  };
  if (there(face)) return std::string(face);
  if (const size_t game = face.rfind('_'); game != std::string_view::npos && game > 0) {
    if (const std::string_view own = face.substr(0, game); there(own)) return std::string(own);
  }
  std::string lower(face);
  for (char& c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));
  if (lower.starts_with("_hrock") && there("_rocking")) return "_rocking";
  return {};
}
