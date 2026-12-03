// Rock Band Blitz - the app: the SDK's virtual hooks (rex::ReXApp), set up as Rock Band 2's RB2Recomp does (MIT,
// Gustavo Garcia), with NativeXRenderer started before the guest.

#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <fstream>
#include <memory>
#include <string>

#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/rex_app.h>

#include <native_x_renderer/native_x_renderer.h>

#include "native_x_renderer_rbb.h"
#include "options.h"
#include "project.h"
#include "crash_handler.h"
#include "glyphs.h"
#include "hitch_report.h"
#include "menu_logo.h"
#include "mods.h"
#include "package_install.h"
#include "quit_prompt.h"
#include "widescreen.h"

namespace rbb {

// rbb.toml, written next to rbb.exe when it is missing. Command line options (--name=value) win over it.
inline constexpr const char kDefaultConfig[] =
    R"(# rbb.exe runtime configuration (Rock Band Blitz, NativeXRenderer build), loaded at startup.
# Delete this file to get the defaults back. Command line options (--name=value) win over it.
log_level = "info"
# A window instead of fullscreen.
fullscreen = false
# The full game, not the trial (XContent license mask).
license_mask = 1
# The SDK's Xenos emulation runs on Vulkan (it also keeps the guest GPU in sync under NativeXRenderer).
gpu_backend = "vulkan"
# Draw the game with NativeXRenderer (native Vulkan rendering of the game's Direct3D calls) instead of the
# SDK's Xenos emulation. false = the Xenos path, as the previous build. If NativeXRenderer cannot start, the
# Xenos path draws.
native_x_renderer = true
)";

inline void EnsureDefaultConfig(const std::filesystem::path& path) {
  if (std::filesystem::exists(path)) return;
  std::ofstream f(path, std::ios::binary);
  f << kDefaultConfig;
}

}  // namespace rbb

namespace rbb {

// The game's files: assets\ next to rbb.exe (the shared package's layout: the player puts their own copy there). A
// development build run from this project also finds them in the folder the project sits in (RBB_DEFAULT_GAME_ROOT,
// not defined in the public package's build).
inline std::filesystem::path DefaultGameRoot() {
  const std::filesystem::path exe_dir = rex::filesystem::GetExecutableFolder();
  const std::filesystem::path assets = exe_dir / "assets";
  std::error_code ec;
  if (std::filesystem::exists(assets / GAME_XEX, ec)) return assets;
#ifdef RBB_DEFAULT_GAME_ROOT
  const std::filesystem::path repository = RBB_DEFAULT_GAME_ROOT;
  if (std::filesystem::exists(repository / GAME_XEX, ec)) return repository;
#endif
  return assets;
}

}  // namespace rbb

class RbbApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<RbbApp>(new RbbApp(ctx, "rbb", PPCImageConfig));
  }

  // The SDK's Xenos GPU plugin (rexgpu-xenos), unless another one was given.
  void OnPreSetup(rex::RuntimeConfig& config) override {
    if (config.gpu_plugin.empty()) config.gpu_plugin = "xenos";
  }

  // Game files: without --game_data_root, the folder this project sits in (D:\RockBandBlitz_extracted).
  // User data (saves, profile, shader cache): userdata\ next to rbb.exe, in the launcher's player profile.
  void OnConfigurePaths(rex::PathConfig& paths) override {
    if (paths.game_data_root.empty()) paths.game_data_root = rbb::DefaultGameRoot();
    rbb::ConfigureUserData(paths.user_data_root, paths.cache_root);
    rbb::ConfigureProfile(paths.user_data_root);
  }

  bool SetupEnvironment() override {
    const auto exe_dir = rex::filesystem::GetExecutableFolder();
    rbb::EnsureDefaultConfig(exe_dir / GAME_CONFIG);
    if (!rex::ReXApp::SetupEnvironment()) return false;
    REXLOG_INFO("[rbb] game data: {}", game_data_root().string());
    REXLOG_INFO("[rbb] user data: {}", user_data_root().string());
    rbb::RepairInstalledNames(game_data_root());
    // A crash's place and call stack in the log (src/crash_handler.cpp).
    rbb::InstallCrashHandler(user_data_root());
    // Rock Band Blitz Launcher's options (rbb_options.toml), after rbb.toml, before the window and the GPU.
    rbb::LoadLauncherOptions(exe_dir / GAME_OPTIONS, rbb::GpuPluginPath());
    REXLOG_INFO("[rbb] {}", native_x_renderer::Describe());
    return true;
  }

  // After rbb.toml and the launcher's options are loaded, before the runtime mounts the game's devices: Blitz
  // Ultimate's patch archive as update: when its switch is on (src/mods.cpp).
  std::optional<rex::PathConfig> OnFinalizePaths(const rex::PathConfig& defaults,
                                                 std::function<void(rex::PathConfig)> resume) override {
    (void)resume;
    rex::PathConfig paths = defaults;
    // The launcher's mod packs (Mods > Packs); a patch archive pack (Blitz Ultimate) is the game's update: device.
    std::filesystem::path update = rbb::ConfigureModPacks(paths.user_data_root);
    if (update.empty()) update = rbb::BlitzUltimateFolder();  // the older Mods switch (tools\build.ps1 -BlitzUltimate)
    update_root_ = update;
    if (!update.empty()) {
      paths.update_data_root = update;
      // The mod saves its settings and scores in the game's folder (GAME:/ulti_settings.dta, GAME:/SCORES).
      if (!rex::cvar::Query<bool>("allow_game_relative_writes")) {
        rex::cvar::SetFlagByName("allow_game_relative_writes", "true");
        REXLOG_INFO("[mods] allow_game_relative_writes set to true: the patch archive's scripts write in the game's folder");
      }
    }
    return paths;
  }

  // NativeXRenderer's tool modes (pipeline preparation): run instead of the game.
  bool OnToolMode() override {
    // The launcher's first run: the game's files from the player's Xbox Live Arcade package (src/package_install.cpp).
    if (rbb::RunPackageInstallToolMode()) return true;
    if (!native_x_renderer::ToolModeRequested()) return false;
    native_x_renderer::RunToolMode(rbb::NativeXRendererProfile(), game_data_root(), cache_root());
    return true;
  }

  // NativeXRenderer before the guest starts: its hooks (src/native_x_renderer_rbb.cpp) only pass through until
  // then.
  void OnPostSetup() override {
    if (window()) window()->SetTitle(GAME_TITLE);
    native_x_renderer::Initialize(rbb::NativeXRendererProfile(), runtime() ? runtime()->graphics_system() : nullptr,
                                  window(), runtime() ? runtime()->cache_root() : std::filesystem::path());
    // B on the main menu asks "Quit the game?" (src/quit_prompt.cpp).
    rbb::RegisterQuitPrompt();
    // The button glyphs chosen in the launcher (src/glyphs.cpp): the game's atlas made again with them.
    rbb::ApplyGameGlyphs(game_data_root(), rex::filesystem::GetExecutablePath().parent_path() / "glyphs",
                         user_data_root() / "cache" / "glyphs", runtime() ? runtime()->input_system() : nullptr);
    // The main menu's logo (src/menu_logo.cpp): the game's, Blitz Ultimate's or Recompiled.
    rbb::ApplyMenuLogo(game_data_root(), update_root_, rex::filesystem::GetExecutablePath().parent_path() / "logo",
                       user_data_root() / "cache" / "menu_logo");
    // A long frame's report in the log, when asked for (src/hitch_report.cpp, rbb_hitch_report).
    rbb::StartHitchReport();
    // Ultrawide (src/widescreen.cpp): the cameras' aspect ratio follows the window.
    if (window()) rbb::SetOutputSize(window()->GetActualPhysicalWidth(), window()->GetActualPhysicalHeight());
  }
  // The folder mounted as the game's update: device (a patch archive mod pack), or empty (OnFinalizePaths).
  std::filesystem::path update_root_;

  void OnShutdown() override {
    // Automatic glyphs (src/glyphs.cpp) stop following the controller before the input system goes.
    rbb::StopGameGlyphs();
    rbb::StopHitchReport();
  }
  void OnWindowPixelSizeChanged(uint32_t pixel_width, uint32_t pixel_height) override {
    rex::ReXApp::OnWindowPixelSizeChanged(pixel_width, pixel_height);
    rbb::SetOutputSize(pixel_width, pixel_height);
  }
};
