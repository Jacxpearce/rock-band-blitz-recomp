// rbb - Rock Band Blitz Launcher's options (rbb_options.toml), the portable user data and the launcher's profiles.

#pragma once

#include <filesystem>

namespace rbb {

// rbb_options.toml (written by the launcher), loaded after rbb.toml so that it wins; the command line wins over both.
// Then the frame rate (the emulated vertical blank), Vulkan with NativeXRenderer, and ultrawide on the Xenos path.
void LoadLauncherOptions(const std::filesystem::path& options_path, const std::filesystem::path& gpu_plugin_path);

// The SDK's GPU plugin next to the executable (its cvars register when it loads).
std::filesystem::path GpuPluginPath();

// User data (saves, profile, shader cache) in userdata\ next to rbb.exe when that folder can be written; otherwise
// the SDK's default (Documents\rbb).
void ConfigureUserData(std::filesystem::path& user_data_root, std::filesystem::path& cache_root);

// The launcher's player profile this run uses (its profile store, recomp_launcher/profile_store.h).
void ConfigureProfile(const std::filesystem::path& user_data_root);

}  // namespace rbb
