// rbb - Rock Band Blitz Launcher's options (see options.h). After Rock Band 2's RB2Recomp (src/options.cpp and
// src/startup.cpp, MIT, Gustavo Garcia).

#include "options.h"

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_video.h>
#include <dlfcn.h>
#endif

#include "profile_store.h"

#include "project.h"

REXCVAR_DEFINE_INT32(rbb_frame_rate, 60, "RBB",
                     "The game's frame rate: 60 as on the console; above 60 the emulated vertical blank runs at this "
                     "rate (video_mode_refresh_rate) and the game presents on each one. Experimental above 60");

REXCVAR_DECLARE(bool, rbb_ultrawide);

namespace rbb {
namespace {

#ifdef _WIN32
// The refresh rate of the display the game opens on (the monitor cvar: 1 = the primary, then the others in
// EnumDisplayMonitors order), exact as Windows keeps it (159.96 for a "160 Hz" monitor); 0 when unknown.
double DisplayRefresh(int32_t monitor) {
  std::vector<HMONITOR> monitors;
  EnumDisplayMonitors(
      nullptr, nullptr,
      [](HMONITOR handle, HDC, LPRECT, LPARAM list) -> BOOL {
        reinterpret_cast<std::vector<HMONITOR>*>(list)->push_back(handle);
        return TRUE;
      },
      LPARAM(&monitors));
  std::stable_partition(monitors.begin(), monitors.end(), [](HMONITOR handle) {
    MONITORINFO info = {sizeof(info)};
    return GetMonitorInfoW(handle, &info) && (info.dwFlags & MONITORINFOF_PRIMARY);
  });
  if (monitors.empty()) return 0.0;
  MONITORINFOEXW info = {};
  info.cbSize = sizeof(info);
  size_t index = monitor >= 1 && size_t(monitor) <= monitors.size() ? size_t(monitor) - 1 : 0;
  if (!GetMonitorInfoW(monitors[index], &info)) return 0.0;
  UINT32 path_count = 0, mode_count = 0;
  if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &path_count, &mode_count) != ERROR_SUCCESS) return 0.0;
  std::vector<DISPLAYCONFIG_PATH_INFO> paths(path_count);
  std::vector<DISPLAYCONFIG_MODE_INFO> modes(mode_count);
  if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &path_count, paths.data(), &mode_count, modes.data(), nullptr) !=
      ERROR_SUCCESS) {
    return 0.0;
  }
  for (UINT32 i = 0; i < path_count; ++i) {
    DISPLAYCONFIG_SOURCE_DEVICE_NAME source = {};
    source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
    source.header.size = sizeof(source);
    source.header.adapterId = paths[i].sourceInfo.adapterId;
    source.header.id = paths[i].sourceInfo.id;
    if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS ||
        std::wcscmp(source.viewGdiDeviceName, info.szDevice) != 0) {
      continue;
    }
    const DISPLAYCONFIG_RATIONAL& rate = paths[i].targetInfo.refreshRate;
    return rate.Denominator ? double(rate.Numerator) / double(rate.Denominator) : 0.0;
  }
  return 0.0;
}
#else
// The refresh rate of the display the game opens on (the monitor cvar: 1 = the primary, then the others in SDL's
// order), as SDL reads it (X11, Wayland, gamescope on the Steam Deck: 60 or 90 Hz); 0 when unknown.
double DisplayRefresh(int32_t monitor) {
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return 0.0;
  double rate = 0.0;
  int count = 0;
  SDL_DisplayID* displays = SDL_GetDisplays(&count);
  if (displays && count > 0) {
    std::vector<SDL_DisplayID> ordered(displays, displays + count);
    const SDL_DisplayID primary = SDL_GetPrimaryDisplay();
    std::stable_partition(ordered.begin(), ordered.end(), [primary](SDL_DisplayID id) { return id == primary; });
    size_t index = monitor >= 1 && size_t(monitor) <= ordered.size() ? size_t(monitor) - 1 : 0;
    if (const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(ordered[index])) {
      rate = mode->refresh_rate_numerator && mode->refresh_rate_denominator
                 ? double(mode->refresh_rate_numerator) / double(mode->refresh_rate_denominator)
                 : double(mode->refresh_rate);
    }
  }
  SDL_free(displays);
  SDL_QuitSubSystem(SDL_INIT_VIDEO);
  return rate;
}
#endif

}  // namespace

void LoadLauncherOptions(const std::filesystem::path& options_path, const std::filesystem::path& gpu_plugin_path) {
#ifdef _WIN32
  // The render scale cvars live in the GPU plugin, which the SDK loads later: loading it now registers them, so the
  // options below apply to them and the log shows their values. It stays loaded (the SDK opens the same DLL).
  if (!LoadLibraryW(gpu_plugin_path.c_str())) {
    REXLOG_WARN("[options] Could not load {} ({})", gpu_plugin_path.string(), GetLastError());
  }
#else
  if (!dlopen(gpu_plugin_path.c_str(), RTLD_NOW | RTLD_GLOBAL)) {
    REXLOG_WARN("[options] Could not load {} ({})", gpu_plugin_path.string(), dlerror());
  }
#endif
  std::error_code ec;
  if (std::filesystem::exists(options_path, ec)) {
    rex::cvar::LoadConfig(options_path);
  } else {
    REXLOG_INFO("[options] {} does not exist: using " GAME_CONFIG " (" GAME_LAUNCHER " creates it)",
                options_path.string());
  }

  // The frame rate: above 60 the emulated vertical blank runs at that rate. With V-Sync off (the vertical blank on
  // its own timer) and the display's own rate chosen, just under it: at the round number the timer ran a hair faster
  // than the panel (RB2Recomp's experience).
  const int32_t frame_rate = REXCVAR_GET(rbb_frame_rate);
  if (frame_rate > 60) {
    double rate = frame_rate;
    if (!rex::cvar::Query<bool>("vblank_follows_display")) {
      const double display = DisplayRefresh(rex::cvar::Query<int32_t>("monitor"));
      if (display > 0.0 && std::abs(display - frame_rate) <= frame_rate * 0.02) rate = display * (1.0 - 0.0025);
    }
    rex::cvar::SetFlagByName("video_mode_refresh_rate", std::to_string(rate));
    REXLOG_INFO("[options] rbb_frame_rate {}: the emulated vertical blank at {:.2f} Hz", frame_rate, rate);

    // V-Sync (FIFO) shows one frame per refresh of the display the window is on: in a window, or on a monitor slower
    // than the rate chosen (a 75 Hz one with 144 chosen), it held the game at that display's rate, and frames queued
    // behind it. MAILBOX instead: still never torn, but the newest frame is shown at each refresh and the game is
    // never made to wait, so it runs at the rate chosen.
    if (rex::cvar::Query<std::string>("native_x_renderer_present_mode") == "vsync") {
      const double display = DisplayRefresh(rex::cvar::Query<int32_t>("monitor"));
      if (display > 0.0 && frame_rate > display * 1.02) {
        rex::cvar::SetFlagByName("native_x_renderer_present_mode", "mailbox");
        REXLOG_INFO("[options] V-Sync: the display refreshes at {:.2f} Hz, below rbb_frame_rate {}: frames shown "
                    "with MAILBOX (no tearing, no wait)",
                    display, frame_rate);
      } else if (rex::cvar::Query<std::string>("native_x_renderer_window_present_mode") == "vsync") {
        rex::cvar::SetFlagByName("native_x_renderer_window_present_mode", "mailbox");
        REXLOG_INFO("[options] V-Sync in a window: frames shown with MAILBOX (no tearing, no wait), so the window "
                    "runs at rbb_frame_rate {} whatever monitor it is on",
                    frame_rate);
      }
    }
  }

  // Blitz Ultimate (src/mods.cpp) saves its in-game settings, its offline scores and its screenshots in the game's
  // own folder (GAME:/ulti_settings.dta, GAME:/SCORES), as on a console. The SDK mounts that folder read-only unless
  // allow_game_relative_writes: the failed write stopped the game when a mod setting was changed.
  if (rex::cvar::Query<bool>("rbb_blitz_ultimate") && !rex::cvar::Query<bool>("allow_game_relative_writes")) {
    rex::cvar::SetFlagByName("allow_game_relative_writes", "true");
    REXLOG_INFO("[options] allow_game_relative_writes set to true: Blitz Ultimate saves its settings and scores in "
                "the game's folder");
  }

  // NativeXRenderer draws through its own Vulkan device; the SDK's backend on Vulkan too keeps one graphics API.
  if (rex::cvar::Query<bool>("native_x_renderer") && rex::cvar::Query<std::string>("gpu_backend") != "vulkan") {
    rex::cvar::SetFlagByName("gpu_backend", "vulkan");
    REXLOG_INFO("[options] gpu_backend set to vulkan: NativeXRenderer draws");
  }

  // Ultrawide on the Xenos path: the cameras see with the window's aspect ratio, so the presenter must stretch the
  // frame over the window instead of showing it 16:9 with bars. NativeXRenderer fills the window itself.
  if (REXCVAR_GET(rbb_ultrawide) && !rex::cvar::Query<bool>("native_x_renderer") &&
      rex::cvar::Query<bool>("present_letterbox")) {
    rex::cvar::SetFlagByName("present_letterbox", "false");
    REXLOG_INFO("[options] present_letterbox set to false: rbb_ultrawide stretches the image");
  }

  REXLOG_INFO("[options] fullscreen={} window={}x{} gpu_backend={} native_x_renderer={} rbb_frame_rate={} "
              "rbb_ultrawide={} fill_screen={}",
              rex::cvar::Query<bool>("fullscreen"), rex::cvar::Query<int32_t>("window_width"),
              rex::cvar::Query<int32_t>("window_height"), rex::cvar::Query<std::string>("gpu_backend"),
              rex::cvar::Query<bool>("native_x_renderer"), frame_rate, REXCVAR_GET(rbb_ultrawide),
              rex::cvar::Query<bool>("native_x_renderer_fill_screen"));
}

std::filesystem::path GpuPluginPath() {
  std::filesystem::path exe_dir = rex::filesystem::GetExecutableFolder();
#if defined(_WIN32)
  const char* names[] = {"rexgpu-xenos.dll", "rexgpu-xenosrd.dll", "rexgpu-xenosd.dll"};
#else
  const char* names[] = {"librexgpu-xenos.so", "librexgpu-xenosrd.so", "librexgpu-xenosd.so"};
#endif
  for (const char* name : names) {
    if (std::filesystem::exists(exe_dir / name)) return exe_dir / name;
  }
  return exe_dir / names[0];
}

void ConfigureUserData(std::filesystem::path& user_data_root, std::filesystem::path& cache_root) {
  if (!rex::cvar::Query<std::string>("user_data_root").empty()) return;  // chosen on the command line
  std::filesystem::path portable = rex::filesystem::GetExecutableFolder() / "userdata";
  std::error_code ec;
  std::filesystem::create_directories(portable, ec);
  std::filesystem::path probe = portable / ".write_test";
  {
    std::ofstream f(probe, std::ios::binary);
    if (!f) return;
  }
  std::filesystem::remove(probe, ec);
  user_data_root = portable;
  if (rex::cvar::Query<std::string>("cache_root").empty()) cache_root = portable / "cache";
}

void ConfigureProfile(const std::filesystem::path& user_data_root) {
  if (!rex::cvar::Query<std::string>("profile_root").empty()) return;  // chosen on the command line
  if (std::optional<launcher::profiles::GameProfile> profile = launcher::profiles::ForGame(user_data_root)) {
    std::u8string folder = profile->folder.u8string();
    rex::cvar::SetFlagByName("profile_root", std::string(folder.begin(), folder.end()));
    if (rex::cvar::Query<std::string>("profile_name").empty()) {
      rex::cvar::SetFlagByName("profile_name", profile->name);
    }
  }
}

}  // namespace rbb
