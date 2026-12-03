// rbb - a faster song lookup (rbb_fast_song_lookup).
//
// The song list hitched for a second or two on Play and on every change of its sort, longer the more songs are
// installed: the hitch report (src/hitch_report.cpp) found ~90% of that time in one game function, sub_82448AE0
// (r3 an object, r4 a song's id). It answers whether the id is in a list of the object's (an STLport list whose
// head node is at +48: each node is {next, prev, id at +8}), walking the list from the start; when it is, the
// song's entry of one of two maps (+56, then +84, found with sub_824A45E8), its value at +20; else 0. The list
// walk is linear in the number of songs, and the song list asks for every song, many times while it sorts.
//
// This hook does the same, with the list's nodes remembered by id: a remembered node is used when it still holds
// the id and is still linked (its previous node's next is the node); any other id makes the list walked once
// more, every node remembered as it goes. An id not in the list is remembered as such only until the next frame
// or a change of the list's first or last node: the same answer as walking the list, without walking it each time.

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include <native_x_renderer/native_x_renderer.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

REXCVAR_DEFINE_BOOL(rbb_fast_song_lookup, true, "RBB",
                    "Look up songs by id without walking the whole song list each time (the song list's hitch on "
                    "Play and on changing its sort, with many songs installed)");

REX_EXTERN(__imp__sub_82448AE0);
REX_EXTERN(sub_824A45E8);

namespace {

constexpr uint32_t kListHead = 48;   // the list's head node: {first, last}
constexpr uint32_t kMapFirst = 56;   // the first map, then the second
constexpr uint32_t kMapSecond = 84;
constexpr uint32_t kNodeId = 8;
constexpr uint32_t kEntryValue = 20;
constexpr int kMaxWalk = 1 << 20;    // a list longer than this is not a list: the game's own code answers

inline uint32_t Load32(uint8_t* base, uint32_t address) {
#if defined(_WIN32)
  if (address >= 0xE0000000u) address += 0x1000u;
#endif
  uint32_t value;
  std::memcpy(&value, base + address, sizeof(value));
  return __builtin_bswap32(value);
}

inline void Store32(uint8_t* base, uint32_t address, uint32_t value) {
#if defined(_WIN32)
  if (address >= 0xE0000000u) address += 0x1000u;
#endif
  value = __builtin_bswap32(value);
  std::memcpy(base + address, &value, sizeof(value));
}

struct ListCache {
  std::unordered_map<int32_t, uint32_t> nodes;  // id -> its node
  std::unordered_set<int32_t> absent;            // ids not in the list, as of:
  uint32_t absent_frame = 0, absent_first = 0, absent_last = 0;
};

std::mutex g_mutex;
std::unordered_map<uint32_t, ListCache> g_lists;  // by the object
std::atomic<uint64_t> g_calls{0}, g_walks{0};

// Whether `id` is in the object's list (the game's walk, remembered).
bool InList(uint8_t* base, uint32_t object, int32_t id) {
  const uint32_t head = object + kListHead;
  std::lock_guard lock(g_mutex);
  ListCache& cache = g_lists[object];
  if (auto it = cache.nodes.find(id); it != cache.nodes.end()) {
    const uint32_t node = it->second;
    const uint32_t prev = Load32(base, node + 4);
    if (int32_t(Load32(base, node + kNodeId)) == id && prev && Load32(base, prev) == node) return true;
    cache.nodes.erase(it);
  }
  const uint32_t frame = native_x_renderer::GuestFrames();
  const uint32_t first = Load32(base, head), last = Load32(base, head + 4);
  if (frame != cache.absent_frame || first != cache.absent_first || last != cache.absent_last) {
    cache.absent.clear();
    cache.absent_frame = frame;
    cache.absent_first = first;
    cache.absent_last = last;
  } else if (cache.absent.count(id)) {
    return false;
  }
  // The game's walk, every node remembered (the first of an id that is there twice: the game's answer is the same).
  g_walks.fetch_add(1, std::memory_order_relaxed);
  bool found = false;
  int steps = 0;
  for (uint32_t node = first; node != head && node && steps < kMaxWalk; node = Load32(base, node), ++steps) {
    const int32_t node_id = int32_t(Load32(base, node + kNodeId));
    cache.nodes.try_emplace(node_id, node);
    if (node_id == id) found = true;
  }
  if (!found) cache.absent.insert(id);
  return found;
}

// The song's entry in one map: sub_824A45E8 (r3 the map, r4 a pointer to the id) returns the map's end when the id
// is not there.
bool FindInMap(PPCContext& ctx, uint8_t* base, uint32_t map, uint32_t id_address, uint32_t& value) {
  ctx.r3.u64 = map;
  ctx.r4.u64 = id_address;
  ctx.lr = 0x82448B3C;
  sub_824A45E8(ctx, base);
  if (ctx.r3.u32 == map) return false;
  value = Load32(base, ctx.r3.u32 + kEntryValue);
  return true;
}

}  // namespace

REX_HOOK_RAW(sub_82448AE0) {
  if (!REXCVAR_GET(rbb_fast_song_lookup)) {
    __imp__sub_82448AE0(ctx, base);
    return;
  }
  const uint32_t object = ctx.r3.u32;
  const int32_t id = ctx.r4.s32;
  const uint64_t lr = ctx.lr;
  const uint64_t calls = g_calls.fetch_add(1, std::memory_order_relaxed) + 1;
  if (calls == 100000) {
    REXLOG_INFO("[songs] fast song lookup: {} lookups, {} list walks so far", calls,
                g_walks.load(std::memory_order_relaxed));
  }
  uint32_t value = 0;
  if (InList(base, object, id)) {
    // A stack frame as the game's function makes (112 bytes, the back chain at its bottom), the id in its locals
    // (above the callee's parameter area), the maps given a pointer to it.
    const uint32_t sp = ctx.r1.u32;
    const uint32_t frame = sp - 112;
    Store32(base, frame, sp);
    const uint32_t id_address = frame + 80;
    Store32(base, id_address, uint32_t(id));
    ctx.r1.u64 = frame;
    if (!FindInMap(ctx, base, object + kMapFirst, id_address, value)) {
      FindInMap(ctx, base, object + kMapSecond, id_address, value);
    }
    ctx.r1.u64 = sp;
  }
  ctx.r3.u64 = value;
  ctx.lr = lr;
}
