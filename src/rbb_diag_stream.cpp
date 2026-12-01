// Rock Band Blitz — song-stream diagnostics. Off unless the environment has RBB_DIAG_STREAM=1.
//
// Watches the MOGG stream object (r3) in three places:
//   sub_8276A598  per-frame stream update on the main thread (TryEnter on stream+4, then parse)
//   sub_82769588  streaming thread's per-stream service (TryEnter on stream+4)
//   sub_82768C88  MOGG header parser (calls XeKeys for encrypted versions)
// Stream lock: wrapper at stream+4 (count at +4, RTL_CRITICAL_SECTION at +8):
//   lock_count at stream+24, recursion at stream+28, owning thread at stream+32.

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <string>

#include <rex/hook.h>
#include <rex/logging.h>

REX_EXTERN(__imp__sub_8276A598);
REX_EXTERN(__imp__sub_82769588);
REX_EXTERN(__imp__sub_82768C88);

namespace {

bool Enabled() {
  static const bool on = [] {
    const char* v = std::getenv("RBB_DIAG_STREAM");
    return v && v[0] == '1';
  }();
  return on;
}

inline uint32_t U32(const uint8_t* base, uint32_t a) {
  return __builtin_bswap32(*reinterpret_cast<const uint32_t*>(base + a));
}
inline uint8_t U8(const uint8_t* base, uint32_t a) { return base[a]; }

bool ShouldLog(std::atomic<uint32_t>& counter, uint32_t& n) {
  n = counter.fetch_add(1);
  return n < 30 || (n % 120) == 0;  // first 30 calls, then about every 2 s at 60 Hz
}

void LogStream(const char* where, uint32_t n, const uint8_t* base, uint32_t s, uint32_t result,
               bool has_result) {
  if (s == 0) {
    REXLOG_INFO("[stream] {} #{} stream=null", where, n);
    return;
  }
  REXLOG_INFO(
      "[stream] {} #{} stream={:08X} lock(count={} rec={} owner={:08X}) f68={} f69={} f196={:08X} "
      "f237={} f238={} f239={} state52={}{}{}",
      where, n, s, static_cast<int32_t>(U32(base, s + 24)), static_cast<int32_t>(U32(base, s + 28)),
      U32(base, s + 32), U8(base, s + 68), U8(base, s + 69), U32(base, s + 196), U8(base, s + 237),
      U8(base, s + 238), U8(base, s + 239), static_cast<int32_t>(U32(base, s + 52)),
      has_result ? " -> r3=" : "", has_result ? std::to_string(result) : std::string());
  // Read/ogg feed state: f56 = read buffer, f60 = read flag, f64 = bytes ready to decrypt,
  // f80 = ogg_sync_state (data ptr +0, storage +4, fill +8, returned +12), f84 = ogg page state.
  const uint32_t sync = U32(base, s + 80);
  std::string head;
  if (sync) {
    const uint32_t data = U32(base, sync + 0);
    const uint32_t fill = U32(base, sync + 8);
    if (data && fill >= 4) {
      char buf[24];
      std::snprintf(buf, sizeof(buf), "%02X%02X%02X%02X", base[data], base[data + 1],
                    base[data + 2], base[data + 3]);
      head = buf;
    }
    REXLOG_INFO("[stream]   feed f56={:08X} f60={} f64={} sync={:08X} fill={} returned={} head={} f84={:08X} ver={}",
                U32(base, s + 56), U8(base, s + 60), static_cast<int32_t>(U32(base, s + 64)), sync,
                static_cast<int32_t>(fill), static_cast<int32_t>(U32(base, sync + 12)), head,
                U32(base, s + 84), static_cast<int32_t>(U32(base, s + 240)));
  }
}

std::atomic<uint32_t> g_update{0}, g_service{0}, g_parse{0};

}  // namespace

REX_HOOK_RAW(sub_8276A598) {
  uint32_t n = 0;
  const bool log = Enabled() && ShouldLog(g_update, n);
  const uint32_t s = ctx.r3.u32;
  if (log) LogStream("update", n, base, s, 0, false);
  __imp__sub_8276A598(ctx, base);
}

REX_HOOK_RAW(sub_82769588) {
  uint32_t n = 0;
  const bool log = Enabled() && ShouldLog(g_service, n);
  const uint32_t s = ctx.r3.u32;
  __imp__sub_82769588(ctx, base);
  if (log) LogStream("service", n, base, s, ctx.r3.u32 & 0xFF, true);
}

REX_HOOK_RAW(sub_82768C88) {
  uint32_t n = 0;
  const bool log = Enabled() && ShouldLog(g_parse, n);
  const uint32_t s = ctx.r3.u32;
  if (log) LogStream("parse-enter", n, base, s, 0, false);
  __imp__sub_82768C88(ctx, base);
  if (log) LogStream("parse-exit", n, base, s, ctx.r3.u32 & 0xFF, true);
}
