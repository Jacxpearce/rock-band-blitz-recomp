<p align="center">
  <img src="res/icon.svg" alt="Rock Band Blitz Recomp icon" width="128">
</p>

<h1 align="center">Rock Band Blitz Recomp</h1>

<p align="center">
  <a href="https://github.com/Jacxpearce/rock-band-blitz-recomp/releases/latest"><img src="https://img.shields.io/github/v/release/Jacxpearce/rock-band-blitz-recomp?label=release" alt="Latest release"></a>
  <img src="https://img.shields.io/badge/platforms-Windows%20%7C%20Linux%20%7C%20Steam%20Deck-blue" alt="Platforms">
  <img src="https://img.shields.io/badge/graphics-Vulkan-red" alt="Vulkan">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-green" alt="MIT license"></a>
</p>

<p align="center"><b>🥁 Rock Band Blitz, rebuilt as a native PC game for Windows and Linux, Built for SteamOS.</b></p>

> [!IMPORTANT]
> **The game is not included.** You need your own Xbox Live Arcade package of Rock Band Blitz for the Xbox 360.
> This repository contains no game code or game files. The game's code is recompiled on your machine at build
> time, from your own `default.xex`.

This project is not affiliated with or endorsed by Harmonix.

---

## 🎮 Getting started

1. Download the latest release:
   - **Windows:** `RBBRecomp-<version>.zip`. Extract it anywhere.
   - **Linux / Steam Deck:** `RBBRecomp-<version>-x86_64.AppImage`.
2. Open the launcher: `Rock Band Blitz Launcher.exe` on Windows, the AppImage on Linux.
3. On the first run, choose your Rock Band Blitz Xbox Live Arcade package. The launcher checks it's the right game
   and installs it for you.
4. Press **Play**.

On a Steam Deck in Game Mode, add the AppImage to Steam as a Non-Steam Game, add `--game` to launch options to boot straight into the game.

## 💻 Requirements

- **Windows:** Windows 10 or 11 (64-bit)
- **Linux:** a 64-bit distribution at least as recent as SteamOS 3 (glibc 2.39 or newer)
- A graphics card with Vulkan 1.3
- Rock Band Blitz Demo XBLA Package
- **Optional, but Recommended** [Rock Band Blitz Ultimate](https://github.com/ultimate-mods-rb/blitz-ultimate)

## ✨ Features

- **Native Vulkan rendering** with NativeXRenderer, at internal resolutions up to 4k
- **Upscaling** with FSR 1 or NIS; on Windows
- **Frame Generation** with DLSS and FSR 3
- **Higher frame rates:** 75, 90, 120, 144, 160, 165 or 240 FPS, with V-Sync
- **Proper Ultrawide and Ultratall support:** the cameras widens and heightens to fit your screen instead of stretching
- **A launcher** for settings, controls, profiles, achievements, DLC and mods
- **DLC from any folder:** your DLC folder is read where it is, with no copying. Song packs stored in
  `00000001` folders work too.
- **Clone Hero song conversions:** turn Clone Hero song folders and `.sng` files into Rock Band 3 song packages, right in the
  launcher thanks to [onyx](https://github.com/mtolly/onyx)
- **Mod packs:** add [Rock Band Blitz Ultimate](https://github.com/ultimate-mods-rb/blitz-ultimate) (Xbox Build) straight from it's zip
- **No "dirty disk" error:** a custom song that can't be read is skipped instead of stopping the game
- **Button glyphs:** the game's prompts and the launcher show the buttons of the controller you play with. Xbox, PlayStation, Steam Deck or Nintendo Switch, changing when you switch controllers, or one set you choose
  (Controls > Glyphs)
- **Change Main menu logo:** original, Rock Band Blitz Ultimate, or the Recompiled logo, change under Settings >
  Game in the launcher
- **Crash reports:** if the game crashes, the log records where

## 🐞 Reporting a problem

Open an [issue](https://github.com/Jacxpearce/rock-band-blitz-recomp/issues) and attach your logs:

- **Windows:** the `logs` folder next to the launcher
- **Linux:** `~/.local/share/rock-band-blitz/logs`

Include the launcher log (`launcher_*.log`) and the game log (`rbb_*.log`) from the session where it went wrong, and
say what you were doing when it happened.

### Known limitations/Issues

- **Linux:** DLSS, FSR 3 frame generation are windows only.
- **Linux:** the launcher hides a few seconds after you press Play, rather than the moment the game window appears.
- **Linux:** if the game is left open when putting the steam deck to sleep, the game will crash shortly after being awake, currently investigating 
- Frame rates above 60 are experimental.

## 🛠️ Building from source

The build scripts download the ReXGlue SDK, NativeXRenderer and RecompLauncher at fixed commits, apply this project's
`patches/`, and recompile the game from your own `default.xex`. Put this repository inside the folder with your game
files:

```
RockBandBlitz/             <- your game files (default.xex, gen/, ...)
RockBandBlitz/RBBRecomp/   <- this repository
```

**Windows** (Visual Studio 2022 Build Tools with C++ and ATL, LLVM/Clang, CMake 3.25+, Git):

```powershell
powershell -ExecutionPolicy Bypass -File tools\build.ps1
```

**Linux / Steam Deck** (Ubuntu 24.04; on the Deck, in a Distrobox container in Desktop Mode):

```bash
distrobox create --name rbb-build --image ubuntu:24.04
distrobox enter rbb-build
bash RBBRecomp/tools/build-linux.sh --install-deps --jobs 4   # the first time
bash RBBRecomp/tools/build-linux.sh --jobs 4                  # later builds
```

This makes `out/RBBRecomp-<version>-x86_64.AppImage`. Settings, saves, mods and the installed game are kept in
`~/.local/share/rock-band-blitz/`.

The first build takes a while, because the SDK is built from source.

## 🙏 Credits

- [ElGuslml](https://github.com/ElGuslml), for the [ReXGlue SDK](https://github.com/ElGuslml/rexglue-sdk) (`recomp`
  branch), [NativeXRenderer](https://github.com/ElGuslml/NativeXRenderer) and
  [RecompLauncher](https://github.com/ElGuslml/RecompLauncher), which this project is built with
- [Onyx](https://github.com/mtolly/onyx) by mtolly, used by the Convert tab (GPL v3, shipped as a separate program)
- [Blitz Ultimate](https://github.com/ultimate-mods-rb/blitz-ultimate), the mod supported in the Mods tab
- [Chillax](https://www.fontshare.com/fonts/chillax) by Indian Type Foundry, the Recompiled plate's lettering
- [Xelu's Free Controllers & Keyboard Prompts](https://thoseawesomeguys.com/prompts/) (CC0), the button glyphs
- Harmonix, for Rock Band Blitz

The full list of third-party licenses is in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## AI

This project is developed with the help of [Claude, by Anthropic](https://claude.ai)

## 📜 License

This project's own code is under the [MIT License](LICENSE). Third-party components keep their own licenses. Rock Band
Blitz and its content belong to their owners, Harmonix.
