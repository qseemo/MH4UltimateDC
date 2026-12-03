// The game's HUD drawn by the port (mh4u-app.ini's [Display] game_hud): the hunter's health,
// stamina and sharpness, the quest clock, the map's place and the selected item, laid out on the
// one screen as in the later games, so that the touch screen isn't needed in quests.
//
// Its look is a skin: hud/<hud_skin>/skin.ini in the user folder names a picture (a 32-bit BMP with
// alpha) and the pieces of it to draw. The pictures come from the player's own games and stay in
// the player's folder; the port ships none. The values come from the game (HudState); until those
// are read from it, game_hud = preview draws the skin with made-up ones.
#pragma once

#include <string>

namespace App {
struct Config;
}

namespace App::Ui {

/// What the HUD shows. `valid` false: nothing to show (no quest, or nothing read yet).
struct HudState {
    bool valid = false;
    float health = 0.0f, health_max = 100.0f, health_red = 0.0f; ///< red: what recovers on its own
    float stamina = 0.0f, stamina_max = 100.0f;
    int sharpness = -1;        ///< colour 0 (red) to 6 (purple), -1: no sharpness (a gun)
    float sharpness_left = 0;  ///< of that colour, 0-1
    float quest_seconds = 0;   ///< the time left, < 0: none
    std::string objective;
    std::string area;
    std::string item;
    int item_count = 0;
};

/// Whether game_hud draws anything.
bool GameHudOn(const Config& config);

/// Draws the HUD over the game in a Dear ImGui frame (the menu's context, its lock held): the skin
/// is loaded the first time and when hud_skin changes.
void DrawGameHud(const Config& config);

/// The skin's state for the log and the menu: empty when it loaded, else why it didn't.
std::string GameHudProblem();

} // namespace App::Ui
