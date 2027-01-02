// The checks of modules/guitar_hero/gh_deflate.h. A program of its own, no test library:
//   c++ -std=c++20 -I modules/guitar_hero -I thirdparty/stb tests/deflate_distance_test.cpp
//       modules/guitar_hero/gh_deflate.cpp -o deflate_distance_test && ./deflate_distance_test
// It ends with 0 when every check holds, and prints the ones that do not.
//
// What it guards: nothing the launcher compresses for the game may hold a copy that reaches farther back than zlib's
// 32506; the games' decoder leaves holes of zeros there (gh_deflate.h). And the stream must give the same bytes back.

#include "gh_deflate.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include <stb_image_write.h>

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int failed = 0;
void Check(bool holds, const char* what, int line) {
  if (holds) return;
  std::printf("FAILED line %d: %s\n", line, what);
  ++failed;
}
#define CHECK(x) Check((x), #x, __LINE__)

using Bytes = std::vector<uint8_t>;

// A raw deflate stream read back: its bytes, its farthest copy and how many copies it has. Stored and fixed-code
// blocks, which are all DeflateRaw writes; `good` is false for anything else or a damaged stream.
struct Read {
  bool good = false;
  Bytes bytes;
  int farthest = 0;
  int copies = 0;
};

Read Inflate(const Bytes& z) {
  static const int kLength[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
  static const int kLengthBits[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  static const int kDistance[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
  static const int kDistanceBits[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
  Read r;
  size_t at = 0;  // in bits
  bool over = false;
  auto bit = [&]() -> int {
    if (at / 8 >= z.size()) {
      over = true;
      return 0;
    }
    const int b = (z[at / 8] >> (at % 8)) & 1;
    ++at;
    return b;
  };
  auto bits = [&](int n) {
    int v = 0;
    for (int i = 0; i < n; ++i) v |= bit() << i;
    return v;
  };
  auto code = [&](int n) {  // a Huffman code, its first bit the highest
    int v = 0;
    for (int i = 0; i < n; ++i) v = (v << 1) | bit();
    return v;
  };
  for (;;) {
    const int last = bits(1), type = bits(2);
    if (over) return r;
    if (type == 0) {
      at = (at + 7) / 8 * 8;
      const int n = bits(16), not_n = bits(16);
      if (over || (n ^ not_n) != 0xFFFF || at / 8 + n > z.size()) return r;
      r.bytes.insert(r.bytes.end(), z.begin() + at / 8, z.begin() + at / 8 + n);
      at += size_t(n) * 8;
    } else if (type == 1) {
      for (;;) {
        int c = code(7), symbol;
        if (c <= 0x17) symbol = 256 + c;
        else {
          c = (c << 1) | bit();
          if (c >= 0x30 && c <= 0xBF) symbol = c - 0x30;
          else if (c >= 0xC0 && c <= 0xC7) symbol = 280 + c - 0xC0;
          else {
            c = (c << 1) | bit();
            symbol = 144 + c - 0x190;
          }
        }
        if (over) return r;
        if (symbol < 256) r.bytes.push_back(uint8_t(symbol));
        else if (symbol == 256) break;
        else {
          if (symbol > 285) return r;
          const int length = kLength[symbol - 257] + bits(kLengthBits[symbol - 257]);
          const int d = code(5);
          if (d > 29) return r;
          const int distance = kDistance[d] + bits(kDistanceBits[d]);
          if (over || distance > int(r.bytes.size())) return r;
          if (distance > r.farthest) r.farthest = distance;
          ++r.copies;
          for (int i = 0; i < length; ++i) r.bytes.push_back(r.bytes[r.bytes.size() - distance]);
        }
      }
    } else {
      return r;
    }
    if (last) break;
  }
  r.good = true;
  return r;
}

// stb_image_write's own stream without zlib's two first bytes and its four last: what the launcher wrote before.
Bytes Stb(const Bytes& data) {
  int length = 0;
  unsigned char* z = stbi_zlib_compress(const_cast<unsigned char*>(data.data()), int(data.size()), &length, 8);
  Bytes out;
  if (z && length > 6) out.assign(z + 2, z + length - 4);
  STBIW_FREE(z);
  return out;
}

uint32_t seed = 12345;
uint8_t Next() {
  seed = seed * 1664525u + 1013904223u;
  return uint8_t(seed >> 24);
}
Bytes Noise(size_t n) {
  Bytes b(n);
  for (uint8_t& v : b) v = Next();
  return b;
}
void Append(Bytes& to, const Bytes& more) { to.insert(to.end(), more.begin(), more.end()); }

// Noise of bytes under 144, which the fixed code writes in 8 bits: the stream stays a block of codes and is not
// stored as it is, as plain noise would be.
Bytes Low(size_t n) {
  Bytes b(n);
  for (uint8_t& v : b) v = Next() % 144;
  return b;
}

// A piece of 200 bytes, then `between` bytes that hardly repeat, then the piece again: a copy of that distance.
Bytes FarRepeat(size_t between) {
  const Bytes piece = Low(200);
  Bytes data = piece;
  Append(data, Low(between));
  Append(data, piece);
  Append(data, Low(300));
  return data;
}

// A texture-like block: 8-byte cells that repeat in runs, as compressed pictures do.
Bytes Cells(size_t n) {
  Bytes data;
  while (data.size() < n) {
    const Bytes cell = Noise(8);
    for (int i = 1 + Next() % 40; i > 0; --i) Append(data, cell);
    if (Next() % 4 == 0) Append(data, Noise(1 + Next() % 60));
  }
  data.resize(n);
  return data;
}

}  // namespace

int main() {
  // 1. The rule: a repeat 32700 bytes back. The old limit (stb's) takes it, a copy the game cannot read; ours does not.
  {
    const Bytes data = FarRepeat(32500);
    const Read old_way = Inflate(gh::DeflateRaw(data, 32767));
    CHECK(old_way.good && old_way.bytes == data);
    CHECK(old_way.farthest > gh::kFarthestCopy);  // the data does ask for a far copy
    const Read ours = Inflate(gh::DeflateRaw(data));
    CHECK(ours.good && ours.bytes == data);
    CHECK(ours.farthest <= gh::kFarthestCopy);
  }
  // 2. Exactly at the limit: a repeat 32506 back is taken, one 32507 back is not.
  for (const int back : {32506, 32507}) {
    seed = 777;
    const Bytes data = FarRepeat(size_t(back) - 200);
    const Read ours = Inflate(gh::DeflateRaw(data));
    CHECK(ours.good && ours.bytes == data);
    CHECK((ours.farthest == 32506) == (back == 32506));
    CHECK(ours.farthest <= gh::kFarthestCopy);
  }
  // 3. Many kinds of data: the same bytes back, and never a copy over the limit.
  for (const size_t size : {0u, 1u, 2u, 3u, 4u, 17u, 258u, 4096u, 40000u, 524288u}) {
    for (const int kind : {0, 1, 2}) {
      seed = uint32_t(size * 3 + kind + 1);
      const Bytes data = kind == 0 ? Noise(size) : kind == 1 ? Cells(size) : Bytes(size, 0x5A);
      const Bytes z = gh::DeflateRaw(data);
      if (size == 0) continue;  // nothing to store: the stream is empty, as stb's was
      const Read ours = Inflate(z);
      CHECK(ours.good && ours.bytes == data);
      CHECK(ours.farthest <= gh::kFarthestCopy);
    }
  }
  // 4. The same compressor as before: with stb's limit, byte for byte stb's stream; and with ours, still the same for
  //    data in which stb chose no copy over the limit.
  for (const size_t size : {0u, 5u, 300u, 20000u, 32000u, 200000u}) {
    for (const int kind : {0, 1, 2}) {
      seed = uint32_t(size + kind * 7 + 3);
      const Bytes data = kind == 0 ? Noise(size) : kind == 1 ? Cells(size) : FarRepeat(size);
      const Bytes stb = Stb(data);
      CHECK(gh::DeflateRaw(data, 32767) == stb);
      const Read read = Inflate(stb);
      if (size != 0 && read.good && read.farthest <= gh::kFarthestCopy) CHECK(gh::DeflateRaw(data) == stb);
    }
  }
  if (failed == 0) std::printf("deflate_distance: all checks hold\n");
  return failed == 0 ? 0 : 1;
}
