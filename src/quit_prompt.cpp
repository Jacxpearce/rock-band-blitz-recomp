// rbb - "Quit the game?" with B on the main menu: the SDK's quit prompt (rex/ui/overlay/quit_prompt.h; A quits,
// B cancels), as Rock Band 2's RB2Recomp does on its title screen (src/quit_prompt.cpp, MIT, Gustavo Garcia).
//
// Milo's UIManager, as Rock Band Blitz has it. Its message handler, sub_824B33B8, is reached through its Hmx::Object
// part at +124 and answers in_transition from +16 (non-zero while going to another screen), bottom_screen from the
// pushed screens (+24 begin, +28 end: dialogs pushed over the current screen; empty when equal) and current_screen
// from +44. Its constructor, sub_824B2F30, is hooked to learn where the one UIManager lives.
//
// A screen's name is read from its Hmx::Object name, a char* inside the screen object: the first pointer in its first
// 0x200 bytes to a string ending in "_screen" (+32 in this game). The main menu is splash_screen (B from the song
// list goes back to it). Each press of B logs the screen it was
// pressed on ("[quit_prompt] B on ..."), and rbb_quit_screens lists the screens that ask (the main menu's).

#include "quit_prompt.h"

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>
#include <rex/ui/overlay/quit_prompt.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>

REXCVAR_DEFINE_STRING(rbb_quit_screens, "splash_screen", "RBB",
                      "The game's screens on which B asks \"Quit the game?\" (names separated by commas; the log "
                      "shows the screen each press of B was on: [quit_prompt] B on ...)");

REX_EXTERN(__imp__sub_824B2F30);

namespace {

constexpr uint32_t kInTransition = 16;
constexpr uint32_t kPushedBegin = 24;
constexpr uint32_t kPushedEnd = 28;
constexpr uint32_t kCurrentScreen = 44;

std::atomic<uint32_t> g_ui_manager{0};

const uint8_t* GuestBase() {
  auto* kernel = rex::system::kernel_state();
  return kernel && kernel->memory() ? kernel->memory()->virtual_membase() : nullptr;
}

uint32_t Load32(const uint8_t* base, uint32_t address) {
  uint32_t value;
  std::memcpy(&value, base + address, sizeof(value));
  return __builtin_bswap32(value);
}

bool Plausible(uint32_t address) { return address >= 0x10000 && address < 0xF0000000u; }

// The NUL-terminated printable string at `address` (at most 63 characters), or empty.
std::string ReadName(const uint8_t* base, uint32_t address) {
  if (!Plausible(address)) return {};
  std::string text;
  for (uint32_t i = 0; i < 64; ++i) {
    const char c = char(base[address + i]);
    if (c == 0) return text;
    if (c < 0x20 || c > 0x7E) return {};
    text.push_back(c);
  }
  return {};
}

bool EndsWithScreen(std::string_view name) {
  constexpr std::string_view kSuffix = "_screen";
  return name.size() > kSuffix.size() && name.substr(name.size() - kSuffix.size()) == kSuffix;
}

// The screen's Hmx::Object name: its char* at +32 (found by searching the first 0x200 bytes of the game's screens for
// a pointer to a name ending in "_screen", the same offset for every screen). Only that pointer is read: following
// arbitrary words as pointers could touch guest pages that are not mapped.
constexpr uint32_t kScreenName = 32;

std::string ScreenName(const uint8_t* base, uint32_t screen) {
  std::string name = ReadName(base, Load32(base, screen + kScreenName));
  return EndsWithScreen(name) ? name : std::string();
}

bool Listed(const std::string& name) {
  const std::string list = REXCVAR_GET(rbb_quit_screens);
  size_t start = 0;
  while (start <= list.size()) {
    size_t end = list.find(',', start);
    if (end == std::string::npos) end = list.size();
    std::string_view item(list.data() + start, end - start);
    while (!item.empty() && item.front() == ' ') item.remove_prefix(1);
    while (!item.empty() && item.back() == ' ') item.remove_suffix(1);
    if (!item.empty() && item == name) return true;
    start = end + 1;
  }
  return false;
}

// Asked by the SDK when a press of B begins, on the thread that reads the pads (the game's main loop).
bool OnMainMenu() {
  const uint32_t ui = g_ui_manager.load(std::memory_order_relaxed);
  const uint8_t* base = GuestBase();
  if (!ui || !base) return false;
  const uint32_t screen = Load32(base, ui + kCurrentScreen);
  if (!Plausible(screen)) return false;
  const std::string name = ScreenName(base, screen);
  const bool transition = Load32(base, ui + kInTransition) != 0;
  const bool pushed = Load32(base, ui + kPushedBegin) != Load32(base, ui + kPushedEnd);
  const bool ask = !transition && !pushed && !name.empty() && Listed(name);
  REXLOG_INFO("[quit_prompt] B on {}{}{}{}", name.empty() ? "an unnamed screen" : name,
              transition ? " (in a transition)" : "", pushed ? " (a dialog over it)" : "",
              ask ? ": asking whether to quit" : "");
  return ask;
}

}  // namespace

// UIManager's constructor (r3 the manager): where the one UIManager lives.
REX_HOOK_RAW(sub_824B2F30) {
  const uint32_t ui = ctx.r3.u32;
  if (g_ui_manager.exchange(ui) != ui) {
    REXLOG_INFO("[quit_prompt] UIManager at 0x{:08X}", ui);
  }
  __imp__sub_824B2F30(ctx, base);
}

namespace rbb {

void RegisterQuitPrompt() {
  static std::once_flag once;
  std::call_once(once, [] {
    rex::ui::SetQuitPromptCondition(OnMainMenu);
    REXLOG_INFO("[quit_prompt] B on the main menu asks whether to quit (rbb_quit_screens: {})",
                REXCVAR_GET(rbb_quit_screens));
  });
}

}  // namespace rbb
