// ---------------------------------------------------------------------------
//  The in-game interface: the bar along the bottom, the toolboxes that open
//  above it, and the mayor's budget, building and settings windows.
//
//  Laid out in units rather than pixels: everything is multiplied by one scale
//  that follows the window and the player's chosen text size, and the toolbar
//  and toolboxes re-flow when that leaves too little room.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "sim/city_simulation.h"
#include "sim/city_state.h"
#include "ui/thumbnails.h"
#include "ui/ui_renderer.h"

#include <string>
#include <vector>

namespace cityscape {

struct UiSettings {
    int  textPercent    = 100;      // 75 to 250
    bool highContrast   = false;
    bool colourSafe     = false;    // blue and orange in place of green and red
    bool load(const std::string& path);
    bool save(const std::string& path) const;
};

struct HudInput {
    int  mouseX = 0, mouseY = 0;
    bool clicked = false, held = false;
    bool next = false, previous = false, activate = false;   // keyboard
    float wheel = 0.0f;
};

struct HudActions {
    const BuildingDef* tool = nullptr;      // picked from a toolbox
    bool  toolCleared = false;              // back to the pointer
    float speed = -1.0f;
    bool  quit = false;
    bool  settingsChanged = false;
};

class Hud {
public:
    enum class Window { None, Budget, Settings, Building };

    HudActions draw(UiRenderer& ui, CityState& city, const CitySimulation& sim,
                    const BuildingRegistry& registry, const Thumbnails& thumbs,
                    const BuildingDef* tool, float gameSpeed, const HudInput& input,
                    float pixelScale);

    void openCategory(BuildCategory c) { category_ = c; page_ = 0; window_ = Window::None; }
    void closeCategory() { category_ = BuildCategory::Count; }
    BuildCategory category() const { return category_; }
    void openWindow(Window w) { window_ = w; }
    Window window() const { return window_; }
    void inspect(int32_t building) { inspected_ = building; window_ = Window::Building; }

    // Markers over places in the world, in screen pixels.
    struct Pin { float x, y; BuildCategory icon; const char* colour; };
    void setPins(std::vector<Pin> pins) { pins_ = std::move(pins); }

    static constexpr float kClockSpeeds[4] = {0.0f, 1.0f, 3.0f, 10.0f};
    void setStatusLine(const std::string& s) { status_ = s; }
    bool pointerOverUi() const { return pointerOverUi_; }
    UiSettings& settings() { return settings_; }

    // The key that opens each toolbox, in toolbar order.
    static const char* shortcutFor(int index);
    static BuildCategory categoryAt(int index);
    static int categoryCount();

private:
    struct Theme;
    struct Frame;
    void drawBar(Frame& f);
    void drawToolbox(Frame& f);
    void drawBudget(Frame& f);
    void drawBuilding(Frame& f);
    void drawSettings(Frame& f);
    void drawAlerts(Frame& f);
    void drawPins(Frame& f);
    std::vector<Pin> pins_;

    UiSettings settings_;
    BuildCategory category_ = BuildCategory::Count;
    Window  window_ = Window::None;
    int32_t inspected_ = -1;
    int     page_ = 0;
    int     focus_ = -1, widgets_ = 0;      // keyboard focus, widgets last frame
    int     dragging_ = -1;
    double  dismissedBefore_ = -1.0;
    std::string status_;
    bool    pointerOverUi_ = false;
};

} // namespace cityscape
