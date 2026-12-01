# Rock Band Blitz Recomp

Rock Band Blitz (Xbox 360) running natively on Windows: a static recompilation made with the
[ReXGlue SDK](https://github.com/ElGuslml/rexglue-sdk) (its `recomp` branch), drawn on Vulkan by
[NativeXRenderer](https://github.com/ElGuslml/NativeXRenderer), with a launcher made from
[RecompLauncher](https://github.com/ElGuslml/RecompLauncher).

**The game is not included.** You need your own copy of Rock Band Blitz for Xbox 360 (its Xbox Live Arcade package).
This repository holds no game code, data or keys: the recompiled code is generated at build time from your own
`default.xex`.

## Features

- Native Vulkan rendering (NativeXRenderer): internal resolution up to 4K, FSR 1 / NIS upscaling
- Frame rates above 60 (75, 120, 144, 160, 165, 240; experimental), V-Sync that follows the frame rate you choose
- Ultrawide: the game's cameras widened to your screen
- A launcher for settings, controls, DLC (your DLC folder, read in place) and mods
- Installing the game from your own Xbox Live Arcade package (the launcher's first run)
- Mods: Compatible with [Rock Band Blitz Ultimate](https://github.com/ultimate-mods-rb/blitz-ultimate)

## Playing

1. Download the release zip and extract it anywhere.
2. Open `Rock Band Blitz Launcher.exe` and choose your Rock Band Blitz Xbox Live Arcade package: the launcher checks it
   and installs the game next to it, in `assets\`.
3. Press Play.
4. The game relies on a now defunct server to save scores and use power ups, use Rock Band Blitz Ultimate to fix this
5. Optional: Under the mods tab in the launcher, select 'Packs' and add the Rock Band Blitz Ultimate zip!

Requirements: Windows 10 or 11 (64-bit), a Vulkan 1.3 graphics card, a CPU with SSE4.2.

## Building

Needs Visual Studio 2022 Build Tools (C++, with ATL), LLVM/Clang, CMake 3.25+, Git, and your own copy of the game:
its files (with `default.xex`) in the folder this repository is cloned into, e.g.

```
D:\RockBandBlitz\            <- the game's files (default.xex, gen\, ...)
D:\RockBandBlitz\RBBNXR\     <- this repository
```

```powershell
powershell -ExecutionPolicy Bypass -File tools\build.ps1           # your own build (out\build\win-amd64-release)
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Public   # the shareable package (package\)
```

`build.ps1` fetches the SDK, NativeXRenderer and RecompLauncher at the commits this project was written against and
applies `patches\`. The first build takes a long time (the SDK is built from source).
`-BlitzUltimate` also builds the Blitz Ultimate mod on your PC (needs Python) and adds it to the launcher's mods.

## Credits and licenses

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Rock Band Blitz is a trademark of its owners; this project is
not affiliated with or endorsed by them.
