// rbb - Rock Band Blitz, recompiled with the ReXGlue SDK (ElGuslml's recomp branch) and drawn by NativeXRenderer.

#include "generated/default/rbb_init.h"

#include "rbb_app.h"

#ifndef _WIN32
#include <cstdlib>
// Linux: the game's window on X11 (XWayland on a Wayland desktop), as the launcher's. On KDE's Wayland session
// NativeXRenderer could not make its swap chain on the Wayland surface (ERROR_OUT_OF_HOST_MEMORY) and the slower
// Xenos path drew. SDL_VIDEO_DRIVER set by the player still wins; without X11, Wayland.
static const bool kVideoDriverChosen = [] {
  if (!std::getenv("SDL_VIDEO_DRIVER")) setenv("SDL_VIDEO_DRIVER", "x11,wayland", 0);
  return true;
}();
#endif

REX_DEFINE_APP(rbb, RbbApp::Create)
