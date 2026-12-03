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

<p align="center"><b>🥁 Rock Band Blitz, rebuilt as a native PC game for Windows, Linux and the Steam Deck.</b></p>

> [!IMPORTANT]
> **The game is not included.** You need your own Xbox Live Arcade package of Rock Band Blitz for the Xbox 360.
> This repository contains no game code, game files or keys. The game's code is recompiled on your machine, at build
> time, from your own `default.xex`.

This project is not affiliated with or endorsed by Harmonix or the owners of Rock Band Blitz.

---

## 🎮 Getting started

1. Download the latest release:
   - **Windows:** `RBBRecomp-<version>.zip`. Extract it anywhere.
   - **Linux / Steam Deck:** `RBBRecomp-<version>-x86_64.AppImage`. Make it executable.
2. Open the launcher: `Rock Band Blitz Launcher.exe` on Windows, the AppImage on Linux.
3. On the first run, choose your Rock Band Blitz Xbox Live Arcade package. The launcher checks it's the right game
   and installs it for you.
4. Press **Play**.

Encrypted song audio needs your own `mogg_keys.txt` next to the game. None is included.

On a Steam Deck in Game Mode, add the AppImage to Steam as a Non-Steam Game.

## 💻 Requirements

- **Windows:** Windows 10 or 11 (64-bit)
- **Linux:** a 64-bit distribution at least as recent as SteamOS 3 (glibc 2.39 or newer)
- A graphics card with Vulkan 1.3
- A CPU with SSE4.2

## ✨ Features

- **Native Vulkan rendering** with NativeXRenderer, at internal resolutions up to 2160 lines
- **Upscaling** with FSR 1 or NIS; on Windows, also DLSS and FSR 3 with frame generation
- **Higher frame rates:** 75, 90, 120, 144, 160, 165 or 240 FPS (experimental), with V-Sync that follows your choice
- **Ultrawide support:** the cameras widen to fit your screen (Hor+), so nothing is stretched
- **A launcher** for settings, controls, profiles, achievements, DLC and mods
- **Install from your own package:** the launcher installs the game from your Xbox Live Arcade package
- **DLC from any folder:** your DLC folder is read where it is, with no copying. Song packs stored as saved games (in
  `00000001` folders) work too.
- **Clone Hero conversion:** turn Clone Hero song folders and `.sng` files into Rock Band 3 song packages, right in the
  launcher
- **Mod packs:** add Blitz Ultimate's Xbox build, or any pack of replacement files, straight from a zip
- **No "dirty disk" error:** a custom song that can't be read is skipped instead of stopping the game
- **Button glyphs:** the game's prompts and the launcher show the buttons of the controller you play with (Xbox
  Series, PlayStation 5, Steam Deck or Nintendo Switch), changing when you switch controllers, or one set you choose
  (Controls > Glyphs)
- **Main menu logo:** the game's own, Blitz Ultimate's, or the Recompiled logo with a plate under BLITZ (Settings >
  Game)
- **Quit prompt:** press B on the main menu to quit
- **Crash reports:** if the game crashes, the log records where
- **Steam Deck ready:** the Linux build is a single AppImage that runs on SteamOS as it is

## 🧭 The launcher

| Tab | | What it does |
|---|---|---|
| **Play** | ▶️ | Starts the game with your profile |
| **DLC** | 📦 | Picks your DLC folder and turns packages on or off |
| **Convert** | 🔄 | Converts Clone Hero songs into `rb3con` packages, saved in `RB3-Blitz Conversions` in your DLC folder |
| **Achievements** | 🏆 | Your achievements and progress |
| **Mods** | 🧩 | Mod packs, Blitz Ultimate and the game's mod switches |
| **Controls** | 🎛️ | Controller and keyboard bindings, and the button glyphs in the game and the launcher |
| **Settings** | ⚙️ | Display, resolution, frame rate, upscaling and more |

## 🐞 Reporting a problem

Open an [issue](https://github.com/Jacxpearce/rock-band-blitz-recomp/issues) and attach your logs:

- **Windows:** the `logs` folder next to the launcher
- **Linux:** `~/.local/share/rock-band-blitz/logs`

Include the launcher log (`launcher_*.log`) and the game log (`rbb_*.log`) from the session where it went wrong, and
say what you were doing when it happened.

### Known limitations

- **Linux:** DLSS, FSR 3 frame generation and Xbox One instrument support through GameInput are Windows-only.
- **Linux:** the launcher hides a few seconds after you press Play, rather than the moment the game window appears.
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
powershell -ExecutionPolicy Bypass -File tools\build.ps1           # a build for yourself
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Public   # the release zip, in package\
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
  [RecompLauncher](https://github.com/ElGuslml/RecompLauncher), which this project is built on
- [Onyx](https://github.com/mtolly/onyx) by mtolly, used by the Convert tab (GPL v3, shipped as a separate program)
- [Blitz Ultimate](https://github.com/ultimate-mods-rb/blitz-ultimate), the mod supported in the Mods tab
- [Chillax](https://www.fontshare.com/fonts/chillax) by Indian Type Foundry, the Recompiled plate's lettering
- [Xelu's Free Controllers & Keyboard Prompts](https://thoseawesomeguys.com/prompts/) (CC0), the button glyphs
- Harmonix, for Rock Band Blitz

The full list of third-party licenses is in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## 📜 License

This project's own code is under the [MIT License](LICENSE). Third-party components keep their own licenses. Rock Band
Blitz and its content belong to their owners.
