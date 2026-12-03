// rbb - the main menu's logo (see menu_logo.h).
//
// The splash screen (ui/splash/gen/splash.milo_xbox) draws its logo from two 1024x1024 DXT5 textures: logo_anim.png,
// its pieces (the shield with ROCK BAND BLITZ at the top left, the flame, the cards, the darts, the swirls) that the
// menu's animation puts together, and splash_static.png, the logo put together. Blitz Ultimate brings its own two
// (ulti/gen/logo_anim.png_xbox and splash_static.png_xbox in its patch archive: the same pieces in the same places,
// "Ultimate" under BLITZ). The setting:
// - original: the game's two, also over Blitz Ultimate's;
// - ultimate: what the game loads (Blitz Ultimate's while it is on, the game's otherwise);
// - recompiled: the game's two with the plate drawn under BLITZ, over the game's and over Blitz Ultimate's.
// Nothing of the game's art ships: the pictures are made from the player's installed game, in the user data folder.

#include "menu_logo.h"

#include <native_x_renderer/native_x_renderer.h>
#include <rex/cvar.h>
#include <rex/logging.h>

#include <string>
#include <thread>
#include <vector>

#include "milo_assets.h"

REXCVAR_DEFINE_STRING(rbb_menu_logo, "recompiled", "RBB",
                      "The main menu's logo: original (the game's), ultimate (Blitz Ultimate's while it is on) or "
                      "recompiled (the game's with this project's plate under BLITZ); with NativeXRenderer");

namespace {

namespace fs = std::filesystem;
using namespace rbb::assets;

constexpr uint32_t kSize = 1024;

struct Logo {
  const char* name;         // the texture's source in the splash screen's milo
  const char* ultimate;     // Blitz Ultimate's own, in its patch archive
  int plate[4];             // where the plate goes: x, y, width, height (under BLITZ, centered on it)
};
constexpr Logo kLogos[] = {
    // The pieces: the shield's BLITZ is at 89-406, 290-375. The game draws this piece through a
    // shape whose lower edges slant inward under BLITZ, so the plate is kept smaller here
    // (its bottom corners inside that shape) or the game cuts off its bottom-left corner.
    {"logo_anim.png", "ulti/gen/logo_anim.png_xbox", {122, 381, 251, 52}},
    // Put together: its BLITZ at 349-674, 580-667.
    {"splash_static.png", "ulti/gen/splash_static.png_xbox", {362, 675, 299, 62}},
};

void Run(std::string setting, fs::path game_root, fs::path update_root, fs::path art_root, fs::path cache) {
  std::vector<uint8_t> milo, objects;
  if (!ReadArkFile(game_root / "gen" / "main_xbox.hdr", "ui/splash/gen/splash.milo_xbox", milo) ||
      !InflateMilo(milo, objects)) {
    REXLOG_WARN("[menu_logo] the splash screen was not found in {}: the logo stays", (game_root / "gen").string());
    return;
  }
  Image plate;
  if (setting == "recompiled" && !LoadPng(art_root / "recompiled_plate.png", plate)) {
    REXLOG_WARN("[menu_logo] {} not found: the logo stays", (art_root / "recompiled_plate.png").string());
    return;
  }
  std::error_code ec;
  fs::create_directories(cache, ec);
  for (const Logo& logo : kLogos) {
    std::vector<uint8_t> dxt;
    if (!FindBitmap(objects, logo.name, kSize, kSize, dxt)) {
      REXLOG_WARN("[menu_logo] {} not found in the splash screen", logo.name);
      continue;
    }
    // The textures to draw over: the game's (recompiled) and Blitz Ultimate's (original and recompiled).
    std::vector<uint64_t> hashes;
    if (setting == "recompiled") {
      for (uint64_t hash : TextureHashes(dxt, kSize, kSize)) hashes.push_back(hash);
    }
    if (!update_root.empty()) {
      std::vector<uint8_t> file, ultimate;
      if (ReadArkFile(update_root / "gen" / "patch_xbox.hdr", logo.ultimate, file) &&
          ReadPngXbox(file, kSize, kSize, ultimate)) {
        for (uint64_t hash : TextureHashes(ultimate, kSize, kSize)) hashes.push_back(hash);
      }
    }
    if (hashes.empty()) continue;  // original without Blitz Ultimate: the game's own already
    Image image = DecodeDxt5(dxt, kSize, kSize);
    if (setting == "recompiled") DrawFitted(image, plate, logo.plate[0], logo.plate[1], logo.plate[2], logo.plate[3]);
    const fs::path path = cache / (std::string(setting) + "_" + fs::path(logo.name).stem().string() + ".tga");
    if (!WriteTga(path, image)) {
      REXLOG_WARN("[menu_logo] could not write {}", path.string());
      continue;
    }
    for (uint64_t hash : hashes) native_x_renderer::ReplaceTexture(hash, path, 1.0f);
  }
  REXLOG_INFO("[menu_logo] the main menu's logo: {}{}", setting,
              update_root.empty() ? "" : " (over Blitz Ultimate's too)");
}

}  // namespace

namespace rbb {

void ApplyMenuLogo(const fs::path& game_root, const fs::path& update_root, const fs::path& art_root,
                   const fs::path& cache) {
  std::string setting = REXCVAR_GET(rbb_menu_logo);
  if (setting.empty() || setting == "ultimate") return;
  if (setting != "original" && setting != "recompiled") {
    REXLOG_WARN("[menu_logo] rbb_menu_logo = {}: not original, ultimate or recompiled", setting);
    return;
  }
  if (setting == "original" && update_root.empty()) return;  // the game's own already
  if (!native_x_renderer::Renders()) {
    REXLOG_INFO("[menu_logo] rbb_menu_logo = {}: only with NativeXRenderer; the game's logo stays", setting);
    return;
  }
  std::thread(Run, setting, game_root, update_root, art_root, cache).detach();
}

}  // namespace rbb
