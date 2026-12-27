// Pictures from files (Windows Imaging Component): the profiles' photo cropped to a square, PNG and JPEG files, the
// games' icons, and the launcher's background.

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

namespace launcher {

// RGBA pixels, straight alpha.
struct Rgba {
  std::vector<uint8_t> pixels;
  int width = 0;
  int height = 0;
};

// Any image Windows reads (JPEG, PNG, BMP, GIF, TIFF, HEIC where installed), cropped to its centered square and
// scaled to `size` x `size`; nullopt if it cannot be read.
std::optional<Rgba> LoadSquarePicture(const std::filesystem::path& path, int size);
// The picture as a PNG file, written whole.
bool SavePng(const std::filesystem::path& path, const Rgba& picture);
// An image file in memory (a PNG), or a file, as it is (at most 1024 x 1024); nullopt if it cannot be read.
std::optional<Rgba> DecodePicture(const std::vector<uint8_t>& file);
std::optional<Rgba> LoadPicture(const std::filesystem::path& path);
// Any image Windows reads stretched to `width` x `height` (launcher 3.30: the note highway's pictures, which the game
// stretches over the highway); the file's own size in `file_width` and `file_height`. nullopt if it cannot be read.
std::optional<Rgba> LoadStretchedPicture(const std::filesystem::path& path, int width, int height, int* file_width,
                                         int* file_height);
// Any image Windows reads, no larger than `max_width` x `max_height` (its own size when it is smaller), turned as its
// camera says (EXIF's orientation), its transparent parts over `background` (0xRRGGBB): the launcher's background.
std::optional<Rgba> DecodeUprightPicture(std::string_view file, int max_width, int max_height, uint32_t background);
std::optional<Rgba> LoadUprightPicture(const std::filesystem::path& path, int max_width, int max_height,
                                       uint32_t background);
// `picture` stretched to `width` x `height`; nullopt if it fails.
std::optional<Rgba> StretchPicture(const Rgba& picture, int width, int height);
// Its transparent parts over `background` (0xRRGGBB), opaque after.
void Flatten(Rgba& picture, uint32_t background);
// The picture as a JPEG file of high quality, without its alpha, written whole.
bool SaveJpeg(const std::filesystem::path& path, const Rgba& picture);

}  // namespace launcher
