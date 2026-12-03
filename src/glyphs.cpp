// rbb - the button glyphs shown in the game (see glyphs.h).
//
// The game's button prompts are the characters of one font, ui/resource/fonts/buttons.milo_xbox, whose texture
// (../image/icons_buttons_xbox_nomip.bmp, 512x512 DXT5, stored linear and in the GPU's byte order) holds the Xbox 360's
// buttons in a grid of 85-pixel cells, and five instrument icons that are not buttons. With another style chosen
// (rbb_glyphs), that texture is read from the player's own installed game (gen/main_xbox.hdr and its .ark: the
// header decrypted with Milo's cipher, the milo's blocks inflated), its button cells are drawn again from the glyph
// images next to the game (glyphs/<style>/, the same images the launcher shows), the instrument icons are kept, and
// NativeXRenderer draws the result instead of the game's texture (ReplaceTexture, by the hash of the texture's guest
// bytes). Nothing of the game's own art ships with this project: the new atlas is made on the player's machine, in
// the user data folder. Only with NativeXRenderer (the Xenos path draws the game's own).

#include "glyphs.h"

#include <native_x_renderer/native_x_renderer.h>
#include <rex/cvar.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/ui/overlay/quit_prompt.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <string_view>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

#include "milo_assets.h"

REXCVAR_DEFINE_STRING(rbb_glyphs, "auto", "RBB",
                      "The button glyphs in the game: auto (the controller in use's, followed while playing), original "
                      "(the Xbox 360's), xbox_series, playstation5, steam_deck or switch (the images in glyphs/ next "
                      "to the game; with NativeXRenderer)");

namespace {

namespace fs = std::filesystem;

struct Style {
  const char* id;
  const char* folder;  // under glyphs/
  const char* prefix;  // of its files
  // The game's A, B, X, Y (by position: A the bottom face button), LT, LB, RT, RB, Start, Back.
  std::array<const char*, 10> buttons;
};

constexpr Style kStyles[] = {
    {"xbox_series", "Xbox Series", "XboxSeriesX_", {"A", "B", "X", "Y", "LT", "LB", "RT", "RB", "Menu", "View"}},
    {"playstation5", "PlayStation 5", "PS5_",
     {"Cross", "Circle", "Square", "Triangle", "L2", "L1", "R2", "R1", "Options", "Share"}},
    {"steam_deck", "Steam Deck", "SteamDeck_", {"A", "B", "X", "Y", "L2", "L1", "R2", "R1", "Menu", "Inventory"}},
    // The Switch's buttons by position: its bottom one is B, its right one A.
    {"switch", "Switch", "Switch_", {"B", "A", "Y", "X", "LT", "LB", "RT", "RB", "Plus", "Minus"}},
};

const Style* FindStyle(std::string_view id) {
  for (const Style& style : kStyles) {
    if (id == style.id) return &style;
  }
  return nullptr;
}

constexpr uint32_t kSize = 512;  // the atlas

// --- The game's atlas ---

using namespace rbb::assets;

// The atlas's DXT5 bytes: the bitmap after its source name (512x512).
bool FindAtlas(const std::vector<uint8_t>& milo, std::vector<uint8_t>& dxt) {
  return FindBitmap(milo, "icons_buttons_xbox_nomip.bmp", kSize, kSize, dxt);
}

// A small arrow at the edge of a stick's glyph, as the game's own stick directions have: white, outlined in the
// glyphs' dark grey. `dir`: 0 up, 1 right, 2 down, 3 left.
void DrawArrow(Image& img, int x0, int y0, int x1, int y1, int dir) {
  const double cx = (x0 + x1) / 2.0, cy = (y0 + y1) / 2.0;
  const double half = (x1 - x0) / 2.0, size = (x1 - x0) * 0.16;
  // The arrow's tip and base, pointing outwards at the edge.
  const double dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
  const double tipx = cx + dx[dir] * (half - 1), tipy = cy + dy[dir] * (half - 1);
  const double basex = tipx - dx[dir] * size, basey = tipy - dy[dir] * size;
  const double px = -dy[dir], py = dx[dir];  // across
  auto inside = [&](double x, double y, double grow) {
    // Barycentric test against the triangle tip, base +- across * size, grown by `grow`.
    const double ax = tipx + dx[dir] * grow, ay = tipy + dy[dir] * grow;
    const double bx = basex - dx[dir] * grow + px * (size + grow), by = basey - dy[dir] * grow + py * (size + grow);
    const double qx = basex - dx[dir] * grow - px * (size + grow), qy = basey - dy[dir] * grow - py * (size + grow);
    auto side = [](double x1, double y1, double x2, double y2, double x3, double y3) {
      return (x1 - x3) * (y2 - y3) - (x2 - x3) * (y1 - y3);
    };
    const double d1 = side(x, y, ax, ay, bx, by), d2 = side(x, y, bx, by, qx, qy), d3 = side(x, y, qx, qy, ax, ay);
    const bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
  };
  for (int y = y0 - 4; y < y1 + 4; ++y) {
    for (int x = x0 - 4; x < x1 + 4; ++x) {
      if (x < 0 || y < 0 || x >= int(img.w) || y >= int(img.h)) continue;
      int cover_fill = 0, cover_line = 0;
      for (int s = 0; s < 4; ++s) {
        const double sx = x + 0.25 + 0.5 * (s & 1), sy = y + 0.25 + 0.5 * (s >> 1);
        if (inside(sx, sy, 0)) ++cover_fill;
        else if (inside(sx, sy, 2.5)) ++cover_line;
      }
      if (!cover_fill && !cover_line) continue;
      uint8_t* q = img.At(uint32_t(x), uint32_t(y));
      const double a = (cover_fill + cover_line) / 4.0;
      const double white = cover_fill / double(cover_fill + cover_line);
      const double r = 38 + (245 - 38) * white;
      const double da = q[3] / 255.0, out_a = a + da * (1 - a);
      for (int c = 0; c < 3; ++c) q[c] = uint8_t(std::clamp((r * a + q[c] * da * (1 - a)) / out_a, 0.0, 255.0));
      q[3] = uint8_t(out_a * 255.0);
    }
  }
}


// --- The atlas's cells ---

// The game's glyphs, each the box it is drawn in (its own pixels' bounds, found in the game's texture), what it
// shows: an index into Style::buttons, or a stick or D-pad glyph, with an arrow for a direction.
enum Glyph : int { kDpad = 100, kDpadUp, kDpadRight, kDpadDown, kDpadLeft, kLeftStick, kRightStick };
struct Cell {
  int x0, y0, x1, y1;
  int glyph;
  int arrow = -1;  // a stick's direction (0 up, 1 right, 2 down, 3 left)
};
constexpr Cell kCells[] = {
    // A, B, X, Y
    {2, 2, 83, 83, 0}, {87, 2, 167, 83, 1}, {172, 2, 252, 83, 2}, {257, 2, 337, 83, 3},
    // LT, LB, RT, RB, Start, Back
    {11, 87, 74, 168, 4}, {86, 98, 168, 158, 5}, {180, 87, 244, 168, 6}, {256, 97, 338, 157, 7},
    {341, 94, 427, 161, 8}, {427, 94, 509, 161, 9},
    // The D-pad (the instrument icons beside it stay the game's)
    {2, 172, 83, 253, kDpad},
    // The D-pad's directions, the left stick, the right stick
    {2, 257, 83, 338, kDpadUp}, {87, 257, 168, 338, kDpadRight}, {172, 257, 253, 338, kDpadDown},
    {257, 257, 338, 338, kDpadLeft}, {342, 257, 423, 338, kLeftStick}, {427, 257, 508, 338, kRightStick},
    // The sticks pushed: up, right, down, left
    {2, 342, 83, 423, kLeftStick, 0}, {87, 342, 168, 423, kLeftStick, 1}, {172, 342, 253, 423, kLeftStick, 2},
    {257, 342, 338, 423, kLeftStick, 3}, {342, 342, 423, 423, kRightStick, 0}, {427, 342, 508, 423, kRightStick, 1},
    {2, 427, 83, 508, kRightStick, 3}, {87, 427, 168, 508, kRightStick, 2},
};

std::string GlyphFile(const Style& style, int glyph) {
  std::string name = style.prefix;
  switch (glyph) {
    case kDpad: return name + "Dpad.png";
    case kDpadUp: return name + "Dpad_Up.png";
    case kDpadRight: return name + "Dpad_Right.png";
    case kDpadDown: return name + "Dpad_Down.png";
    case kDpadLeft: return name + "Dpad_Left.png";
    case kLeftStick: return name + "Left_Stick.png";
    case kRightStick: return name + "Right_Stick.png";
    default: return name + style.buttons[size_t(glyph)] + ".png";
  }
}

// --- Choosing and drawing ---

struct Glyphs {
  fs::path game_root, glyph_root, cache;
  rex::input::InputSystem* input = nullptr;
  bool loaded = false;  // the game's atlas read (or found missing)
  Image atlas;          // the game's, decoded
  std::array<uint64_t, 2> hashes{};
  std::map<std::string, fs::path> made;  // each style's atlas, made once
  std::string shown = "original";        // what the texture shows now
  bool textures = false;                 // NativeXRenderer draws the game: its texture can change
  // The quit prompt's A and B (src/quit_prompt.cpp's dialog, the SDK's): the style's pictures; empty for the Xbox
  // 360's (its own colored discs). Under `mutex`.
  std::pair<fs::path, fs::path> prompt;

  std::thread thread;
  std::mutex mutex;
  std::condition_variable wake;
  bool stop = false;
};
Glyphs* g_glyphs = nullptr;

bool LoadAtlas(Glyphs& g) {
  if (g.loaded) return !g.atlas.rgba.empty();
  g.loaded = true;
  std::vector<uint8_t> milo, objects, dxt;
  if (!ReadArkFile(g.game_root / "gen" / "main_xbox.hdr", "ui/resource/fonts/gen/buttons.milo_xbox", milo) ||
      !InflateMilo(milo, objects) || !FindAtlas(objects, dxt)) {
    REXLOG_WARN("[glyphs] the game's button font was not found in {}: its own glyphs stay",
                (g.game_root / "gen").string());
    return false;
  }
  g.atlas = DecodeDxt5(dxt, kSize, kSize);
  g.hashes = TextureHashes(dxt, kSize, kSize);
  return true;
}

// The style's atlas, made the first time it is asked for: the game's with the style's glyphs drawn over its
// buttons. Empty if it could not be made.
fs::path MakeStyle(Glyphs& g, const Style& style) {
  if (auto it = g.made.find(style.id); it != g.made.end()) return it->second;
  fs::path& image = g.made[style.id];
  Image atlas = g.atlas;
  const fs::path folder = g.glyph_root / style.folder;
  int drawn = 0;
  for (const Cell& cell : kCells) {
    Image glyph;
    const fs::path file = folder / GlyphFile(style, cell.glyph);
    if (!LoadPng(file, glyph)) {
      REXLOG_WARN("[glyphs] {} not found: the game's own glyph stays there", file.string());
      continue;
    }
    Clear(atlas, cell.x0, cell.y0, cell.x1, cell.y1);
    DrawFitted(atlas, glyph, cell.x0, cell.y0, cell.x1 - cell.x0, cell.y1 - cell.y0);
    if (cell.arrow >= 0) DrawArrow(atlas, cell.x0, cell.y0, cell.x1, cell.y1, cell.arrow);
    ++drawn;
  }
  std::error_code ec;
  fs::create_directories(g.cache, ec);
  const fs::path path = g.cache / (std::string("buttons_") + style.id + ".tga");
  if (!drawn || !WriteTga(path, atlas)) {
    REXLOG_WARN("[glyphs] the {} glyphs could not be made ({} drawn, {})", style.folder, drawn, path.string());
    return image;
  }
  REXLOG_INFO("[glyphs] {} glyphs made ({} of {} from {})", style.folder, drawn, std::size(kCells), folder.string());
  image = path;
  return image;
}

// The style's pictures of the buttons in A's and B's places (the quit prompt's choices).
std::pair<fs::path, fs::path> PromptPictures(const Glyphs& g, const std::string& id) {
  const Style* style = FindStyle(id);
  if (!style) return {};
  const fs::path folder = g.glyph_root / style->folder;
  return {folder / (std::string(style->prefix) + style->buttons[0] + ".png"),
          folder / (std::string(style->prefix) + style->buttons[1] + ".png")};
}

// The game shows the style from now on ("original": the game's own): its texture, and the quit prompt's buttons.
void Show(Glyphs& g, const std::string& id) {
  if (id == g.shown) return;
  {
    std::lock_guard<std::mutex> lock(g.mutex);
    g.prompt = PromptPictures(g, id);
  }
  if (!g.textures || !LoadAtlas(g)) {
    g.shown = id;
    REXLOG_INFO("[glyphs] the game's buttons: {} (the quit prompt's; the game's texture stays: {})", id,
                g.textures ? "its button font was not found" : "not drawn by NativeXRenderer");
    return;
  }
  fs::path image;
  if (id != "original") {
    const Style* style = FindStyle(id);
    if (!style) return;
    image = MakeStyle(g, *style);
    if (image.empty()) return;
  }
  for (uint64_t hash : g.hashes) native_x_renderer::ReplaceTexture(hash, image, 1.0f);
  g.shown = id;
  REXLOG_INFO("[glyphs] the game's buttons: {}", id);
}

// Automatic: the style of the controller that speaks for the player now (the SDK's GetActiveDevice, the one most
// recently in the player's hands); empty for the keyboard or none (the last one's stays).
std::string StyleOfActiveController(Glyphs& g) {
  if (!g.input) return {};
  const rex::input::DeviceInfo device = g.input->GetActiveDevice(g.input->GetLastUsedUser());
  if (device.id == rex::input::DeviceId::kInvalid || device.synthetic || device.keyboard) return {};
  using rex::input::GamepadType;
  // A Steam Deck's own controls are a "standard" pad to SDL (and Steam Input's virtual one follows it): by name.
  if (device.name.find("Steam Deck") != std::string::npos) return "steam_deck";
  switch (device.gamepad_type) {
    case GamepadType::kPS3:
    case GamepadType::kPS4:
    case GamepadType::kPS5:
      return "playstation5";
    case GamepadType::kSwitchPro:
    case GamepadType::kJoyConLeft:
    case GamepadType::kJoyConRight:
    case GamepadType::kJoyConPair:
    case GamepadType::kGameCube:
      return "switch";
    case GamepadType::kXbox360:
      return "original";
    default:
      // Xbox One and Series pads, XInput's (Windows), and the others.
      return "xbox_series";
  }
}

void Run(Glyphs& g, std::string setting) {
  if (setting != "auto") {
    Show(g, setting);
    return;
  }
  // Automatic: the controller in use, looked at four times a second while the game runs.
  std::unique_lock<std::mutex> lock(g.mutex);
  while (!g.stop) {
    lock.unlock();
    const std::string style = StyleOfActiveController(g);
    if (!style.empty()) Show(g, style);
    lock.lock();
    g.wake.wait_for(lock, std::chrono::milliseconds(250), [&] { return g.stop; });
  }
}

}  // namespace

namespace rbb {

void ApplyGameGlyphs(const fs::path& game_root, const fs::path& glyph_root, const fs::path& cache,
                     rex::system::IInputSystem* input) {
  std::string setting = REXCVAR_GET(rbb_glyphs);
  if (setting.empty()) setting = "auto";
  if (setting != "auto" && setting != "original" && !FindStyle(setting)) {
    REXLOG_WARN("[glyphs] rbb_glyphs = {}: not a style (auto, original, xbox_series, playstation5, steam_deck, "
                "switch)",
                setting);
    return;
  }
  if (g_glyphs || setting == "original") return;
  g_glyphs = new Glyphs;
  g_glyphs->game_root = game_root;
  g_glyphs->glyph_root = glyph_root;
  g_glyphs->cache = cache;
  // The SDK's input system is its InputSystem (as ReXApp itself takes it).
  g_glyphs->input = static_cast<rex::input::InputSystem*>(input);
  // The game's texture only with NativeXRenderer; the quit prompt's buttons whatever draws the game.
  g_glyphs->textures = native_x_renderer::Renders();
  rex::ui::SetQuitPromptGlyphs([] {
    std::lock_guard<std::mutex> lock(g_glyphs->mutex);
    return g_glyphs->prompt;
  });
  REXLOG_INFO("[glyphs] rbb_glyphs = {}{}", setting,
              g_glyphs->textures ? "" : " (the quit prompt only: the game's texture needs NativeXRenderer)");
  // Off the main thread: reading and decoding take a moment; the texture shows the game's own until it is ready.
  g_glyphs->thread = std::thread(Run, std::ref(*g_glyphs), setting);
}

void StopGameGlyphs() {
  if (!g_glyphs) return;
  rex::ui::SetQuitPromptGlyphs(nullptr);
  {
    std::lock_guard<std::mutex> lock(g_glyphs->mutex);
    g_glyphs->stop = true;
  }
  g_glyphs->wake.notify_all();
  if (g_glyphs->thread.joinable()) g_glyphs->thread.join();
}

}  // namespace rbb
