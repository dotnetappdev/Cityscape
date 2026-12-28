// ---------------------------------------------------------------------------
//  The front end: title, new city, load. In the manner of a 1980s title
//  screen: chunky pixel lettering and hot sunset colours, over a real city
//  going about its night behind it.
//
//  Works entirely from the keyboard or entirely from the mouse, and follows
//  the player's text size.
// ---------------------------------------------------------------------------
#pragma once

#include "platform/platform.h"
#include "save/save_game.h"
#include "ui/hud.h"
#include "ui/ui_renderer.h"
#include "world/terrain.h"

#include <string>
#include <vector>

namespace cityscape {

class MainMenu {
public:
    enum class Screen { Title, NewCity, Load, Settings };
    enum class Action { None, NewCity, LoadCity, Demo, Back, Quit, SettingsChanged, RegionChanged };

    // `inGame` when a city is waiting behind the menu to go back to.
    void open(Screen screen, bool inGame);
    Action draw(UiRenderer& ui, const InputState& input, UiSettings& settings, float time, float pixelScale);

    // What was asked for.
    const TerrainSettings& terrain() const { return terrain_; }
    const std::string& cityName() const { return name_; }
    int64_t startingFunds() const;
    int startingAge() const { return age_; }
    // Which country: for a new city, and for the one that is open.
    int  region() const { return region_; }
    void setRegion(int r) { region_ = r; }
    const std::string& savePath() const { return chosen_; }
    void fail(const std::string& message) { message_ = message; }
    // Shown while a map is being built or a file read.
    static void drawWait(UiRenderer& ui, const std::string& what);

private:
    struct Frame;
    void logo(Frame& f, float cx, float y, float height);
    void title(Frame& f);
    void newCity(Frame& f);
    void load(Frame& f);
    void settingsScreen(Frame& f);
    void refreshPreview();

    Screen screen_ = Screen::Title;
    bool   inGame_ = false;
    int    focus_ = 0, count_ = 0;
    std::vector<SaveInfo> saves_;
    int    page_ = 0;
    std::string confirmDelete_, chosen_, message_;

    std::string name_ = "New Haven";
    bool   typing_ = false;
    int    kind_ = 0, size_ = 1, money_ = 1, age_ = 0, region_ = 0;
    TerrainSettings terrain_;
    std::vector<Color> preview_;
    bool   previewStale_ = true;
    Action action_ = Action::None;
};

} // namespace cityscape
