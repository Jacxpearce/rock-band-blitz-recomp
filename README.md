# RBBRecomp

Rock Band Blitz (Xbox 360) running natively on Windows: a static recompilation made with the
[ReXGlue SDK](https://github.com/ElGuslml/rexglue-sdk) (its `recomp` branch), drawn on Vulkan by
[NativeXRenderer](https://github.com/ElGuslml/NativeXRenderer), with a launcher made from
[RecompLauncher](https://github.com/ElGuslml/RecompLauncher).

**The game is not included.** You need your own copy of Rock Band Blitz for Xbox 360 (its Xbox Live Arcade package).
This repository holds no game code, data or keys: the recompiled code is generated at build time from your own
`default.xex`.

## Features

- Native Vulkan rendering (NativeXRenderer): internal resolution up to 2160 lines, FSR 1 / NIS upscaling
- Frame rates above 60 (75, 120, 144, 160, 165, 240; experimental), V-Sync that follows the frame rate you choose
- Ultrawide: the game's cameras widened to your screen (Hor+)
- A launcher for settings, controls, DLC (your DLC folder, read in place) and mods
- Installing the game from your own Xbox Live Arcade package (the launcher's first run)
- Mods: add Blitz Ultimate's Xbox build (or any pack of files) from the launcher's Mods > Packs
- No "dirty disk" error with custom songs; "Quit the game?" with B on the main menu

## Playing (the release)

1. Download the release zip and extract it anywhere.
2. Open `Rock Band Blitz Launcher.exe` and choose your Rock Band Blitz Xbox Live Arcade package: the launcher checks it
   and installs the game next to it, in `assets\`.
3. Optional: your own `mogg_keys.txt` next to `rbb.exe` for encrypted song audio (see the README in the release).
4. Press Play.

Requirements: Windows 10 or 11 (64-bit), a Vulkan 1.3 graphics card, a CPU with SSE4.2.

## Building

Needs Visual Studio 2022 Build Tools (C++, with ATL), LLVM/Clang, CMake 3.25+, Git, and your own copy of the game:
its files (with `default.xex`) in the folder this repository is cloned into, e.g.

```
D:\RockBandBlitz\            <- the game's files (default.xex, gen\, ...)
D:\RockBandBlitz\RBBRecomp\     <- this repository
```

```powershell
powershell -ExecutionPolicy Bypass -File tools\build.ps1           # your own build (out\build\win-amd64-release)
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Public   # the shareable package (package\)
```

`build.ps1` fetches the SDK, NativeXRenderer and RecompLauncher at the commits this project was written against and
applies `patches\`. The first build takes a long time (the SDK is built from source).
`-BlitzUltimate` also builds the Blitz Ultimate mod on your PC (needs Python) and adds it to the launcher's mods.

### Converting Clone Hero songs

The launcher's **Convert** tab makes Clone Hero songs (a song folder with `song.ini`, a folder of them, or `.sng`
files) into Rock Band 3 packages (`rb3con`) in a `RB3-Blitz Conversions` folder inside your DLC folder, where the game reads
them. It uses [Onyx](https://github.com/mtolly/onyx) (GPL v3), which the build scripts put in `onyx/` next to the
launcher. Choose your DLC folder on the DLC tab first.

### Linux and the Steam Deck

A native Linux build of the game and its launcher (the same pages; drawn with Vulkan through SDL), built on the
machine itself with `tools/build-linux.sh`. On a Steam Deck, in Desktop Mode, inside a Distrobox container
(SteamOS is read-only; Distrobox comes with it):

```bash
distrobox create --name rbb-build --image ubuntu:24.04
distrobox enter rbb-build
bash ~/RockBandBlitz/RBBRecomp/tools/build-linux.sh --install-deps --jobs 4 --desktop-entry   # the first time
bash ~/RockBandBlitz/RBBRecomp/tools/build-linux.sh --jobs 4                                  # later builds
```

Same layout as on Windows (the game's files around `RBBRecomp/`). The result is one file,
`out/RBBRecomp-<version>-x86_64.AppImage`, with the launcher, the game and their libraries; it runs on SteamOS itself,
outside the container (`--game` starts the game without the launcher). Settings, saves, logs, mods and installed game
files go to `~/.local/share/rock-band-blitz/`, or beside the AppImage in a `RBBRecomp-<version>-x86_64.AppImage.home`
folder if you make one. For Game Mode add the AppImage to Steam as a Non-Steam Game.

What Linux lacks: DLSS, FSR 3 and frame generation (Windows-only libraries), and GameInput (Xbox One guitars); the
launcher hides a few seconds after Play instead of when the game's window appears.

## Credits and licenses

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Rock Band Blitz is a trademark of its owners; this project is
not affiliated with or endorsed by them.
