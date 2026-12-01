// rbb - a crash's report in the log: where it happened (rbb.exe's function names from rbb.map) and a minidump.

#pragma once

#include <filesystem>

namespace rbb {

void InstallCrashHandler(const std::filesystem::path& user_data_root);

}  // namespace rbb
