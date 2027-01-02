// The Guitar Hero module: the compressor of our archives' chunks (raw deflate), with a limit on how far back a copy
// reaches.
//
// The games' decoder cannot take every stream that is valid deflate. It keeps the last 32768 bytes in a ring and
// copies a long match with the game's general copy routine, which clears the destination's next 128-byte line before
// it has read all of its source. A copy that reaches back nearly the whole ring has its source just ahead of the
// place being written, inside that line, and reads zeros: holes of zeros in the unpacked file (black blocks in a
// texture). zlib never writes such a copy: its farthest distance is 32768 - 262 = 32506, and the games' own files were
// made with it. Ours must keep that limit.

#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace gh {

// zlib's farthest distance (its window less MIN_LOOKAHEAD): the farthest the games' decoder is known to take.
inline constexpr int kFarthestCopy = 32506;

// Raw deflate of the data: one block of fixed Huffman codes, or stored blocks when that is smaller. No copy reaches
// farther back than `farthest`. stb_image_write's compressor (stbi_zlib_compress, quality 8) with that one limit: a
// stream in which it chose no copy beyond the limit comes out byte for byte the same.
std::vector<uint8_t> DeflateRaw(std::span<const uint8_t> data, int farthest = kFarthestCopy);

}  // namespace gh
