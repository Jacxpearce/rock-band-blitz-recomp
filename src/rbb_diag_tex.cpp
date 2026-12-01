// Rock Band Blitz — highway table diagnostic. Off unless the environment has RBB_DIAG_TEX=1.
//
// The note highway samples eight 1024x16 k_32_32_32_32 tables (256 KB each) at guest physical
// 0x0F75A000 + n * 0x40000, n = 0..7 (from the "RBB k_32_32_32_32 fetch" log lines). About once a
// second (on the per-frame D3D block-on-fence call) this logs a hash of each table and how many of
// its 4 KB pages changed since the last sample, to show whether the CPU keeps updating them.
// Physical memory is read through the 0xA0000000 mirror of the guest address space.

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <bit>
#include <string>

#include <rex/hook.h>
#include <rex/logging.h>

REX_EXTERN(__imp__sub_8251E390);

namespace {

// The highway's tables seen so far lie between 0x0EBD4000 and 0x0F95A000 (1024x16 and 1024x32, at many bases): watch
// 0x0EB00000-0x0FA00000 in 256 KB blocks.
constexpr uint32_t kFirstTable = 0x0EB00000;
constexpr uint32_t kTableBytes = 0x40000;
constexpr uint32_t kTableCount = (0x0FA00000 - 0x0EB00000) / kTableBytes;  // 60
constexpr uint32_t kPages = kTableBytes / 4096;

bool Enabled() {
  static const bool on = [] {
    const char* v = std::getenv("RBB_DIAG_TEX");
    return v && v[0] == '1';
  }();
  return on;
}

uint64_t Fnv(const uint8_t* p, size_t n) {
  uint64_t h = 1469598103934665603ull;
  for (size_t i = 0; i < n; ++i) {
    h = (h ^ p[i]) * 1099511628211ull;
  }
  return h;
}

std::atomic<uint32_t> g_frames{0};
std::array<std::array<uint64_t, kPages>, kTableCount> g_page_hash{};
bool g_have_prev = false;

void Sample(const uint8_t* base) {
  // Only the blocks that changed since the last sample, with how many of their pages changed and how many hold data.
  std::string line;
  uint32_t blocks_changed = 0;
  for (uint32_t t = 0; t < kTableCount; ++t) {
    const uint32_t phys = kFirstTable + t * kTableBytes;
    const uint8_t* p = base + (0xA0000000u | phys);
    uint32_t changed = 0, nonzero_pages = 0;
    for (uint32_t pg = 0; pg < kPages; ++pg) {
      const uint64_t h = Fnv(p + pg * 4096, 4096);
      if (g_have_prev && h != g_page_hash[t][pg]) ++changed;
      g_page_hash[t][pg] = h;
      bool any = false;
      for (uint32_t i = 0; i < 4096 && !any; i += 64) any = p[pg * 4096 + i] != 0;
      nonzero_pages += any;
    }
    if (changed) {
      ++blocks_changed;
      char buf[64];
      std::snprintf(buf, sizeof(buf), " [%08X changed=%u used=%u]", phys, changed, nonzero_pages);
      line += buf;
    }
  }
  g_have_prev = true;
  REXLOG_INFO("[tex] frame {}: {} blocks changed{}", g_frames.load(), blocks_changed, line);
}

// The device's vertex shader constants (+1920, 256 vec4, big-endian floats): the road parameters the world's vertex
// shaders read (c34: road offset, scale, table width and height; c93: the road axis) and the view-projection matrix
// they place vertices with (c4-c7): the camera.
float BeFloat(const uint8_t* p) {
  uint32_t v = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
  return std::bit_cast<float>(v);
}

void LogRoadConstants(const uint8_t* base, uint32_t device) {
  std::string line;
  for (uint32_t c : {34u, 93u, 4u, 5u, 6u, 7u}) {
    const uint8_t* p = base + device + 1920 + c * 16;
    char buf[96];
    std::snprintf(buf, sizeof(buf), " c%u=(%.6g %.6g %.6g %.6g)", c, BeFloat(p), BeFloat(p + 4), BeFloat(p + 8),
                  BeFloat(p + 12));
    line += buf;
  }
  REXLOG_INFO("[road] frame {}:{}", g_frames.load(), line);
}

}  // namespace

// sub_8251E390: D3D block-on-fence, called about once per presented frame.
REX_HOOK_RAW(sub_8251E390) {
  if (Enabled()) {
    const uint32_t frame = g_frames.fetch_add(1);
    if (frame % 30 == 0) Sample(base);
    // r3 is the D3D device (0x4042CE80 in the traces) in the library's calls; anything else is skipped.
    if (frame % 15 == 0 && (ctx.r3.u32 & 0xF0000000u) == 0x40000000u) LogRoadConstants(base, ctx.r3.u32);
  }
  __imp__sub_8251E390(ctx, base);
}
