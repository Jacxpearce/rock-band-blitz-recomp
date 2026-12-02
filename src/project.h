// rbb - the names this project's executables and files share (the game, src/, and its launcher, launcher/game.h).

#pragma once

#define GAME_TITLE "Rock Band Blitz"
#ifdef _WIN32
#define GAME_EXE "rbb.exe"
#define GAME_EXE_SUFFIX ".exe"
#else
#define GAME_EXE "rbb"
#define GAME_EXE_SUFFIX ""
#endif
#define GAME_LAUNCHER "Rock Band Blitz Launcher"
#define GAME_XEX "default.xex"
// rbb.toml: the game's base settings (src/rbb_app.h writes the defaults). rbb_options.toml: what the launcher
// saves, loaded after it (src/options.cpp).
#define GAME_CONFIG "rbb.toml"
#define GAME_OPTIONS "rbb_options.toml"
#define GAME_FRAME_WIDTH 1280
#define GAME_FRAME_HEIGHT 720
// The frame rate (src/options.cpp): the emulated vertical blank's rate, which the game presents on.
#define GAME_FRAME_RATE_CVAR "rbb_frame_rate"
// The cameras widened on a screen wider than 16:9 (src/widescreen.cpp), on the Xenos path.
#define GAME_ULTRAWIDE_CVAR "rbb_ultrawide"
#define GAME_HAS_NATIVE_X_RENDERER 1
