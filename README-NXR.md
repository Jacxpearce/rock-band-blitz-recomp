# Rock Band Blitz with NativeXRenderer (RBBRecomp)

This folder is a second build of the game, next to `RBBRex` (which stays as it was). It draws the game with
[NativeXRenderer](https://github.com/ElGuslml/NativeXRenderer) (MIT, Gustavo Garcia): the game's Direct3D calls are
hooked and drawn natively on Vulkan, instead of emulating the Xbox 360 GPU.

What it contains:

| Piece | What |
|---|---|
| `thirdparty/rexglue-sdk` (fetched) | ElGuslml's `recomp` branch of the ReXGlue SDK, which NativeXRenderer needs (its changes 26-33), plus `patches/rexglue-sdk-rbb.patch` (the 32-bit UNORM texture load for the note highway) |
| `native_x_renderer` (fetched) | NativeXRenderer, plus `patches/native-x-renderer-rbb.patch` (the same texture format in its own texture loader) |
| `src/native_x_renderer_rbb.cpp` | The game side: where the game's D3D functions are (XDK 2.0.21076) and the D3D device layout |
| `src/rbb_mogg_keys.cpp` | Song audio keys (as before, now on the recomp branch's XeKeys support) |
| `src/rbb_app.h` | Startup: windowed, full-game license, Vulkan, NativeXRenderer on (written to `rbb.toml` on first run) |

## Build

```powershell
powershell -ExecutionPolicy Bypass -File D:\RockBandBlitz_extracted\RBBRecomp\tools\build.ps1
```

## Run

```powershell
cd D:\RockBandBlitz_extracted\RBBRecomp\out\build\win-amd64-release
.\rbb.exe
```

`rbb.toml` next to `rbb.exe` holds the settings. `native_x_renderer = false` there (or `--native_x_renderer=false` on
the command line) goes back to the SDK's Xenos path for comparison.

## Checking the mapping

This XDK version (21076) had not been mapped for NativeXRenderer before, so the first runs check it. These are the
library's own tools:

- Trace: `.\rbb.exe --native_x_renderer_trace=true` logs a per-frame summary of the D3D calls; **F9** dumps a whole
  frame call by call.
- Observer: `.\rbb.exe --native_x_renderer=false --native_x_renderer_verify=true`, then **F10** in a menu and in a
  song. About 10 frames later the log has a report: how many draws' rebuilt GPU state matched the emulated GPU's.

The log is in the `logs` folder next to `rbb.exe` (the newest `rbb_*.log`). Lines start with `[native_x_renderer]`.

## Rock Band Blitz Launcher

`tools\build.ps1` also builds `Rock Band Blitz Launcher.exe` next to `rbb.exe` (ElGuslml/RecompLauncher). Open it to
change settings, then press Play. It writes `rbb_options.toml` next to `rbb.exe`, which the game loads after `rbb.toml`.

- Graphics: renderer (NativeXRenderer or Xenos), internal resolution, FSR 1 / NIS upscaling, image format, V-Sync.
- Frame rate: 60 (console), or 120 / 144 / 160 / 165 / 240 where the monitor reaches it (experimental:
  `rbb_frame_rate` raises the emulated vertical blank, `video_mode_refresh_rate`).
- Ultrawide: the game's 3D cameras are widened to the window's aspect ratio (Hor+, `src/widescreen.cpp`, a hook in
  Milo's RndCam projection update at 0x821FF7AC). With NativeXRenderer, `native_x_renderer_fill_screen`; on the Xenos
  path, `rbb_ultrawide`. Pick 16:9 in the launcher's image format to turn it off.
- DLC: choose your DLC folder (the extracted CON/LIVE packages); the game reads them in place through
  `userdata\content\0000000000000000\5841122D\content_packages.txt`.
- Saves and the profile: `userdata\` next to `rbb.exe`, in the launcher's player profile.
