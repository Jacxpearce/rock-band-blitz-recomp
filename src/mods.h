// rbb - the launcher's Mods tab: the game's own fixes (src/mods.cpp) and Blitz Ultimate's script patch.

#pragma once

#include <filesystem>

namespace rbb {

// With rbb_blitz_ultimate on: the folder mounted as the game's update: device, where it looks for its patch archive
// (update:\gen\patch_xbox.hdr), if that archive is there; empty otherwise.
std::filesystem::path BlitzUltimateFolder();

// The launcher's mod packs (Mods > Packs: <user data>\Mods\<pack>\files, those listed in Mods\enabled.txt), read at
// start. A pack with a Rock Band patch archive (files\gen\patch_xbox.hdr, Blitz Ultimate's) is returned, to be
// mounted as the game's update: device (the first such pack; the game reads one); the others' files are mounted over
// the game's own (the SDK's game_data_overlays). Empty when no patch archive pack is on.
std::filesystem::path ConfigureModPacks(const std::filesystem::path& user_data_root);

}  // namespace rbb
