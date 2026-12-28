// Where a custom character's hair is, when nothing in its files says it: the community's World Tour characters have
// their hair weighted to the head, or to the head and the chest, and never to the accessory bones the other games' hair
// hangs from (hair_cloth.h's MakeHairCloth finds it by those). Our own design.
//
// The crown's color in its texture, against the face's skin, says what color the hair is; then the mesh's islands (joined
// by index) that are of that color, hang from the head and reach above the eyes, what shares a mesh with them (ribbons)
// and what touches them.
// When unsure, none: a character whose hair is still is as it was, and a scalp that moves is a defect.

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "gh_formats.h"
#include "gh_models.h"

namespace gh {

struct FoundHair {
  std::vector<std::vector<uint8_t>> vertices;      // a mesh of the skin's records: 1 for each of its vertices on the hair
  std::vector<std::vector<uint32_t>> triangles;    // a mesh: its hair's triangles, three vertices each
  std::vector<uint32_t> materials;                 // a mesh: its material's key
  std::array<double, 3> centre{};                  // the scalp as a sphere
  double radius = 0;
  double eyes = 0;                                 // the eyes' height
  size_t count = 0;                                // the hair's vertices
  std::string report;                              // what was found, or why nothing
};

// `skin` in WoR's layout (Gh5SkinToWor), its skeleton, and its textures by key (empty when there is none).
FoundHair FindHair(std::span<const uint8_t> skin, const Skeleton& skeleton,
                   const std::function<Image(uint32_t key)>& texture);

}  // namespace gh
