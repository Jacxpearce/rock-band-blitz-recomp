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
      .dlc_where = "The game lists the songs with its own in the song list.",
  };
  return kEnglish;
}

const std::vector<GameControlGroup>& GameControlsFor(uint32_t) {
  static const std::vector<GameControlGroup> kNone;
  return kNone;
}

}  // namespace launcher::game
