// rbb - the main menu's logo (rbb_menu_logo): the game's own, Blitz Ultimate's (when it is on), or "Recompiled",
// the game's own with this project's plate under BLITZ (logo/recompiled_plate.png next to the game). Made on the
// player's machine from their installed game, drawn by NativeXRenderer instead of the game's (ReplaceTexture).

#pragma once

#include <filesystem>

namespace rbb {

// After NativeXRenderer is initialized. `update_root`: the folder mounted as the game's update: device (a patch archive
// mod pack's: Blitz Ultimate), or empty.
void ApplyMenuLogo(const std::filesystem::path& game_root, const std::filesystem::path& update_root,
                   const std::filesystem::path& art_root, const std::filesystem::path& cache);

}  // namespace rbb
