// rbb - installing the game from its Xbox Live Arcade package (the launcher's first run).

#pragma once

namespace rbb {

// With --extract_game_package=<package> --extract_game_package_to=<folder>: extracts the package's files into the
// folder and returns true (the process then ends). Progress goes to standard output for the launcher.
bool RunPackageInstallToolMode();
bool PackageInstallRequested();

}  // namespace rbb
