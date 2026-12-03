// Rock Band Blitz's launcher profile: everything RecompLauncher (recomp_launcher\, the same code for every game)
// knows about this game. game.cpp has the game's own texts, palette.h its colors, art\background.svg its art.
// Modeled on Rock Band 2's RB2Recomp profile (MIT, Gustavo Garcia); the field meanings are in
// recomp_launcher\game_types.h.

#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "game_types.h"
#include "project.h"
#include "version.h"

namespace launcher::game {

// --- Names ---

inline constexpr const char* kName = GAME_TITLE;
inline constexpr const char* kRecompExecutable = GAME_EXE;
inline constexpr const char* kLauncherExecutable = GAME_LAUNCHER GAME_EXE_SUFFIX;
inline constexpr const char* kLauncherName = GAME_LAUNCHER;
inline constexpr const char* kConfigFile = GAME_CONFIG;
inline constexpr const char* kOptionsFile = GAME_OPTIONS;
// User data when the folder next to rbb.exe cannot be written: Documents\rbb (the SDK's default, the app's name).
inline constexpr const char* kDocumentsFolder = "rbb";
inline constexpr const char* kVersion = RECOMP_VERSION_STR;

// --- The look ---

inline constexpr const char* kArtKicker = "";
inline constexpr const char* kArtTitle = "Rock Band Blitz";
// The header's mark (24-unit box, stroked): a two-lane track running into the distance, a lightning bolt over it.
inline constexpr const char* kBrandIcon =
    "<path d='M4 21L9 3M20 21L15 3M12 21v-3M12 14v-2M12 8V6'/>"
    "<path d='M13.5 9.5L10 14h3l-1.5 4.5'/>";
inline constexpr const char* kBrandTitle = "";
inline constexpr const char* kBrandSubtitle = "Rock Band Blitz";
// The art's point kept in view in a window of another shape: the track's vanishing point, right of center.
inline constexpr float kArtFocusX = 0.72f;
inline constexpr float kArtFocusY = 0.4f;
inline constexpr bool kBrandRound = false;
inline constexpr bool kUppercaseTitles = false;

// --- The game files ---

// An extracted Xbox Live Arcade package, not a disc: a development build reads the files from the folder this
// project sits in (CMake's DEFAULT_GAME_ROOT), so the launcher's first run (an ISO) is skipped.
inline constexpr const char* kDiscExecutable = GAME_XEX;
inline constexpr uint32_t kTitleId = 0x5841122D;
inline constexpr uint32_t kExecutableCrc32 = 0x83AE3EE0;
inline constexpr const char* kRegion = "Xbox Live Arcade";
inline constexpr uint64_t kInstalledBytes = 2000000000;
inline constexpr int kFrameWidth = GAME_FRAME_WIDTH;
inline constexpr int kFrameHeight = GAME_FRAME_HEIGHT;

// --- Updates: none (no public releases) ---

inline constexpr const char* kReleasesApi = "";
inline constexpr const char* kReleasesPage = "";

// --- Graphics ---

// NativeXRenderer draws this game (src/native_x_renderer_rbb.cpp): the renderer cards, the internal resolution,
// FSR 1 / NIS upscaling and the image format. The game's views are not marked for NativeXRenderer (BeginView), so
// no DLAA / DLSS / FSR 3.1, no ambient occlusion or texture detail rows, and no shadow quality.
inline constexpr bool kHasNativeXRenderer = GAME_HAS_NATIVE_X_RENDERER;
inline constexpr bool kNativeXRendererDefault = true;
inline constexpr bool kHasDlaa = false;
inline constexpr bool kShadowQuality = false;

// The frame rate row (src/options.cpp, rbb_frame_rate): 60 as on the console; above it the emulated vertical
// blank's rate, which the game presents on. Rates above 60 are offered where the monitor reaches them.
inline constexpr const char* kFrameRateCvar = GAME_FRAME_RATE_CVAR;
inline constexpr bool kFrameRateIsBool = false;
inline constexpr std::array<FrameRate, 8> kFrameRates{
    {{60, 60}, {75, 75}, {90, 90}, {120, 120}, {144, 144}, {160, 160}, {165, 165}, {240, 240}}};
inline constexpr int kFrameRateDefault = 60;

// No MSAA switch of the game's own on the Xenos path.
inline constexpr const char* kNoMsaaCvar = "";
inline constexpr const char* kMsaaLabel = "";

// The cameras widened on a screen wider than 16:9 (src/widescreen.cpp), written with the image format; with
// NativeXRenderer its native_x_renderer_fill_screen does it.
inline constexpr const char* kUltrawideCvar = GAME_ULTRAWIDE_CVAR;

// The game asks for its language itself.
inline constexpr std::array<Language, 0> kLanguages{};

// Switches of the game's own (src/mods.cpp), in the Mods tab; titles, hints and help in game.cpp (GameTexts::toggles,
// toggle_help, in this order). Mods > Tools: no "dirty disk" error (on).
inline constexpr std::array<Toggle, 1> kToggles{{
    {"rbb_no_dirty_disk", true, ToggleGroup::kModsTools},
}};
// Mods > Packs: the player's mods, added from a .zip or a folder (Add mod...), each switched on or off. A pack of
// files replaces the game's own; a Rock Band patch archive (gen\patch_xbox.hdr, as Blitz Ultimate's Xbox build) is
// taken as it comes, a pack made for it (recomp_launcher patch, mod_packs.cpp), and the game reads it as its update
// (src/mods.cpp, ConfigureModPacks).
inline constexpr bool kHasModPacks = true;
// The Convert tab: Clone Hero songs and .sng files made into rb3con packages by Onyx, into <DLC folder>\RB3-Blitz Conversions
// (tools/build.ps1 and tools/build-linux.sh put Onyx's command line in onyx\ next to the launcher).
inline constexpr bool kHasConvert = true;
// Controls > Glyphs: the button glyphs, in the game (src/glyphs.cpp) and in the launcher (one setting for both):
// automatic (the controller in use's, followed while playing), the Xbox 360's (the game's own), or one controller's
// whatever is used, from the glyphs folder next to the game (in the game: drawn over its button font texture, with
// NativeXRenderer). In the launcher's GlyphSet order (settings.h).
inline constexpr const char* kGlyphValues[] = {"auto",       "original",   "xbox_series",
                                               "playstation5", "steam_deck", "switch"};
// Settings > Game: the main menu's logo (src/menu_logo.cpp): the game's, Blitz Ultimate's while it is on, or the
// game's with this project's Recompiled plate (logo/ next to the game; with NativeXRenderer).
inline constexpr const char* kMenuLogoValues[] = {"original", "ultimate", "recompiled"};
inline constexpr std::array<Choice, 2> kChoices{{
    {"rbb_glyphs", kGlyphValues, "auto", ToggleGroup::kControlsGlyphs, "", true},
    {"rbb_menu_logo", kMenuLogoValues, "recompiled", ToggleGroup::kGame, "", true},
}};
inline constexpr bool kHighwayPreview = false;
inline constexpr HighwayGallery kHighwayGallery{};
inline constexpr HighwayAssets kHighwayAssets{};

// --- Downloadable content ---

// The DLC page: the player's DLC folder, its packages read by the game where they are (the SDK's
// <title ID>\content_packages.txt, its change 80), nothing copied. Every package is listed (no check).
inline constexpr bool kHasDlcPage = true;
inline constexpr DlcMode kDlcMode = DlcMode::kFolder;
inline constexpr DlcRule kDlcRule{};

// NativeXRenderer's pipeline list: not made for this game yet.
inline constexpr bool kHasPipelineList = false;

// --- Controls: a controller (no instruments, no microphone) ---

inline constexpr std::array<KeyDefault, 0> kKeyboardDefaults{};
inline constexpr const char* kKeyboardTapTarget = "";
inline constexpr bool kHasWhammy = false;
inline constexpr bool kHasMicrophones = false;
inline constexpr int kMicrophoneGainDefault = 0;
inline constexpr bool kHasOnline = false;

// The game's functions on the controls pages; empty: the Xbox 360 controls (game.cpp).
const std::vector<GameControlGroup>& GameControlsFor(uint32_t language);

// --- Texts of the game's own (game.cpp) ---

struct GameTexts {
  const char* welcome_title;
  const char* welcome_text;
  std::array<const char*, kToggles.size() * 2> toggles;
  std::array<const char*, kToggles.size()> toggle_help{};
  std::array<const char*, kChoices.size() * 2> choices{};
  std::array<const char*, kChoices.size()> choice_help{};
  std::array<std::array<const char*, 6>, kChoices.size()> choice_values{};
  const char* done_title = nullptr;
  const char* done_text = nullptr;
  const char* dlc_where = nullptr;
  const char* extracting_title = nullptr;
  const char* extracting_text = nullptr;
  const char* keyboard_tap_title = nullptr;
  const char* keyboard_tap_hint = nullptr;
  const char* part_instrument = nullptr;
  const char* part_vocals = nullptr;
};
const GameTexts& GameTextsFor(uint32_t language);

}  // namespace launcher::game
