// Pictures from files (picture.h).

#include "picture.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

namespace launcher {
namespace {

// COM for the calling thread, released with the scope when this call started it.
struct Com {
  HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  ~Com() {
    if (SUCCEEDED(result)) {
      CoUninitialize();
    }
  }
};

template <typename T>
void Free(T*& object) {
  if (object) {
    object->Release();
    object = nullptr;
  }
}

// The decoder's first frame as RGBA pixels.
std::optional<Rgba> Decode(IWICBitmapDecoder* decoder) {
  IWICBitmapFrameDecode* frame = nullptr;
  IWICBitmapSource* converted = nullptr;
  std::optional<Rgba> result;
  UINT width = 0, height = 0;
  if (SUCCEEDED(decoder->GetFrame(0, &frame)) &&
      SUCCEEDED(WICConvertBitmapSource(GUID_WICPixelFormat32bppRGBA, frame, &converted)) &&
      SUCCEEDED(converted->GetSize(&width, &height)) && width > 0 && height > 0 && width <= 1024 && height <= 1024) {
    Rgba picture;
    picture.width = int(width);
    picture.height = int(height);
    picture.pixels.resize(size_t(width) * height * 4);
    if (SUCCEEDED(converted->CopyPixels(nullptr, width * 4, UINT(picture.pixels.size()), picture.pixels.data()))) {
      result = std::move(picture);
    }
  }
  Free(converted);
  Free(frame);
  return result;
}

}  // namespace

std::optional<Rgba> DecodePicture(const std::vector<uint8_t>& file) {
  if (file.empty()) {
    return std::nullopt;
  }
  Com com;
  IWICImagingFactory* factory = nullptr;
  IWICStream* stream = nullptr;
  IWICBitmapDecoder* decoder = nullptr;
  std::optional<Rgba> result;
  if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
      SUCCEEDED(factory->CreateStream(&stream)) &&
      SUCCEEDED(stream->InitializeFromMemory(const_cast<BYTE*>(file.data()), DWORD(file.size()))) &&
      SUCCEEDED(factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, &decoder))) {
    result = Decode(decoder);
  }
  Free(decoder);
  Free(stream);
  Free(factory);
  return result;
}

std::optional<Rgba> LoadPicture(const std::filesystem::path& path) {
  Com com;
  IWICImagingFactory* factory = nullptr;
  IWICBitmapDecoder* decoder = nullptr;
  std::optional<Rgba> result;
  if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
      SUCCEEDED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                                   &decoder))) {
    result = Decode(decoder);
  }
  Free(decoder);
  Free(factory);
  return result;
}

std::optional<Rgba> LoadSquarePicture(const std::filesystem::path& path, int size) {
  Com com;
  IWICImagingFactory* factory = nullptr;
  IWICBitmapDecoder* decoder = nullptr;
  IWICBitmapFrameDecode* frame = nullptr;
  IWICBitmapClipper* clipper = nullptr;
  IWICBitmapScaler* scaler = nullptr;
  IWICFormatConverter* converter = nullptr;
  std::optional<Rgba> result;
  UINT width = 0, height = 0;
  if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
      SUCCEEDED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                   WICDecodeMetadataCacheOnDemand, &decoder)) &&
      SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&width, &height)) && width && height) {
    UINT side = std::min(width, height);
    WICRect square{INT((width - side) / 2), INT((height - side) / 2), INT(side), INT(side)};
    if (SUCCEEDED(factory->CreateBitmapClipper(&clipper)) && SUCCEEDED(clipper->Initialize(frame, &square)) &&
        SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
        SUCCEEDED(scaler->Initialize(clipper, UINT(size), UINT(size), WICBitmapInterpolationModeHighQualityCubic)) &&
        SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
        SUCCEEDED(converter->Initialize(scaler, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                        WICBitmapPaletteTypeCustom))) {
      Rgba picture;
      picture.width = size;
      picture.height = size;
      picture.pixels.resize(size_t(size) * size_t(size) * 4);
      if (SUCCEEDED(converter->CopyPixels(nullptr, UINT(size) * 4, UINT(picture.pixels.size()), picture.pixels.data()))) {
        result = std::move(picture);
      }
    }
  }
  Free(converter);
  Free(scaler);
  Free(clipper);
  Free(frame);
  Free(decoder);
  Free(factory);
  return result;
}

std::optional<Rgba> LoadStretchedPicture(const std::filesystem::path& path, int width, int height, int* file_width,
                                         int* file_height) {
  Com com;
  IWICImagingFactory* factory = nullptr;
  IWICBitmapDecoder* decoder = nullptr;
  IWICBitmapFrameDecode* frame = nullptr;
  IWICBitmapScaler* scaler = nullptr;
  IWICFormatConverter* converter = nullptr;
  std::optional<Rgba> result;
  UINT w = 0, h = 0;
  if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
      SUCCEEDED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                   WICDecodeMetadataCacheOnDemand, &decoder)) &&
      SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&w, &h)) && w && h) {
    if (file_width) *file_width = int(w);
    if (file_height) *file_height = int(h);
    if (SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
        SUCCEEDED(scaler->Initialize(frame, UINT(width), UINT(height), WICBitmapInterpolationModeFant)) &&
        SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
        SUCCEEDED(converter->Initialize(scaler, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                        WICBitmapPaletteTypeCustom))) {
      Rgba picture;
      picture.width = width;
      picture.height = height;
      picture.pixels.resize(size_t(width) * size_t(height) * 4);
      if (SUCCEEDED(converter->CopyPixels(nullptr, UINT(width) * 4, UINT(picture.pixels.size()), picture.pixels.data()))) {
        result = std::move(picture);
      }
    }
  }
  Free(converter);
  Free(scaler);
  Free(frame);
  Free(decoder);
  Free(factory);
  return result;
}

bool SavePng(const std::filesystem::path& path, const Rgba& picture) {
  Com com;
  // PNG's encoder takes BGRA.
  std::vector<uint8_t> bgra = picture.pixels;
  for (size_t i = 0; i + 3 < bgra.size(); i += 4) {
    std::swap(bgra[i], bgra[i + 2]);
  }
  std::filesystem::path temporary = path;
  temporary += L".tmp";
  IWICImagingFactory* factory = nullptr;
  IWICStream* stream = nullptr;
  IWICBitmapEncoder* encoder = nullptr;
  IWICBitmapFrameEncode* frame = nullptr;
  bool ok = false;
  WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
  if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
      SUCCEEDED(factory->CreateStream(&stream)) &&
      SUCCEEDED(stream->InitializeFromFilename(temporary.c_str(), GENERIC_WRITE)) &&
      SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
      SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache)) &&
      SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
      SUCCEEDED(frame->SetSize(UINT(picture.width), UINT(picture.height))) &&
      SUCCEEDED(frame->SetPixelFormat(&format)) && format == GUID_WICPixelFormat32bppBGRA &&
      SUCCEEDED(frame->WritePixels(UINT(picture.height), UINT(picture.width) * 4, UINT(bgra.size()), bgra.data())) &&
      SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit())) {
    ok = true;
  }
  Free(frame);
  Free(encoder);
  Free(stream);
  Free(factory);
  return ok && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

void Flatten(Rgba& picture, uint32_t background) {
  const int under[3] = {int(background >> 16 & 0xFF), int(background >> 8 & 0xFF), int(background & 0xFF)};
  for (size_t i = 0; i + 3 < picture.pixels.size(); i += 4) {
    const int a = picture.pixels[i + 3];
    if (a == 255) continue;
    for (size_t c = 0; c < 3; ++c) {
      picture.pixels[i + c] = uint8_t((picture.pixels[i + c] * a + under[c] * (255 - a) + 127) / 255);
    }
    picture.pixels[i + 3] = 255;
  }
}

std::optional<Rgba> StretchPicture(const Rgba& picture, int width, int height) {
  if (picture.width <= 0 || picture.height <= 0 || width <= 0 || height <= 0) return std::nullopt;
  if (picture.width == width && picture.height == height) return picture;
  Com com;
  IWICImagingFactory* factory = nullptr;
  IWICBitmap* bitmap = nullptr;
  IWICBitmapScaler* scaler = nullptr;
  IWICBitmapSource* scaled_rgba = nullptr;  // the scaler gives its pixels in an order of its own (BGRA)
  std::optional<Rgba> result;
  // Fant averages every pixel it takes away; the cubic one is for enlarging.
  const WICBitmapInterpolationMode mode = width < picture.width || height < picture.height
                                              ? WICBitmapInterpolationModeFant
                                              : WICBitmapInterpolationModeHighQualityCubic;
  if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
      SUCCEEDED(factory->CreateBitmapFromMemory(UINT(picture.width), UINT(picture.height), GUID_WICPixelFormat32bppRGBA,
                                                UINT(picture.width) * 4, UINT(picture.pixels.size()),
                                                const_cast<BYTE*>(picture.pixels.data()), &bitmap)) &&
      SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
      SUCCEEDED(scaler->Initialize(bitmap, UINT(width), UINT(height), mode)) &&
      SUCCEEDED(WICConvertBitmapSource(GUID_WICPixelFormat32bppRGBA, scaler, &scaled_rgba))) {
    Rgba scaled;
    scaled.width = width;
    scaled.height = height;
    scaled.pixels.resize(size_t(width) * size_t(height) * 4);
    if (SUCCEEDED(scaled_rgba->CopyPixels(nullptr, UINT(width) * 4, UINT(scaled.pixels.size()), scaled.pixels.data()))) {
      result = std::move(scaled);
    }
  }
  Free(scaled_rgba);
  Free(scaler);
  Free(bitmap);
  Free(factory);
  return result;
}

namespace {

// The picture turned as EXIF's orientation (1-8) says it is seen.
Rgba Turned(Rgba picture, int orientation) {
  if (orientation <= 1 || orientation > 8) return picture;
  const int w = picture.width;
  const int h = picture.height;
  const bool across = orientation >= 5;  // its rows are the picture's columns
  Rgba out;
  out.width = across ? h : w;
  out.height = across ? w : h;
  out.pixels.resize(picture.pixels.size());
  for (int y = 0; y < out.height; ++y) {
    for (int x = 0; x < out.width; ++x) {
      int sx = across ? y : x;
      int sy = across ? x : y;
      if (orientation == 2 || orientation == 3 || orientation == 7 || orientation == 8) sx = w - 1 - sx;
      if (orientation == 3 || orientation == 4 || orientation == 6 || orientation == 7) sy = h - 1 - sy;
      std::memcpy(&out.pixels[(size_t(y) * size_t(out.width) + size_t(x)) * 4],
                  &picture.pixels[(size_t(sy) * size_t(w) + size_t(sx)) * 4], 4);
    }
  }
  return out;
}

// A photo's EXIF orientation (a JPEG's; other formats': 1).
int OrientationOf(IWICBitmapFrameDecode* frame) {
  int orientation = 1;
  IWICMetadataQueryReader* reader = nullptr;
  if (SUCCEEDED(frame->GetMetadataQueryReader(&reader))) {
    PROPVARIANT value;
    PropVariantInit(&value);
    if (SUCCEEDED(reader->GetMetadataByName(L"/app1/ifd/{ushort=274}", &value)) && value.vt == VT_UI2) {
      orientation = value.uiVal;
    }
    PropVariantClear(&value);
  }
  Free(reader);
  return orientation;
}

}  // namespace

std::optional<Rgba> LoadUprightPicture(const std::filesystem::path& path, int max_width, int max_height,
                                       uint32_t background) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  const std::string file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  return DecodeUprightPicture(file, max_width, max_height, background);
}

std::optional<Rgba> DecodeUprightPicture(std::string_view file, int max_width, int max_height, uint32_t background) {
  if (file.empty()) return std::nullopt;
  Com com;
  IWICImagingFactory* factory = nullptr;
  IWICStream* stream = nullptr;
  IWICBitmapDecoder* decoder = nullptr;
  IWICBitmapFrameDecode* frame = nullptr;
  IWICBitmapScaler* scaler = nullptr;
  IWICFormatConverter* converter = nullptr;
  IWICBitmapSource* scaled_rgba = nullptr;  // as StretchPicture's
  std::optional<Rgba> result;
  UINT w = 0, h = 0;
  if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
      SUCCEEDED(factory->CreateStream(&stream)) &&
      SUCCEEDED(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<char*>(file.data())),
                                             DWORD(file.size()))) &&
      SUCCEEDED(factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) &&
      SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&w, &h)) && w && h) {
    const int orientation = OrientationOf(frame);
    if (orientation >= 5) std::swap(max_width, max_height);  // the limits are of the picture as it is seen
    const double scale = std::min({1.0, double(max_width) / double(w), double(max_height) / double(h)});
    const UINT width = std::max(1u, UINT(double(w) * scale + 0.5));
    const UINT height = std::max(1u, UINT(double(h) * scale + 0.5));
    // As RGBA first: a PNG with a palette is not scaled.
    if (SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
        SUCCEEDED(converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                        WICBitmapPaletteTypeCustom)) &&
        SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
        SUCCEEDED(scaler->Initialize(converter, width, height, WICBitmapInterpolationModeFant)) &&
        SUCCEEDED(WICConvertBitmapSource(GUID_WICPixelFormat32bppRGBA, scaler, &scaled_rgba))) {
      Rgba picture;
      picture.width = int(width);
      picture.height = int(height);
      picture.pixels.resize(size_t(width) * size_t(height) * 4);
      if (SUCCEEDED(scaled_rgba->CopyPixels(nullptr, width * 4, UINT(picture.pixels.size()), picture.pixels.data()))) {
        Flatten(picture, background);
        result = Turned(std::move(picture), orientation);
      }
    }
  }
  Free(scaled_rgba);
  Free(scaler);
  Free(converter);
  Free(frame);
  Free(decoder);
  Free(stream);
  Free(factory);
  return result;
}

bool SaveJpeg(const std::filesystem::path& path, const Rgba& picture) {
  if (picture.width <= 0 || picture.height <= 0) return false;
  Com com;
  // JPEG's encoder takes BGR.
  std::vector<uint8_t> bgr(size_t(picture.width) * size_t(picture.height) * 3);
  for (size_t i = 0; i < size_t(picture.width) * size_t(picture.height); ++i) {
    bgr[i * 3] = picture.pixels[i * 4 + 2];
    bgr[i * 3 + 1] = picture.pixels[i * 4 + 1];
    bgr[i * 3 + 2] = picture.pixels[i * 4];
  }
  std::filesystem::path temporary = path;
  temporary += L".tmp";
  IWICImagingFactory* factory = nullptr;
  IWICStream* stream = nullptr;
  IWICBitmapEncoder* encoder = nullptr;
  IWICBitmapFrameEncode* frame = nullptr;
  IPropertyBag2* options = nullptr;
  bool ok = false;
  WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
  if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
      SUCCEEDED(factory->CreateStream(&stream)) &&
      SUCCEEDED(stream->InitializeFromFilename(temporary.c_str(), GENERIC_WRITE)) &&
      SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &encoder)) &&
      SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache)) &&
      SUCCEEDED(encoder->CreateNewFrame(&frame, &options))) {
    wchar_t name[] = L"ImageQuality";
    PROPBAG2 option{};
    option.pstrName = name;
    VARIANT quality;
    VariantInit(&quality);
    quality.vt = VT_R4;
    quality.fltVal = 0.95f;
    options->Write(1, &option, &quality);
    ok = SUCCEEDED(frame->Initialize(options)) && SUCCEEDED(frame->SetSize(UINT(picture.width), UINT(picture.height))) &&
         SUCCEEDED(frame->SetPixelFormat(&format)) && format == GUID_WICPixelFormat24bppBGR &&
         SUCCEEDED(frame->WritePixels(UINT(picture.height), UINT(picture.width) * 3, UINT(bgr.size()), bgr.data())) &&
         SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
  }
  Free(options);
  Free(frame);
  Free(encoder);
  Free(stream);
  Free(factory);
  return ok && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

}  // namespace launcher
