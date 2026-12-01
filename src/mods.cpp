// rbb - the launcher's Mods tab (launcher/game.h kToggles).
//
// - rbb_no_dirty_disk: the game's disc error handler, sub_8236C108, shows the "dirty disk" error and then sleeps
//   forever (its loop at 0x8236C1B8). A custom song whose files the game cannot read stopped the game there. With the
//   switch on, the handler returns at once and the game goes on (the song is skipped or fails to load instead).
//
// - rbb_blitz_ultimate: the Blitz Ultimate mod (github.com/ultimate-mods-rb/blitz-ultimate): its scripts, packed as a
//   patch archive (gen\patch_xbox.hdr and its .ark), which the game itself loads from its update: device over its
//   own files. The folder rbb_blitz_ultimate_folder (default mods\blitz_ultimate next to rbb.exe) is mounted as
//   update: (src/rbb_app.h, OnFinalizePaths). The mod's files are not part of this project: tools\build.ps1
//   -BlitzUltimate builds them on this PC from the mod's repository, or its "RBBU-Xbox" build goes there.
//
// The addresses were found by comparing the game's executable with the mod's (the console version of the mod
// changes the same two places: this handler and the patch archive's device).

#include "mods.h"

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include <atomic>
#include <fstream>
#include <string>
#include <vector>
#include <system_error>

REXCVAR_DEFINE_BOOL(rbb_no_dirty_disk, true, "RBB",
                    "Remove the \"dirty disk\" error: when the game cannot read a file (a custom song's), it goes on "
                    "instead of stopping on the error screen");
REXCVAR_DEFINE_BOOL(rbb_blitz_ultimate, false, "RBB",
                    "Load the Blitz Ultimate mod's patch archive (gen\\patch_xbox.hdr) from rbb_blitz_ultimate_folder "
                    "as the game's update: device");
REXCVAR_DEFINE_STRING(rbb_blitz_ultimate_folder, "", "RBB",
                      "The folder holding Blitz Ultimate's gen\\patch_xbox.hdr and .ark (empty: mods\\blitz_ultimate "
                      "next to rbb.exe)");

REXCVAR_DECLARE(std::string, game_data_overlays);
REX_EXTERN(__imp__sub_8236C108);

namespace rbb {

std::filesystem::path BlitzUltimateFolder() {
  if (!REXCVAR_GET(rbb_blitz_ultimate)) return {};
  std::filesystem::path folder = REXCVAR_GET(rbb_blitz_ultimate_folder);
  if (folder.empty()) folder = rex::filesystem::GetExecutableFolder() / "mods" / "blitz_ultimate";
  std::error_code ec;
  if (!std::filesystem::exists(folder / "gen" / "patch_xbox.hdr", ec)) {
    REXLOG_WARN("[mods] Blitz Ultimate is on, but {} has no gen\\patch_xbox.hdr: the game runs without it",
                folder.string());
    return {};
  }
  REXLOG_INFO("[mods] Blitz Ultimate: {} mounted as update: (gen\\patch_xbox.hdr)", folder.string());
  return folder;
}

std::filesystem::path ConfigureModPacks(const std::filesystem::path& user_data_root) {
  const std::filesystem::path mods = user_data_root / "Mods";
  std::ifstream list(mods / "enabled.txt", std::ios::binary);
  if (!list) return {};
  std::filesystem::path update;
  std::string overlays = REXCVAR_GET(game_data_overlays);
  std::string line;
  std::error_code ec;
  while (std::getline(list, line)) {
    if (line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.erase(line.begin());
    if (line.empty() || line[0] == '#') continue;
    const std::filesystem::path files = mods / rex::to_path(line) / "files";
    if (!std::filesystem::is_directory(files, ec)) {
      REXLOG_WARN("[mods] pack {}: no files folder, skipped", line);
      continue;
    }
    if (std::filesystem::exists(files / "gen" / "patch_xbox.hdr", ec)) {
      if (update.empty()) {
        update = files;
        REXLOG_INFO("[mods] pack {}: its patch archive (gen\\patch_xbox.hdr) mounted as update:", line);
      } else {
        REXLOG_WARN("[mods] pack {}: another patch archive pack is on already, the game reads one: skipped", line);
      }
      continue;
    }
    if (!overlays.empty()) overlays += "|";
    overlays += rex::path_to_utf8(files);
    REXLOG_INFO("[mods] pack {}: its files mounted over the game's", line);
  }
  if (overlays != REXCVAR_GET(game_data_overlays)) rex::cvar::SetFlagByName("game_data_overlays", overlays);
  return update;
}

}  // namespace rbb

// The game's disc error handler (r3 its object, r4 the error): returns at once with rbb_no_dirty_disk.
REX_HOOK_RAW(sub_8236C108) {
  if (REXCVAR_GET(rbb_no_dirty_disk)) {
    static std::atomic<int> logged{0};
    if (logged.fetch_add(1) < 5) {
      REXLOG_WARN("[mods] the game reported a disc read error ({}): ignored (rbb_no_dirty_disk)", ctx.r4.s32);
    }
    return;
  }
  __imp__sub_8236C108(ctx, base);
}
