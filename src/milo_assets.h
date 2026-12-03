// rbb - the installed game's archive and textures, read on the player's machine: what src/glyphs.cpp and
// src/menu_logo.cpp draw over (the game's own pictures never ship with the project; the new ones are made from the
// player's copy, in the user data folder, and NativeXRenderer draws them instead: ReplaceTexture).

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string_view>
#include <vector>

namespace rbb::assets {

namespace fs = std::filesystem;

// A file's bytes (from `offset`, `size` of them; all of it when 0).
bool ReadFile(const fs::path& path, std::vector<uint8_t>& data, uint64_t offset = 0, size_t size = 0);
// The raw bytes of `wanted` (a path in the archive, "ui/splash/gen/splash.milo_xbox") from a version 6 header
// (gen/main_xbox.hdr, a mod's gen/patch_xbox.hdr) and its archive beside it.
bool ReadArkFile(const fs::path& hdr_path, std::string_view wanted, std::vector<uint8_t>& out);
// A milo's objects, its compressed blocks inflated.
bool InflateMilo(const std::vector<uint8_t>& milo, std::vector<uint8_t>& out);
// The base level (DXT5, linear, in the GPU's byte order) of the bitmap after `name` (its source file's name) in a
// milo's objects.
bool FindBitmap(const std::vector<uint8_t>& milo, std::string_view name, uint32_t width, uint32_t height,
                std::vector<uint8_t>& dxt);
// The base level of a .png_xbox file (a texture of its own: a mod's).
bool ReadPngXbox(const std::vector<uint8_t>& file, uint32_t width, uint32_t height, std::vector<uint8_t>& dxt);

struct Image {
  uint32_t w = 0, h = 0;
  std::vector<uint8_t> rgba;
  uint8_t* At(uint32_t x, uint32_t y) { return rgba.data() + (size_t(y) * w + x) * 4; }
  const uint8_t* At(uint32_t x, uint32_t y) const { return rgba.data() + (size_t(y) * w + x) * 4; }
};

Image DecodeDxt5(const std::vector<uint8_t>& dxt, uint32_t width, uint32_t height);
bool LoadPng(const fs::path& path, Image& img);
// `src` over `dst`'s rectangle, fitted with its aspect ratio kept, centered.
void DrawFitted(Image& dst, const Image& src, int x, int y, int w, int h);
void Clear(Image& img, int x0, int y0, int x1, int y1);
bool WriteTga(const fs::path& path, const Image& img);
// The hashes NativeXRenderer may know the texture by (XXH3 of its base level's guest bytes): as stored (linear), and
// in the GPU's tiled layout in case the game tiles it as it loads it.
std::array<uint64_t, 2> TextureHashes(const std::vector<uint8_t>& dxt, uint32_t width, uint32_t height);

}  // namespace rbb::assets
