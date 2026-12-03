// rbb - the installed game's archive and its textures, for pictures made on the player's machine (see
// milo_assets.h): the header decrypted with Milo's cipher, a milo's blocks inflated, a DXT5 bitmap found and decoded,
// pictures drawn over it, written as TGA for NativeXRenderer's ReplaceTexture, and the hashes it knows a texture by.

#include "milo_assets.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"

#define XXH_INLINE_ALL
#include "xxhash.h"

namespace rbb::assets {

namespace {

int32_t CryptRound(int32_t key) {
  int32_t value = (key - ((key / 0x1F31D) * 0x1F31D)) * 0x41A7 - (key / 0x1F31D) * 0xB14;
  if (value <= 0) value += 0x7FFFFFFF;
  return value;
}

}  // namespace

bool ReadFile(const fs::path& path, std::vector<uint8_t>& data, uint64_t offset, size_t size) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  if (!size) {
    in.seekg(0, std::ios::end);
    size = size_t(in.tellg());
    in.seekg(0);
  } else {
    in.seekg(std::streamoff(offset));
  }
  data.resize(size);
  return bool(in.read(reinterpret_cast<char*>(data.data()), std::streamsize(size)));
}

namespace {

struct Reader {
  const std::vector<uint8_t>& d;
  size_t p = 0;
  bool ok = true;
  uint32_t U32() {
    if (p + 4 > d.size()) return ok = false, 0;
    uint32_t v;
    std::memcpy(&v, d.data() + p, 4);
    p += 4;
    return v;
  }
  uint64_t U64() {
    uint64_t lo = U32(), hi = U32();
    return lo | (hi << 32);
  }
  void Skip(size_t n) {
    if (p + n > d.size()) ok = false;
    p += n;
  }
};

}  // namespace

// The raw bytes of `wanted` (a path in the archive) from a version 6 header (Rock Band 3's, Blitz's).
bool ReadArkFile(const fs::path& hdr_path, std::string_view wanted, std::vector<uint8_t>& out) {
  std::vector<uint8_t> raw;
  if (!ReadFile(hdr_path, raw) || raw.size() < 8) return false;
  int32_t key;
  std::memcpy(&key, raw.data(), 4);
  std::vector<uint8_t> hdr(raw.size() - 4);
  for (size_t i = 0; i < hdr.size(); ++i) {
    key = CryptRound(key);
    hdr[i] = raw[i + 4] ^ uint8_t(key);
  }
  Reader r{hdr};
  if (r.U32() != 6) return false;
  r.Skip(size_t(r.U32()) * 16);  // the parts' hashes
  r.U32();
  std::vector<uint64_t> part_sizes(r.U32());
  for (auto& size : part_sizes) size = r.U32();
  std::vector<std::string> parts(r.U32());
  for (auto& name : parts) {
    uint32_t length = r.U32();
    if (!r.ok || r.p + length > hdr.size()) return false;
    name.assign(reinterpret_cast<const char*>(hdr.data() + r.p), length);
    r.p += length;
  }
  r.Skip(size_t(r.U32()) * 4);  // checksums
  uint32_t strings_size = r.U32();
  if (!r.ok || r.p + strings_size > hdr.size()) return false;
  const char* strings = reinterpret_cast<const char*>(hdr.data() + r.p);
  r.p += strings_size;
  std::vector<uint32_t> offsets(r.U32());
  for (auto& o : offsets) o = r.U32();
  auto string_at = [&](uint32_t index) -> std::string_view {
    if (index >= offsets.size() || offsets[index] >= strings_size) return {};
    const char* s = strings + offsets[index];
    return std::string_view(s, strnlen(s, strings_size - offsets[index]));
  };
  uint32_t count = r.U32();
  for (uint32_t i = 0; i < count && r.ok; ++i) {
    uint64_t offset = r.U64();
    uint32_t file = r.U32(), dir = r.U32(), size = r.U32();
    r.U32();  // inflated size (0: stored)
    std::string path(string_at(dir));
    path += '/';
    path += string_at(file);
    if (path != wanted) continue;
    // Its part: the parts hold the archive's bytes one after another.
    for (size_t part = 0; part < parts.size() && part < part_sizes.size(); ++part) {
      if (offset < part_sizes[part]) {
        return ReadFile(hdr_path.parent_path().parent_path() / parts[part], out, offset, size);
      }
      offset -= part_sizes[part];
    }
    return false;
  }
  return false;
}

// A milo's objects, its compressed blocks inflated (0xCDBEDEAF: each block deflated after its 4-byte size, a size's
// bit 24 marking one stored as it is; 0xCABEDEAF: none compressed).
bool InflateMilo(const std::vector<uint8_t>& milo, std::vector<uint8_t>& out) {
  Reader r{milo};
  uint32_t magic = r.U32(), start = r.U32(), blocks = r.U32();
  r.U32();
  if (!r.ok || (magic != 0xCDBEDEAF && magic != 0xCABEDEAF) || blocks > 4096) return false;
  std::vector<uint32_t> sizes(blocks);
  for (auto& size : sizes) size = r.U32();
  size_t p = start;
  for (uint32_t size : sizes) {
    const uint32_t length = size & 0xFFFFFF;
    if (p + length > milo.size()) return false;
    const uint8_t* block = milo.data() + p;
    p += length;
    if (magic == 0xCABEDEAF || (size & 0x01000000)) {
      out.insert(out.end(), block, block + length);
      continue;
    }
    if (length < 4) return false;
    uint32_t inflated;
    std::memcpy(&inflated, block, 4);
    const size_t at = out.size();
    out.resize(at + inflated);
    int made = stbi_zlib_decode_noheader_buffer(reinterpret_cast<char*>(out.data() + at), int(inflated),
                                                reinterpret_cast<const char*>(block + 4), int(length - 4));
    if (made != int(inflated)) return false;
  }
  return true;
}

bool FindBitmap(const std::vector<uint8_t>& milo, std::string_view name, uint32_t width, uint32_t height,
                std::vector<uint8_t>& dxt) {
  const size_t bytes = size_t(width) * height;  // DXT5: a byte a texel
  // bpp 8, encoding 24 (DXT5), the mip levels (any), the width, the height, a row of `width` bytes; then 15 bytes.
  const uint8_t header[] = {8, 0, 0, 0, 24, 0, uint8_t(width >> 8), uint8_t(width), uint8_t(height >> 8),
                            uint8_t(height), uint8_t(width >> 8), uint8_t(width)};
  // The name can be written elsewhere too (an object's): the bitmap follows the one its texture names.
  for (auto it = milo.begin(); (it = std::search(it, milo.end(), name.begin(), name.end())) != milo.end(); ++it) {
    const size_t from = size_t(it - milo.begin()) + name.size();
    for (size_t h = from; h + sizeof(header) + 15 + bytes <= milo.size() && h < from + 64; ++h) {
      bool same = true;
      for (size_t i = 0; i < sizeof(header) && same; ++i) same = i == 5 || milo[h + i] == header[i];
      if (same) {
        const uint8_t* data = milo.data() + h + sizeof(header) + 15;
        dxt.assign(data, data + bytes);
        return true;
      }
    }
  }
  return false;
}

bool ReadPngXbox(const std::vector<uint8_t>& file, uint32_t width, uint32_t height, std::vector<uint8_t>& dxt) {
  // A 32-byte header, little-endian: version 1, bpp 8, encoding 24 (DXT5), the mip levels, the width, the height.
  const size_t bytes = size_t(width) * height;
  if (file.size() < 32 + bytes || file[1] != 8 || file[2] != 24) return false;
  const uint32_t w = uint32_t(file[7]) | (uint32_t(file[8]) << 8), h = uint32_t(file[9]) | (uint32_t(file[10]) << 8);
  if (w != width || h != height) return false;
  dxt.assign(file.begin() + 32, file.begin() + 32 + bytes);
  return true;
}

namespace {

void Color565(uint16_t c, int out[3]) {
  out[0] = ((c >> 11) & 31) * 255 / 31;
  out[1] = ((c >> 5) & 63) * 255 / 63;
  out[2] = (c & 31) * 255 / 31;
}

}  // namespace

// DXT5 in the GPU's byte order (16-bit words big-endian), linear.
Image DecodeDxt5(const std::vector<uint8_t>& dxt, uint32_t width, uint32_t height) {
  Image img{width, height, std::vector<uint8_t>(size_t(width) * height * 4)};
  const uint32_t blocks_x = width / 4, blocks_y = height / 4;
  if (dxt.size() < size_t(blocks_x) * blocks_y * 16) return {};
  for (uint32_t by = 0; by < blocks_y; ++by) {
    for (uint32_t bx = 0; bx < blocks_x; ++bx) {
      uint8_t b[16];
      const uint8_t* src = dxt.data() + (size_t(by) * blocks_x + bx) * 16;
      for (int i = 0; i < 16; i += 2) {
        b[i] = src[i + 1];
        b[i + 1] = src[i];
      }
      int alpha[8] = {b[0], b[1]};
      if (b[0] > b[1]) {
        for (int i = 1; i < 7; ++i) alpha[i + 1] = ((7 - i) * b[0] + i * b[1]) / 7;
      } else {
        for (int i = 1; i < 5; ++i) alpha[i + 1] = ((5 - i) * b[0] + i * b[1]) / 5;
        alpha[6] = 0;
        alpha[7] = 255;
      }
      uint64_t alpha_bits = 0;
      for (int i = 0; i < 6; ++i) alpha_bits |= uint64_t(b[2 + i]) << (8 * i);
      uint16_t c0 = uint16_t(b[8] | (b[9] << 8)), c1 = uint16_t(b[10] | (b[11] << 8));
      int pal[4][3];
      Color565(c0, pal[0]);
      Color565(c1, pal[1]);
      for (int c = 0; c < 3; ++c) {
        pal[2][c] = (2 * pal[0][c] + pal[1][c]) / 3;
        pal[3][c] = (pal[0][c] + 2 * pal[1][c]) / 3;
      }
      uint32_t color_bits = uint32_t(b[12]) | (uint32_t(b[13]) << 8) | (uint32_t(b[14]) << 16) |
                            (uint32_t(b[15]) << 24);
      for (int i = 0; i < 16; ++i) {
        uint8_t* px = img.At(bx * 4 + i % 4, by * 4 + i / 4);
        const int* c = pal[(color_bits >> (2 * i)) & 3];
        px[0] = uint8_t(c[0]);
        px[1] = uint8_t(c[1]);
        px[2] = uint8_t(c[2]);
        px[3] = uint8_t(alpha[(alpha_bits >> (3 * i)) & 7]);
      }
    }
  }
  return img;
}

bool LoadPng(const fs::path& path, Image& img) {
  std::vector<uint8_t> file;
  if (!ReadFile(path, file)) return false;
  int w, h, n;
  uint8_t* pixels = stbi_load_from_memory(file.data(), int(file.size()), &w, &h, &n, 4);
  if (!pixels) return false;
  img.w = uint32_t(w);
  img.h = uint32_t(h);
  img.rgba.assign(pixels, pixels + size_t(w) * h * 4);
  stbi_image_free(pixels);
  return true;
}

// `src` drawn over `dst`'s rectangle (x, y, w, h), scaled to fit it with its aspect ratio kept, centered; each
// target texel the average of the source texels it covers (premultiplied, so transparent edges stay clean).
void DrawFitted(Image& dst, const Image& src, int x, int y, int w, int h) {
  if (!src.w || !src.h || w <= 0 || h <= 0) return;
  const double scale = std::min(double(w) / src.w, double(h) / src.h);
  const double dw = src.w * scale, dh = src.h * scale;
  const double ox = x + (w - dw) / 2, oy = y + (h - dh) / 2;
  for (int ty = int(std::floor(oy)); ty < int(std::ceil(oy + dh)); ++ty) {
    for (int tx = int(std::floor(ox)); tx < int(std::ceil(ox + dw)); ++tx) {
      if (tx < 0 || ty < 0 || tx >= int(dst.w) || ty >= int(dst.h)) continue;
      const double sx0 = (tx - ox) / scale, sx1 = (tx + 1 - ox) / scale;
      const double sy0 = (ty - oy) / scale, sy1 = (ty + 1 - oy) / scale;
      double sum[4] = {}, weight = 0;
      for (int sy = std::max(0, int(std::floor(sy0))); sy < std::min(int(src.h), int(std::ceil(sy1))); ++sy) {
        const double wy = std::min(sy1, double(sy + 1)) - std::max(sy0, double(sy));
        for (int sx = std::max(0, int(std::floor(sx0))); sx < std::min(int(src.w), int(std::ceil(sx1))); ++sx) {
          const double wx = std::min(sx1, double(sx + 1)) - std::max(sx0, double(sx));
          const double k = wx * wy;
          if (k <= 0) continue;
          const uint8_t* p = src.At(uint32_t(sx), uint32_t(sy));
          const double a = p[3] / 255.0;
          for (int c = 0; c < 3; ++c) sum[c] += p[c] * a * k;
          sum[3] += a * k;
          weight += k;
        }
      }
      if (weight <= 0) continue;
      const double a = sum[3] / weight;
      if (a <= 0) continue;
      uint8_t* q = dst.At(uint32_t(tx), uint32_t(ty));
      const double da = q[3] / 255.0, out_a = a + da * (1 - a);
      for (int c = 0; c < 3; ++c) {
        const double s = sum[c] / weight;  // premultiplied
        q[c] = uint8_t(std::clamp((s + q[c] * da * (1 - a)) / out_a, 0.0, 255.0));
      }
      q[3] = uint8_t(std::clamp(out_a * 255.0, 0.0, 255.0));
    }
  }
}

void Clear(Image& img, int x0, int y0, int x1, int y1) {
  for (int y = std::max(0, y0); y < std::min(int(img.h), y1); ++y) {
    std::memset(img.At(uint32_t(std::max(0, x0)), uint32_t(y)), 0, size_t(std::min(int(img.w), x1) - std::max(0, x0)) * 4);
  }
}

bool WriteTga(const fs::path& path, const Image& img) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  uint8_t header[18] = {};
  header[2] = 2;  // uncompressed true color
  header[12] = uint8_t(img.w);
  header[13] = uint8_t(img.w >> 8);
  header[14] = uint8_t(img.h);
  header[15] = uint8_t(img.h >> 8);
  header[16] = 32;
  header[17] = 0x28;  // 8 alpha bits, the first row at the top
  out.write(reinterpret_cast<const char*>(header), sizeof(header));
  std::vector<uint8_t> bgra(img.rgba.size());
  for (size_t i = 0; i < img.rgba.size(); i += 4) {
    bgra[i] = img.rgba[i + 2];
    bgra[i + 1] = img.rgba[i + 1];
    bgra[i + 2] = img.rgba[i];
    bgra[i + 3] = img.rgba[i + 3];
  }
  out.write(reinterpret_cast<const char*>(bgra.data()), std::streamsize(bgra.size()));
  return bool(out);
}


namespace {

uint32_t TiledOffset(uint32_t x, uint32_t y, uint32_t width, uint32_t log_bpp) {
  const uint32_t aligned_width = (width + 31) & ~31u;
  const uint32_t macro = ((x >> 5) + (y >> 5) * (aligned_width >> 5)) << (log_bpp + 7);
  const uint32_t micro = ((x & 7) + ((y & 0xE) << 2)) << log_bpp;
  const uint32_t offset = macro + ((micro & ~0xFu) << 1) + (micro & 0xF) + ((y & 1) << 4);
  return ((offset & ~0x1FFu) << 3) + ((y & 16) << 7) + ((offset & 0x1C0) << 2) +
         (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (offset & 0x3F);
}

}  // namespace

std::array<uint64_t, 2> TextureHashes(const std::vector<uint8_t>& dxt, uint32_t width, uint32_t height) {
  const uint32_t blocks_x = width / 4, blocks_y = height / 4;
  const size_t base = size_t(blocks_x) * blocks_y * 16;
  if (dxt.size() < base) return {};
  // The tiled layout's rows are 32 blocks wide at least (a texture this size, a power of two from 128 texels, fills
  // them exactly).
  std::vector<uint8_t> tiled(base);
  for (uint32_t y = 0; y < blocks_y; ++y) {
    for (uint32_t x = 0; x < blocks_x; ++x) {
      const uint32_t at = TiledOffset(x, y, blocks_x, 4);
      if (at + 16 <= tiled.size()) std::memcpy(tiled.data() + at, dxt.data() + (size_t(y) * blocks_x + x) * 16, 16);
    }
  }
  return {XXH3_64bits(dxt.data(), base), XXH3_64bits(tiled.data(), tiled.size())};
}

}  // namespace rbb::assets
