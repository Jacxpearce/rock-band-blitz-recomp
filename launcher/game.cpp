// Rock Band Blitz's own texts for the launcher (game.h). The first run's screens and the controls pages are the
// launcher's own.

#include "game.h"

namespace launcher::game {

const GameTexts& GameTextsFor(uint32_t) {
  static const GameTexts kEnglish{
      .welcome_title = nullptr,
      .welcome_text = nullptr,
      .toggles = {
          "No dirty disk error", "The game goes on when it cannot read a custom song's files.",
      },
      .toggle_help = {
          "On the console the game stops on a \"dirty disk\" error screen when it cannot read a file, which happens "
          "with some custom songs. On, the error is skipped and the game goes on; a song that cannot be read just "
          "does not load. Off: as on the console.",
      },
      .choices = {
          "Button glyphs", "The buttons shown in the game's prompts and in the launcher.",
          "Main menu logo", "The logo on the game's main menu.",
      },
      .choice_help = {
          "Automatic shows the buttons of the controller you play with, and changes when you pick up another one "
          "(the launcher shows the keyboard's keys while you use the keyboard). Original keeps the Xbox 360's. Or "
          "choose one controller's buttons whatever you play with. In the game the new buttons are drawn over the "
          "game's own picture, from your installed game, on your computer. Needs NativeXRenderer in the game.",
          "Original shows the game's own logo, also while Blitz Ultimate is on. Blitz Ultimate shows the mod's logo "
          "while it is on (the game's otherwise). Recompiled shows the game's logo with a Recompiled plate under "
          "BLITZ, made from your installed game on your computer. Needs NativeXRenderer.",
      },
      .choice_values = {{
          {"Automatic", "Original (Xbox 360)", "Xbox Series", "PlayStation 5", "Steam Deck", "Nintendo Switch"},
          {"Original", "Blitz Ultimate", "Recompiled"},
      }},
      .dlc_where = "The game lists the songs with its own in the song list.",
  };
  return kEnglish;
}

const std::vector<GameControlGroup>& GameControlsFor(uint32_t) {
  static const std::vector<GameControlGroup> kNone;
  return kNone;
}

}  // namespace launcher::game
