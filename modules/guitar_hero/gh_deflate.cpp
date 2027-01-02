// The Guitar Hero module: the compressor of our archives' chunks (gh_deflate.h).
//
// The method is stb_image_write's stbi_zlib_compress (v1.16, Sean Barrett, public domain or MIT:
// thirdparty/stb/stb_image_write.h), written again here because its window is a number inside the function: a hash of
// the next three bytes, a short list of earlier places for each hash, the longest match among them, and one step of
// lazy matching. The choices are made in the same order, so that the bytes are the same wherever the limit does not
// matter.

#include "gh_deflate.h"

#include <cstring>

namespace gh {
namespace {

constexpr int kHashes = 16384;
constexpr int kQuality = 8;  // the list of a hash is cut to this many when it reaches twice as many

uint32_t Hash(const uint8_t* data) {
  uint32_t hash = data[0] + (data[1] << 8) + (data[2] << 16);
  hash ^= hash << 3;
  hash += hash >> 5;
  hash ^= hash << 4;
  hash += hash >> 17;
  hash ^= hash << 25;
  hash += hash >> 6;
  return hash;
}

int Same(const uint8_t* a, const uint8_t* b, int limit) {
  int i = 0;
  for (; i < limit && i < 258; ++i) {
    if (a[i] != b[i]) break;
  }
  return i;
}

int Reversed(int code, int bits) {
  int result = 0;
  while (bits--) {
    result = (result << 1) | (code & 1);
    code >>= 1;
  }
  return result;
}

struct Bits {
  std::vector<uint8_t> out;
  uint32_t buffer = 0;
  int count = 0;

  void Add(uint32_t code, int bits) {
    buffer |= code << count;
    count += bits;
    while (count >= 8) {
      out.push_back(uint8_t(buffer));
      buffer >>= 8;
      count -= 8;
    }
  }
  // A symbol of the literal and length alphabet in the fixed code.
  void Symbol(int n) {
    if (n <= 143) Add(Reversed(0x30 + n, 8), 8);
    else if (n <= 255) Add(Reversed(0x190 + n - 144, 9), 9);
    else if (n <= 279) Add(Reversed(n - 256, 7), 7);
    else Add(Reversed(0xc0 + n - 280, 8), 8);
  }
};

}  // namespace

std::vector<uint8_t> DeflateRaw(std::span<const uint8_t> input, int farthest) {
  static const uint16_t kLength[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23,  27,
                                     31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258, 259};
  static const uint8_t kLengthBits[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  static const uint16_t kDistance[] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,  193,
                                       257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577, 32768};
  static const uint8_t kDistanceBits[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

  const uint8_t* data = input.data();
  const int size = int(input.size());
  if (farthest > 32767) farthest = 32767;
  std::vector<std::vector<const uint8_t*>> lists(kHashes);
  Bits bits;
  bits.Add(1, 1);  // the last block
  bits.Add(1, 2);  // fixed Huffman codes

  int i = 0;
  while (i < size - 3) {
    int h = Hash(data + i) & (kHashes - 1), best = 3;
    const uint8_t* where = nullptr;
    for (const uint8_t* earlier : lists[h]) {
      if (earlier - data >= i - farthest) {
        const int same = Same(earlier, data + i, size - i);
        if (same >= best) {
          best = same;
          where = earlier;
        }
      }
    }
    std::vector<const uint8_t*>& list = lists[h];
    if (int(list.size()) == 2 * kQuality) list.erase(list.begin(), list.begin() + kQuality);
    list.push_back(data + i);

    if (where) {
      // Lazy matching: a better match at the next byte makes this byte a literal. Only a match that the next byte
      // may use counts, so the same limit from there.
      h = Hash(data + i + 1) & (kHashes - 1);
      for (const uint8_t* earlier : lists[h]) {
        if (earlier - data >= i + 1 - farthest) {
          if (Same(earlier, data + i + 1, size - i - 1) > best) {
            where = nullptr;
            break;
          }
        }
      }
    }

    if (where) {
      const int distance = int(data + i - where);
      int j = 0;
      for (; best > kLength[j + 1] - 1; ++j) {
      }
      bits.Symbol(j + 257);
      if (kLengthBits[j]) bits.Add(best - kLength[j], kLengthBits[j]);
      for (j = 0; distance > kDistance[j + 1] - 1; ++j) {
      }
      bits.Add(Reversed(j, 5), 5);
      if (kDistanceBits[j]) bits.Add(distance - kDistance[j], kDistanceBits[j]);
      i += best;
    } else {
      bits.Symbol(data[i]);
      ++i;
    }
  }
  for (; i < size; ++i) bits.Symbol(data[i]);
  bits.Symbol(256);
  while (bits.count) bits.Add(0, 1);

  // Stored blocks instead, when the codes made it larger.
  if (int(bits.out.size()) > size + ((size + 32766) / 32767) * 5) {
    std::vector<uint8_t> stored;
    for (int j = 0; j < size;) {
      int block = size - j;
      if (block > 32767) block = 32767;
      stored.push_back(uint8_t(size - j == block));
      stored.push_back(uint8_t(block));
      stored.push_back(uint8_t(block >> 8));
      stored.push_back(uint8_t(~block));
      stored.push_back(uint8_t(~block >> 8));
      stored.insert(stored.end(), data + j, data + j + block);
      j += block;
    }
    return stored;
  }
  return bits.out;
}

}  // namespace gh
