// rbb - ultrawide displays: the game's 16:9 cameras widened to the window's aspect ratio (Hor+).

#pragma once

#include <cstdint>

namespace rbb {

// The window's (or the screen's) size in pixels: the factor the cameras are widened by follows it, or follows
// NativeXRenderer's when it renders (native_x_renderer_fill_screen).
void SetOutputSize(uint32_t width, uint32_t height);

double AspectFactor();

}  // namespace rbb
