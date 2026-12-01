// Rock Band Blitz - the song audio (MOGG) keys.
//
// The game's MOGG header parser (sub_82768C88) unlocks encrypted MOGGs (versions 12-16) by putting one of
// four built-in 16-byte keys (the table at 0x8280C568, one key per encryption method) into key slot 0xE0
// through its wrapper sub_82727218 -> XeKeysSetKey, then running one AES block over the header's key with
// sub_827272B0 -> XeKeysAesCbc (no feed, decrypt).
//
// The SDK's recomp branch keeps and uses a title's keys (its change 118), but the keys in the game's table
// are obscured: on a console the hypervisor turns them into the real ones. This hook hands XeKeysSetKey the
// real key for the same method instead: the "HvKeys" published in maxton's MOGG code (onyx,
// haskell/packages/onyx-moggcrypt/cbits/keys.h), which decrypts the header key as
// AES-ECB-decrypt(HvKeys[method], key), the same operation the game performs.
//
// sub_82727218(index r3 (0-7, slot 0xE0 + index), key r4, size r5 (16)) -> status.

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>

REX_EXTERN(__imp__sub_82727218);

namespace {

struct KeyMapping {
  std::array<uint8_t, 16> game;  // as stored in default.xex
  std::array<uint8_t, 16> real;  // HvKey for the same encryption method
};

#if !defined(RBB_PUBLIC) && __has_include("rbb_mogg_keys_private.inc")
// A personal build: the keys in src/rbb_mogg_keys_private.inc (this machine's, kept out of the repository).
#include "rbb_mogg_keys_private.inc"


const std::vector<KeyMapping>& Keys() {
  static const std::vector<KeyMapping> keys(std::begin(kMoggKeys), std::end(kMoggKeys));
  return keys;
}
#else
// No keys built in (the repository and the public package): a player's own mogg_keys.txt next to rbb.exe, one key per line in the
// method's order, "<the key as stored in default.xex, 32 hex digits> <its real key, 32 hex digits>". Without it the
// game's encrypted song audio stays silent.
bool ParseHex(const std::string& text, std::array<uint8_t, 16>& out) {
  if (text.size() != 32) return false;
  for (size_t i = 0; i < 16; ++i) {
    unsigned value = 0;
    if (std::sscanf(text.c_str() + i * 2, "%2x", &value) != 1) return false;
    out[i] = uint8_t(value);
  }
  return true;
}

const std::vector<KeyMapping>& Keys() {
  static const std::vector<KeyMapping> keys = [] {
    std::vector<KeyMapping> loaded;
    const std::filesystem::path path = rex::filesystem::GetExecutableFolder() / "mogg_keys.txt";
    std::ifstream in(path);
    std::string game, real;
    while (in >> game >> real) {
      KeyMapping mapping;
      if (ParseHex(game, mapping.game) && ParseHex(real, mapping.real)) loaded.push_back(mapping);
    }
    if (loaded.empty()) {
      REXLOG_WARN("[mogg] no song audio keys ({} is missing or empty): encrypted song audio will not play",
                  path.string());
    } else {
      REXLOG_INFO("[mogg] {} song audio keys from {}", loaded.size(), path.string());
    }
    return loaded;
  }();
  return keys;
}
#endif

}  // namespace

REX_HOOK_RAW(sub_82727218) {
  const uint32_t key_address = ctx.r4.u32;
  const uint32_t slot = 0xE0 + ctx.r3.u32;
  int method = -1;
  if (key_address && ctx.r5.u32 == 16) {
    const uint8_t* key = base + key_address;
    const std::vector<KeyMapping>& keys = Keys();
    for (size_t i = 0; i < keys.size(); ++i) {
      if (std::memcmp(keys[i].game.data(), key, 16) == 0) {
        method = static_cast<int>(i);
        break;
      }
    }
  }
  if (method < 0) {
    __imp__sub_82727218(ctx, base);
    return;
  }
  // The real key goes on the guest stack, in a frame of this hook's own below the caller's: the wrapper
  // builds its frame below it, and XeKeysSetKey copies the key before returning.
  const uint32_t saved_sp = ctx.r1.u32;
  const uint32_t frame = (saved_sp - 64) & ~uint32_t(15);
  const uint32_t real_key = frame + 32;
  std::memcpy(base + real_key, Keys()[size_t(method)].real.data(), 16);
  ctx.r1.u64 = frame;
  ctx.r4.u64 = real_key;
  __imp__sub_82727218(ctx, base);
  std::memset(base + real_key, 0, 16);
  ctx.r1.u64 = saved_sp;
  REXLOG_INFO("[mogg] key slot {:#x}: method {} key in place (status {:#x})", slot, method, ctx.r3.u32);
}
