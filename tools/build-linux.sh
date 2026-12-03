#!/usr/bin/env bash
# Builds Rock Band Blitz (RBBRecomp) natively for Linux: the game (rbb) and its launcher, for the Steam Deck or a desktop.
# The Windows build's tools/build.ps1, for Linux. A private build: this machine's game folder and song audio keys
# built in, as on Windows.
#
# On a Steam Deck, in Desktop Mode, inside a Distrobox container (SteamOS itself is read-only):
#   distrobox create --name rbb-build --image ubuntu:24.04
#   distrobox enter rbb-build
#   bash ~/RockBandBlitz_extracted/RBBRecomp/tools/build-linux.sh --install-deps     (the first time)
#   bash ~/RockBandBlitz_extracted/RBBRecomp/tools/build-linux.sh                    (later builds)
#
# The folder layout is the Windows one: RBBRecomp/ inside the game's extracted folder, whose default.xex the codegen reads
# (rbb_manifest.toml: ../default.xex) and which the personal build plays from.
#
# It fetches, into RBBRecomp/ (as build.ps1 does, at the same commits, with the same patches):
#   thirdparty/rexglue-sdk   ElGuslml/rexglue-sdk (branch recomp) + patches/rexglue-sdk-rbb.patch
#   native_x_renderer        ElGuslml/NativeXRenderer + patches/native-x-renderer-rbb.patch
#   recomp_launcher          ElGuslml/RecompLauncher + patches/recomp-launcher-rbb.patch
# then configures and builds out/build/linux-amd64-release/ (the first build takes an hour or more on a Deck), and
# packs the launcher, the game and their libraries into one file, out/RBBRecomp-<version>-x86_64.AppImage (the version from res/version.h), which runs on
# SteamOS itself, outside the container (tools/appimage/AppRun says where it keeps settings and saves).
#
# Options:
#   --install-deps   install the compilers and libraries first (Ubuntu 24.04 container: apt and LLVM's clang 20;
#                    Arch: pacman), with sudo
#   --skip-fetch     use the checkouts as they are
#   --jobs N         parallel compile jobs (default: the CPU count; 4 keeps a Deck responsive)
#   --desktop-entry  also add the AppImage to the desktop's application menu as "Rock Band Blitz"

set -uo pipefail

SDK_COMMIT=ad3d19415428cd2a7b8d4cf70bba2c47b5ea3901
NXR_COMMIT=6af3de0779f7c033d62c7b50009d2f0d17c7b415
LAUNCHER_COMMIT=da869bffd1924bba4fb9d416c89dd89febc6cf59
PRESET=linux-amd64-release
# Onyx (github.com/mtolly/onyx, GPL v3): its Linux AppImage's contents go into the AppImage, for the launcher's Convert tab.
ONYX_VERSION=20261111

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GAME_ROOT="$(dirname "$PROJECT_DIR")"
SDK_DIR="$PROJECT_DIR/thirdparty/rexglue-sdk"
NXR_DIR="$PROJECT_DIR/native_x_renderer"
LAUNCHER_DIR="$PROJECT_DIR/recomp_launcher"
BUILD_DIR="$PROJECT_DIR/out/build/$PRESET"
LOG_DIR="$PROJECT_DIR/build-logs"
mkdir -p "$LOG_DIR"

INSTALL_DEPS=0
SKIP_FETCH=0
DESKTOP_ENTRY=0
JOBS="$(nproc)"
while [ $# -gt 0 ]; do
  case "$1" in
    --install-deps) INSTALL_DEPS=1 ;;
    --skip-fetch) SKIP_FETCH=1 ;;
    --desktop-entry) DESKTOP_ENTRY=1 ;;
    --jobs) shift; JOBS="$1" ;;
    -h|--help) sed -n '2,32p' "$0"; exit 0 ;;
    *) echo "Unknown option: $1 (see --help)"; exit 1 ;;
  esac
  shift
done

cyan() { printf '\n\033[36m=== %s ===\033[0m\n' "$*"; }
red() { printf '\033[31m%s\033[0m\n' "$*"; }
green() { printf '\033[32m%s\033[0m\n' "$*"; }
yellow() { printf '\033[33m%s\033[0m\n' "$*"; }

# Runs a step with its output to the terminal and to build-logs/<log>; stops the script when it fails.
step() {
  local name="$1" log="$LOG_DIR/$2"
  shift 2
  cyan "$name  (log: $log)"
  echo "=== $name  $(date -Iseconds)" >> "$log"
  "$@" 2>&1 | tee -a "$log"
  local status=${PIPESTATUS[0]}
  if [ "$status" -ne 0 ]; then
    red "$name FAILED (exit $status). Full log: $log"
    exit 1
  fi
}

# --- Dependencies ------------------------------------------------------------------------------------------------
install_deps_apt() {
  # Ubuntu 24.04 only: a newer Ubuntu's C library (glibc) is newer than SteamOS's, so what it builds does not start on
  # the Steam Deck.
  . /etc/os-release
  if [ "${ID:-}" = ubuntu ] && [ "${VERSION_ID:-}" != "24.04" ]; then
    echo "This is Ubuntu ${VERSION_ID:-?}: build in Ubuntu 24.04 (WSL: wsl --install -d Ubuntu-24.04, then wsl -d Ubuntu-24.04),"
    echo "whose C library SteamOS has too. What a newer Ubuntu builds does not start on the Steam Deck."
    return 1
  fi
  sudo apt-get update
  sudo DEBIAN_FRONTEND=noninteractive apt-get install -y \
    build-essential git cmake ninja-build pkg-config python3 nasm curl wget gnupg lsb-release \
    software-properties-common ca-certificates file squashfs-tools \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev \
    libxinerama-dev libxkbcommon-dev libxkbcommon-x11-dev libx11-xcb-dev libxcb1-dev libxcb-randr0-dev libxrender-dev libdrm-dev libgbm-dev libegl-dev libgl-dev libgles-dev \
    libwayland-dev wayland-protocols libdecor-0-dev libdbus-1-dev libudev-dev libibus-1.0-dev \
    libasound2-dev libpulse-dev libpipewire-0.3-dev libusb-1.0-0-dev libvulkan-dev mesa-vulkan-drivers zenity
  # Clang 20 (the SDK's compiler; Ubuntu 24.04 has 18): LLVM's own packages.
  if ! command -v clang++-20 >/dev/null 2>&1 && ! apt-cache show clang-20 >/dev/null 2>&1; then
    wget -qO /tmp/llvm.sh https://apt.llvm.org/llvm.sh && sudo bash /tmp/llvm.sh 20 || return 1
  fi
  sudo apt-get install -y clang-20 lld-20 llvm-20 || return 1
  sudo ln -sf /usr/bin/ld.lld-20 /usr/local/bin/ld.lld
}

install_deps_pacman() {
  sudo pacman -Syu --noconfirm --needed \
    base-devel git cmake ninja pkgconf python nasm curl clang lld llvm squashfs-tools \
    libx11 libxcb libxext libxrandr libxcursor libxfixes libxi libxss libxtst libxinerama libxkbcommon libdrm mesa \
    wayland wayland-protocols libdecor dbus systemd-libs ibus alsa-lib libpulse pipewire libusb \
    vulkan-icd-loader vulkan-headers vulkan-radeon zenity
}

if [ "$INSTALL_DEPS" = 1 ]; then
  if command -v apt-get >/dev/null 2>&1; then
    step 'Install the compilers and libraries (apt)' deps.log install_deps_apt
  elif command -v pacman >/dev/null 2>&1; then
    step 'Install the compilers and libraries (pacman)' deps.log install_deps_pacman
  else
    red 'No apt-get or pacman here: install clang (18 or later), lld, cmake, ninja, git and the X11/Wayland/ALSA/'
    red 'PulseAudio/PipeWire development packages yourself, then run this again without --install-deps.'
    exit 1
  fi
fi

# --- Tool checks -------------------------------------------------------------------------------------------------
CC_BIN=""; CXX_BIN=""
for v in 20 21 19 18; do
  if command -v "clang++-$v" >/dev/null 2>&1 && command -v "clang-$v" >/dev/null 2>&1; then
    CC_BIN="$(command -v clang-$v)"; CXX_BIN="$(command -v clang++-$v)"; break
  fi
done
if [ -z "$CXX_BIN" ] && command -v clang++ >/dev/null 2>&1; then
  major="$(clang++ -dumpversion | cut -d. -f1)"
  if [ "${major:-0}" -ge 18 ]; then CC_BIN="$(command -v clang)"; CXX_BIN="$(command -v clang++)"; fi
fi
if [ -z "$CXX_BIN" ]; then
  red 'Clang 18 or later was not found. Run this script with --install-deps (inside the Distrobox container).'
  exit 1
fi
echo "Clang: $("$CXX_BIN" --version | head -1)"
for tool in cmake ninja git ld.lld mksquashfs curl; do
  if ! command -v "$tool" >/dev/null 2>&1; then
    red "$tool was not found. Run this script with --install-deps."
    exit 1
  fi
done
if [ ! -f "$GAME_ROOT/default.xex" ]; then
  red "The game's default.xex was not found in $GAME_ROOT (the folder RBBRecomp is in)."
  red 'Copy the whole extracted game folder (with RBBRecomp inside it) to this machine, as it is on the PC.'
  exit 1
fi
if [ ! -f "$PROJECT_DIR/src/rbb_mogg_keys_private.inc" ]; then
  yellow 'Note: src/rbb_mogg_keys_private.inc is not here: encrypted song audio needs a mogg_keys.txt next to rbb.'
fi

# Checkouts copied from a PC (an exFAT or NTFS drive) can belong to another user: Git refuses them otherwise.
git config --global --get-all safe.directory 2>/dev/null | grep -qx "$PROJECT_DIR/\*" ||
  { git config --global --add safe.directory "$PROJECT_DIR"; git config --global --add safe.directory "$PROJECT_DIR/*"; }

# --- Fetch -------------------------------------------------------------------------------------------------------
# Clones $url into $dir (once), checks out $commit with its submodules, applies $patch (once).
fetch() {
  local name="$1" url="$2" dir="$3" commit="$4" patch="$5" log="$6"
  if [ ! -d "$dir/.git" ]; then
    rm -rf "$dir"
    step "Clone $name" "$log" git -c core.autocrlf=false clone --config core.autocrlf=false "$url" "$dir"
  fi
  local head
  head="$(git -C "$dir" rev-parse HEAD 2>/dev/null || true)"
  if [ "${head#"$commit"}" = "$head" ]; then
    step "Check out $name ${commit:0:7}" "$log" bash -c \
      "git -C '$dir' fetch origin && git -C '$dir' reset --hard && git -C '$dir' checkout --force '$commit'"
  fi
  step "$name submodules" "$log" git -C "$dir" submodule update --init --recursive
  if git -C "$dir" apply --reverse --check --whitespace=nowarn "$patch" >/dev/null 2>&1; then
    echo "$name: patch already applied"
  else
    # An older version of the patch may be in: from the clean commit again, then the patch.
    step "Patch $name" "$log" bash -c \
      "git -C '$dir' reset --hard --quiet && git -C '$dir' clean -fd --quiet && git -C '$dir' apply --whitespace=nowarn '$patch'"
  fi
}

if [ "$SKIP_FETCH" = 0 ]; then
  mkdir -p "$PROJECT_DIR/thirdparty"
  # A Windows symlink placeholder or an empty folder from the copy goes.
  for d in "$SDK_DIR" "$NXR_DIR" "$LAUNCHER_DIR"; do [ -L "$d" ] && rm -f "$d"; done
  fetch 'ReXGlue SDK (recomp branch)' https://github.com/ElGuslml/rexglue-sdk.git "$SDK_DIR" "$SDK_COMMIT" \
    "$PROJECT_DIR/patches/rexglue-sdk-rbb.patch" fetch-sdk.log
  fetch 'NativeXRenderer' https://github.com/ElGuslml/NativeXRenderer.git "$NXR_DIR" "$NXR_COMMIT" \
    "$PROJECT_DIR/patches/native-x-renderer-rbb.patch" fetch-nxr.log
  fetch 'RecompLauncher' https://github.com/ElGuslml/RecompLauncher.git "$LAUNCHER_DIR" "$LAUNCHER_COMMIT" \
    "$PROJECT_DIR/patches/recomp-launcher-rbb.patch" fetch-launcher.log
fi

# The programs can't be replaced while they run.
if pgrep -x rbb >/dev/null 2>&1 || pgrep -f 'Rock Band Blitz Launcher' >/dev/null 2>&1; then
  red 'Close Rock Band Blitz Launcher and the game first, then run this again.'
  exit 1
fi

# --- Configure and build -------------------------------------------------------------------------------------------
cd "$PROJECT_DIR" || exit 1
# A build folder configured on another machine or with another compiler starts again.
if [ -f "$BUILD_DIR/CMakeCache.txt" ] && ! grep -q "CMAKE_CXX_COMPILER:[A-Z]*=$CXX_BIN\$" "$BUILD_DIR/CMakeCache.txt"; then
  rm -rf "$BUILD_DIR"
fi
step 'Configure (SDK + NativeXRenderer + game + launcher)' configure-linux.log \
  cmake --preset "$PRESET" -DCMAKE_C_COMPILER="$CC_BIN" -DCMAKE_CXX_COMPILER="$CXX_BIN"
step 'Build (SDK, codegen, game, NativeXRenderer, launcher; Release)' build-linux.log \
  cmake --build --preset "$PRESET" -j "$JOBS"
# The first build runs the codegen, which lists the game's generated sources: CMake configures again for them and the
# build goes on (as on Windows, where the second pass is the same command).
if [ ! -x "$BUILD_DIR/rbb" ]; then
  step 'Build (after the codegen)' build-linux.log cmake --build --preset "$PRESET" -j "$JOBS"
fi
if [ ! -x "$BUILD_DIR/rbb" ]; then
  red "The build finished but $BUILD_DIR/rbb is not there; see build-logs/build-linux.log."
  exit 1
fi

# --- The AppImage ------------------------------------------------------------------------------------------------
# The container's C++ runtime next to rbb (its rpath is its own folder): SteamOS's may be older than the one it was
# built against. The launcher has its own linked in.
for lib in libstdc++.so.6 libgcc_s.so.1; do
  path="$("$CXX_BIN" -print-file-name="$lib")"
  if [ -f "$path" ]; then cp -L "$path" "$BUILD_DIR/$lib"; fi
done
# SDK runtime libraries the post-build step did not copy (an older CMake run).
for lib in "$SDK_DIR"/out/linux-amd64/*.so*; do
  [ -f "$lib" ] && cp -u "$lib" "$BUILD_DIR/"
done

# The newest C library version the programs need, against the host's when the container can ask it.
need="$(objdump -T "$BUILD_DIR/rbb" "$BUILD_DIR"/*.so* "$BUILD_DIR/Rock Band Blitz Launcher" 2>/dev/null |
        grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)"
if command -v distrobox-host-exec >/dev/null 2>&1; then
  host="$(distrobox-host-exec ldd --version 2>/dev/null | head -1 | grep -o '[0-9]\+\.[0-9]\+$')"
  if [ -n "$host" ] && [ -n "$need" ] && [ "$(printf '%s\n%s\n' "${need#GLIBC_}" "$host" | sort -V | tail -1)" != "$host" ]; then
    yellow "SteamOS has glibc $host but the build needs ${need#GLIBC_}: the AppImage will only start inside the"
    yellow "container (distrobox enter rbb-build). Build in an older container (ubuntu:24.04) to run it on SteamOS."
  fi
fi

# Onyx for the Convert tab: its release's AppImage, unpacked once into out/onyx/ (its own runtime does it, no FUSE).
ONYX_DIR="$PROJECT_DIR/out/onyx/onyx-$ONYX_VERSION"
fetch_onyx() {
  local cache="$PROJECT_DIR/out/onyx"
  local image="$cache/onyx-$ONYX_VERSION-linux-x64.AppImage"
  mkdir -p "$cache" || return 1
  if [ ! -s "$image" ]; then
    curl -fL --retry 3 -o "$image.part" \
      "https://github.com/mtolly/onyx/releases/download/$ONYX_VERSION/onyx-$ONYX_VERSION-linux-x64.AppImage" || return 1
    mv -f "$image.part" "$image"
  fi
  chmod +x "$image"
  rm -rf "$cache/squashfs-root" "$ONYX_DIR"
  (cd "$cache" && "$image" --appimage-extract >/dev/null) || return 1
  mv "$cache/squashfs-root" "$ONYX_DIR"
}
if [ ! -x "$ONYX_DIR/AppRun" ]; then
  step "Fetch Onyx $ONYX_VERSION (the Convert tab)" onyx.log fetch_onyx
fi

# The AppDir: AppRun (tools/appimage/AppRun), the desktop entry and icon at its top, the program in usr/lib.
APPDIR="$PROJECT_DIR/out/appimage/AppDir"
RECOMP_VERSION="$(sed -n 's/.*RECOMP_VERSION_STR *"\([^"]*\)".*/\1/p' "$PROJECT_DIR/res/version.h" | head -n 1)"
APPIMAGE_FILE="$PROJECT_DIR/out/RBBRecomp-${RECOMP_VERSION:-0.0.0}-x86_64.AppImage"
RUNTIME="$PROJECT_DIR/out/appimage/runtime-x86_64"
make_appdir() {
  rm -rf "$APPDIR"
  local program="$APPDIR/usr/lib/rock-band-blitz"
  mkdir -p "$program" || return 1
  local file
  for file in rbb "Rock Band Blitz Launcher" rexsteam rbb.map mogg_keys.txt; do
    if [ -e "$BUILD_DIR/$file" ]; then cp -L "$BUILD_DIR/$file" "$program/"; fi
  done
  for file in "$BUILD_DIR"/*.so "$BUILD_DIR"/*.so.*; do
    if [ -f "$file" ]; then cp -L "$file" "$program/"; fi
  done
  if [ ! -x "$program/rbb" ] || [ ! -x "$program/Rock Band Blitz Launcher" ]; then
    echo "rbb or the launcher is missing from $BUILD_DIR"
    return 1
  fi
  # The button glyphs (the launcher's hints and the game's prompts, src/glyphs.cpp).
  cp -a "$PROJECT_DIR/glyphs" "$program/glyphs" || return 1
  # The Recompiled logo's plate (src/menu_logo.cpp).
  cp -a "$PROJECT_DIR/logo" "$program/logo" || return 1
  # Onyx, whole (its own libraries and resources), for the Convert tab: onyx/AppRun.
  cp -a "$ONYX_DIR" "$program/onyx" || return 1
  printf '%s\n' "Onyx $ONYX_VERSION by Michael Tolly: https://github.com/mtolly/onyx" \
    'Free software under the GNU General Public License v3 (usr/bin/onyx-resources/LICENSE.txt).' \
    "Its source code, this release's: https://github.com/mtolly/onyx/tree/$ONYX_VERSION" \
    "The launcher's Convert tab runs it to make Clone Hero songs into Rock Band 3 packages." \
    > "$program/onyx/ABOUT ONYX.txt"
  install -m 755 "$PROJECT_DIR/tools/appimage/AppRun" "$APPDIR/AppRun" || return 1
  printf '%s\n' '[Desktop Entry]' 'Type=Application' 'Name=Rock Band Blitz' \
    'Comment=Rock Band Blitz (Xbox 360), recompiled' 'Exec=AppRun' 'Icon=rock-band-blitz' 'Categories=Game;' \
    'StartupWMClass=rbb-launcher' 'Terminal=false' > "$APPDIR/rock-band-blitz.desktop"
  cp "$PROJECT_DIR/res/icon.png" "$APPDIR/rock-band-blitz.png" || return 1
  ln -sf rock-band-blitz.png "$APPDIR/.DirIcon"
  # Licenses of what the AppImage carries.
  local licenses="$APPDIR/usr/share/licenses/rock-band-blitz"
  mkdir -p "$licenses"
  cp "$PROJECT_DIR/THIRD_PARTY_NOTICES.md" "$licenses/" 2>/dev/null
  cp "$SDK_DIR/LICENSE" "$licenses/rexglue-sdk-LICENSE.txt" 2>/dev/null
  cp "$NXR_DIR/LICENSE" "$licenses/NativeXRenderer-LICENSE.txt" 2>/dev/null
  cp "$LAUNCHER_DIR/LICENSE" "$licenses/RecompLauncher-LICENSE.txt" 2>/dev/null
  cp "$LAUNCHER_DIR"/fonts/OFL-*.txt "$licenses/" 2>/dev/null
  cp "$ONYX_DIR/usr/bin/onyx-resources/LICENSE.txt" "$licenses/Onyx-LICENSE.txt" 2>/dev/null
  return 0
}
step 'Gather the AppImage contents' appimage.log make_appdir

# The AppImage runtime (AppImage's static type 2 runtime: it needs no libfuse2 on the system), fetched once.
if [ ! -s "$RUNTIME" ]; then
  step 'Fetch the AppImage runtime' appimage.log curl -fL --retry 3 --create-dirs -o "$RUNTIME" \
    https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64
fi
pack_appimage() {
  local squashfs="$PROJECT_DIR/out/appimage/AppDir.squashfs"
  rm -f "$squashfs" "$APPIMAGE_FILE.part"
  mksquashfs "$APPDIR" "$squashfs" -root-owned -noappend -comp zstd -Xcompression-level 15 -b 1M -quiet || return 1
  cat "$RUNTIME" "$squashfs" > "$APPIMAGE_FILE.part" || return 1
  chmod 755 "$APPIMAGE_FILE.part" && mv -f "$APPIMAGE_FILE.part" "$APPIMAGE_FILE"
  rm -f "$squashfs"
}
step 'Pack the AppImage' appimage.log pack_appimage

if [ "$DESKTOP_ENTRY" = 1 ]; then
  apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
  icons="${XDG_DATA_HOME:-$HOME/.local/share}/icons/hicolor/256x256/apps"
  mkdir -p "$apps" "$icons"
  cp "$PROJECT_DIR/res/icon.png" "$icons/rock-band-blitz.png"
  printf '%s\n' '[Desktop Entry]' 'Type=Application' 'Name=Rock Band Blitz' \
    'Comment=Rock Band Blitz (Xbox 360), recompiled' "Exec=\"$APPIMAGE_FILE\"" 'Icon=rock-band-blitz' \
    'Categories=Game;' 'StartupWMClass=rbb-launcher' 'Terminal=false' > "$apps/rock-band-blitz.desktop"
  green "Added to the application menu: $apps/rock-band-blitz.desktop"
fi

green "
Built: $APPIMAGE_FILE  ($(du -h "$APPIMAGE_FILE" | cut -f1))
One file with the launcher, the game, Onyx (the Convert tab) and their libraries: copy it anywhere. Settings, saves, logs, mods and the
installed game files go to ~/.local/share/rock-band-blitz/ (to keep them beside the AppImage instead, make a folder
named \"$(basename "$APPIMAGE_FILE").home\" next to it).
  Launcher:  \"$APPIMAGE_FILE\"
  Game only: \"$APPIMAGE_FILE\" --game
For Game Mode: Steam > Games > Add a Non-Steam Game to My Library > Browse > the AppImage."
