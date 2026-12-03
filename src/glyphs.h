// rbb - the button glyphs in the game: the controller in use's, the Xbox 360's, or another controller's (rbb_glyphs), from the images
// in glyphs/ next to the game (the launcher's too) over the game's own button font texture, on the player's machine.

#pragma once

#include <filesystem>

namespace rex::system {
class IInputSystem;
}

namespace rbb {

// After NativeXRenderer is initialized: with a style chosen (rbb_glyphs), the game's button atlas is made again with
// its glyphs (`game_root`: the installed game, with gen/main_xbox.hdr; `glyph_root`: the glyphs folder; `cache`:
// where the new atlases are written) and drawn instead of the game's. "auto" follows the controller in use (`input`,
// the SDK's) while the game runs, until StopGameGlyphs.
void ApplyGameGlyphs(const std::filesystem::path& game_root, const std::filesystem::path& glyph_root,
                     const std::filesystem::path& cache, rex::system::IInputSystem* input);
// Before the game shuts down (ReXApp::OnShutdown): automatic's watch ends.
void StopGameGlyphs();

}  // namespace rbb
