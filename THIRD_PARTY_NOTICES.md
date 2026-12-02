# Third-party notices

- NativeXRenderer (fetched into `native_x_renderer/`): MIT License, Copyright (c) 2026 Gustavo Garcia.
- ReXGlue SDK, ElGuslml's recomp branch (fetched into `thirdparty/rexglue-sdk/`): BSD 3-Clause License, Tom Clay
  and contributors; the recomp branch's changes by Gustavo Garcia.
- `CMakeLists.txt`, `CMakePresets.json` and `src/rbb_app.h` follow RB2Recomp's layout (MIT License, Copyright (c) 2026
  Gustavo Garcia).
- The 32-bit UNORM texture load shader in `patches/rexglue-sdk-rbb.patch` is based on Xenia's texture load shaders
  (BSD License, Ben Vanik and contributors); its sources and Xenia's license are in the patch
  (`src/graphics/shaders/rbb_xesl/`).
- The MOGG keys in `src/rbb_mogg_keys.cpp` are from onyx (maxton's MOGG code).

## RecompLauncher (Rock Band Blitz Launcher)

`recomp_launcher/` is ElGuslml/RecompLauncher (MIT License, Gustavo Garcia), fetched by `tools/build.ps1`. Its fonts
(Source Sans 3, Oswald) are under the SIL Open Font License (`recomp_launcher/fonts/OFL-*.txt`). This project's
`launcher/game.h`, `src/options.cpp` and `src/widescreen.cpp` follow RB2Recomp's (MIT, Gustavo Garcia). The launcher art
(`launcher/art/background.svg`) is original to this project.

## Onyx (the launcher's Convert tab)

Onyx by Michael Tolly (https://github.com/mtolly/onyx), release 20261111, is included as a separate program in
`onyx/` (its Windows command-line build; on Linux, its AppImage's contents inside the AppImage). The launcher's
Convert tab runs it to make Clone Hero songs into Rock Band 3 packages. Onyx is free software under the GNU General
Public License v3 (its LICENSE.txt, also in `licenses/Onyx-LICENSE.txt`); its source code for this release is at
https://github.com/mtolly/onyx/tree/20261111. It is not part of this project's code, which only starts it.
