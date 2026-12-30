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
#include "buildings/road_network.h"
#include "sim/city_simulation.h"
#include "sim/city_state.h"
#include "render/city_layers.h"
#include "agents/player.h"
#include "ui/thumbnails.h"
#include "ui/ui_renderer.h"

#include <string>
#include <vector>

namespace cityscape {

struct UiSettings {
    int  textPercent    = 100;      // 75 to 250
    bool highContrast   = false;
    bool colourSafe     = false;    // blue and orange in place of green and red
    int  soundPercent   = 80;       // 0 to 100, everything but the tune
    int  musicPercent   = 40;
    int  graphics       = -1;       // -1 whatever suits the card, or 0 low to 3 ultra
    int  sharpness      = 100;      // size the picture is drawn at, 75 to 200 percent
    std::string card;               // the graphics card asked for, by the system's name for it
    int  region         = 0;        // where new cities are: 0 the USA, 1 the UK
    int  background     = 1;        // when you are doing something else: 0 pause, 1 carry on, 2 let the years go by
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
    bool  save = false, load = false, mainMenu = false;
    bool  goTo = false;                     // move the camera to `place`
    Vec3  place{};
    bool  followPerson = false;             // the one in the window
    int   ride = -1;                        // take a seat on this ride
    int32_t rideAt = -1;
    bool  photo = false;
    bool  walk = false; uint32_t walkAs = 0;   // step into the city, perhaps as somebody
    int   answer = -1;                      // which choice was clicked
    bool  advance = false;                  // into the next age
    int   voyage = 0;                       // 1 to the Moon, 2 to Mars
    int   disaster = -1;                    // start this one
    bool  rebuild = false, junction = false;
    int   passYears = 0;                    // let this many years go by
    bool  stopPassing = false;
};

class Hud {
public:
    // What the graphics window shows.
    struct Graphics { struct Card { std::string name; int memoryMb = 0; bool builtIn = false, inUse = false; }; std::vector<Card> cards; std::string running; int suits = 1, now = 1, frames = 0; };
    void setGraphics(Graphics g) { graphics_ = std::move(g); }
    Graphics& graphics() { return graphics_; }
private:
    Graphics graphics_;
public:
    enum class Window { None, Budget, Settings, Graphics, Building, People, Person, Menu, Bands, Travel, Districts, Lines, Disasters, Junction, Ages, Family, Time, Return, Weather };
    // What happened while nobody was looking.
    struct Absence { bool passing = false; float done = 0.0f; int months = 0, births = 0, deaths = 0, weddings = 0, people = 0; int64_t money = 0; std::vector<std::string> news; };
    Absence absence;

    HudActions draw(UiRenderer& ui, CityState& city, const CitySimulation& sim,
                    const BuildingRegistry& registry, const Thumbnails& thumbs,
                    const BuildingDef* tool, float gameSpeed, const HudInput& input,
                    float pixelScale);

    // Setting up a picture, with everything else put away.
    struct Photo { bool on = false, blur = true, take = false; float hour = 12.0f, lens = 38.0f; int sky = 0; };
    HudActions drawPhoto(UiRenderer& ui, CityState& city, const CitySimulation& sim, const BuildingRegistry& registry, const Thumbnails& thumbs, Photo& photo, const HudInput& input, float pixelScale);
    // What you see when you are down in the city yourself.
    HudActions drawPlayer(UiRenderer& ui, CityState& city, const CitySimulation& sim, const BuildingRegistry& registry, const Thumbnails& thumbs, const Player::View& v, bool walking, bool throttle, const HudInput& input, float pixelScale);
    const std::string& citizenName() const { return citizen_.name; }
    uint32_t citizenSeed() const { return citizen_.seed; }

    // The junction being looked at.
    struct JunctionView { Coord at{}; RoadNetwork::Control control; int ways = 4; bool lights = false; float jam = 0; };
    JunctionView& junction() { return junction_; }

    void openCategory(BuildCategory c) { category_ = c; page_ = 0; window_ = Window::None; }
    void closeCategory() { category_ = BuildCategory::Count; }
    BuildCategory category() const { return category_; }
    void openWindow(Window w) { window_ = w; }
    Window window() const { return window_; }
    void inspect(int32_t building) { inspected_ = building; window_ = Window::Building; }

    // Markers over places in the world, in screen pixels.
    enum class PinKind : uint8_t { Power, Fire, Crime, Medical, Complaint };
    struct Pin { float x, y; PinKind kind; };
    void setPins(std::vector<Pin> pins) { pins_ = std::move(pins); }

    static constexpr float kClockSpeeds[4] = {0.0f, 1.0f, 3.0f, 10.0f};
    // A line shown for a few seconds, such as "City saved". `now` is in seconds.
    void notify(const std::string& s, double now) { note_ = s; noteUntil_ = now + 3.5; }
    CityLayer layer() const { return layer_; }
    void setLayer(CityLayer l) { layer_ = l; layersOpen_ = l != CityLayer::Normal; }
    void toggleLayers() { layersOpen_ = !layersOpen_; if (!layersOpen_) layer_ = CityLayer::Normal; }
    void setClock(double now) { now_ = now; }
    void reset() { category_ = BuildCategory::Count; window_ = Window::None; inspected_ = -1; dismissedBefore_ = -1.0; guideHidden_ = false; layer_ = CityLayer::Normal; layersOpen_ = false; pins_.clear(); status_.clear(); }
    // Someone in the street, and what they have to say.
    struct Citizen { uint32_t seed = 0; int flat = 0; std::string looks, family, doing, thought, likes; float need[4] = {}; std::string gift, band; int age = 0; std::string name, job, says; int32_t home = -1; float stars = 0.0f; Topic worst = Topic::Power; };
    void meet(Citizen c) { citizen_ = std::move(c); window_ = Window::Person; }
    void think(const std::string& doing, const std::string& thought, const std::string& likes, const float* need) { citizen_.doing = doing; citizen_.thought = thought; citizen_.likes = likes; for (int i = 0; i < 4; ++i) citizen_.need[i] = need[i]; }
    void visit(int32_t home, int flat) { inspected_ = home; flat_ = flat; window_ = Window::Family; }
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
    void drawGraphics(Frame& f);
    static std::string oneLine(Frame& f, const std::string& s, float size, float width);
    void drawAlerts(Frame& f);
    void drawPins(Frame& f);
    void drawPeople(Frame& f);
    void drawPerson(Frame& f);
    void drawFamily(Frame& f);
    void drawGraves(Frame& f, const BuildingInstance& b, float x, float cy, float w);
    void drawBands(Frame& f);
    void drawTravel(Frame& f);
    void drawMenu(Frame& f);
    void drawDistricts(Frame& f);
    void drawLines(Frame& f);
    void drawDisasters(Frame& f);
    void drawWeather(Frame& f);
    void drawAges(Frame& f);
    void drawTime(Frame& f);
    void drawReturn(Frame& f);
    void drawJunction(Frame& f);
    JunctionView junction_;
    Theme theme() const;
    float scale(const UiRenderer& ui, float pixelScale) const;
    void drawGuide(Frame& f);
    void drawLayers(Frame& f);
    CityLayer layer_ = CityLayer::Normal;
    bool layersOpen_ = false;
    bool guideHidden_ = false;
    std::string note_;
    double noteUntil_ = 0.0;
    Citizen citizen_;
    std::vector<Pin> pins_;

    UiSettings settings_;
    BuildCategory category_ = BuildCategory::Count;
    Window  window_ = Window::None;
    int32_t inspected_ = -1;
    int     flat_ = 0;                      // which household of the building
    int     page_ = 0;
    int     focus_ = -1, widgets_ = 0;      // keyboard focus, widgets last frame
    int     dragging_ = -1;
    double  dismissedBefore_ = -1.0;
    std::string status_;
    bool    pointerOverUi_ = false;
    double  now_ = 0.0;
};

} // namespace cityscape
