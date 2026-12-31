#include <thread>
#include <chrono>
#include <filesystem>
// ---------------------------------------------------------------------------
//  Cityscape entry point.
// ---------------------------------------------------------------------------
#include "math/bend.h"
#include "world/region.h"
#include "platform/platform.h"
#include "platform/gl.h"
#include "render/camera.h"
#include "render/shader.h"
#include "render/shaders.h"
#include "render/shadow_map.h"
#include "render/precipitation.h"
#include "world/weather.h"
#include "world/terrain.h"
#include "world/terrain_renderer.h"
#include "tools/showcase.h"
#include "film/movie.h"
#include "film/trailer.h"
#include <future>
#include "tools/demo_town.h"
#include "buildings/road_network.h"
#include "buildings/building_registry.h"
#include "agents/agent_manager.h"
#include "ui/ui_renderer.h"
#include "ui/hud.h"
#include "ui/main_menu.h"
#include "agents/boats.h"
#include "agents/countryside.h"
#include "agents/graves.h"
#include "agents/building_sites.h"
#include "sim/construction.h"
#include "agents/crowds.h"
#include "agents/offworld.h"
#include "agents/indoors.h"
#include "agents/player.h"
#include "audio/listener.h"
#include "audio/sound.h"
#include "agents/movers.h"
#include "agents/rockets.h"
#include "agents/rides.h"
#include "agents/catastrophe.h"
#include "buildings/mods.h"
#include "mesh/mini_golf.h"
#include "mesh/humans.h"
#include "platform/gpu.h"
#include "render/quality.h"
#include "render/studio.h"
#include "agents/match_day.h"
#include "agents/street_life.h"
#include "save/save_game.h"
#include "sim/city_state.h"
#include "sim/city_simulation.h"
#include "farming/crop_def.h"
#include "math/rng.h"
#include "buildings/placement.h"
#include "mesh/citizen_mesh.h"
#include "math/scale.h"
#include "mesh/building_mesh.h"
#include "tools/starter.h"
#include "render/daylight.h"
#include "render/light_map.h"
#include "render/city_layers.h"
#include "render/particles.h"
#include "render/scene_copy.h"
#include "buildings/building_database.h"

#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <array>
#include <string>
#include <vector>

using namespace cityscape;

namespace {

struct Lighting {
    // Mid-afternoon rather than noon. A sun almost overhead casts shadows
    // straight down and under things, so nothing reads as having a shape;
    // dropping it lengthens them and models the massing.
    Vec3 sunDirection{0.56f, 0.52f, 0.40f};   // towards the sun

    // Daylight is mostly sun, with the sky filling in behind it. The old
    // balance had them about equal, which was fine when the result was never
    // tone mapped: now that it is, a shadowed face lit by an ambient that
    // strong barely darkens at all and the cast shadows disappear. Outdoors
    // the sun is several times the sky fill, and nothing clips any more
    // because the tone curve rolls the highlights off instead.
    Color sunColor    = palette::hex("FFEBCB") * 1.45f;
    Color skyColor    = palette::hex("7E9CBE") * 0.62f;
    Color groundColor = palette::hex("4A463C") * 0.40f;
    Color fogColor    = palette::hex("A8BBCB");
    float fogDensity  = 0.0032f;
    // How much light reaches the film before the tone curve. Lower for a
    // bright noon, higher for an overcast afternoon.
    float exposure    = 0.95f;
    Daylight sky;             // broad day unless told otherwise
    float overcast    = 0.0f;
};

// The fine shadow map for what is close, if there is one, and whether brightness beyond white is kept.
const ShadowMap* gNearShadows = nullptr;
float gSpill = 0.0f;
const char* const kLevels[] = {"low", "medium", "high", "ultra"};

// Hands the shadow map to whichever shader is about to draw. With no map
// the texel size is zero, which the shader reads as "no shadows".
void applyShadows(const Shader& shader, const ShadowMap& shadows, float strength = 0.82f) {
    if (!shadows.valid() || strength <= 0.0f) {
        shader.set("uShadowTexel", 0.0f);
        shader.set("uShadowStrength", 0.0f);
        return;
    }
    shadows.bindTexture(gl::TEXTURE1);
    shader.set("uShadowMap", 1);
    shader.set("uShadowTexel", 1.0f / float(shadows.resolution()));
    shader.set("uShadowStrength", strength);
    shader.set("uLightViewProjection", shadows.lightViewProjection());
    shader.set("uNearMap", 10); shader.set("uNearTexel", gNearShadows ? 1.0f / float(gNearShadows->resolution()) : 0.0f);
    if (gNearShadows) { gNearShadows->bindTexture(gl::TEXTURE0 + 10); shader.set("uNearViewProjection", gNearShadows->lightViewProjection()); shader.set("uNearRange", gNearShadows->depthRange()); shader.set("uNearWidth", gNearShadows->width()); }
}

void applySkyOcclusion(const Shader& shader, const ShadowMap& top) {
    shader.set("uTopTexel", top.valid() ? 1.0f / float(top.resolution()) : 0.0f);
    shader.set("uTopMap", 2);
    if (!top.valid()) return;
    top.bindTexture(gl::TEXTURE1 + 1);
    shader.set("uTopViewProjection", top.lightViewProjection());
    shader.set("uTopDepthRange", top.depthRange());
}

inline float flat2(const Vec3& v) { return std::hypot(v.x, v.z); }
Vec4 gSkies{}, gSway{};      // lying snow, ice and wet; and the wind
float gRoadAge = 4.0f, gSpace = 0.0f, gLampFloor = 0.0f; Vec4 gLamps{};
void applyLighting(const Shader& shader, const Lighting& light, const Camera& camera) {
    if (humans::ready()) { shader.set("uPeople", 7); shader.set("uDyes", 8); shader.set("uSharp", 9); const float* b = humans::headBox(); shader.set("uHeadBox", Vec4{b[0], b[1], b[2], b[3]}); shader.set("uClothLight", 13); shader.set("uClothFolds", 14); shader.set("uStrands", 15); shader.set("uFine", humans::fine() ? 1.0f : 0.0f); humans::bind(7); int colours, folds; humans::castLayers(colours, folds); shader.set("uCast", Vec4{float(colours), float(folds), 0, 0}); int many; const float* keys = humans::castKeys(many); shader.set("uDress", keys, many); }
    shader.set("uSkies", bend::on ? gSkies : Vec4{}); shader.set("uSway", bend::on ? gSway : Vec4{}); shader.set("uFrozen", gSkies.y);
    shader.set("uSpill", gSpill); shader.set("uLamps", gLamps); shader.set("uLampFloor", gLampFloor);
    shader.set("uSunDirection", light.sunDirection.normalised());
    shader.set("uSunColor",     Vec3{light.sunColor.r, light.sunColor.g, light.sunColor.b});
    shader.set("uSkyColor",     Vec3{light.skyColor.r, light.skyColor.g, light.skyColor.b});
    shader.set("uGroundColor",  Vec3{light.groundColor.r, light.groundColor.g, light.groundColor.b});
    shader.set("uFogDensity",   light.fogDensity);
    shader.set("uCameraPos",    camera.eye());
    shader.set("uViewProjection", camera.viewProjection()); shader.set("uBend", bend::on ? 1.0f : 0.0f);
    shader.set("uModel",          Mat4::identity());
    shader.set("uTint",           Vec4{1.0f, 1.0f, 1.0f, 1.0f});
    // Lighting is done in linear light now, so there has to be an exposure
    // before the tone map decides what counts as white.
    shader.set("uExposure",       light.exposure);
    shader.set("uDay",            light.sky.day);
    shader.set("uGlow",           light.sky.glow);
    shader.set("uOvercast",       light.overcast);
    shader.set("uTrueSun",        light.sky.sun);
    shader.set("uMoon",           light.sky.light);
    shader.set("uFieldStrength", 0.0f);
    shader.set("uGhost", 0.0f);
    shader.set("uAge", gRoadAge);
    shader.set("uSpace", gSpace);
    LightMap::applyNone(shader);           // set by the grid's own map where wanted
    shader.set("uTopTexel",       0.0f);   // set by applySkyOcclusion where wanted
}

} // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);      // so a slow start can be watched
    WindowConfig cfg;
    cfg.title = "Cityscape";

    TerrainSettings terrainSettings;
    std::string shotPath;
    float sceneryDensity = 1.0f;
    // Camera overrides, used by the render tests to frame a specific spot.
    float camDistance = 46.0f, camYaw = 35.0f, camPitch = 30.0f;
    int   focusX = -1, focusZ = -1; std::string focusOn;
    std::string showcaseName;
    bool trailer = false, sized = false; int trailerShots = 0; double recordFor = 0.0; std::string trailerTo;
    bool pretendLive = false, pace = false; std::vector<double> work; std::vector<std::pair<const char*, double>> laps;
    // Render-test hooks: there is no pointer in a headless run, so the tool
    // and the hover position can be set from the command line.
    std::string forcedTool;
    int wantQuality = -2, wantSharp = 0, wantSamples = 0; bool showGpus = false; std::vector<std::string> pretendCards; bool plainPeople = false; int simTestDays = 0, lifeTestYears = 0, passAtStart = 0, backgroundMode = -1; float awayFor = 0.0f;
    int warmupDays = 0;
    int inspectX = -1, inspectZ = -1, inspectR = 6;
    int forcedMouseX = -1, forcedMouseY = -1;
    bool demoTown = false;
    bool showMenu = argc <= 1;      // the title screen, unless told what to do
    std::string forcedMenu, saveTest, loadPath;
    int forcedLayer = 0;
    float forcedFlight = SpaceProgram::kIdle;
    std::string lookFor; float lookFrom = 0.8f, lookTurn = 35.0f; int lookId = -1; float faceOff = 9.0f;      // how far off the person being looked in the face is
    std::string filmPath, filmFollow; float filmSeconds = 10.0f, filmSpeed = 1.0f; int filmRate = 24, filmRide = -1; bool filmRateGiven = false; bool forcedPhoto = false;
    std::string playAs, playNear; int playCash = 0; std::vector<std::pair<float, std::string>> playScript;
    int startAge = kAges - 1, startRegion = -1, switchTo = -1, shopKind = -1; bool shopAt = false, shopTest = false; float hurt = 0; float shopX = 0, shopZ = 0, shopYaw = 0; int disastersOnly = -1; bool listBuildings = false; int roomFloor = -1; bool roomMine = false; std::vector<int> roomDo;
    bool disastersOften = false, disasterLook = false, disasterRebuild = false;
    float rideClock = 0.0f, disasterTime = 0.0f; std::string forcedDisaster, siteOf, stand; int standAt[3] = {}; float siteAt = 0.5f;
    std::vector<std::vector<float>> filmShots;      // seconds, x, z, distance, pitch, yaw, height
    bool scratchTest = false, startNew = false;
    float settleSeconds = 0.0f;      // let the streets run this long before the first frame
    float forcedHour = -1.0f;        // show the city at this time of day
    bool roadMap = false;
    int  superSample = 1;
    std::string forcedWeather;
    float callsEvery = 0.0f;      // while settling, somebody rings for help this often
    std::vector<Trouble> forcedTrouble;     // start one of these near the camera
    std::string forcedUi;            // open a panel for a render test
    int  forcedText = 0;
    bool forcedContrast = false, forcedColours = false;
    Coord sculptAt = Coord::invalid();
    // Bit 0 ground, 1 roads, 2 buildings, 3 scenery, 4 water, 5 agents, 6 UI.
    int layers = 0x7F;   // bit 5 agents, bit 6 interface

    float grownTo = -1.0f;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        if      (!std::strcmp(a, "--shot")   && i + 1 < argc) shotPath = argv[++i];
        else if (!std::strcmp(a, "--width")  && i + 1 < argc) sized = true, cfg.width  = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--height") && i + 1 < argc) cfg.height = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--seed")   && i + 1 < argc) terrainSettings.seed = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--map")    && i + 1 < argc) {
            terrainSettings.width = terrainSettings.depth = std::atoi(argv[++i]);
        }
        else if (!std::strcmp(a, "--scenery") && i + 1 < argc)
            sceneryDensity = float(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--dist")  && i + 1 < argc) camDistance = float(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--yaw")   && i + 1 < argc) camYaw   = float(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--pitch") && i + 1 < argc) camPitch = float(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--grown") && i + 1 < argc) grownTo = float(std::atof(argv[++i]));             // every kind of crop, all as tall as this, 0 to 1
        else if (!std::strcmp(a, "--focus-on") && i + 1 < argc) focusOn = argv[++i];                 // a kind of building, such as stadium
        else if (!std::strcmp(a, "--focus") && i + 2 < argc) {
            focusX = std::atoi(argv[++i]);
            focusZ = std::atoi(argv[++i]);
        }
        else if (!std::strcmp(a, "--showcase") && i + 1 < argc) showcaseName = argv[++i];
        else if (!std::strcmp(a, "--town")) demoTown = true;
        else if (!std::strcmp(a, "--menu")) { showMenu = true; if (i + 1 < argc && argv[i + 1][0] != '-') forcedMenu = argv[++i]; }
        else if (!std::strcmp(a, "--new"))  startNew = true;
        else if (!std::strcmp(a, "--load") && i + 1 < argc) loadPath = argv[++i];
        else if (!std::strcmp(a, "--save-folder") && i + 1 < argc) savegame::setFolder(argv[++i]);
        else if (!std::strcmp(a, "--save-test") && i + 1 < argc) saveTest = argv[++i];
        else if (!std::strcmp(a, "--stand") && i + 4 < argc) { stand = argv[i + 1]; for (int k = 0; k < 3; ++k) standAt[k] = std::atoi(argv[i + 2 + k]); i += 4; }      // for pictures: this building, here, facing that way
        else if (!std::strcmp(a, "--site") && i + 2 < argc) { siteOf = argv[++i]; siteAt = float(std::atof(argv[++i])); }
        else if (!std::strcmp(a, "--starter")) scratchTest = startNew = true;
        else if (!std::strcmp(a, "--sound-test") && i + 1 < argc) return Sound::tour(argv[++i]) ? 0 : 1;
        else if (!std::strcmp(a, "--film") && i + 1 < argc) filmPath = argv[++i];
        else if (!std::strcmp(a, "--film-seconds") && i + 1 < argc) filmSeconds = float(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--film-rate") && i + 1 < argc) filmRate = std::max(1, std::atoi(argv[++i])), filmRateGiven = true;
        else if (!std::strcmp(a, "--film-speed") && i + 1 < argc) filmSpeed = float(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--look-at") && i + 3 < argc) { lookFor = argv[++i]; lookFrom = float(std::atof(argv[++i])); lookTurn = float(std::atof(argv[++i])); }     // baby, pram, expecting, elder, pupil, family, talk, woman, man
        else if (!std::strcmp(a, "--film-follow") && i + 1 < argc) filmFollow = argv[++i];
        else if (!std::strcmp(a, "--film-ride") && i + 1 < argc) filmRide = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--ride-clock") && i + 1 < argc) rideClock = float(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--disaster") && i + 1 < argc) forcedDisaster = argv[++i];
        else if (!std::strcmp(a, "--disaster-rebuild")) disasterRebuild = true;
        else if (!std::strcmp(a, "--play") && i + 1 < argc) playAs = argv[++i];
        else if (!std::strcmp(a, "--play-near") && i + 1 < argc) playNear = argv[++i];
        else if (!std::strcmp(a, "--play-cash") && i + 1 < argc) playCash = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--play-keys") && i + 2 < argc) { const float t = float(std::atof(argv[++i])); playScript.push_back({t, argv[++i]}); }
        else if (!std::strcmp(a, "--disasters-only") && i + 1 < argc) { disastersOften = true; disastersOnly = std::atoi(argv[++i]); }
        else if (!std::strcmp(a, "--age") && i + 1 < argc) startAge = std::clamp(std::atoi(argv[++i]), 0, kAges - 1);
        else if (!std::strcmp(a, "--region-later") && i + 1 < argc) switchTo = !std::strcmp(argv[++i], "uk") ? 1 : 0;      // as if changed in the settings with the city open
        else if (!std::strcmp(a, "--shop") && i + 1 < argc) shopKind = std::atoi(argv[++i]);      // for pictures: 0 food, 1 clothes, 2 books, 3 a cafe
        else if (!std::strcmp(a, "--hurt") && i + 1 < argc) hurt = float(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--shop-test")) shopTest = true;
        else if (!std::strcmp(a, "--shop-at") && i + 3 < argc) { shopAt = true; shopX = float(std::atof(argv[++i])); shopZ = float(std::atof(argv[++i])); shopYaw = float(std::atof(argv[++i])); }
        else if (!std::strcmp(a, "--room-floor") && i + 1 < argc) roomFloor = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--room-mine")) roomMine = true;
        else if (!std::strcmp(a, "--room-do") && i + 1 < argc) roomDo.push_back(std::atoi(argv[++i]));
        else if (!std::strcmp(a, "--region") && i + 1 < argc) startRegion = !std::strcmp(argv[++i], "uk") || !std::strcmp(argv[i], "UK") ? 1 : 0;
        else if (!std::strcmp(a, "--list-buildings")) listBuildings = true;
        else if (!std::strcmp(a, "--disasters-often")) disastersOften = true;
        else if (!std::strcmp(a, "--disaster-look")) disasterLook = true;
        else if (!std::strcmp(a, "--disaster-time") && i + 1 < argc) disasterTime = float(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--photo")) forcedPhoto = true;
        else if (!std::strcmp(a, "--film-shot") && i + 7 < argc) { std::vector<float> v; for (int k = 0; k < 7; ++k) v.push_back(float(std::atof(argv[++i]))); filmShots.push_back(std::move(v)); }
        else if (!std::strcmp(a, "--flight") && i + 1 < argc) forcedFlight = float(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--layer") && i + 1 < argc) forcedLayer = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--settle") && i + 1 < argc) settleSeconds = float(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--time") && i + 1 < argc) forcedHour = float(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--incident") && i + 1 < argc) {
            const std::string k = argv[++i];
            forcedTrouble.push_back(k == "fire" ? Trouble::Fire : k == "crime" ? Trouble::Crime : Trouble::Medical);
        }
        else if (!std::strcmp(a, "--calls") && i + 1 < argc) callsEvery = float(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--roadmap")) roadMap = true;
        else if (!std::strcmp(a, "--ui") && i + 1 < argc) forcedUi = argv[++i];
        else if (!std::strcmp(a, "--text-size") && i + 1 < argc) forcedText = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--high-contrast")) forcedContrast = true;
        else if (!std::strcmp(a, "--colour-safe")) forcedColours = true;
        else if (!std::strcmp(a, "--ss") && i + 1 < argc) superSample = std::max(1, std::atoi(argv[++i]));
        else if (!std::strcmp(a, "--weather") && i + 1 < argc) forcedWeather = argv[++i];
        else if (!std::strcmp(a, "--sculpt") && i + 2 < argc) {
            sculptAt = Coord{std::atoi(argv[i + 1]), std::atoi(argv[i + 2])};
            i += 2;
        }
        else if (!std::strcmp(a, "--tool") && i + 1 < argc) forcedTool = argv[++i];
        else if (!std::strcmp(a, "--background") && i + 1 < argc) backgroundMode = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--pass") && i + 1 < argc) passAtStart = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--away") && i + 1 < argc) awayFor = float(std::atof(argv[++i]));     // as if in another window for this long
        else if (!std::strcmp(a, "--plain-people")) plainPeople = true;
        else if (!std::strcmp(a, "--quality") && i + 1 < argc) { const std::string q = argv[++i]; wantQuality = q == "low" ? 0 : q == "medium" ? 1 : q == "high" ? 2 : q == "ultra" ? 3 : -1; }
        else if (!std::strcmp(a, "--sharpness") && i + 1 < argc) wantSharp = std::clamp(std::atoi(argv[++i]), 50, 200);
        else if (!std::strcmp(a, "--gpus")) showGpus = true;
        else if (!std::strcmp(a, "--samples") && i + 1 < argc) wantSamples = std::clamp(std::atoi(argv[++i]), 1, 8);
        else if (!std::strcmp(a, "--pretend-card") && i + 1 < argc) pretendCards.push_back(argv[++i]);     // to try the list without having the card
        else if (!std::strcmp(a, "--lifetest") && i + 1 < argc) lifeTestYears = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--simtest") && i + 1 < argc) simTestDays = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--warmup")  && i + 1 < argc) warmupDays  = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--inspect") && i + 3 < argc) {
            inspectX = std::atoi(argv[++i]);
            inspectZ = std::atoi(argv[++i]);
            inspectR = std::atoi(argv[++i]);
        }
        else if (!std::strcmp(a, "--mouse") && i + 2 < argc) {
            forcedMouseX = std::atoi(argv[++i]);
            forcedMouseY = std::atoi(argv[++i]);
        }
        else if (!std::strcmp(a, "--layers") && i + 1 < argc) layers = int(std::strtol(argv[++i], nullptr, 0));
        else if (!std::strcmp(a, "--no-vsync"))   cfg.vsync = false;
        else if (!std::strcmp(a, "--trailer"))    trailer = true;   // film the whole trailer here
        else if (!std::strcmp(a, "--trailer-shots") && i + 1 < argc) trailerShots = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--trailer-to") && i + 1 < argc) trailerTo = argv[++i];
        else if (!std::strcmp(a, "--record") && i + 1 < argc) recordFor = std::atof(argv[++i]);  // as if F10 were pressed, twice
        else if (!std::strcmp(a, "--pace"))       pace = pretendLive = true;      // how long the game itself takes, leaving out the drawing
        else if (!std::strcmp(a, "--fullscreen")) cfg.fullscreen = true;
    }
    {
        // Mods beside the game, in the folder it was started from, and with the saves.
        std::error_code ec; const std::filesystem::path beside = std::filesystem::path(argc > 0 ? argv[0] : "").parent_path() / "mods", here = "mods", saves = std::filesystem::u8path(savegame::folder()).parent_path() / "mods";
        std::vector<std::string> folders; std::vector<std::filesystem::path> seen;
        for (const std::filesystem::path& p : {beside, here, saves}) { if (!std::filesystem::is_directory(p, ec)) continue; const auto full = std::filesystem::canonical(p, ec); if (ec || std::find(seen.begin(), seen.end(), full) != seen.end()) continue; seen.push_back(full); folders.push_back(p.u8string()); if (folders.size() == 1 && p == beside && std::filesystem::is_directory(here, ec)) break; }
        if (std::filesystem::is_directory(saves, ec) && std::find(folders.begin(), folders.end(), saves.u8string()) == folders.end()) folders.push_back(saves.u8string());
        mods::setFolders(std::move(folders));
    }

    // The title screen has a finished town living its life behind it.
    if (showMenu) { demoTown = true; if (warmupDays == 0) warmupDays = 12; if (forcedHour < 0.0f) forcedHour = 20.4f; }

    std::string error;
    if (trailer) {
        // Runs this same program once for every shot.
        std::error_code ec; const std::filesystem::path self(argc > 0 ? argv[0] : "cityscape"); std::filesystem::path beside = self.parent_path();
        std::string folder; for (const std::filesystem::path& p : {beside / "trailer", std::filesystem::path("trailer"), beside / ".." / "trailer"}) if (folder.empty() && std::filesystem::exists(p / "shots.txt", ec)) folder = p.u8string();
        const std::string quality = wantQuality < -1 ? "auto" : wantQuality < 0 ? "auto" : std::array<const char*, 4>{"low", "medium", "high", "ultra"}[size_t(std::clamp(wantQuality, 0, 3))];
        const std::filesystem::path to = trailerTo.empty() ? std::filesystem::absolute("Cityscape trailer.avi", ec) : std::filesystem::absolute(std::filesystem::u8path(trailerTo), ec);
        return trailer::film(self.u8string(), folder, to.u8string(), sized ? cfg.width & ~1 : 1920, sized ? cfg.height & ~1 : 1080, filmRateGiven ? filmRate : 30, quality, trailerShots);
    }
    if (!filmPath.empty()) { cfg.msaa = 0; cfg.vsync = false; }
    // Render larger than the picture that gets saved: the frame is box
    // filtered down afterwards, which is the cheapest anti-aliasing there is.
    cfg.width  *= superSample;
    cfg.height *= superSample;
    const char* kSettingsFile = "cityscape-settings.txt";
    // The graphics cards, and the one asked for last time.
    std::vector<gpu::Card> cards = gpu::list();
    for (const std::string& name : pretendCards) { gpu::Card c; c.name = name; c.memoryMb = name.find("RT") != std::string::npos ? 8192 : 512; c.builtIn = c.memoryMb < 1024; cards.push_back(c); }
    if (showGpus) { for (const gpu::Card& c : cards) std::printf("card     : %s, %d MB%s, suits %s\n", c.name.c_str(), c.memoryMb, c.builtIn ? ", built in" : "", kLevels[gpu::suits(c.name)]); if (cards.empty()) std::printf("card     : this system does not say\n"); return 0; }
    { UiSettings last; last.load(kSettingsFile); for (const gpu::Card& c : cards) if (c.name == last.card) gpu::applyPreference(c.id); }
    auto platform = Platform::create(cfg, error);
    if (!platform) {
        std::fprintf(stderr, "Cityscape could not start: %s\n", error.c_str());
        return 1;
    }

    std::printf("backend  : %s\n", platform->backendName());
    std::printf("renderer : %s\n", reinterpret_cast<const char*>(gl::GetString(gl::RENDERER)));
    std::printf("GL       : %s\n", reinterpret_cast<const char*>(gl::GetString(gl::VERSION)));

    Shader groundShader, waterShader;
    Shader depthShader, skyShader, lensShader, beamShader, particleShader;
    ShadowMap shadows;
    ShadowMap topDown;      // looking straight down, for sky occlusion
    WeatherSystem weather(uint32_t(terrainSettings.seed) ^ 0x5A17u);
    // Weather cannot be waited for in a render test, so it can be pinned.
    bool weatherPinned = false;
    if (!forcedWeather.empty()) {
        weatherPinned = true;
        if      (forcedWeather == "rain")  weather.force(WeatherKind::Rain,   0.75f);
        else if (forcedWeather == "storm") weather.force(WeatherKind::Storm,  1.0f);
        else if (forcedWeather == "snow")  weather.force(WeatherKind::Snow,   0.85f, 0.85f);
        else if (forcedWeather == "ice")   weather.force(WeatherKind::Ice,    0.0f);
        else if (forcedWeather == "wind")  weather.force(WeatherKind::Wind,   0.0f);
        else if (forcedWeather == "fog")   weather.force(WeatherKind::Fog,    0.0f);
        else if (forcedWeather == "cloud") weather.force(WeatherKind::Cloudy, 0.0f);
        else                               weather.force(WeatherKind::Clear,  0.0f);
    }
    Precipitation precipitation;
    LightMap gridLight;
    Particles particles;
    SceneCopy sceneCopy;
    CityLayers cityLayers;
    if (!groundShader.build("vertex-color-lit", shaders::kVertexColorLitVS,
                            shaders::kVertexColorLitFS, error) ||
        !depthShader.build("shadow-depth", shaders::kShadowDepthVS,
                           shaders::kShadowDepthFS, error) ||
        !waterShader.build("water", shaders::kWaterVS, shaders::kWaterFS, error) ||
        !lensShader.build("lens", shaders::kLensVS, shaders::kLensFS, error) ||
        !skyShader.build("sky", shaders::kSkyVS, shaders::kSkyFS, error) ||
        !particleShader.build("particles", shaders::kParticleVS, shaders::kParticleFS, error) ||
        !beamShader.build("beams", shaders::kVertexColorLitVS, shaders::kBeamFS, error)) {
        std::fprintf(stderr, "shader build failed:\n%s\n", error.c_str());
        return 2;
    }
    {
        // The bodies travel beside the game. Without them everyone is a simpler shape.
        const std::filesystem::path beside = std::filesystem::path(argc > 0 ? argv[0] : "").parent_path();
        if (!plainPeople && !humans::load({(beside / "people" / "people.bin").u8string(), "people/people.bin", (beside / ".." / "people" / "people.bin").u8string(), (beside / ".." / "Resources" / "people" / "people.bin").u8string()})) std::fprintf(stderr, "people: no people/people.bin, so using the simple bodies\n");
    }
    groundShader.bind(); groundShader.set("uPeople", 7); groundShader.set("uDyes", 8); groundShader.set("uSharp", 9); groundShader.set("uClothLight", 13); groundShader.set("uClothFolds", 14); groundShader.set("uStrands", 15);

    if (startRegion < 0) { UiSettings saved; startRegion = saved.load(kSettingsFile) ? saved.region : 0; }
    region::here = region::Place(startRegion);
    if (showcaseName == "counts") { for (int d = 0; d < 3; ++d) { MeshBuilder mb; citizenmesh::build(mb, CitizenRole::Resident, 700, 3, d); std::printf("person, detail %d: %zu corners\n", d, mb.vertices().size()); } for (int k = 0; k < int(VehicleKind::Count); ++k) { std::printf("vehicle %d:", k); for (int d : {1, 0}) { MeshBuilder mb; vehiclemesh::build(mb, VehicleKind(k), 3000, d); std::printf(" %zu", mb.vertices().size()); } std::printf("\n"); } return 0; }
    if (!showcaseName.empty()) {
        MeshBuilder builder;
        float sceneWidth = 0.0f, sceneDepth = 0.0f;
        if (!showcase::build(showcaseName, builder, sceneWidth, sceneDepth)) {
            std::fprintf(stderr, "unknown showcase scene: %s\n", showcaseName.c_str());
            return 3;
        }
        Mesh mesh;
        builder.toMesh(mesh);
        std::printf("showcase : %s, %zu triangles\n",
                    showcaseName.c_str(), builder.triangleCount());

        Camera showcaseCamera;
        showcaseCamera.setDistanceLimits(0.2f, 900.0f);
        // Frame the whole scene, including its depth, rather than assuming a
        // single row along X.
        showcaseCamera.setFocus({sceneWidth * 0.5f, showcaseName.rfind("crop:", 0) == 0 || showcaseName == "hedge" ? 0.10f : showcaseName == "portraits" || showcaseName.rfind("detail", 0) == 0 || showcaseName.rfind("cast", 0) == 0 ? (std::getenv("CITYSCAPE_BUST") ? 0.455f : 0.275f) : showcaseName.rfind("heads", 0) == 0 || showcaseName.rfind("mood:", 0) == 0 ? 0.98f : showcaseName.rfind("stroll:", 0) == 0 ? 1.15f : showcaseName == "joints" || showcaseName.rfind("clip:", 0) == 0 ? 4.2f : showcaseName.rfind("ways:", 0) == 0 && buildingdb::get(showcaseName.substr(5)) ? buildingmesh::estimateHeight(*buildingdb::get(showcaseName.substr(5))) * 0.5f : showcaseName.rfind("vehicle:", 0) == 0 ? 0.08f : showcaseName == "people" || showcaseName == "doing" || showcaseName == "moving" || showcaseName == "stages" || showcaseName == "variety" ? 0.17f : 1.0f, sceneDepth * 0.5f});
        showcaseCamera.setDistance(camDistance > 0.0f
                                   ? camDistance
                                   : std::max(sceneWidth, sceneDepth) * 0.9f + 4.0f);
        showcaseCamera.setYaw(camYaw);
        showcaseCamera.setPitch(camPitch);

        const Lighting showcaseLight;
        int sw = 0, sh = 0;
        platform->drawableSize(sw, sh);
        showcaseCamera.setViewport(sw, sh);

        gl::Enable(gl::DEPTH_TEST);
        gl::DepthFunc(gl::LEQUAL);
        gl::Enable(gl::CULL_FACE);
        gl::CullFace(gl::BACK);
        gl::FrontFace(gl::CCW);
        gl::Viewport(0, 0, sw, sh);
        gl::ClearColor(0.78f, 0.84f, 0.90f, 1.0f);
        gl::Clear(gl::COLOR_BUFFER_BIT | gl::DEPTH_BUFFER_BIT);
        groundShader.bind();
        applyLighting(groundShader, showcaseLight, showcaseCamera);
        groundShader.set("uWindowsLit", Vec2{0.4f, 0.66f}); groundShader.set("uRoomRays", 4);
        if (showcaseName == "trees" || showcaseName.rfind("tree:", 0) == 0 || showcaseName == "crops" || showcaseName == "growth" || showcaseName.rfind("crop:", 0) == 0) gl::Disable(gl::CULL_FACE);
        mesh.draw();
        platform->present();

        if (!shotPath.empty() && platform->saveScreenshot(shotPath, superSample))
            std::printf("wrote %s\n", shotPath.c_str());
        return 0;
    }


    GenerationReport report;
    auto grid = terrain::generate(terrainSettings, &report);
    std::printf("map      : %dx%d seed %d, %d rivers, %d%% water\n",
                grid->width(), grid->depth(), terrainSettings.seed,
                report.riversCarved, int(report.waterShare * 100.0f + 0.5f));

    RoadNetwork roads;
    BuildingRegistry registry;
    roads.initialise(*grid);
    registry.initialise(*grid, roads);

    if (demoTown) {
        const demo::TownReport town =
            demo::buildTown(*grid, roads, registry, report.startingSite,
                            terrainSettings.seed ^ 0x5EED, startAge == 0 ? 15 : startAge == 1 ? 21 : startAge == 2 ? 26 : 29, startAge);
        std::printf("town     : %d road tiles (%d bridged), %d buildings, %d tiles zoned\n",
                    town.roadTiles, town.bridgeTiles, town.buildings, town.zonedTiles);
        const RoadNetwork::GradeReport gr = roads.gradeReport(*grid);
        std::printf("roads    : steepest %.0f%%, %d tiles under water\n",
                    double(gr.steepest * 100.0f), gr.flooded);
        std::printf("frontage : %d of %d buildings face their street\n",
                    town.facingRoad, town.needFrontage);
        if (town.farmSample.valid())
            std::printf("farmland : %d tiles, for example (%d,%d)\n",
                        town.farmTiles, town.farmSample.x, town.farmSample.z);
    }

    citizenmesh::setAge(startAge); roads.setAge(startAge); roads.refresh(*grid);
    AgentManager agents;
    Boats boats;
    Crowds crowds;
    BuildingSites sites;
    Countryside farms;
    Graves graves;
    Rockets rockets;
    Sound sound;
    Listener listener;
    Movers movers;
    boats.initialise(terrainSettings.seed ^ 0x0A7B);
    StreetLife street;
    street.initialise(*grid, terrainSettings.seed ^ 0x51B3);
    Rides rides;
    MatchDay matchDay;
    Catastrophe catastrophe;
    farms.initialise(terrainSettings.seed ^ 0x77);
    movers.initialise(terrainSettings.seed ^ 0x3F1D);
    agents.initialise(*grid, roads, terrainSettings.seed ^ 0x4A9E);
    agents.setPlaces(registry, Matches{}, MusicScene{}, 12.0f);
    if (demoTown) {
        // Traffic scales with the size of the network rather than a fixed
        // number, so a hamlet does not get city-centre congestion.
        TrafficPlan busy; busy.age = startAge; busy.people = 700; busy.cityBuses = 3; busy.farms = busy.police = true;
        agents.follow(*grid, roads, busy);
    }

    CityState city; city.ages.age = startAge; city.region = uint8_t(startRegion);
    if (disastersOften) city.disasters.often = 2;
    if (disastersOnly >= 0) for (int k = 0; k < kCalamities; ++k) city.disasters.allow(Calamity(k), k == disastersOnly);
    if (demoTown && startAge >= 3) demo::planTown(*grid, roads, report.startingSite, city.districts, city.lines);
    city.name = "Rivermouth";

    CitySimulation sim;
    sim.initialise(*grid, roads, terrainSettings.seed ^ 0x51A7);
    sim.zones().recountZones(*grid);

    if (demoTown) {
        const int sownTiles = sim.sowFarmland(*grid, city, 99);
        sim.farms().refresh(*grid);
        // The middle of the thickest block of sown tiles, which is where a
        // camera should look. The centroid of the farmland ring is the town.
        Coord heart = Coord::invalid();
        int bestDensity = -1;
        for (int z = 0; z < grid->depth(); ++z)
            for (int x = 0; x < grid->width(); ++x) {
                if (!sim.farms().isSown({x, z})) continue;
                int n = 0;
                for (int dz = -4; dz <= 4; ++dz)
                    for (int dx = -4; dx <= 4; ++dx)
                        if (sim.farms().isSown({x + dx, z + dz})) ++n;
                if (n > bestDensity) { bestDensity = n; heart = {x, z}; }
            }
        if (roadMap) {
            // Where the street furniture went, so there is somewhere to point a camera.
            int signs = 0, hydrants = 0; Vec3 at; float facing;
            for (int z = 0; z < grid->depth(); ++z) for (int x = 0; x < grid->width(); ++x) {
                for (int d = 0; d < 4; ++d) if (roads.stopSignAt({x, z}, d, at, facing)) { ++signs; if (signs % 6 == 1) std::printf("stop sign: %.1f %.1f faces %.0f\n", at.x, at.z, facing); }
                for (int k = 0; k < 2; ++k) if (roads.hydrantAt({x, z}, k, at)) { ++hydrants; if (hydrants % 6 == 1) std::printf("hydrant  : %.1f %.1f\n", at.x, at.z); }
            }
            std::printf("furniture: %d stop signs, %d hydrants\n", signs, hydrants);
            for (const BuildingInstance& b : registry.buildings()) if (b.def && (b.def->id.rfind("fire_", 0) == 0 || b.def->id.rfind("police_", 0) == 0 || b.def->id.rfind("school", 0) == 0 || b.def->id == "hospital")) std::printf("%-15s: %d %d turned %d\n", b.def->id.c_str(), b.frontDoor.x, b.frontDoor.z, int(b.rotation));
        }
        std::printf("fields   : %d tiles sown", sownTiles);
        if (heart.valid())
            std::printf(", thickest at (%d,%d)", heart.x, heart.z);
        std::printf("\n");
    }

    UiRenderer ui;
    if (!ui.initialise(error)) {
        std::fprintf(stderr, "UI failed to start: %s\n", error.c_str());
        return 2;
    }
    Hud hud;

    PlacementController placement;

    hud.settings().load(kSettingsFile);
    if (backgroundMode >= 0) hud.settings().background = std::clamp(backgroundMode, 0, 2);
    if (forcedText > 0)  hud.settings().textPercent = std::clamp(forcedText, 75, 250);
    if (forcedContrast)  hud.settings().highContrast = true;
    if (forcedColours)   hud.settings().colourSafe = true;

    // The game starts with the pointer, not with a tool in hand.
    placement.setTool(nullptr);
    if (!forcedTool.empty()) {
        if (const BuildingDef* def = buildingdb::get(forcedTool)) {
            placement.setTool(def);
            hud.openCategory(def->category);
        } else {
            std::fprintf(stderr, "unknown tool: %s\n", forcedTool.c_str());
        }
    }

    Thumbnails thumbnails;
    thumbnails.build([&](const Mesh& mesh, const Mat4& viewProjection, const Vec3& eye) {
        Lighting studio;
        studio.fogDensity = 0.0f;
        studio.sunDirection = {0.35f, 0.75f, 0.75f};
        groundShader.bind();
        Camera unused;
        applyLighting(groundShader, studio, unused);
        applyShadows(groundShader, shadows, 0.0f);
        groundShader.set("uViewProjection", viewProjection);
        groundShader.set("uCameraPos", eye);
        mesh.draw();
    });
    ui.setImage(thumbnails.texture());

    TerrainRenderer terrainView;
    terrainView.setHeightScale(terrainSettings.heightScale);
    terrainView.setSeason(0.35f); terrainView.setStreets(&roads, [&](Coord c) { const BuildingInstance* b = registry.at(c); return b && b->def && (b->def->service == ServiceKind::Police || b->def->service == ServiceKind::Fire || b->def->archetype == BuildingArchetype::BusDepot || b->def->archetype == BuildingArchetype::Warehouse); });
    terrainView.setSceneryDensity(sceneryDensity);
    // A scripted sculpt, so the terrain tools can be checked without a mouse:
    // a hill on the spot given and a hollow a little to the east of it.
    if (sculptAt.valid()) {
        placement.setBrushRadius(4.5f);
        for (int i = 0; i < 26; ++i)
            placement.applyTerrainBrush(*grid, sculptAt, BuildingDef::TerrainOp::Raise, 0.12f);
        placement.setBrushRadius(3.2f);
        for (int i = 0; i < 22; ++i)
            placement.applyTerrainBrush(*grid, {sculptAt.x + 11, sculptAt.z + 2},
                                        BuildingDef::TerrainOp::Lower, 0.12f);
        placement.setBrushRadius(2.6f);
        roads.refresh(*grid);
        registry.refresh(*grid);
        std::printf("sculpt   : hill at (%d,%d), hollow at (%d,%d)\n",
                    sculptAt.x, sculptAt.z, sculptAt.x + 11, sculptAt.z + 2);
    }

    terrainView.build(*grid);

    if (startNew && !demoTown) { city.name = "New Haven"; city.funds = 30000; }
    if (scratchTest) starter::build(*grid, roads, registry, city, report.startingSite);
    if (scratchTest) terrainView.markAllDirty(), terrainView.refresh(*grid);

    Camera camera;
    Coord start = report.startingSite;
    if (focusX >= 0 && focusZ >= 0) start = {focusX, focusZ};
    if (!focusOn.empty()) for (const BuildingInstance& b : registry.buildings()) if (b.def && b.isComplete() && b.def->id == focusOn) { start = {int(b.worldCentre.x), int(b.worldCentre.z)}; std::printf("focus    : %s at %d, %d\n", focusOn.c_str(), start.x, start.z); break; }
    camera.setFocus({float(start.x) + 0.5f,
                     grid->sampleHeight(float(start.x) + 0.5f, float(start.z) + 0.5f),
                     float(start.z) + 0.5f});
    camera.setDistanceLimits(1.8f, 600.0f);
    camera.setDistance(camDistance);
    camera.setYaw(camYaw);
    camera.setPitch(camPitch);

    const Lighting light;
    // A city with no cast shadows reads as cardboard laid on a table. If the
    // driver will not give us a depth framebuffer we carry on without it.
    topDown.create(1024);
    const std::string renderer = reinterpret_cast<const char*>(gl::GetString(gl::RENDERER)); const int cardInUse = gpu::match(cards, renderer), suited = gpu::suits(cardInUse >= 0 && gpu::suits(renderer) > 0 ? cards[size_t(cardInUse)].name : renderer);
    ShadowMap nearShadows; Studio stage; Turf turf; bool stageMade = false; int madeFor = -1;
    // Sets everything up for one level of quality. If the card will not give a thing, do without it.
    const auto setQuality = [&](int level) {
        if (level == madeFor) return; madeFor = level; gQuality = Quality::of(level); std::string why; if (wantSamples && gQuality.samples > 0) gQuality.samples = wantSamples;
        if (gQuality.samples > 0 && !stageMade) { stageMade = stage.build(why) && turf.build(why); if (!stageMade) { std::fprintf(stderr, "graphics : %s\n", why.c_str()); gQuality = Quality::of(1); } }
        topDown.create(gQuality.overhead); while (!shadows.create(gQuality.shadows) && gQuality.shadows > 1024) gQuality.shadows /= 2;
        if (gQuality.near > 0) { if (!nearShadows.create(gQuality.near)) gQuality.near = 0; } else nearShadows.destroy();
        std::printf("graphics : %s\n", kLevels[std::clamp(gQuality.level, 0, 3)]);
    };
    setQuality(wantQuality >= 0 ? wantQuality : 1);
    if (!shadows.valid())
        std::fprintf(stderr, "shadow map unavailable; rendering without cast shadows\n");


    uint32_t skyVao = 0;
    gl::GenVertexArrays(1, &skyVao);

    gl::Enable(gl::DEPTH_TEST);
    gl::DepthFunc(gl::LEQUAL);
    gl::Enable(gl::CULL_FACE);
    gl::CullFace(gl::BACK);
    gl::FrontFace(gl::CCW);

    // A soak test for the simulation: run the clock forward with no renderer
    // and report what the city actually did. Numbers that look plausible in a
    // single screenshot can still be drifting badly over a year.
    if (lifeTestYears > 0) {
        // The same town, its buildings held still, while its people live their lives.
        for (int i = 0; i < 240; ++i) sim.update(*grid, roads, registry, city, 0.25f * CitySimulation::kSecondsPerDay, 1.0f);
        Families& fam = city.families; double day = city.elapsedDays + city.clockOffset; std::unordered_map<int, int> seen; std::unordered_map<uint64_t, float> read;
        std::printf("\nyear people under18 over65 oldest births deaths waiting behind cutoff looking pupils unplaced savings mood\n");
        for (int year = 0; year <= lifeTestYears; ++year) {
            for (int step = 0; step < 288 && year; ++step) {
                Families::Conditions c; c.population = city.population; c.age = city.ages.age; c.tax = city.budget.taxResidential; c.winter = 0.5f - 0.5f * std::sin(float(std::fmod(day / 288.0, 1.0)) * kTwoPi);
                fam.update(day, 1.0f, c, registry); day += 1.0;
                for (const auto& [k, a] : fam.books) if (a.diary[0].what != Moment::None && a.diary[0].day > read[k]) { for (const Account::Note& n : a.diary) if (n.what != Moment::None && n.day > read[k]) ++seen[int(n.what)]; read[k] = a.diary[0].day; }
            }
            if (year % std::max(1, lifeTestYears / 12)) continue;
            int people = 0, young = 0, old = 0, oldest = 0, empty = 0; double mood = 0; int homes = 0;
            for (const BuildingInstance& b : registry.buildings()) for (int k = 0; b.def && k < Families::homesIn(b); ++k) { const Household h = fam.at(registry, b.id, k, day); ++homes; empty += h.members.empty(); mood += h.books.mood; for (const Member& m : h.members) { ++people; young += m.age < 18; old += m.age > 65; oldest = std::max(oldest, m.age); } }
            const auto& t = fam.tally; std::printf("%4d %6d %6d %6d %6d %6d %6d %6d %6d %6d %6d %6d %6d %8.0f %5.0f%s\n", year, people, young, old, oldest, fam.births, fam.deaths, fam.waiting(), t.behind, t.cutOff, t.looking, t.pupils, t.unplaced, t.savings / std::max(1, t.homes), mood / std::max(1, homes), empty ? " EMPTY HOMES" : "");
        }
        std::printf("homes in the books %zu, children at home %zu, graves %zu\n", fam.books.size(), fam.babies.size(), fam.graves.size());
        for (int i = 1; i < int(Moment::Count); ++i) std::printf("%d:%d ", i, seen[i]);
        int shown = 0; for (const auto& [k, a] : fam.books) { if (shown++ >= 5) break; const Household h = fam.at(registry, a.home, a.which, day); std::printf("\n%s, savings %.0f, mood %d\n", h.surname.c_str(), double(a.savings), int(a.mood)); for (const Member& m : h.members) std::printf("   %s %d %s %s, %s, %s hair, %s eyes, tone %.2f\n", m.first.c_str(), m.age, m.woman ? "F" : "M", m.job.c_str(), Families::grade(m.learned), Genes::hairName(m.genes.hair()), Genes::eyeName(m.genes.eyes()), double(m.genes.tone())); for (const Account::Note& n : a.diary) if (n.what != Moment::None) std::printf("   - %s\n", fam.say(n, h).c_str()); }
        return 0;
    }
    if (simTestDays > 0) {
        std::printf("\n day    pop   emp    funds    bal  pwr  wtr  sew  joy  land  poll "
                    "bldgs grown aband  cond\n");
        const float step = 0.25f;                 // game days per iteration
        for (int day = 0; day <= simTestDays; ++day) {
            if (day % 25 == 0) { int old = 0, all = 0; for (const BuildingInstance& b : registry.buildings()) all += b.def && b.def->isGrowable, old += b.def && b.def->isGrowable && b.def->lastAge < city.ages.age; std::printf("  hour %d: %s, %d people, knowledge %.0f (%.1f an hour), landmark %d, %d old buildings of %d, mood %.2f, $%lld, %d an hour\n", day, Ages::name(city.ages.age), city.population, double(city.ages.knowledge), double(city.ages.perHour), int(city.ages.hasLandmark), old, all, double(city.happiness), (long long)city.funds, city.balancePerDay()); }
            if (city.ages.ready(city.population)) { city.ages.advance(); registry.age = city.ages.age; roads.setAge(city.ages.age); std::printf("  hour %d: into the %s\n", day, Ages::name(city.ages.age));
                // A mayor would see to the power first.
                if (city.ages.age == 2) for (const char* id : {"power_coal", "power_substation", "power_coal", "power_substation", "power_coal", "power_substation", "water_tower", "water_tower", "sewage_septic", "sewage_septic", "sewage_treatment", "water_tower", "water_tower", "sewage_treatment", "power_substation"}) { const BuildingDef* d = buildingdb::get(id); Rng rng(uint64_t(registry.liveCount()) + 5); for (int k = 0; k < 20000; ++k) { const Coord at{int(camera.focus().x) + rng.range(-24, 25), int(camera.focus().z) + rng.range(-24, 25)}; if (registry.validate(*d, at, 0) == PlacementResult::Ok) { registry.place(*grid, *d, at, 0, 3); break; } } } }
            { static bool was = false; const Disasters& d = city.disasters; if (d.active() && !was) std::printf("  a %s begins at %d\n", Disasters::name(d.kind), day); was = d.active(); }
            for (int i = 0; i < int(1.0f / step); ++i)
                sim.update(*grid, roads, registry, city, step * CitySimulation::kSecondsPerDay, 1.0f);

            if (day % std::max(1, simTestDays / 20) == 0 || day == simTestDays) {
                // Mean condition of the growables, which is what decides
                // whether the city is quietly rotting.
                float condSum = 0.0f; int condCount = 0;
                for (const BuildingInstance& b : registry.buildings()) {
                    if (!b.def || !b.def->isGrowable) continue;
                    condSum += b.condition; ++condCount;
                }
                const float meanCondition = condCount > 0 ? condSum / float(condCount) : 1.0f;

                std::printf("%4d %6d %5d %8lld %6d %4.0f %4.0f %4.0f %4.0f %5.2f %5.2f "
                            "%5d %5d %5d %5.2f\n",
                            day, city.population, city.employed,
                            (long long)city.funds, city.balancePerDay(),
                            city.powerServed * 100.0f, city.waterServed * 100.0f,
                            city.sewageServed * 100.0f, city.happiness * 100.0f,
                            sim.fields().averageLandValue(*grid),
                            sim.fields().averagePollution(*grid),
                            registry.liveCount(), sim.zones().totalGrown(),
                            sim.zones().totalAbandoned(), meanCondition);
            }
        }
        // Break down what is actually wearing buildings out, since a falling
        // building count says nothing about which service is missing.
        int growables = 0, noRoad = 0, noPower = 0, noWater = 0, noSewage = 0, worn = 0;
        for (const BuildingInstance& b : registry.buildings()) {
            if (!b.def || !b.def->isGrowable) continue;
            ++growables;
            if (!b.hasRoadAccess) ++noRoad;
            if (b.def->powerDemand  > 0.01f && !b.hasPower)  ++noPower;
            if (b.def->waterDemand  > 0.01f && !b.hasWater)  ++noWater;
            if (b.def->sewageOutput > 0.01f && !b.hasSewage) ++noSewage;
            if (b.condition < 0.999f) ++worn;
        }
        std::printf("\ngrowable buildings: %d   no road: %d   no power: %d   "
                    "no water: %d   no sewage: %d   worn: %d\n",
                    growables, noRoad, noPower, noWater, noSewage, worn);
        std::printf("grown over the run: %d   abandoned: %d\n",
                    sim.zones().totalGrown(), sim.zones().totalAbandoned());

        std::printf("budget  : homes %d shops %d works %d sales %d | utilities %d other %d roads %d safety %d health %d schools %d leisure %d\n",
                    city.budget.inResidential, city.budget.inCommercial, city.budget.inIndustrial, city.budget.inSales, city.budget.outUtilities, city.budget.outOther,
                    city.budget.out[int(Department::Roads)], city.budget.out[int(Department::Safety)], city.budget.out[int(Department::Health)],
                    city.budget.out[int(Department::Education)], city.budget.out[int(Department::Leisure)]);
        std::printf("\nshopping: $%d a day wanted, $%d sold\n"
                    "books   : homes %d, commerce %d, industry %d, sales %d | upkeep %d\n"
                    "alerts raised: %zu\n", city.shoppingWanted, city.shoppingDone,
                    city.budget.inResidential, city.budget.inCommercial, city.budget.inIndustrial,
                    city.budget.inSales, city.upkeepPerDay, sim.alerts().size());
        const CityOpinion& mood = sim.opinion();
        std::printf("rating  : %.2f of 5 |", double(mood.stars()));
        for (int t = 0; t < kTopics; ++t)
            std::printf(" %s %.0f%%", opinions::name(Topic(t)), double(mood.score[t] * 100.0f));
        const char* kinds[] = {"crimes", "fires", "ill"};
        std::printf("\ncalls   :");
        for (int k = 0; k < 3; ++k)
            std::printf(" %s %d answered, %d missed.", kinds[k], sim.emergencies().answered(Trouble(k)), sim.emergencies().missed(Trouble(k)));
        std::printf("\n");
        for (const CityAlert& a : sim.alerts())
            std::printf("  day %6.1f  [%d] %s - %s\n", a.atDay, a.severity,
                        a.title.c_str(), a.detail.c_str());
        return 0;
    }

    // Run the clock forward before the first frame, so a screenshot shows a
    // city that has actually been lived in rather than one placed a moment ago.
    if (warmupDays > 0) {
        for (int i = 0; i < warmupDays * 4; ++i)
            sim.update(*grid, roads, registry, city, CitySimulation::kSecondsPerDay * 0.25f, 1.0f);
        registry.refresh(*grid);
        terrainView.markAllDirty();
        terrainView.refresh(*grid);
        std::printf("warmup   : %d days, pop %d, %d buildings, %d grown, %d abandoned\n",
                    warmupDays, city.population, registry.liveCount(),
                    sim.zones().totalGrown(), sim.zones().totalAbandoned());
    }
    if (grownTo >= 0.0f) { sim.sowFarmland(*grid, city, 99); sim.farms().bringOn(grownTo); std::array<int, 40> said{}; for (int z = 2; z < grid->depth(); z += 5) for (int x = 2; x < grid->width(); x += 5) if (sim.farms().isSown({x, z})) { const CropType c = sim.farms().at({x, z}).crop; if (said[size_t(c) % 40]++ < 2) std::printf("field    : %s at %d %d\n", cropdb::get(c).displayName.c_str(), x, z); } sim.farms().refresh(*grid); }
    if (forcedHour >= 0.0f) {
        city.clockOffset += std::fmod(double(forcedHour) - std::fmod(city.elapsedDays + city.clockOffset, 24.0) + 24.0, 24.0);
        sim.update(*grid, roads, registry, city, CitySimulation::kSecondsPerDay * 0.26f, 1.0f);
        city.clockOffset -= 0.26;
    }

    // Name what is standing in a patch of the map. Far quicker than trying
    // to identify an archetype from a screenshot.
    if (inspectX >= 0) {
        std::printf("\nbuildings within %d tiles of (%d,%d):\n", inspectR, inspectX, inspectZ);
        for (const BuildingInstance& b : registry.buildings()) {
            if (!b.def) continue;
            const int dx = b.origin.x - inspectX;
            const int dz = b.origin.z - inspectZ;
            if (dx * dx + dz * dz > inspectR * inspectR) continue;
            std::printf("  %-18s at (%3d,%3d) %dx%d rot %d%s, %d staff, %d living there\n", b.def->id.c_str(),
                        b.origin.x, b.origin.z, b.sizeX(), b.sizeZ(), b.rotation, b.hasPower ? "" : ", no power", b.staffedJobs, b.occupants);
        }
        return 0;
    }

    // Someone seen coming out of a shop stands for a couple of dozen shoppers.
    agents.onPurchase = [&](int32_t id, const Vec3&) {
        for (BuildingInstance& b : registry.mutableBuildings()) {
            if (b.id != id || !b.def) continue;
            const int people = std::max(1, city.population / std::max(1, agents.pedestrianCount()));
            sim.recordPurchase(b, people, people * 6);
            break;
        }
    };

    agents.setEmergencies(&sim.emergencies());
    for (const Trouble kind : forcedTrouble) {
        // The nearest building to the camera that something can happen to.
        const BuildingInstance* best = nullptr;
        float nearest = 1.0e9f;
        for (const BuildingInstance& b : registry.buildings()) {
            if (!b.def || b.occupants + b.staffedJobs <= 0 || b.onFire) continue;
            bool busy = false;
            for (const Incident& i : sim.emergencies().incidents()) busy = busy || i.building == b.id;
            const float d = (b.worldCentre - camera.focus()).length();
            if (!busy && d < nearest) { nearest = d; best = &b; }
        }
        if (best && sim.emergencies().begin(kind, registry, best->id))
            std::printf("incident : %s at %d %d\n", best->def->id.c_str(), int(best->worldCentre.x), int(best->worldCentre.z));
    }


    auto trafficPlan = [&] {
        TrafficPlan p;
        p.people = city.population; p.age = city.ages.age;
        int schools = 0;
        for (const BuildingInstance& b : registry.buildings()) {
            if (!b.def) continue;
            schools  += b.def->service == ServiceKind::Education;
            p.police |= b.def->service == ServiceKind::Police;
            if (b.def->service == ServiceKind::Police || b.def->service == ServiceKind::Fire || b.def->service == ServiceKind::Health || b.def->archetype == BuildingArchetype::BusDepot) for (int z = -1; z <= b.sizeZ(); ++z) for (int x = -1; x <= b.sizeX(); ++x) p.keepClear.push_back({int(std::floor(b.worldCentre.x - float(b.sizeX()) * 0.5f + 0.01f)) + x, int(std::floor(b.worldCentre.z - float(b.sizeZ()) * 0.5f + 0.01f)) + z});
        }
        p.farms = sim.zoneTiles(ZoneType::Farmland) > 0;
        p.cityBuses = city.population > 60 ? city.budget.cityBuses : 0;
        p.schoolBuses = schools > 0 ? city.budget.schoolBuses : 0;
        p.schoolRun = city.schoolRun();
        p.lines = &city.lines; p.districts = &city.districts;
        return p;
    };
    if (settleSeconds > 0.0f) {
        agents.setPlaces(registry, city.matches, city.music, city.hour);
        agents.follow(*grid, roads, trafficPlan());
        agents.setHomes(registry, city.families, city.elapsedDays + city.clockOffset);
        movers.follow(*grid, roads, registry);
        boats.follow(*grid, registry); street.follow(*grid, roads, city.districts, city.lines, city.population);
        farms.follow(*grid, registry);
        double peopleMs = 0, bumps = 0, jams = 0, strays = 0, over = 0; float slide = 0.0f; int overlaps = 0, stuck = 0, frames = 0, clashes = 0, drawn = 0, outOn = 0;
        for (float t = 0.0f; t < settleSeconds; t += 0.05f) {
            if (callsEvery > 0.0f && int(t / callsEvery) != int((t + 0.05f) / callsEvery)) { const int k = int(t / callsEvery); for (int tries = 0; tries < 40; ++tries) { const size_t at = size_t(k * 7919 + tries * 104729) % registry.buildings().size(); if (registry.buildings()[at].def && registry.buildings()[at].occupants + registry.buildings()[at].staffedJobs > 0 && sim.emergencies().begin(Trouble(k % 3), registry, int32_t(at))) break; } }
            sim.update(*grid, roads, registry, city, 0.05f, 1.0f);
            movers.update(*grid, roads, registry, sim.emergencies(), 0.05f);
            boats.update(*grid, 0.05f, 0.5f);
            agents.setViewer(camera.eye()); agents.setView(camera.viewProjection());
            agents.setDay(city.hour, weather.state().precipitation > 0.25f, city.disasters.active() && city.disasters.kind != Calamity::Wildfire);
            { const auto from = std::chrono::steady_clock::now(); agents.update(*grid, roads, 0.05f); peopleMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count(); }
            if (city.ages.age >= 3) street.update(roads, agents.traffic(), camera.eye(), 0.05f);
            if (int(t) != int(t + 0.05f)) agents.traffic().report(roads);
            slide = std::max(slide, agents.traffic().worstSlide()); bumps += agents.overlapping(); jams += agents.jammed(); strays += agents.strays(); over += agents.crossing();
            clashes += agents.traffic().crewClashes(); drawn += agents.traffic().drawnIn(); outOn += int(sim.emergencies().responders().size()); overlaps += agents.traffic().overlapping(); stuck += agents.traffic().standing(); ++frames;
        }
        // The busiest bit of pavement, for pointing a test camera at.
        Vec3 busiest{}; int most = 0;
        for (int i = 0; i < agents.personCount(); ++i) {
            const AgentManager::Person p = agents.person(i);
            if (!p.valid) continue;
            int near = 0;
            for (int k = 0; k < agents.personCount(); ++k) near += agents.person(k).valid && (agents.person(k).at - p.at).length() < 1.6f;
            if (near > most) { most = near; busiest = p.at; }
        }
        static const char* kBoats[] = {"rowing", "sailing", "narrowboat", "motorboat", "trawler", "ferry", "container", "destroyer", "submarine"};
        std::printf("transport: %d boats, %d aground:", boats.count(), boats.aground(*grid));
        for (const Boats::Sighting& b : boats.sightings()) std::printf(" %s %.0f,%.0f", kBoats[int(b.kind)], double(b.at.x), double(b.at.z));
        std::printf("\n");
        std::printf("transport: %d jets, %d tractors, serving %d %d %d, travel %d an hour\n", movers.jets(), farms.tractors(), city.forces.serving[0], city.forces.serving[1], city.forces.serving[2], city.travel.perHour);
        std::printf("transport: people and traffic take %.1f ms a frame, %d corners, %d of them traffic\n", peopleMs / std::max(1, frames), agents.corners(), agents.trafficCorners());
        std::printf("transport: %.2f pairs of people overlapping and %.2f people stuck at a time, %.2f straying into the road, %.1f crossing it\n", bumps / std::max(1, frames), jams / std::max(1, frames), strays / std::max(1, frames), over / std::max(1, frames));
        std::printf("transport: busiest pavement %.1f %.1f, %d people\n", double(busiest.x), double(busiest.z), most);
        { static const char* kWants[] = {"home", "work", "school", "food", "shops", "park", "rides", "match", "concert", "quiet", "stroll"}; const auto n = agents.census(); std::printf("transport: minds"); for (size_t i = 0; i < n.size(); ++i) std::printf(" %s %d", kWants[i], n[i]); std::printf(", inside %d, chats %d, lorries where banned %d, bikes %d, bus stops %d\n", agents.shoppersInside(), agents.chats(), agents.traffic().lorriesWhereBanned(), int(street.riders().size()), street.stops()); }
        registry.refresh(*grid);
        std::printf("transport: %d trains, %d stations, %d runways, %d helicopters\n", movers.trains().count(), movers.trains().stations(), movers.runways(), movers.helicopters());
        sites.update(*grid, registry, city.ages.age, city.hour, camera.eye(), 0.05f);
        std::printf("sites    : %d buildings going up, %d builders about, slowest to draw %.1f ms, %d people\n", sites.sites(), sites.workers(), double(sites.slowest()), city.population);
        std::printf("traffic  : %d vehicles, worst slide %.0f degrees, %.2f overlaps and %.1f stuck at a time\n",
                    agents.vehicleCount(), double(slide), double(overlaps) / std::max(1, frames), double(stuck) / std::max(1, frames));
        if (outOn > 0) std::printf("sirens   : %.1f crews out, touching another vehicle %.2f%% of the time, forced through %d times, %.1f drivers drawn in, %d calls answered and %d missed\n", double(outOn) / std::max(1, frames), 100.0 * double(clashes) / double(outOn), agents.traffic().crewsForced(), double(drawn) / std::max(1, frames),
                                   sim.emergencies().answered(Trouble::Crime) + sim.emergencies().answered(Trouble::Fire) + sim.emergencies().answered(Trouble::Medical), sim.emergencies().missed(Trouble::Crime) + sim.emergencies().missed(Trouble::Fire) + sim.emergencies().missed(Trouble::Medical));
    }

    // --- opening cities ---
    MainMenu menu;
    CameraPose pose;
    bool inMenu = showMenu, cityBehind = false;     // a real city is waiting behind the menu
    bool worthSaving = !showMenu && (startNew || !loadPath.empty());
    double shopsAt = -1.0, lightsAt = -1.0e9, lastSaved = 0.0;
    auto parts = [&] {
        pose = {camera.focus(), camera.distance(), camera.yaw(), camera.pitch()};
        return savegame::Parts{grid, roads, registry, sim, city, weather, pose};
    };
    // Whatever kind of city just arrived, everything that draws it or lives in
    // it has to be told.
    auto dressFor = [&] { citizenmesh::setAge(city.ages.age); roads.setAge(city.ages.age); registry.age = city.ages.age; region::here = region::Place(city.region); roads.markAllDirty(); menu.setRegion(city.region); };
    menu.setRegion(startRegion);
    auto settleIn = [&] {
        dressFor();
        registry.refresh(*grid);
        roads.refresh(*grid);
        sim.farms().refresh(*grid);
        terrainView.build(*grid);
        agents.initialise(*grid, roads, grid->seed() ^ 0x4A9E);
        agents.follow(*grid, roads, trafficPlan());
        boats.initialise(grid->seed() ^ 0x0A7B); street.initialise(*grid, grid->seed() ^ 0x51B3);
        boats.follow(*grid, registry); street.follow(*grid, roads, city.districts, city.lines, city.population);
        farms.initialise(grid->seed() ^ 0x77);
        farms.follow(*grid, registry);
        movers.initialise(grid->seed() ^ 0x3F1D);
        movers.follow(*grid, roads, registry);
        placement.setTool(nullptr);
        hud.reset();
        shopsAt = -1.0; lightsAt = -1.0e9;
        lastSaved = platform->now();
        inMenu = false; cityBehind = true;
        platform->setWindowTitle("Cityscape: " + city.name);
    };
    auto openLoaded = [&](const std::string& path) {
        std::string why;
        savegame::Parts to = parts();
        if (!savegame::read(path, to, why)) { menu.fail(why); return false; }
        camera.setFocus(pose.focus); camera.setDistance(pose.distance);
        camera.setYaw(pose.yaw); camera.setPitch(pose.pitch);
        settleIn();
        worthSaving = true;
        return true;
    };
    auto openNew = [&](const TerrainSettings& settings, const std::string& name, int64_t funds, int age, int country) {
        terrainSettings = settings;
        GenerationReport made;
        grid = terrain::generate(settings, &made);
        roads.initialise(*grid);
        registry.initialise(*grid, roads);
        sim.initialise(*grid, roads, settings.seed ^ 0x51A7);
        city = CityState{};
        city.name = name;
        city.region = uint8_t(country); region::here = region::Place(country); hud.settings().region = country; hud.settings().save(kSettingsFile);
        city.funds = funds; city.ages.age = age; city.level = std::array<int, 5>{1, 2, 3, 5, 8}[size_t(age)];
        weather = WeatherSystem(uint32_t(settings.seed) ^ 0x5A17u);
        const Coord at = made.startingSite;
        camera.setFocus({float(at.x) + 0.5f, grid->sampleHeight(float(at.x) + 0.5f, float(at.z) + 0.5f), float(at.z) + 0.5f});
        camera.setDistance(34.0f); camera.setPitch(38.0f); camera.setYaw(35.0f);
        settleIn();
        worthSaving = true;
    };
    auto save = [&](bool automatic) {
        std::string why;
        const bool ok = savegame::write(savegame::pathFor(city.name, automatic), parts(), automatic, why);
        if (ok) lastSaved = platform->now();
        hud.notify(ok ? (automatic ? "Autosaved" : city.name + " saved") : "Could not save. " + why, platform->now());
        return ok;
    };
    if (!loadPath.empty() && !openLoaded(loadPath)) { std::fprintf(stderr, "could not load %s\n", loadPath.c_str()); return 4; }
    if (!saveTest.empty()) {
        // Save, load into the same objects, save again: byte for byte the same
        // apart from the time stamp, or something was left out.
        std::string why;
        const std::string a = saveTest + ".a", b = saveTest + ".b";
        if (!forcedDisaster.empty()) { city.disasters.begin(Calamity::Tornado, *grid, registry, true); for (float t = 0; t < 52.0f; t += 0.05f) sim.update(*grid, roads, registry, city, 0.05f, 1.0f); for (int z = 0, k = 0; z < grid->depth(); ++z) for (int x = 0; x < grid->width(); ++x) if (roads.isJunction({x, z})) roads.setControl({x, z}, {RoadNetwork::Junction(k % 4), k % 3, (k / 3) % 3}), ++k; }
        const size_t lostBefore = city.disasters.lost.size(), tornBefore = city.disasters.torn.size(); int marked = 0; for (int z = 0; z < grid->depth(); ++z) for (int x = 0; x < grid->width(); ++x) marked += int(roads.controlAt({x, z}).kind);
        const auto familiesMark = [&] {
            const Families& f = city.families; std::string all; double sum = 0; std::hash<std::string> h;
            for (const auto& [k, v] : f.books) { std::string one = std::to_string(k); for (const float x : {v.savings, v.due, v.from, v.idle[0], v.idle[1], v.diary[0].day}) one += "," + std::to_string(x); for (const int x : {int(v.turn), int(v.gone), int(v.work[0]), int(v.work[1]), int(v.school), int(v.off), int(v.mood), v.behind(), int(v.founded), int(v.founder.copy[0][0]), int(v.diary[5].what)}) one += "," + std::to_string(x); sum += double(h(one) % 1000003u); }
            for (const auto& b : f.babies) all += std::to_string(b.day) + "," + std::to_string(b.learned) + "," + std::to_string(b.genes.copy[1][1]) + "," + std::to_string(b.genes.male) + ";"; for (const auto& g : f.graves) all += g.name + std::to_string(g.place) + std::to_string(g.age) + ";";
            return std::make_pair(sum, h(all));
        };
        const auto familyMark = familiesMark();
        const int people = city.population, live = registry.liveCount();
        const int64_t money = city.funds;
        if (!savegame::write(a, parts(), false, why) || !openLoaded(a) || !savegame::write(b, parts(), false, why)) {
            std::printf("save test: FAILED %s\n", why.c_str());
            return 5;
        }
        std::printf("save test: families %s\n", familyMark == familiesMark() ? "the same" : "DIFFERENT");
        std::printf("save test: people %d/%d, buildings %d/%d, money %lld/%lld\n", people, city.population, live,
                    registry.liveCount(), (long long)money, (long long)city.funds);
        int still = 0; for (int z = 0; z < grid->depth(); ++z) for (int x = 0; x < grid->width(); ++x) still += int(roads.controlAt({x, z}).kind);
        std::printf("save test: to rebuild %zu/%zu, roads %zu/%zu, junctions %d/%d\n", lostBefore, city.disasters.lost.size(), tornBefore, city.disasters.torn.size(), marked, still);
        for (int i = 0; i < 48 * 4; ++i) sim.update(*grid, roads, registry, city, CitySimulation::kSecondsPerDay * 0.25f, 1.0f);
        std::printf("save test: two days on, people %d, buildings %d, money %lld\n", city.population, registry.liveCount(), (long long)city.funds);
        return 0;
    }
    if (inMenu) menu.open(forcedMenu == "new" ? MainMenu::Screen::NewCity : forcedMenu == "load" ? MainMenu::Screen::Load
                          : forcedMenu == "settings" ? MainMenu::Screen::Settings : MainMenu::Screen::Title, false);
    MainMenu::Action pending = MainMenu::Action::None;     // done a frame late, so "one moment" is seen first

    InputState device;
    Player player; std::vector<std::pair<float, std::string>> playKeys = playScript; InputState lastPlay;
    double previous = platform->now();
    float gameSpeed = 1.0f;
    struct Left { int births = 0, deaths = 0, weddings = 0, people = 0; int64_t funds = 0; double when = 0, clock = 0; } left;
    double passUntil = 1e18, firstFrame = -1.0; bool wasAbsent = false; int wantPass = 0, babiesTold = 0; double owedTime = 0;
    bool wantPhoto = false, sayDisaster = false;
    std::function<void(int)> meet;

    hud.setLayer(CityLayer(std::clamp(forcedLayer, 0, int(CityLayer::Count) - 1)));
    if (shotPath.empty() && filmPath.empty()) platform->startAudio(&Sound::callback, &sound);
    if (forcedFlight > SpaceProgram::kIdle) city.space.flight = forcedFlight;
    // --- following somebody, riding something, taking a picture, filming ---
    struct Follow { enum { None, Person, Vehicle, Bike } kind = None; uint32_t id = 0; float heading = 0, lost = 0; bool turned = false; } follow;
    int rideKind = -1; int32_t rideAt = -1; int* playerClick = nullptr;
    Hud::Photo photo;
    if (forcedPhoto) { photo.on = true; photo.hour = city.hour; }
    WeatherSystem skyBefore = weather; float hourBefore = 12.0f, speedBefore = 1.0f; int skyShown = 0; uint32_t picture = 0;
    auto endPhoto = [&] { city.hour = hourBefore; gameSpeed = speedBefore; if (skyShown != 0) weather = skyBefore; skyShown = 0; camera.setLens(42.0f); };
    auto letGo = [&] { if (follow.kind != Follow::None && camera.distance() < 12.0f) camera.setDistance(14.0f); follow = {}; if (rideKind >= 0) { rideKind = -1; camera.stepOff(); } };
    if (filmFollow == "bus" || filmFollow == "car" || filmFollow == "lorry") for (const auto& v : agents.traffic().sightings()) if ((filmFollow == "bus") == (v.line >= 0) && (filmFollow != "lorry" || v.kind == VehicleKind::TractorUnit)) { follow.kind = Follow::Vehicle; follow.id = v.id; break; }
    if (filmFollow == "bike" && !street.riders().empty()) { follow.kind = Follow::Bike; follow.id = street.riders()[0].id; }
    if (filmFollow == "person") for (int i = 0; i < agents.personCount(); ++i) if (agents.person(i).valid) { follow.kind = Follow::Person; follow.id = agents.person(i).seed; break; }
    if (follow.kind != Follow::None) camera.setDistance(follow.kind == Follow::Bike || follow.kind == Follow::Person ? 3.0f : 5.0f);
    rides.skip(rideClock);
    if (!forcedDisaster.empty()) {
        static const char* kNames[] = {"tornado", "earthquake", "flood", "meteor", "lightning", "wildfire"};
        for (int k = 0; k < kCalamities; ++k) if (forcedDisaster == kNames[k]) {
            for (int tries = 0; tries < 9 && !city.disasters.active(); ++tries) city.disasters.begin(Calamity(k), *grid, registry, true);
            for (float t = 0; t < disasterTime; t += 0.05f) sim.update(*grid, roads, registry, city, 0.05f, 1.0f);
            const Disasters& d = city.disasters; std::printf("disaster : %s at %.0f %.0f, t %.1f, %d lost, %d damaged, %d hurt, %zu roads, surge %.2f, %zu low tiles, %zu bolts, %zu blazes\n", kNames[k], double(d.at.x), double(d.at.z), double(d.t), d.destroyed, d.damaged, d.hurt, d.torn.size(), double(d.surge), d.low.size(), d.bolts.size(), d.blazes.size());
            if (disasterRebuild) { const int64_t had = city.funds; const int cost = city.disasters.rebuildCost(), back = city.disasters.rebuild(*grid, roads, registry, city.funds); std::printf("rebuilt  : %d stand again, cost %d, paid %lld, %zu buildings and %zu roads left\n", back, cost, (long long)(had - city.funds), city.disasters.lost.size(), city.disasters.torn.size()); }
            city.disasters.landChanged = true; if (disasterLook) camera.setFocus(d.at);
        }
    }
    if (filmRide >= 0) for (const BuildingInstance& b : registry.buildings()) if (Funfair::holds(b) && (rideKind < 0)) { rideKind = filmRide; rideAt = b.id; }
    std::FILE *filmPictures = nullptr, *filmSound = nullptr;
    std::vector<uint8_t> filmFrame; std::vector<float> filmAudio; int filmed = 0; double filmHeard = 0.0;
    if (!filmPath.empty()) { filmPictures = std::fopen((filmPath + ".rgb").c_str(), "wb"); filmSound = std::fopen((filmPath + ".f32").c_str(), "wb"); if (!filmPictures || !filmSound) return 6; gameSpeed = filmSpeed; }
    // A film is drawn to a buffer of exactly the size asked for, whatever fits on the screen.
    uint32_t filmBuffer = 0; const int filmW = cfg.width, filmH = cfg.height;
    if (filmPictures) {
        uint32_t colour = 0, depth = 0; gl::GenTextures(1, &colour); gl::BindTexture(gl::TEXTURE_2D, colour); gl::TexImage2D(gl::TEXTURE_2D, 0, gl::RGBA8, filmW, filmH, 0, gl::RGBA, gl::UNSIGNED_BYTE, nullptr); gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MIN_FILTER, gl::LINEAR); gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MAG_FILTER, gl::LINEAR);
        gl::GenRenderbuffers(1, &depth); gl::BindRenderbuffer(gl::RENDERBUFFER, depth); gl::RenderbufferStorage(gl::RENDERBUFFER, gl::DEPTH_COMPONENT24, filmW, filmH);
        gl::GenFramebuffers(1, &filmBuffer); gl::BindFramebuffer(gl::FRAMEBUFFER, filmBuffer); gl::FramebufferTexture2D(gl::FRAMEBUFFER, gl::COLOR_ATTACHMENT0, gl::TEXTURE_2D, colour, 0); gl::FramebufferRenderbuffer(gl::FRAMEBUFFER, gl::DEPTH_ATTACHMENT, gl::RENDERBUFFER, depth);
        if (gl::CheckFramebufferStatus(gl::FRAMEBUFFER) == gl::FRAMEBUFFER_COMPLETE) gl::screenTarget = gl::windowTarget = filmBuffer; else { gl::BindFramebuffer(gl::FRAMEBUFFER, 0); filmBuffer = 0; }
    }
    Movie tape; std::vector<uint8_t> tapeFrame; int tapeW = 0, tapeH = 0; double tapeFrom = 0.0; std::string tapePath; std::future<std::string> squeezing;
    int framesDrawn = 0;
    const auto world = [&] { return Player::World{*grid, roads, registry, city, agents}; };
    Indoors room; OffWorld away; const auto fly = [&](int to) { hud.openWindow(Hud::Window::None); placement.setTool(nullptr); hud.closeCategory(); hud.setLayer(CityLayer::Normal); if (gameSpeed != 1.0f) gameSpeed = 1.0f; if (player.on()) player.leave(); away.begin(OffWorld::World(to), city.ages, city.life.seed); };
    const auto stepIn = [&](const Vec3& where, uint32_t as) { hud.openWindow(Hud::Window::None); placement.setTool(nullptr); hud.closeCategory(); hud.setLayer(CityLayer::Normal); if (gameSpeed != 1.0f) gameSpeed = 1.0f; player.enter(world(), where, as); };
    if (const BuildingDef* d = stand.empty() ? nullptr : buildingdb::get(stand)) {
        const Coord at{standAt[0], standAt[1]}; for (int z = 0; z < d->sizeZ; ++z) for (int x = 0; x < d->sizeX; ++x) registry.demolish(*grid, {at.x + x, at.z + z});
        if (const int32_t id = registry.place(*grid, *d, at, standAt[2], 4100); id >= 0) for (BuildingInstance& b : registry.mutableBuildings()) if (b.def == d && b.origin == at) { b.buildProgress = 1.0f; b.staffedJobs = d->jobs; b.occupants = d->residents; b.hasPower = true; }
        registry.refresh(*grid);
    }
    // The open city moves country: repaint every street, and swap every vehicle, parked ones too.
    const auto moveTo = [&](int country) {
        hud.settings().region = country; hud.settings().save(kSettingsFile); city.region = uint8_t(country);
        dressFor(); roads.refresh(*grid); for (int z = 0; z < grid->depth(); z += 4) for (int x = 0; x < grid->width(); x += 4) registry.markDirty({x, z}); registry.refresh(*grid);
        agents.initialise(*grid, roads, grid->seed() ^ 0x4A9E); agents.follow(*grid, roads, trafficPlan()); street.follow(*grid, roads, city.districts, city.lines, city.population); lightsAt = -1.0e9;
    };
    if (switchTo >= 0) moveTo(switchTo);
    if (!siteOf.empty()) {                                    // for pictures: the nearest of these goes back to being built
        BuildingInstance* best = nullptr; float near = 1e9f; for (BuildingInstance& b : registry.mutableBuildings()) if (b.def && (b.def->id == siteOf || siteOf == "any")) { const float d = std::hypot(b.worldCentre.x - camera.focus().x, b.worldCentre.z - camera.focus().z); if (d < near) { near = d; best = &b; } }
        if (best) { best->buildProgress = siteAt; best->occupants = 0; best->staffedJobs = construction::crew(*best); registry.markDirty(best->origin); registry.refresh(*grid); camera.setFocus({best->worldCentre.x, best->worldCentre.y, best->worldCentre.z}); std::printf("site     : %s at %.1f %.1f, %s\n", best->def->id.c_str(), double(best->worldCentre.x), double(best->worldCentre.z), construction::stage(siteAt)); }
    }
    if (listBuildings) for (const BuildingInstance& b : registry.buildings()) if (b.def) std::printf("building : %s %.1f %.1f rotation %d\n", b.def->id.c_str(), double(b.worldCentre.x), double(b.worldCentre.z), int(b.rotation));
    if (playAs == "moon" || playAs == "mars") {
        fly(playAs == "moon" ? 1 : 2); if (playNear == "walk" || playNear == "base") away.settle(city.ages, OffWorld::Phase::Walk, playNear == "base"); if (playNear == "land") away.settle(city.ages, OffWorld::Phase::Descent, false); if (playNear == "rover") away.settle(city.ages, OffWorld::Phase::Rover, true);
    } else if (!playAs.empty()) {
        // For tests: a town without one of these gets one.
        if (const BuildingDef* need = buildingdb::get(playNear)) {
            bool has = false; for (const BuildingInstance& b : registry.buildings()) has = has || (b.def && b.def == need);
            for (int z = 4; z < grid->depth() - 16 && !has; ++z) for (int x = 4; x < grid->width() - 16 && !has; ++x) if (registry.validate(*need, {x, z}, 0) == PlacementResult::Ok) { registry.place(*grid, *need, {x, z}, 0, 7); has = true; }
            registry.mutableBuildings().back().buildProgress = std::max(registry.buildings().back().buildProgress, 1.0f); registry.refresh(*grid); terrainView.markAllDirty(); terrainView.refresh(*grid);
        }
        stepIn(camera.focus(), 0); if (!playNear.empty() && !player.goTo(world(), playNear)) std::printf("play     : no %s\n", playNear.c_str());
        static const char* crafts[] = {"car", "heli", "light", "airliner", "jet"}; static const char* games[] = {"penalties", "ice", "hoops", "fieldgoals", "batting", "golf", "rally", "range", "minigolf"}; bool ok = playAs == "walk";
        if (playAs == "shop") for (const BuildingInstance& b : registry.buildings()) if ((b.isShop() || b.def->id == playNear) && b.def->id != "travel_agent" && b.def->id != "market" && !ok && (playNear.empty() || b.def->id == playNear)) { player.goTo(world(), b.def->id); room.begin(b, city.life, agents, city.hour, false, shopKind); for (int i = 0; i < 3; ++i) room.update({}, city.life, 0.02f); if (roomFloor >= 0) room.visitStorey(roomFloor, roomMine, city.life); if (shopAt) room.stand(shopX, shopZ, shopYaw); for (int what : roomDo) { if (what < 0) { for (int i = 0; i < -what; ++i) { Player::Controls c; room.update(c, city.life, 0.1f); } } else room.doing(what, city.life); } (void)room.takeCues(); if (hurt > 0) city.life.health = hurt; ok = true;
            if (shopTest && room.kind() > Indoors::Kind::Hospital) room.trial(city.life); else if (shopTest) for (int k = 0; k < 4; ++k) { if (k && room.kind() >= Indoors::Kind::Hospital) break; room.begin(b, city.life, agents, 13.0f, false, k); room.stand(-2.2f, 3.4f, 0.0f); int bad = 0, worst = 0; const int frames = 30 * 600; for (int f = 0; f < frames; ++f) { Player::Controls c; c.ahead = (f / 60) % 3 ? 1.0f : 0.0f; c.turn = float((f * 7919) % 11 - 5) * 1.6f; room.update(c, city.life, 1.0f / 30.0f); (void)room.takeCues(); const int n = room.tangled(); bad += n; worst = std::max(worst, n); } std::printf("shop test: %s kind %d, %d customers, %d served in ten minutes, %d gave up on a path, tangled %.3f on average, %d at worst, %d shelves out of reach\n", b.def->id.c_str(), k, room.customers(), room.served(), room.gaveUp(), double(bad) / frames, worst, room.cutOff()); std::fflush(stdout); } }
        for (int i = 1; i < 5; ++i) if (playAs == crafts[i]) ok = player.fly(world(), Player::Craft(i));
        for (int i = 0; i < 9; ++i) if (playAs == games[i]) ok = player.play(world(), Player::Game(i));
        if (playAs == "police" || playAs == "fire" || playAs == "ambulance") { player.drive(world(), playAs == "police" ? VehicleKind::PoliceCar : playAs == "fire" ? VehicleKind::FireEngine : VehicleKind::Ambulance, 0); ok = true; } if (playAs == "car") { player.drive(world(), VehicleKind::Sports, 1); ok = true; } if (playAs == "work") ok = player.work(world());
        std::printf("play     : %s %s at %.1f %.1f %.1f\n", playAs.c_str(), ok ? "started" : "FAILED", double(player.at().x), double(player.at().y), double(player.at().z));
    }
    bool mouseHeld = false; double playFrom = -1.0;
    while (platform->pumpEvents(device)) {
        bend::on = !(!inMenu && (room.on() || away.on()));
        const auto began = std::chrono::steady_clock::now(); auto lapped = began;
        const auto lap = [&](const char* what) {
            if (!pace) return;
            const auto t = std::chrono::steady_clock::now(); const double ms = std::chrono::duration<double, std::milli>(t - lapped).count(); lapped = t; if (work.size() < 20) return;
            if (ms > 12.0) std::printf("pace     : %s took %.0f ms on frame %d\n", what, ms, int(work.size()));
            for (auto& l : laps) if (l.first == what) { l.second += ms; return; }
            laps.push_back({what, ms});
        };
        if (filmPictures) { device = InputState{}; }     // nobody at the keyboard may spoil the shot
        InputState input = device; InputState keys = device;
        // A picture was asked for: let things settle for a few frames, then stop.
        if (!shotPath.empty() && ++framesDrawn > 20) break;
        const double current = filmPictures ? double(filmed) / double(filmRate) : platform->now();
        const float dt = filmPictures ? 1.0f / float(filmRate) : float(current - previous);
        previous = current;

        // Down in the city yourself, the keys are yours and not the mayor's.
        const bool was = away.on(); if (inMenu && !cityBehind && was) { away.end(); camera.stepOff(); } if (room.on() && ((inMenu && !cityBehind) || !player.on())) room.end();
        if (inMenu && player.on() && !cityBehind) { player.leave(); camera.stepOff(); }
        const bool playing = (player.on() || away.on()) && !inMenu; int answered = -1;
        if (playing) {
            input = InputState{}; input.mouseX = keys.mouseX; input.mouseY = keys.mouseY;
            for (Key k : {Key::LeftCtrl, Key::RightCtrl}) input.keyDown[size_t(k)] = keys.down(k);
            if (keys.ctrl()) input.keyPressed[size_t(Key::S)] = keys.pressed(Key::S);
        }
        if (const bool want = playing && (away.on() || (!player.choosing() && !room.choosing())) && shotPath.empty() && !filmPictures; want != mouseHeld) { mouseHeld = want; platform->setRelativeMouse(want); }
        if (sayDisaster) { sayDisaster = false; sim.announce(city, city.disasters.title, city.disasters.detail, city.disasters.severity, city.disasters.at); }
        sim.setWeatherLight(0.35f + 0.65f * weather.sunFactor());
        // Somebody using another window: wait, carry on, or let the years go by.
        const bool elsewhereNow = awayFor > 0.0f ? current - firstFrame < double(awayFor) : !platform->focused(); if (firstFrame < 0.0) firstFrame = current;
        const bool hiddenNow = awayFor > 0.0f ? elsewhereNow : platform->hidden(), settled = !inMenu && shotPath.empty() == (awayFor <= 0.0f) && !filmPictures;
        const int habit = hud.settings().background; const bool absent = settled && elsewhereNow && !hud.absence.passing && gameSpeed > 0.0f && !player.on() && !away.on();
        const auto remember = [&] { left = {city.families.births, city.families.deaths, city.families.weddings, city.population, city.funds, city.elapsedDays, current}; hud.absence = {}; babiesTold = 0; };
        const auto report = [&] { Hud::Absence& a = hud.absence; a.passing = false; a.months = int((city.elapsedDays - left.when) / 24.0 + 0.5); a.births = city.families.births - left.births; a.deaths = city.families.deaths - left.deaths; a.weddings = city.families.weddings - left.weddings; a.people = city.population - left.people; a.money = city.funds - left.funds; hud.openWindow(Hud::Window::Return); };
        const auto quick = [&](double units, double most) {
            // Nothing is drawn of this, so it goes as fast as the machine can work it out.
            const auto from = std::chrono::steady_clock::now(); const double stop = std::min(passUntil, city.elapsedDays + units); const int often = city.disasters.often; city.disasters.often = 0; const size_t told = sim.alerts().size();
            while (city.elapsedDays < stop - 1e-6 && std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count() < most) {
                sim.update(*grid, roads, registry, city, 0.5f * CitySimulation::kSecondsPerDay, 1.0f);
                // Two babies are enough to mention: the rest are in the count.
                const bool birth = city.families.news.rfind("Baby", 0) == 0; if (birth && ++babiesTold > 2) continue;
                if (!city.families.news.empty() && hud.absence.news.size() < 400) hud.absence.news.push_back(city.families.news + ". " + city.families.detail);
            }
            city.disasters.often = often; (void)told;
        };
        if (absent && !wasAbsent) { remember(); passUntil = 1e18; }
        if (!absent && wasAbsent && !elsewhereNow && city.elapsedDays - left.when > 20.0) report();
        wasAbsent = absent;
        if (wantPass) { passAtStart = wantPass; wantPass = 0; }
        if (passAtStart > 0 && !inMenu) { remember(); hud.absence.passing = true; passUntil = city.elapsedDays + 288.0 * passAtStart; hud.openWindow(Hud::Window::Time); passAtStart = 0; }
        if (hud.absence.passing || (elsewhereNow && awayFor > 0.0f)) framesDrawn = 0;
        if (hud.absence.passing) {
            quick(1e9, 0.11); hud.absence.done = float((city.elapsedDays - left.when) / std::max(1.0, passUntil - left.when));
            if (city.elapsedDays >= passUntil - 1e-3) report();
        } else if (absent && habit == 2) { owedTime = std::min(owedTime + double(std::min(dt, 0.5f)) * 7.2, 6.0); if (owedTime >= 0.5) { const double was = city.elapsedDays; quick(std::floor(owedTime * 2.0) * 0.5, 0.08); owedTime -= city.elapsedDays - was; } }
        else if (!(absent && habit == 0)) sim.update(*grid, roads, registry, city, std::min(dt, 0.1f), inMenu && cityBehind ? 0.0f : gameSpeed);
        if (elsewhereNow && settled) {
            if (worthSaving && current - lastSaved > 240.0 && awayFor <= 0.0f) save(true);
            // Nobody is watching, so leave the machine to whatever they are doing.
            if (habit == 2 || habit == 0) std::this_thread::sleep_for(std::chrono::milliseconds(hiddenNow ? 40 : 60)); else if (!hiddenNow) std::this_thread::sleep_for(std::chrono::milliseconds(30));
            if (hiddenNow) { if (habit == 1) { std::this_thread::sleep_for(std::chrono::milliseconds(30)); } sound.quiet(true); if (awayFor > 0.0f) platform->present(); continue; }
        }
        sound.quiet(false);

        if (pending != MainMenu::Action::None) {
            const MainMenu::Action act = pending;
            pending = MainMenu::Action::None;
            if (act == MainMenu::Action::NewCity) openNew(menu.terrain(), menu.cityName(), menu.startingFunds(), menu.startingAge(), menu.region());
            if (act == MainMenu::Action::LoadCity && !openLoaded(menu.savePath())) {
                const std::string why = "That city would not load. It may be damaged.";
                menu.open(MainMenu::Screen::Load, cityBehind);
                menu.fail(why);
            }
        }
        // Every few minutes, and never while something is half drawn.
        if (!inMenu && worthSaving && current - lastSaved > 240.0 && shotPath.empty()) save(true);
        if (!inMenu && worthSaving && input.ctrl() && input.pressed(Key::S)) save(false);
        if (inMenu && !cityBehind) camera.orbit(dt * 1.6f, 0.0f);

        // Escape backs out one step at a time, and only then offers to quit.
        if (!inMenu && input.pressed(Key::Escape) && photo.on) { photo.on = false; endPhoto(); }
        else if (!inMenu && input.pressed(Key::Escape) && (follow.kind != Follow::None || rideKind >= 0)) letGo();
        else if (!inMenu && input.pressed(Key::Escape)) {
            if (hud.window() != Hud::Window::None) hud.openWindow(Hud::Window::None);
            else if (placement.tool() || hud.category() != BuildCategory::Count) {
                placement.setTool(nullptr);
                hud.closeCategory();
            } else hud.openWindow(Hud::Window::Menu);
        }
        if (input.ctrl() && (input.pressed(Key::Equals) || input.pressed(Key::Minus))) {
            int& size = hud.settings().textPercent;
            size = std::clamp(size + (input.pressed(Key::Equals) ? 25 : -25), 75, 250);
            hud.settings().save(kSettingsFile);
        }

        // Space pauses; comma and period step the speed down and up.
        if (!inMenu && input.pressed(Key::Space))  gameSpeed = gameSpeed > 0.0f ? 0.0f : 1.0f;
        if (!inMenu && (input.pressed(Key::Comma) || input.pressed(Key::Period))) {
            int at = 0;
            for (int i = 0; i < 4; ++i) if (gameSpeed >= Hud::kClockSpeeds[i]) at = i;
            gameSpeed = Hud::kClockSpeeds[std::clamp(at + (input.pressed(Key::Period) ? 1 : -1), 0, 3)];
        }

        if (forcedMouseX >= 0) { input.mouseX = forcedMouseX; input.mouseY = forcedMouseY; }

        // --- camera controls ---
        if (!inMenu) {
            const float panSpeed = 900.0f * dt;
            if (input.down(Key::W) || input.down(Key::Up))    camera.pan(0.0f,  panSpeed);
            if (input.down(Key::S) || input.down(Key::Down))  camera.pan(0.0f, -panSpeed);
            if (input.down(Key::A) || input.down(Key::Left))  camera.pan(-panSpeed, 0.0f);
            if (input.down(Key::D) || input.down(Key::Right)) camera.pan( panSpeed, 0.0f);
            if (input.down(Key::Q)) camera.orbit(-90.0f * dt, 0.0f);
            if (input.down(Key::E)) camera.orbit( 90.0f * dt, 0.0f);
            if (input.wheel != 0.0f && !hud.pointerOverUi()) camera.zoom(input.wheel);
            if (input.down(MouseButton::Right))
                camera.orbit(float(input.mouseDX) * 0.25f, float(-input.mouseDY) * 0.2f);
        }
        if (!inMenu && input.pressed(Key::P) && !input.ctrl()) { photo.on = !photo.on; if (photo.on) wantPhoto = true; else endPhoto(); }
        if (wantPhoto) { wantPhoto = false; photo.on = true; photo.take = false; photo.sky = 0; photo.lens = 38.0f; photo.hour = hourBefore = city.hour; speedBefore = gameSpeed; gameSpeed = 0.0f; skyBefore = weather; skyShown = 0; hud.openWindow(Hud::Window::None); placement.setTool(nullptr); hud.closeCategory(); }
        if (photo.on) {
            city.hour = photo.hour; camera.setLens(photo.lens);
            if (photo.sky != skyShown) {
                skyShown = photo.sky; weather = skyBefore;
                const WeatherKind kinds[] = {WeatherKind::Clear, WeatherKind::Clear, WeatherKind::Cloudy, WeatherKind::Rain, WeatherKind::Snow, WeatherKind::Fog};
                if (photo.sky > 0) weather.force(kinds[photo.sky], photo.sky == 3 || photo.sky == 4 ? 0.8f : 0.0f, photo.sky == 4 ? 0.9f : 0.0f);
            }
        }
        // Wherever they go, the camera goes. Moving it yourself lets go.
        const bool pushed = input.down(Key::W) || input.down(Key::A) || input.down(Key::S) || input.down(Key::D) || input.down(Key::Up) || input.down(Key::Down) || input.down(Key::Left) || input.down(Key::Right);
        if ((follow.kind != Follow::None || rideKind >= 0) && pushed) letGo();
        if (follow.kind != Follow::None) {
            bool found = false; Vec3 at{}; float heading = follow.heading;
            if (follow.kind == Follow::Person) for (int i = 0; i < agents.personCount() && !found; ++i) { const AgentManager::Person p = agents.person(i); if ((p.valid || p.inside) && p.seed == follow.id) { found = true; const Vec3 d = p.at - camera.focus(); if (std::hypot(d.x, d.z) > 0.004f && std::hypot(d.x, d.z) < 1.0f) heading = std::atan2(d.x, d.z) * kRad2Deg; at = p.at + Vec3{0, 0.26f, 0}; } }
            if (follow.kind == Follow::Vehicle) for (const auto& v : agents.traffic().sightings()) if (v.id == follow.id) { found = true; at = v.at + Vec3{0, 0.3f, 0}; heading = v.heading; }
            if (follow.kind == Follow::Bike) for (const auto& v : street.riders()) if (v.id == follow.id) { found = true; at = v.at + Vec3{0, 0.25f, 0}; heading = v.heading; }
            if (!found && (follow.lost += dt) < 4.0f) {}         // turning round, or just out of sight
            else if (!found) { hud.notify(follow.kind == Follow::Person ? "They have gone inside" : "They have reached the end of their journey", current); letGo(); }
            else {
                follow.heading = heading; follow.lost = 0;
                const Vec3 was = camera.focus(); const bool far = (at - was).length() > 3.0f; const float ease = far ? 1.0f : std::min(1.0f, dt * 9.0f);
                camera.setFocus(was + (at - was) * ease);
                // Swing round behind them, unless you are looking about.
                if (input.down(MouseButton::Right) || input.down(Key::Q) || input.down(Key::E)) follow.turned = true;
                if (!follow.turned) { const float off = std::fmod(heading + 180.0f + 6.0f - camera.yaw() + 540.0f + 720.0f, 360.0f) - 180.0f; camera.orbit(off * std::min(1.0f, dt * 1.6f), 0.0f); camera.setPitch(camera.pitch() + (15.0f - camera.pitch()) * std::min(1.0f, dt * 1.5f)); }
            }
        }
        if (filmPictures && !filmShots.empty()) {
            // Along the shots in order, easing in and out of each.
            size_t k = 0; while (k + 1 < filmShots.size() && filmShots[k + 1][0] <= float(current)) ++k;
            const auto& a = filmShots[k]; const auto& b = filmShots[std::min(k + 1, filmShots.size() - 1)];
            const float u = b[0] > a[0] ? clampf((float(current) - a[0]) / (b[0] - a[0]), 0.0f, 1.0f) : 0.0f; const auto& p = filmShots[k > 0 ? k - 1 : k]; const auto& q = filmShots[std::min(k + 2, filmShots.size() - 1)];
            // One unbroken curve through every position.
            const auto v = [&](int n) { const size_t i = size_t(n); const float ma = k > 0 ? (b[i] - p[i]) / (b[0] - p[0]) * (b[0] - a[0]) : b[i] - a[i], mb = k + 2 < filmShots.size() ? (q[i] - a[i]) / (q[0] - a[0]) * (b[0] - a[0]) : b[i] - a[i], u2 = u * u, u3 = u2 * u; return a[i] * (2 * u3 - 3 * u2 + 1) + ma * (u3 - 2 * u2 + u) + b[i] * (3 * u2 - 2 * u3) + mb * (u3 - u2); };
            const float gx = v(1), gz = v(2); camera.setFocus({gx, grid->sampleHeight(gx, gz) + 0.4f + (a.size() > 6 ? v(6) : 0.0f), gz}); camera.setDistance(v(3)); camera.setPitch(v(4)); camera.setYaw(v(5));
        }
        camera.clampFocus(0.0f, float(grid->width()), 0.0f, float(grid->depth()));
        {
            // Ride the ground, and never let a hill come between the lens and
            // what it is looking at.
            Vec3 at = camera.focus();
            const float ground = grid->sampleHeight(at.x, at.z) + 0.4f;
            if (follow.kind == Follow::None && filmShots.empty()) at.y += (ground - at.y) * std::min(1.0f, dt * 6.0f);
            camera.setFocus(at);
            for (int i = 0; i < 40 && rideKind < 0 && !player.on() && !away.on(); ++i) {
                const Vec3 eye = camera.eye();
                float floor = grid->sampleHeight(eye.x, eye.z) + 0.6f;
                // Nor inside a building, nor scraping one.
                for (int k = 0; k < 9; ++k)
                    if (const BuildingInstance* b = registry.at({int(std::floor(eye.x + float(k % 3 - 1) * 0.6f)), int(std::floor(eye.z + float(k / 3 - 1) * 0.6f))}))
                        floor = std::max(floor, b->worldCentre.y + buildingmesh::estimateHeight(*b->def) + 0.9f);
                if (eye.y > floor || camera.pitch() >= 80.0f) break;
                camera.setPitch(camera.pitch() + 1.0f);
            }
        }

        int w = 0, h = 0;
        platform->drawableSize(w, h); if (filmBuffer) { w = filmW; h = filmH; }
        camera.setViewport(w, h);
        gl::Viewport(0, 0, w, h);

        if (layers & 0x20) {
            lap("city"); if (std::fabs(city.elapsedDays - shopsAt) > 1.0) {
                shopsAt = city.elapsedDays;
                agents.setPlaces(registry, city.matches, city.music, city.hour);
                agents.follow(*grid, roads, trafficPlan());
                agents.setHomes(registry, city.families, city.elapsedDays + city.clockOffset);
                movers.follow(*grid, roads, registry);
                boats.follow(*grid, registry); street.follow(*grid, roads, city.districts, city.lines, city.population);
                farms.follow(*grid, registry);
            }
            // Long steps are taken in short ones, or fast forward has cars
            // jumping through each other.
            agents.setDay(city.hour, weather.state().precipitation > 0.25f, city.disasters.active() && city.disasters.kind != Calamity::Wildfire);
            lap("plans"); const float span = std::min(dt, 0.1f) * std::min(gameSpeed, 3.0f);
            const int pieces = std::max(1, int(std::ceil(span / 0.05f)));
            Stamps::look(camera.viewProjection());
            player.report(world());
            for (int i = 0; i < pieces; ++i) {
                movers.update(*grid, roads, registry, sim.emergencies(), span / float(pieces)); lap("planes and trains");
                boats.update(*grid, span / float(pieces), std::min(1.0f, weather.state().wind.length() * 0.8f)); lap("boats");
                agents.setLive((shotPath.empty() && !filmPictures) || pretendLive); agents.setViewer(camera.eye()); agents.setView(camera.viewProjection()); agents.setPlayer(player.at(), player.on() && player.mode() == Player::Mode::Walk);
                agents.update(*grid, roads, span / float(pieces)); lap("people and cars");
                if (city.ages.age >= 3) street.update(roads, agents.traffic(), camera.eye(), span / float(pieces)); lap("street");
            }
            static float sinceReport = 0.0f;
            if ((sinceReport += span) > 1.0f) { sinceReport = 0.0f; agents.traffic().report(roads); }
        }

        // --- districts and bus lines that have just changed ---
        {
            static double looked = -1.0; static int32_t drawn = -1; static int rows = -1;
            if (current - looked > 0.4 || looked > current) {
                looked = current;
                std::vector<uint8_t> lanes(city.districts.of.size(), 0);
                for (size_t i = 0; i < lanes.size(); ++i) { const int d = int(city.districts.of[i]) - 1; lanes[i] = d >= 0 && city.districts.list[d].has(Policy::CycleLanes); }
                // Outside anywhere people might need getting out of in a hurry, the kerb is a fire lane.
                std::vector<uint8_t> clear(lanes.size(), 0);
                if (clear.size() == size_t(grid->width()) * size_t(grid->depth())) for (const BuildingInstance& b : registry.buildings()) {
                    if (!b.def || !b.isComplete()) continue; const std::string& id = b.def->id;
                    if (!(b.def->category == BuildCategory::Education || id.rfind("fire_", 0) == 0 || id.rfind("police_", 0) == 0 || id == "hospital" || id == "clinic" || id == "town_hall" || (b.def->isGrowable && buildingmesh::estimateHeight(*b.def) > 3.2f))) continue;
                    const int turn = ((int(b.rotation) % 4) + 4) % 4; const Coord out = turn == 0 ? Coord{0, 1} : turn == 1 ? Coord{1, 0} : turn == 2 ? Coord{0, -1} : Coord{-1, 0}; const int side = out.x > 0 ? 1 : out.x < 0 ? 0 : out.z > 0 ? 3 : 2;
                    for (int z = 0; z < b.sizeZ(); ++z) for (int x = 0; x < b.sizeX(); ++x) if (const Coord on{b.origin.x + x + out.x, b.origin.z + z + out.z}; grid->inBounds(on) && roads.hasRoad(on)) clear[size_t(on.z * grid->width() + on.x)] |= uint8_t(1u << side);
                }
                roads.setFireLanes(clear); roads.setCycleLanes(lanes); roads.refresh(*grid);
                const int now = city.lines.version * 8 + city.lines.drawing;
                if (now != rows) { rows = now; agents.follow(*grid, roads, trafficPlan()); street.follow(*grid, roads, city.districts, city.lines, city.population); street.buildRoutes(roads, city.lines); }
            }
            (void)drawn;
        }
        // --- when the earth moves ---
        static double shapedAt = -10.0;
        if (city.disasters.landChanged && (current - shapedAt > 1.4 || current < shapedAt || !city.disasters.active())) {
            shapedAt = current; city.disasters.landChanged = false; registry.reseat(*grid); registry.refresh(*grid); roads.refresh(*grid); terrainView.markAllDirty(); terrainView.refresh(*grid); shopsAt = -1.0; }
        {
            static WeatherSystem before = weather; static bool stormy = false;
            const Disasters& d = city.disasters; const bool want = d.active() && (d.kind == Calamity::Tornado || d.kind == Calamity::Lightning || d.kind == Calamity::Flood);
            if (want && !stormy) before = weather;
            if (want) weather.force(WeatherKind::Storm, d.kind == Calamity::Tornado ? 0.3f : d.kind == Calamity::Flood ? 0.5f : 0.9f);
            else if (stormy) weather = before;
            stormy = want;
        }
        const Vec3 steady = camera.focus();
        if (lookFor == "lights") {
            Coord best = Coord::invalid(); float near = 1e9f; const Vec3 mid = camera.focus(); if (lookId < 0) { for (int z = 0; z < grid->depth(); ++z) for (int x = 0; x < grid->width(); ++x) if (roads.isSignalised({x, z})) { const float d = std::hypot(float(x) - mid.x, float(z) - mid.z); if (d < near) { near = d; best = {x, z}; } } if (best.valid()) lookId = best.z * grid->width() + best.x; }
            if (lookId >= 0) { const float x = float(lookId % grid->width()) + 0.5f, z = float(lookId / grid->width()) + 0.5f, a = lookTurn * kDeg2Rad; const Vec3 aim{x, roads.walkYAt(x, z) + 0.22f, z}, eye = aim + Vec3{std::sin(a) * lookFrom, 0.12f + lookFrom * 0.22f, std::cos(a) * lookFrom}; camera.setFocus(aim); camera.setDistance(6.0f); camera.ride(eye, (aim - eye).normalised(), {0, 1, 0}); }
        } else if (!lookFor.empty()) {
            // Face to face with somebody of the kind asked for.
            const auto fits = [&](const AgentManager::Person& p) {
                using namespace citizenmesh; if (!p.valid) return false; const Look& k = p.look;
                return lookFor == "baby" ? k.arms == Arms::Carry : lookFor == "pram" ? k.arms == Arms::Push : lookFor == "expecting" ? k.expecting : lookFor == "elder" ? k.stage == Stage::Elder : lookFor == "pupil" ? k.stage == Stage::Teen || k.stage == Stage::Child : lookFor == "talk" ? p.mind && p.mind->chatting > 1.5f : lookFor == "woman" ? k.woman && k.stage == Stage::Adult : !k.woman && k.stage == Stage::Adult; };
            if (lookId < 0 || !agents.person(lookId).valid) { lookId = -1; for (int i = 0; i < agents.personCount(); ++i) if (fits(agents.person(i))) { lookId = i; break; } }
            if (lookId >= 0) { const AgentManager::Person p = agents.person(lookId); const float a = (p.heading + lookTurn) * kDeg2Rad; const Vec3 aim = p.at + Vec3{0, 0.114f + 0.045f * smoothstepf(0.18f, 0.108f, lookFrom), 0}, eye = aim + Vec3{std::sin(a) * lookFrom, 0.03f * smoothstepf(0.09f, 0.21f, lookFrom) + lookFrom * 0.10f, std::cos(a) * lookFrom}; camera.setFocus(p.at); camera.setDistance(6.0f); camera.ride(eye, (aim - eye).normalised(), {0, 1, 0}); }
        }
        if (const float quake = gameSpeed > 0.0f ? city.disasters.shake() : 0.0f; quake > 0.01f && rideKind < 0 && !player.on() && !away.on()) { const float c = float(current) * 31.0f, k = quake * std::min(0.45f, camera.distance() * 0.007f); camera.setFocus(steady + Vec3{std::sin(c * 1.3f) * k, std::sin(c * 1.9f + 1.0f) * k * 0.7f, std::sin(c * 1.1f + 2.0f) * k}); }
        if (rideKind >= 0) {
            Vec3 at, way, up;
            if (Funfair::open(city.hour) && rides.seat(rideAt, rideKind, at, way, up)) { camera.setFocus({at.x, at.y, at.z}); camera.setDistance(16.0f); camera.ride(at, way, up); }
            else if (!Funfair::open(city.hour)) { letGo(); hud.notify("The rides have closed for the night", current); }
        }

        if (playing) {
            if (playFrom < 0.0) playFrom = current;
            if (!playKeys.empty()) {
                // A script of held keys, for films and tests. Several for a still are told apart by the frame, not the second.
                static int frame = 0; ++frame; if (playCash > 0) { city.life.cash = playCash; playCash = 0; }
                std::string now; for (const auto& s : playKeys) if (float(current - playFrom) >= s.first || (!shotPath.empty() && (playKeys.size() == 1 || float(frame) >= s.first))) now = s.second;
                keys = InputState{}; std::stringstream list(now); std::string one;
                while (std::getline(list, one, ',')) {
                    if (one.rfind("turn=", 0) == 0) { keys.mouseDX = int(std::atof(one.c_str() + 5) * dt / 0.12f); continue; } if (one.rfind("look=", 0) == 0) { keys.mouseDY = int(-std::atof(one.c_str() + 5) * dt / 0.12f); continue; }
                    const Key k = one == "shift" ? Key::LeftShift : one == "space" ? Key::Space : one == "left" ? Key::Left : one == "right" ? Key::Right : one == "up" ? Key::Up : one == "down" ? Key::Down : one.size() == 1 && one[0] >= 'a' && one[0] <= 'z' ? Key(int(Key::A) + one[0] - 'a') : one.size() == 1 && one[0] >= '1' && one[0] <= '9' ? Key(int(Key::Num1) + one[0] - '1') : Key::Unknown; keys.keyDown[size_t(k)] = true; }
                for (size_t i = 1; i < size_t(Key::Count); ++i) { keys.keyPressed[i] = keys.keyDown[i] && !lastPlay.keyDown[i]; keys.keyReleased[i] = !keys.keyDown[i] && lastPlay.keyDown[i]; } lastPlay = keys;
            }
            Player::Controls c; c.warp = !playKeys.empty() && keys.pressed(Key::Z); const bool flying = player.mode() == Player::Mode::Fly, driving = player.mode() == Player::Mode::Drive;
            c.ahead = float(keys.down(Key::W)) - float(keys.down(Key::S)); c.side = float(keys.down(Key::D)) - float(keys.down(Key::A));
            const float sideways = float(keys.down(Key::Right)) - float(keys.down(Key::Left)), upways = float(keys.down(Key::Up)) - float(keys.down(Key::Down));
            if (driving) { if (c.ahead == 0) c.ahead = upways; if (c.side == 0) c.side = sideways; } else { c.turn += sideways * 110.0f * dt; c.look += upways * (flying ? -1.6f : 55.0f * dt); }
            c.turn += float(keys.mouseDX) * 0.12f; c.look -= float(keys.mouseDY) * 0.12f; c.run = keys.shift(); c.up = keys.down(Key::Space); c.down = keys.shift(); c.jump = keys.pressed(Key::Space); c.use = keys.pressed(Key::E) || (player.mode() == Player::Mode::Walk && keys.pressed(Key::Enter)); c.view = keys.pressed(Key::V); c.car = keys.pressed(Key::C);
            c.held = keys.down(Key::Space) || keys.down(MouseButton::Left); c.let = player.aiming() ? keys.released(Key::Space) || keys.released(MouseButton::Left) : keys.pressed(Key::Space) || keys.pressed(MouseButton::Left);
            for (int i = 0; i < 9; ++i) if (keys.pressed(Key(int(Key::Num1) + i))) c.pick = i;
            static int clicked = -1; if (clicked >= 0) { c.pick = clicked; clicked = -1; } (void)answered; playerClick = &clicked;
            c.flag = keys.pressed(Key::F); c.build = keys.pressed(Key::B); c.pilot = keys.pressed(Key::R); c.siren = keys.pressed(Key::Q);
            const auto cue = [&](const std::vector<Player::Cue>& all) { const float loud = float(hud.settings().soundPercent) / 100.0f; for (Player::Cue q : all) switch (q) {  case Player::Cue::Kick: sound.play(Sfx::Build, 0.5f * loud, 0, 1.7f); break; case Player::Cue::Goal: sound.play(Sfx::Cheer, 0.8f * loud); sound.play(Sfx::Applause, 0.5f * loud); break; case Player::Cue::Miss: sound.play(Sfx::Error, 0.35f * loud); break; case Player::Cue::Crash: sound.play(Sfx::Boom, loud); break; case Player::Cue::Splash: sound.play(Sfx::Splash, 0.8f * loud); break; case Player::Cue::Cash: sound.play(Sfx::Cash, 0.7f * loud); break; case Player::Cue::Horn: sound.play(Sfx::CarHorn, 0.6f * loud); break; case Player::Cue::Door: sound.play(Sfx::Click, 0.7f * loud, 0, 0.6f); break; case Player::Cue::Whistle: sound.play(Sfx::SchoolBell, 0.25f * loud, 0, 1.8f); break; case Player::Cue::Roll: sound.play(Sfx::Roll, 0.7f * loud); break; case Player::Cue::Pins: sound.play(Sfx::Pins, 0.8f * loud); break; case Player::Cue::Bell: sound.play(Sfx::SchoolBell, 0.8f * loud); break; case Player::Cue::Step: sound.play(Sfx::Click, 0.09f * loud, 0, 0.5f); break; default: break; } };
            if (away.on()) {
                const auto backHome = [&] { away.end(); camera.stepOff(); camera.setFocus(city.space.centre >= 0 ? registry.buildings()[size_t(city.space.centre)].worldCentre : camera.focus()); camera.setDistance(24.0f); camera.setPitch(24.0f); };
                if (keys.pressed(Key::Escape)) { backHome(); hud.notify("Mission called off", current); }
                else { if (gameSpeed > 0.0f) away.update(c, city.ages, city.funds, std::min(dt, 0.1f)); cue(away.takeCues()); if (away.wantsHome()) { backHome(); hud.notify("Home again, and the whole city is out to meet you", current); sound.play(Sfx::Cheer, 0.9f * float(hud.settings().soundPercent) / 100.0f); } else away.look(camera); }
            } else
            if (room.on()) {
                if (keys.pressed(Key::Escape)) c.back = true; room.hour = city.hour;
                if (gameSpeed > 0.0f) room.update(c, city.life, std::min(dt, 0.1f)); cue(room.takeCues());
                if (room.takeSleep()) city.clockOffset += std::fmod(7.5 - std::fmod(city.elapsedDays + city.clockOffset, 24.0) + 24.0, 24.0);
                if (room.wants() != Indoors::Exit::None) { const int to = int(room.wants()) - 1; room.end(); player.comeOut(world(), to); player.look(camera, world()); } else room.look(camera);
            } else {
            if (keys.pressed(Key::Escape)) { if (player.mode() == Player::Mode::Walk || player.mode() == Player::Mode::Drive || player.mode() == Player::Mode::Fly) { const Vec3 where = player.at(); player.leave(); camera.stepOff(); camera.setFocus(where); camera.setDistance(18.0f); camera.setPitch(26.0f); hud.notify("You are the mayor again", current); } else c.back = true; }
            if (player.on()) {
                if (gameSpeed > 0.0f) player.update(world(), c, std::min(dt, 0.1f)); player.look(camera, world());
                cue(player.takeCues());
                if (const int32_t shop = player.takeDoor(); shop >= 0 && size_t(shop) < registry.buildings().size() && registry.buildings()[size_t(shop)].def) { room.begin(registry.buildings()[size_t(shop)], city.life, agents, city.hour, weather.state().precipitation > 0.25f, shopKind); room.look(camera); }
            }
            }
        }

        // --- weather ---
        // The simulation turns real seconds into days at its own rate; the
        // weather follows the same clock so a spell lasts in game-hours.
        if (!weatherPinned)
            weather.rule(city.skies.hold, city.skies.allowed, city.skies.changed), city.skies.changed = false, weather.tick(city.season01,
                         float(std::min(dt, 0.1f)) * gameSpeed / CitySimulation::kSecondsPerDay * 0.25f, inMenu ? 0.0f : float(std::min(dt, 0.1f)));
        const WeatherState& sky = weather.state();
        { Skies& s = city.skies; s.now = int(sky.kind); s.ice = sky.ice; s.wind = sky.wind.length(); s.temperature = sky.temperature; s.snow = sky.snowCover; agents.setSlippery(std::max(sky.ice, sky.snowCover * 0.6f)); }
        gSkies = {sky.snowCover, sky.ice, sky.kind == WeatherKind::Snow ? 0.0f : clampf(sky.precipitation * 1.6f, 0.0f, 1.0f), 0.0f}; { const float blow = sky.wind.length(); gSway = {sky.wind.x / std::max(0.01f, blow), sky.wind.z / std::max(0.01f, blow), float(std::fmod(current, 6283.185)), std::min(blow, 4.0f)}; }
        lap("land"); if (!inMenu || cityBehind) Stamps::look(camera.viewProjection());
        graves.update(registry, city.families, city.elapsedDays + city.clockOffset, city.hour, city.ages.age, camera.eye());
        farms.update(*grid, registry, city.hour, city.month, camera.eye(), std::min(0.1f, dt) * std::min(gameSpeed, 3.0f)); lap("graves and farms");
        rockets.update(registry, city.space, std::min(0.1f, dt));
        rides.update(registry, city.fair, city.hour, camera.eye(), std::min(0.1f, dt) * std::min(gameSpeed, 1.0f)); lap("rides");
        matchDay.update(registry, city.matches, city.hour, camera.eye(), std::min(0.1f, dt) * std::min(gameSpeed, 1.0f)); lap("matches");
        catastrophe.update(city.disasters, *grid, camera.eye(), std::min(0.1f, dt) * std::min(gameSpeed, 1.0f));
        sites.update(*grid, registry, city.ages.age, city.hour, camera.eye(), float(std::min(0.1f, dt)) * std::min(gameSpeed, 1.0f));
        crowds.update(*grid, registry, city.music, city.hour, sky.precipitation > 0.25f, camera.eye(), float(std::min(0.1f, dt)) * std::min(gameSpeed, 1.0f));
        lap("crowds");
        if (pace) work.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
        listener.ownSiren = !away.on() && player.on() ? player.siren() : -1; listener.engine = away.on() ? away.engine() : player.on() ? player.engine() : 0.0f; listener.engineKind = away.on() ? 2 : player.craft() == Player::Craft::Car ? 0 : player.craft() == Player::Craft::Helicopter ? 1 : 2;
        listener.hear(sound, camera, *grid, roads, registry, sim, city, agents, movers, boats, crowds, rockets, rides, matchDay, sky, Daylight::at(city.hour, city.season01).day, inMenu, gameSpeed > 0.0f,
                      float(hud.settings().soundPercent) / 100.0f * (away.on() ? 0.25f : room.on() ? 0.35f : 1.0f), float(hud.settings().musicPercent) / 100.0f, float(dt));

        // Snow settling on the ground is baked into the terrain mesh, so it
        // is only rebuilt when there is enough change to see.
        if (terrainView.setSnowCover(sky.snowCover)) {
            terrainView.markAllDirty();
            terrainView.refresh(*grid);
        }

        // --- light ---
        gRoadAge = float(city.ages.age);
        Lighting lit = light;
        lit.sky      = Daylight::at(city.hour, city.season01);
        lit.overcast = clampf(sky.cloud * 0.9f + sky.precipitation * 0.25f, 0.0f, 1.0f);
        const Daylight& now = lit.sky; const float flash = catastrophe.flash(city.disasters);
        const float through = weather.sunFactor() * now.strength;
        // A low sun is orange; the moon is a dim blue lamp from the other side.
        const Color low = palette::hex("FF9A4E") * 1.2f, moon = palette::hex("8FA8D8") * 0.16f;
        const Color beam = now.moonlit ? moon : lerp(low, light.sunColor, Daylight::ease(0.05f, 0.5f, now.height));
        lit.sunDirection = now.light;
        lit.sunColor     = beam * through;
        // Tint the ambient, do not amplify it, or cast shadows vanish into it.
        const Color tint = weather.skyTint();
        const Color daySky{light.skyColor.r * tint.r, light.skyColor.g * tint.g, light.skyColor.b * tint.b, 1.0f};
        // Night is kept bright enough to build by.
        lit.skyColor    = lerp(palette::hex("5E79B0") * 0.115f, daySky, now.day);
        lit.groundColor = lerp(palette::hex("2A3040") * 0.06f, light.groundColor, now.day);
        lit.exposure    = lerpf(1.25f, light.exposure, now.day) + 0.45f * now.glow * now.day;
        if (flash > 0.01f) { lit.skyColor = lit.skyColor + palette::hex("C8D6FF") * (1.3f * flash); lit.exposure *= 1.0f + 0.7f * flash; }
        lit.fogDensity  = light.fogDensity * 0.22f + weather.fogBoost() * 0.5f;
        const bool indoors = room.on() && !inMenu, offWorld = away.on() && !inMenu, elsewhere = offWorld || indoors; bend::on = !elsewhere; const float sunny = elsewhere ? 1.0f : weather.sunFactor(); gSpace = 0.0f;
        const Lighting outdoors = lit;
        if (indoors) {
            // Lamps in the ceiling stand in for the sun, and white walls throw a good deal of it about.
            const bool cosy = room.kind() == Indoors::Kind::Cafe || room.kind() == Indoors::Kind::Books; lit.sky = Daylight{}; lit.sunDirection = lit.sky.sun = lit.sky.light = Vec3{0.22f, 0.93f, -0.28f}.normalised(); lit.sky.day = 1; lit.sky.glow = 0; lit.overcast = 0;
            lit.sunColor = palette::hex(cosy ? "FFDDB0" : "FFF4E4") * 0.50f; lit.skyColor = palette::hex(cosy ? "FFE6C8" : "EEF2F6") * 0.36f; lit.groundColor = palette::hex(cosy ? "E8C8A0" : "E4E1DA") * 0.40f; lit.exposure = light.exposure; lit.fogDensity = 0.0f;
            const Vec3 size = room.size(); gLamps = {size.x * 0.5f, size.z, std::min(size.y, 4.2f), (cosy ? 1.5f : 1.7f) * room.lamps()}; lit.sunColor = lit.sunColor * room.lamps(); lit.skyColor = lit.skyColor * room.lamps() + room.screenLight() * (0.16f * (1.0f - room.lamps())); lit.groundColor = lit.groundColor * room.lamps(); gLampFloor = room.kind() == Indoors::Kind::Home && room.storey() == 1 ? 2.9f * scale::kMetre : 0.0f;
        } else gLamps = {};
        if (offWorld) {
            // No air on the Moon: a hard sun, a black sky and almost nothing in between.
            const bool mars = away.world() == OffWorld::World::Mars; gSpace = mars ? 2.0f : 1.0f; lit.sky = Daylight{}; lit.sky.sun = lit.sky.light = OffWorld::sun(away.world()); if (!mars) lit.sky.light = OffWorld::earth(); lit.sky.day = 1; lit.sky.glow = 0; lit.overcast = 0; lit.sunDirection = lit.sky.sun;
            lit.sunColor = palette::hex(mars ? "FFD9B4" : "FFF8EE") * (mars ? 1.25f : 1.75f); lit.skyColor = palette::hex(mars ? "B07A5C" : "8FA0C0") * (mars ? 0.42f : 0.05f); lit.groundColor = palette::hex(mars ? "8A4A2C" : "8A8880") * (mars ? 0.30f : 0.10f); lit.exposure = light.exposure; lit.fogDensity = mars ? 0.0085f : 0.0f;
        }

        // What is being looked at: the town, a map of it, or what is under it.
        const bool painting = placement.tool() && placement.tool()->id.rfind("district_", 0) == 0;
        const CityLayer layer = inMenu || photo.on ? CityLayer::Normal : painting ? CityLayer::Districts : hud.layer();
        {
            static CityLayer shown = CityLayer::Normal;
            static double builtAt = -1.0e9;
            if (layer != CityLayer::Normal && (layer != shown || current - builtAt > (painting ? 0.05 : 0.7) || builtAt > current)) {
                if (CityLayers::isMap(layer)) cityLayers.buildMap(layer, *grid, roads, sim.fields(), city.districts);
                else cityLayers.buildPipes(layer, *grid, roads, registry, sim.utilities());
                builtAt = current;
            }
            shown = layer;
        }
        if (layer != CityLayer::Normal) {
            // A map is read in daylight, whatever the hour.
            lit.sky = Daylight{}; lit.sky.sun = lit.sky.light = Vec3{0.4f, 0.8f, 0.45f}.normalised();
            lit.sunDirection = lit.sky.light;
            lit.sunColor = light.sunColor * 0.8f; lit.skyColor = light.skyColor; lit.groundColor = light.groundColor;
            lit.exposure = light.exposure; lit.overcast = 0.6f;
        }

        // The grid's own light is redrawn a couple of times a second at most.
        {
            if (current - lightsAt > 0.5) {
                gridLight.floodlit = [&](const BuildingInstance& b) { if (Funfair::holds(b)) return Funfair::open(city.hour) ? 0.7f : 0.0f; if (const Matches::Game* g = city.matches.at(b.id)) return g->on ? 1.0f : 0.0f; if (b.def->id == "mini_golf" || b.def->id == "driving_range") return (player.playingAt() >= 0 && &b == &registry.buildings()[size_t(player.playingAt())]) || city.hour > 14.0f || city.hour < 1.0f ? 1.0f : 0.0f; return MusicScene::seats(b) > 0 && city.music.playing ? 0.45f : 0.0f; };
                gridLight.pools = [](const BuildingInstance& b, float x, float z) { return b.def->id == "mini_golf" ? minigolf::light(x, z) : b.def->id == "driving_range" ? 0.50f : 1.0f; };
                gridLight.rebuild(*grid, roads, registry, sim.utilities());
                lightsAt = current;
                if (gQuality.blades > 0) {
                    // Where grass grows: open ground that is not road, water, field or built on.
                    static std::vector<float> heights; static std::vector<uint32_t> tiles; const int W = grid->width(), D = grid->depth(); heights.resize(size_t(W + 1) * size_t(D + 1)); tiles.resize(size_t(W) * size_t(D)); const float snow = terrainView.snowCover();
                    for (int z = 0; z <= D; ++z) for (int x = 0; x <= W; ++x) heights[size_t(z) * size_t(W + 1) + size_t(x)] = grid->getCorner(x, z);
                    for (int z = 0; z < D; ++z) for (int x = 0; x < W; ++x) { const Tile& t = grid->at(x, z); Color c = terrainView.groundColour(*grid, x, z); const bool grass = c.g > c.r * 1.02f && c.g > c.b * 1.12f, bare = t.isOccupied() || t.zone == ZoneType::Farmland || t.isWater() || roads.hasRoad({x, z}) || registry.at({x, z}); c.a = !grass || bare ? 0.0f : (t.terrain == TerrainType::Meadow ? 1.0f : 0.8f) * (1.0f - snow * 0.9f); tiles[size_t(z) * size_t(W) + size_t(x)] = c.packed(); }
                    turf.map(W, D, heights.data(), tiles.data());
                }
            }
        }

        // Everything solid, in one place, so the shadow pass and the lit pass
        // cannot disagree about what casts and what does not.
        sim.farms().look(camera.eye()); terrainView.look(camera.eye());
        auto drawSolidWorld = [&](const Mat4& seenBy, bool bent = false) {
            Mesh::look(seenBy, bent);
            if (indoors) { room.drawRoom(false); return; }
            if (elsewhere) { away.drawSolid(); return; }
            if (layers & 0x01) terrainView.drawGround();
            if (layers & 0x02) roads.draw();
            if (layers & 0x04) { registry.draw(); sim.farms().draw(*grid); }
            if (layers & 0x20) { if (player.on() && !inMenu) player.draw(); agents.draw(); movers.draw(); boats.draw(); sites.draw(); crowds.draw(); farms.draw(); graves.draw(); rockets.draw(); if (city.ages.age >= 3) street.draw(); rides.draw(); matchDay.draw(); catastrophe.draw(); }
            // Leaves are flat cards, seen from both sides.
            if (layers & 0x08) { gl::Disable(gl::CULL_FACE); terrainView.drawScenery(); gl::Enable(gl::CULL_FACE); }
        };

        // How much to ask of the card: what the player chose, or what suits it, less if that turned out slow.
        static int autoLevel = -1; static double slowSince = 0.0, frameEvery = 0.016;
        if (autoLevel < 0) autoLevel = suited;
        {
            frameEvery += (std::clamp(double(dt), 0.0, 0.2) - frameEvery) * 0.03; const int chosen = wantQuality >= -1 ? wantQuality : shotPath.empty() && !filmPictures ? hud.settings().graphics : 1;
            if (chosen < 0 && shotPath.empty() && !filmPictures && current > 8.0 && platform->focused() && !platform->hidden()) { if (frameEvery < 0.030) slowSince = current; else if (current - slowSince > 5.0 && autoLevel > 0) { --autoLevel; slowSince = current + 4.0; } } else slowSince = current;
            setQuality(chosen < 0 ? autoLevel : chosen); Hud::Graphics& g = hud.graphics(); g.suits = suited; g.now = gQuality.level; g.frames = int(1.0 / std::max(0.001, frameEvery) + 0.5);
            if (g.running.empty()) { g.running = renderer; for (size_t i = 0; i < cards.size(); ++i) g.cards.push_back({cards[i].name, cards[i].memoryMb, cards[i].builtIn, int(i) == cardInUse}); }
        }
        // The size the world is drawn at; the window size again for everything on top.
        const int windowW = w, windowH = h; const float drawAt = gQuality.samples > 0 ? float(wantSharp ? wantSharp : hud.settings().sharpness) / 100.0f : 1.0f;
        const bool staged = gQuality.samples > 0 && layer == CityLayer::Normal; if (staged) { w = std::max(16, int(float(w) * drawAt)); h = std::max(16, int(float(h) * drawAt)); } gSpill = staged ? 1.0f : 0.0f;

        // --- shadow pass ---
        if (gQuality.near > 0 && nearShadows.valid()) {
            // A second map for what is close, fine enough for fingers and window ledges.
            const float reach = clampf(camera.distance() * 0.42f + 3.5f, 4.5f, 46.0f); const Vec3 eye = camera.eye(), to = camera.focus() - eye; const float off = to.length(); const Vec3 at = eye + to * (std::min(off, std::max(off * 0.92f, 1.0f)) / std::max(off, 0.01f));
            // Closer still when somebody's face fills the picture, so that a nose and a collar cast their own.
            faceOff = 9.0f; if (lookId >= 0 && lookFor != "lights") faceOff = lookFrom; else if (!player.on() && rideKind < 0 && off < 0.42f) faceOff = off;
            if (faceOff < 0.42f) nearShadows.fit(eye + to.normalised() * faceOff, 0.10f + faceOff * 1.6f, lit.sunDirection); else nearShadows.fit(player.on() || away.on() || rideKind >= 0 || off < 3.0f ? eye + to.normalised() * (indoors ? 0.9f : 3.0f) : at, indoors ? 1.6f : player.on() || rideKind >= 0 ? 7.0f : reach, lit.sunDirection); nearShadows.beginDepthPass();
            depthShader.bind(); depthShader.set("uLightViewProjection", nearShadows.lightViewProjection()); depthShader.set("uModel", Mat4::identity()); drawSolidWorld(nearShadows.lightViewProjection()); nearShadows.endDepthPass(w, h);
        }
        gNearShadows = gQuality.near > 0 && nearShadows.valid() ? &nearShadows : nullptr;
        if (shadows.valid()) {
            // Fit the map to what the camera can actually see. Covering the
            // whole map instead would spend almost all of the resolution on
            // ground nobody is looking at.
if (const Vec3 size = room.size(); indoors) shadows.fit({0, gLampFloor, size.z * 0.5f * scale::kMetre}, std::hypot(size.x, size.z) * 0.5f * scale::kMetre + 0.15f, lit.sunDirection);
            else shadows.fit(camera.focus(), camera.distance() * 0.85f + 26.0f, lit.sunDirection);
            shadows.beginDepthPass();
            depthShader.bind();
            depthShader.set("uLightViewProjection", shadows.lightViewProjection());
            depthShader.set("uModel", Mat4::identity());
            drawSolidWorld(shadows.lightViewProjection());
            shadows.endDepthPass(w, h);
        }
        if (topDown.valid()) {
            topDown.fit(camera.focus(), camera.distance() * 0.85f + 26.0f, {0.0f, 1.0f, 0.0f});
            topDown.beginDepthPass(false);
            depthShader.bind();
            depthShader.set("uLightViewProjection", topDown.lightViewProjection());
            depthShader.set("uModel", Mat4::identity());
            drawSolidWorld(topDown.lightViewProjection());
            topDown.endDepthPass(w, h);
        }

        const bool drawnToStage = staged && stage.begin(w, h, gQuality.samples);
        if (!drawnToStage) { w = windowW; h = windowH; gSpill = 0.0f; gl::BindFramebuffer(gl::FRAMEBUFFER, gl::windowTarget); gl::Viewport(0, 0, w, h); }
        gl::ClearColor(lit.fogColor.r, lit.fogColor.g, lit.fogColor.b, 1.0f);
        gl::Clear(gl::COLOR_BUFFER_BIT | gl::DEPTH_BUFFER_BIT);

        // Grass, for a camera low enough to see a blade of it.
        const float above = camera.eye().y - grid->sampleHeight(camera.eye().x, camera.eye().z); const bool grassy = drawnToStage && gQuality.blades > 0 && !elsewhere && (layers & 0x01) && turf.ready() && above < 16.0f;
        auto drawSkyAndWorld = [&](bool turfToo = true) {
            // The sky, behind everything.
            gl::Disable(gl::DEPTH_TEST);
            gl::Disable(gl::BLEND);
            gl::Disable(gl::CULL_FACE);
            skyShader.bind();
            applyLighting(skyShader, indoors ? outdoors : lit, camera);
            skyShader.set("uInverse", camera.viewProjection().inverted());
            gl::BindVertexArray(skyVao);
            gl::DrawArrays(gl::TRIANGLES, 0, 3);
            gl::BindVertexArray(0);
            gl::Enable(gl::CULL_FACE);
            gl::Enable(gl::DEPTH_TEST);

            // Opaque ground first, so the blended water has something to sit on.
            gl::Disable(gl::BLEND);
            gl::DepthMask(gl::TRUE_);
            groundShader.bind();
            applyLighting(groundShader, lit, camera);
            // Heavy cloud means no hard shadows, because there is no hard sun.
            applyShadows(groundShader, shadows, 1.0f * sunny);
            applySkyOcclusion(groundShader, topDown);
            if (!elsewhere) gridLight.apply(groundShader, now.homes, now.work, float(current));
            if (CityLayers::isMap(layer)) cityLayers.applyMap(groundShader, 1.0f, hud.settings().colourSafe, *grid);
            if (CityLayers::underground(layer)) groundShader.set("uGhost", 0.86f);
            if (indoors) {
                Mesh::look(camera.viewProjection(), true); LightMap::applyNone(groundShader); groundShader.set("uPowered", 0.0f); room.drawRoom(true);
                // Through the window it is whatever time and weather it is.
                gLamps.w = 0; applyLighting(groundShader, outdoors, camera); applyShadows(groundShader, shadows, 0.0f); gridLight.apply(groundShader, now.homes, now.work, float(current)); LightMap::applyNone(groundShader); groundShader.set("uPowered", 1.0f); room.drawStreet(); groundShader.set("uPowered", 0.0f);
                if (room.filming()) { Lighting set = outdoors; set.sky = lit.sky; set.overcast = 0; set.sunDirection = set.sky.sun = set.sky.light = Vec3{-0.45f, 0.62f, -0.64f}.normalised(); const Color g = room.screenLight(); set.sunColor = g * 1.25f; set.skyColor = g * 0.45f; set.groundColor = g * 0.30f; set.fogDensity = 0; applyLighting(groundShader, set, camera); applyShadows(groundShader, shadows, 0.0f); room.drawScreen(); }
            } else
            drawSolidWorld(camera.viewProjection(), true);
            if (grassy && turfToo) {
                turf.shader.bind(); applyLighting(turf.shader, lit, camera); applyShadows(turf.shader, shadows, 1.0f * sunny); applySkyOcclusion(turf.shader, topDown); gridLight.apply(turf.shader, now.homes, now.work, float(current));
                const Vec3 eye = camera.eye(), to = camera.focus() - eye; const float reach = clampf(above * 1.6f + 5.0f, 5.0f, 22.0f); const Vec3 flat = Vec3{to.x, 0, to.z}.normalised();
                turf.draw(eye + flat * reach * 0.82f, reach, gQuality.blades, float(current), sky.wind, camera.viewProjection()); groundShader.bind();
            }
        };
        const bool water = !elsewhere && (layers & 0x10) && terrainView.hasWater(), soft = photo.on && photo.blur;
        if ((water || soft) && sceneCopy.begin(w, h, gQuality.mirror)) {
            drawSkyAndWorld(false);                       // nobody looks for single blades in a reflection
            sceneCopy.end(w, h);
        }
        drawSkyAndWorld();

        if (drawnToStage) stage.shade(camera, lit.sunDirection, elsewhere ? 1.0f : sunny, gQuality.shade);

        // Headlamps on the road.
        if (!elsewhere && (layers & 0x20) && now.day < 0.6f) {
            gl::Enable(gl::BLEND);
            gl::BlendFunc(gl::ONE, gl::ONE);
            gl::DepthMask(gl::FALSE_);
            beamShader.bind();
            beamShader.set("uViewProjection", camera.viewProjection()); beamShader.set("uBend", bend::on ? 1.0f : 0.0f);
            beamShader.set("uModel", Mat4::identity());
            beamShader.set("uStrength", 0.45f * (1.0f - now.day / 0.6f));
            agents.drawBeams();
            gl::DepthMask(gl::TRUE_);
            gl::Disable(gl::BLEND);
        }

        if (water) {
            gl::Enable(gl::BLEND);
            gl::BlendFunc(gl::SRC_ALPHA, gl::ONE_MINUS_SRC_ALPHA);
            // Water still tests depth but does not write it, so overlapping
            // surfaces blend instead of punching holes in each other.
            gl::DepthMask(gl::FALSE_);
            waterShader.bind();
            applyLighting(waterShader, lit, camera);
            applyShadows(waterShader, shadows, 1.0f * sunny);
            gridLight.apply(waterShader, now.homes, now.work, float(current));
            waterShader.set("uTime", float(current));
            waterShader.set("uFar", camera.farPlane());
            waterShader.set("uNearPlane", camera.nearPlane());
            waterShader.set("uWind", Vec2{sky.wind.x, sky.wind.z});
            sceneCopy.apply(waterShader);
            terrainView.drawWater();
            if (catastrophe.flooding()) catastrophe.drawFlood();
            gl::DepthMask(gl::TRUE_);
            gl::Disable(gl::BLEND);
        }

        // The network, drawn over the darkened town as if the ground were glass.
        if (CityLayers::underground(layer)) {
            gl::Clear(gl::DEPTH_BUFFER_BIT);
            groundShader.bind();
            applyLighting(groundShader, lit, camera);
            applyShadows(groundShader, shadows, 0.0f);
            cityLayers.drawPipes();
        }

        // --- rain and snow ---
        if (!elsewhere && (layers & 0x10) && layer == CityLayer::Normal) {
            precipitation.update(camera, sky, float(std::min(dt, 0.1f)));
            if (precipitation.active()) {
                gl::Enable(gl::BLEND);
                gl::BlendFunc(gl::SRC_ALPHA, gl::ONE_MINUS_SRC_ALPHA);
                gl::DepthMask(gl::FALSE_);
                groundShader.bind();
                applyLighting(groundShader, lit, camera);
                applyShadows(groundShader, shadows, 0.0f);
                groundShader.set("uTint", Vec4{1.0f, 1.0f, 1.0f, precipitation.opacity()});
                precipitation.draw();
                gl::DepthMask(gl::TRUE_);
                gl::Disable(gl::BLEND);
            }
        }

        // --- fire, smoke and flashing lights ---
        if (layers & 0x20) {
            const float t = float(city.elapsedDays * double(CitySimulation::kSecondsPerDay));
            particles.begin(camera, t);
            const Vec3 look = camera.focus();
            if (indoors) {} else if (elsewhere) away.effects(particles); else {
            // Traffic lights glow, so they can be read from up here.
            if (city.ages.age >= 2 && camera.distance() < 70.0f) agents.eachLamp(roads, [&](const Vec3& at, float facing, int which) {
                if (which > 2 || flat2(at - look) > 42.0f) return; static const Color glow[] = {{1.0f, 0.16f, 0.10f, 1}, {1.0f, 0.62f, 0.12f, 1}, {0.14f, 1.0f, 0.42f, 1}};
                const float a = facing * kDeg2Rad; particles.sprite(at + Vec3{std::sin(a) * 0.075f, 0.688f - 0.088f * float(which), std::cos(a) * 0.075f} * scale::kStreet, 0.055f + 0.0020f * camera.distance(), glow[which].withAlpha(0.55f), 1.0f, -1.0f);
            });
            // Fires in the early ages: a flicker, a glow and a thread of smoke.
            if (city.ages.age < 2) for (const BuildingInstance& b : registry.buildings()) {
                if (!b.def || !b.isComplete() || flat2(b.worldCentre - look) > 34.0f) continue;
                const std::string& id = b.def->id; Vec3 at; float size = 1.0f;
                if (id == "big_fire") { at = {0, 0.2f, 0}; size = 2.0f; } else if (id == "grow_stone_hut") at = {0.5f, 0.12f, 0.68f}; else if (id == "grow_stone_longhouse") at = {-0.8f, 0.12f, 0.67f}; else if (id == "grow_med_smithy") { at = {0.42f, 0.32f, -0.45f}; size = 0.8f; } else if (id == "painted_cave") at = {0.75f, 0.12f, 0.55f}; else if (id == "grow_stone_flint") at = {-0.35f, 0.12f, 0.5f}; else continue;
                { const float k = buildingmesh::standing(*b.def); at = at * k; size *= k; }
                const float a = float(b.rotation) * 90.0f * kDeg2Rad, dark = 1.0f - lit.sky.day, t = float(current) * 5.0f + float(b.id); const Vec3 p = b.worldCentre + Vec3{at.x * std::cos(a) + at.z * std::sin(a), at.y, -at.x * std::sin(a) + at.z * std::cos(a)};
                const float flick = 0.85f + 0.15f * std::sin(t) * std::sin(t * 1.7f);
                particles.sprite(p + Vec3{0, 0.04f * size, 0}, 0.34f * size * flick, Color{1.0f, 0.62f, 0.20f, 0.55f + 0.3f * dark}, 1.0f, -1.0f);
                if (dark > 0.1f) particles.sprite(p + Vec3{0, 0.1f, 0}, 4.0f * size * flick, Color{1.0f, 0.46f, 0.14f, 0.30f * dark}, 1.0f, -1.0f);
                for (int k = 0; k < 4; ++k) { const float u = std::fmod(float(current) * 0.16f + float(k) * 0.25f + float(b.id) * 0.13f, 1.0f); particles.sprite(p + Vec3{u * 0.5f, 0.2f + u * 1.9f * size, u * 0.2f}, (0.12f + u * 0.5f) * size, Color{0.45f, 0.43f, 0.41f, 0.20f * (1.0f - u)}, 0.0f, float(k)); }
            }
            for (const BuildingInstance& b : registry.buildings()) {
                if (!b.def || !b.isComplete()) continue;
                const float a = float(b.rotation) * 90.0f * kDeg2Rad;
                const Vec3 fx{std::cos(a), 0.0f, -std::sin(a)}, fz{std::sin(a), 0.0f, std::cos(a)};
                if (b.onFire) {
                    const float h = buildingmesh::estimateHeight(*b.def);
                    particles.fire(b.worldCentre, float(b.sizeX()) * 0.92f, float(b.sizeZ()) * 0.92f, h, b.fireIntensity, b.id);
                    particles.smoke(b.worldCentre + Vec3{0.0f, h, 0.0f}, 0.4f + b.fireIntensity, 5.0f, 1.0f, b.id);
                }
                // Coal stations smoke while they are running.
                if (b.def->id == "power_coal" && b.staffedJobs > 0 && (b.worldCentre - look).length() < 120.0f)
                    for (float side : {-0.3f, 0.3f})
                        particles.smoke(b.worldCentre + fx * (side * float(b.def->sizeX)) + fz * (-0.34f * float(b.def->sizeZ)) +
                                        Vec3{0.0f, 4.3f * buildingmesh::standing(*b.def), 0.0f}, 0.25f, 3.6f, 0.35f, b.id + int(side * 10.0f));
            }
            if (!inMenu) for (const Player::Beacon& b : player.beacons(world())) {
                const float h = b.heading * kDeg2Rad; const Vec3 f{std::sin(h), 0.0f, std::cos(h)};
                if (b.hose) { particles.spray(b.at + f * 0.1f + Vec3{0.0f, 0.40f, 0.0f}, b.to, 77); continue; }
                const bool flash = std::fmod(t * 2.6f, 1.0f) < 0.5f; const Vec3 side = Vec3{f.z, 0.0f, -f.x} * (flash ? -0.06f : 0.06f); const float roof = b.kind == Trouble::Crime ? 0.183f : b.kind == Trouble::Fire ? 0.352f : 0.324f;
                particles.sprite(b.at + side + Vec3{0.0f, roof, 0.0f}, 0.10f, flash && !region::uk() ? Color{1.0f, 0.22f, 0.16f, 1.0f} : Color{0.35f, 0.55f, 1.0f, 1.0f}, 1.0f, -1.0f);
                particles.sprite(b.at + side + Vec3{0.0f, roof, 0.0f}, 0.50f, flash && !region::uk() ? Color{1.0f, 0.12f, 0.08f, 0.35f + 0.3f * (1.0f - lit.sky.day)} : Color{0.15f, 0.32f, 1.0f, 0.35f + 0.3f * (1.0f - lit.sky.day)}, 1.0f, -1.0f);
            }
            for (const Responder& r : sim.emergencies().responders()) {
                if (r.state == Responder::State::Returning) continue;
                // Red one side, then blue the other.
                const bool left = std::fmod(t * 2.6f + float(r.incident), 1.0f) < 0.5f;
                const float h = r.heading * kDeg2Rad;
                const Vec3 side = Vec3{std::cos(h), 0.0f, -std::sin(h)} * (left ? -0.06f : 0.06f); const bool flash = left;
                const float roof = r.kind == Trouble::Crime ? 0.183f : r.kind == Trouble::Fire ? 0.352f : 0.324f;
                particles.sprite(r.position + side + Vec3{0.0f, roof, 0.0f}, 0.10f, flash && !region::uk() ? Color{1.0f, 0.22f, 0.16f, 1.0f} : Color{0.35f, 0.55f, 1.0f, 1.0f}, 1.0f, -1.0f);
                particles.sprite(r.position + side + Vec3{0.0f, roof, 0.0f}, 0.50f, flash && !region::uk() ? Color{1.0f, 0.12f, 0.08f, 0.35f + 0.3f * (1.0f - lit.sky.day)} : Color{0.15f, 0.32f, 1.0f, 0.35f + 0.3f * (1.0f - lit.sky.day)}, 1.0f, -1.0f);
                if (r.kind != Trouble::Fire || r.state != Responder::State::Working) continue;
                for (const Incident& i : sim.emergencies().incidents()) {
                    if (i.id != r.incident) continue;
                    const BuildingInstance& b = registry.buildings()[size_t(i.building)];
                    if (!b.def) continue;
                    const Vec3 road{float(i.road.x) + 0.5f, i.door.y, float(i.road.z) + 0.5f};
                    Vec3 in{i.door.x - road.x, 0.0f, i.door.z - road.z};
                    particles.spray(road + in.normalised() * 0.42f + Vec3{-in.z * 0.2f, 0.24f, in.x * 0.2f},
                                    b.worldCentre + Vec3{0.0f, buildingmesh::estimateHeight(*b.def) * 0.75f, 0.0f}, r.station);
                }
            }
            movers.lights(particles, 1.0f - lit.sky.day);
            boats.effects(particles, 1.0f - lit.sky.day);
            farms.effects(particles);
            if (hud.window() == Hud::Window::Junction && !inMenu && !photo.on) { const Coord j = hud.junction().at; const float y = roads.surfaceY(j) + 0.12f; for (int i = 0; i < 40; ++i) { const float a = float(i) / 40.0f * kTwoPi + float(current) * 0.5f; particles.sprite({float(j.x) + 0.5f + std::cos(a) * 0.72f, y, float(j.z) + 0.5f + std::sin(a) * 0.72f}, 0.06f, Color{1.0f, 0.75f, 0.2f, 0.9f}, 0.6f, -1.0f); } }
            catastrophe.effects(particles, city.disasters, *grid, 1.0f - lit.sky.day);
            rides.effects(particles, 1.0f - lit.sky.day); if (!inMenu) player.effects(particles, 1.0f - lit.sky.day);
            rockets.effects(particles, 1.0f - lit.sky.day);
            crowds.effects(particles, registry, city.music, 1.0f - lit.sky.day);
            }
            if (!particles.empty()) {
                gl::Enable(gl::BLEND);
                gl::BlendFunc(gl::ONE, gl::ONE_MINUS_SRC_ALPHA);
                gl::DepthMask(gl::FALSE_);
                gl::Disable(gl::CULL_FACE);
                particleShader.bind();
                applyLighting(particleShader, lit, camera);
                particles.draw();
                gl::Enable(gl::CULL_FACE);
                gl::DepthMask(gl::TRUE_);
                gl::Disable(gl::BLEND);
            }
        }

        if (drawnToStage) { { const bool portrait = !indoors && !elsewhere && faceOff < 0.42f && gQuality.shade > 0; stage.finish(gQuality.glow, portrait ? Vec4{camera.nearPlane(), camera.farPlane(), faceOff * 1.25f, smoothstepf(0.42f, 0.16f, faceOff)} : Vec4{}); } if (w != windowW || h != windowH) { w = windowW; h = windowH; gl::Viewport(0, 0, w, h); } gSpill = 0.0f; }

        // --- build tools ---
        if (!inMenu && !photo.on && !player.on() && !away.on()) {
            if (input.pressed(Key::F) && !input.ctrl()) stepIn(camera.focus(), 0);
            if (input.pressed(Key::T) && !input.ctrl()) hud.openWindow(hud.window() == Hud::Window::Weather ? Hud::Window::None : Hud::Window::Weather);
            if (input.pressed(Key::X) && !input.ctrl()) hud.openWindow(hud.window() == Hud::Window::Disasters ? Hud::Window::None : Hud::Window::Disasters);
            if (input.pressed(Key::G) && !input.ctrl()) hud.openWindow(hud.window() == Hud::Window::Ages ? Hud::Window::None : Hud::Window::Ages);
            if (input.pressed(Key::N) && !input.ctrl()) hud.openWindow(hud.window() == Hud::Window::Districts ? Hud::Window::None : Hud::Window::Districts);
            if (input.pressed(Key::L) && !input.ctrl()) hud.openWindow(hud.window() == Hud::Window::Lines ? Hud::Window::None : Hud::Window::Lines);
            if (input.pressed(Key::V) && !input.ctrl()) hud.toggleLayers();
            const Key categoryKeys[] = {Key::Num1, Key::Num2, Key::Num3, Key::Num4, Key::Num5,
                                        Key::Num6, Key::Num7, Key::Num8, Key::Num9, Key::Num0,
                                        Key::Minus, Key::Equals, Key::B};
            auto pickFrom = [&](BuildCategory c, int step) {
                const auto options = buildingdb::inCategory(c, city.level, city.ages.age);
                if (options.empty()) return;
                int at = 0;
                for (size_t i = 0; i < options.size(); ++i)
                    if (options[i] == placement.tool()) at = int(i) + step;
                const int n = int(options.size());
                placement.setTool(options[size_t(((at % n) + n) % n)]);
            };
            for (int i = 0; i < Hud::categoryCount() && !input.ctrl(); ++i)
                if (input.pressed(categoryKeys[i])) {
                    hud.openCategory(Hud::categoryAt(i));
                    pickFrom(Hud::categoryAt(i), 0);
                }
            if (hud.category() != BuildCategory::Count) {
                if (input.pressed(Key::LeftBracket))  pickFrom(hud.category(), -1);
                if (input.pressed(Key::RightBracket)) pickFrom(hud.category(), 1);
            }
            meet = [&](int index) {
                const AgentManager::Person p = agents.person(index);
                if (!p.valid) return;
                Hud::Citizen c;
                c.seed = p.seed;
                c.name = opinions::personName(p.seed);
                c.job = p.job;
                // Children on the street are children; anyone else is as old as they are.
                c.age = c.job == "Child" ? 6 + int(p.seed % 8u) : c.job == "Student" ? 14 + int(p.seed % 7u) : std::max(18, ageOf(p.seed));
                if (c.job == "Resident" && mayServe(p.seed) && city.forces.total() > 0) {
                    int most = 0; for (int k = 1; k < Forces::kServices; ++k) if (city.forces.serving[k] > city.forces.serving[most]) most = k;
                    const int pick = int(p.seed / 7u % 3u);
                    c.job = std::string("Serving in the ") + Forces::name(Service(city.forces.serving[pick] > 0 ? pick : most));
                }
                c.gift = giftText(giftOf(p.seed));
                for (const Band& b : city.music.bands) if (std::find(b.members.begin(), b.members.end(), p.seed) != b.members.end()) c.band = b.name();
                if (!p.name.empty()) { c.name = p.name; c.age = p.age; if (c.job == "Resident" || c.job == "Out shopping" || c.job == "Student" || c.job == "Child") c.job = p.work; c.family = p.family; c.looks = p.looks; c.flat = p.flat; }
                c.home = p.home;
                const auto& all = registry.buildings();
                if (p.home >= 0 && size_t(p.home) < all.size() && all[size_t(p.home)].def) {
                    const Opinion o = sim.opinionOf(all[size_t(p.home)], city);
                    // Neighbours do not all care about the same thing.
                    Topic about = o.worst;
                    const int other = int(p.seed % uint32_t(kTopics));
                    if (o.score[other] < opinions::kComplainAt) about = Topic(other);
                    c.stars = o.stars();
                    c.worst = about;
                    c.says = o.score[int(about)] < opinions::kComplainAt ? opinions::complaint(about, p.seed) : opinions::praise(p.seed);
                    if (c.family.empty()) c.job += ", lives in a " + all[size_t(p.home)].def->displayName;
                } else { c.stars = 1.0f; c.says = "I haven't got anywhere to live."; }
                hud.meet(std::move(c));
            };
            // With nothing in hand, a click asks about whatever is there.
            if (!placement.tool() && input.pressed(MouseButton::Left) && !hud.pointerOverUi()) {
                // People first: they are small, so give them some room.
                int who = -1;
                float closest = 16.0f * float(h) / 900.0f;
                const Mat4 vp = camera.viewProjection();
                for (int i = 0; i < agents.personCount() && camera.distance() < 60.0f; ++i) {
                    const AgentManager::Person p = agents.person(i);
                    if (!p.valid) continue;
                    const Vec4 c = vp * Vec4{bend::to(p.at) + Vec3{0.0f, 0.17f, 0.0f}, 1.0f};
                    if (c.w <= 0.1f) continue;
                    const float dx = (c.x / c.w * 0.5f + 0.5f) * float(w) - float(input.mouseX);
                    const float dy = (0.5f - c.y / c.w * 0.5f) * float(h) - float(input.mouseY);
                    const float d = std::sqrt(dx * dx + dy * dy);
                    if (d < closest) { closest = d; who = i; }
                }
                if (who >= 0) meet(who);
                // Then anything on wheels: ride along with it.
                if (who < 0 && camera.distance() < 60.0f) {
                    const auto near = [&](const Vec3& at) { const Vec4 c = vp * Vec4{bend::to(at) + Vec3{0, 0.15f, 0}, 1.0f}; return c.w <= 0.1f ? 1e9f : std::hypot((c.x / c.w * 0.5f + 0.5f) * float(w) - float(input.mouseX), (0.5f - c.y / c.w * 0.5f) * float(h) - float(input.mouseY)); };
                    float best = 20.0f * float(h) / 900.0f; Follow pick;
                    for (const auto& v : agents.traffic().sightings()) if (const float d = near(v.at); d < best) { best = d; pick.kind = Follow::Vehicle; pick.id = v.id; pick.heading = v.heading; }
                    for (const auto& v : street.riders()) if (const float d = near(v.at); d < best) { best = d; pick.kind = Follow::Bike; pick.id = v.id; pick.heading = v.heading; }
                    if (pick.kind != Follow::None) { follow = pick; who = 0; camera.setDistance(std::min(camera.distance(), 7.0f)); hud.notify("Riding along. Press Escape to stop.", current); }
                }
                const picking::Hit hit = who >= 0 ? picking::Hit{} : picking::pickTerrain(camera, *grid, input.mouseX, input.mouseY, w, h);
                const BuildingInstance* b = hit.valid ? registry.at(hit.tile) : nullptr;
                if (b) hud.inspect(b->id);
                else if (hit.valid && roads.isJunction(hit.tile) && who < 0) { hud.junction() = {hit.tile, roads.controlAt(hit.tile), roads.waysAt(hit.tile), false, 0.0f}; hud.openWindow(Hud::Window::Junction); }
                else if (hud.window() == Hud::Window::Junction) hud.openWindow(Hud::Window::None);
                else if (hud.window() == Hud::Window::Building) hud.openWindow(Hud::Window::None);
            }

            const int hadBuildings = registry.liveCount(), hadRoads = roads.tileCount() + roads.rails().count(); const int64_t hadFunds = city.funds;
            placement.update(input, camera, hud.pointerOverUi(), *grid, roads, registry,
                             terrainView, city, w, h);
            {
                const float loud = float(hud.settings().soundPercent) / 100.0f;
                const int more = registry.liveCount() - hadBuildings, longer = roads.tileCount() + roads.rails().count() - hadRoads;
                if (more > 0) sound.play(Sfx::Build, 0.8f * loud);
                else if (more < 0 || longer < 0) sound.play(Sfx::Demolish, (more < 0 ? 0.9f : 0.4f) * loud);
                else if (longer > 0) sound.play(Sfx::Road, 0.7f * loud);
                else if (city.funds < hadFunds) sound.play(Sfx::Plant, 0.6f * loud);
                else if (input.pressed(MouseButton::Left) && hud.pointerOverUi()) sound.play(Sfx::Click, 0.5f * loud);
                static int level = city.level;
                if (city.level > level) sound.play(Sfx::Fanfare, 0.8f * loud);
                level = city.level;
            }

            if (placement.hasGhost()) {
                gl::Enable(gl::BLEND);
                gl::BlendFunc(gl::SRC_ALPHA, gl::ONE_MINUS_SRC_ALPHA);
                gl::DepthMask(gl::FALSE_);
                groundShader.bind();
                applyLighting(groundShader, light, camera);   // always lit as by day
                const Color tint = placement.ghostTint();
                groundShader.set("uTint", Vec4{tint.r, tint.g, tint.b, tint.a});
                placement.ghost().draw();
                gl::DepthMask(gl::TRUE_);
                gl::Disable(gl::BLEND);
            }
        }

        // --- bus routes, while they are being drawn or looked at ---
        if (!inMenu && !photo.on && ((placement.tool() && placement.tool()->id == "bus_line") || hud.window() == Hud::Window::Lines)) {
            gl::Enable(gl::BLEND); gl::BlendFunc(gl::SRC_ALPHA, gl::ONE_MINUS_SRC_ALPHA);
            groundShader.bind(); applyLighting(groundShader, light, camera); groundShader.set("uTint", Vec4{1, 1, 1, 0.85f});
            street.drawRoutes(); gl::Disable(gl::BLEND);
        } else if (!inMenu && city.lines.drawing >= 0 && !(placement.tool() && placement.tool()->id == "bus_line")) city.lines.finish();

        // --- soft focus ---
        if (soft && sceneCopy.valid()) {
            static uint32_t whole = 0;
            if (whole == 0) gl::GenTextures(1, &whole);
            gl::ActiveTexture(gl::TEXTURE0); gl::BindTexture(gl::TEXTURE_2D, whole);
            for (auto [n, v] : {std::pair{gl::TEXTURE_MIN_FILTER, gl::LINEAR}, {gl::TEXTURE_MAG_FILTER, gl::LINEAR}, {gl::TEXTURE_WRAP_S, gl::CLAMP_TO_EDGE}, {gl::TEXTURE_WRAP_T, gl::CLAMP_TO_EDGE}}) gl::TexParameteri(gl::TEXTURE_2D, n, gl::GLint(v));
            gl::CopyTexImage2D(gl::TEXTURE_2D, 0, gl::RGBA8, 0, 0, w, h, 0);
            lensShader.bind(); sceneCopy.apply(lensShader);
            gl::ActiveTexture(gl::TEXTURE0); gl::BindTexture(gl::TEXTURE_2D, whole);
            lensShader.set("uPicture", 0); lensShader.set("uDepth", 5); lensShader.set("uTexel", Vec2{1.0f / float(w), 1.0f / float(h)});
            lensShader.set("uNear", camera.nearPlane()); lensShader.set("uFar", camera.farPlane()); lensShader.set("uFocus", camera.distance()); lensShader.set("uBlur", float(h) * 0.014f);
            gl::Disable(gl::DEPTH_TEST); gl::Disable(gl::CULL_FACE); gl::BindVertexArray(skyVao); gl::DrawArrays(gl::TRIANGLES, 0, 3); gl::BindVertexArray(0); gl::Enable(gl::CULL_FACE); gl::Enable(gl::DEPTH_TEST);
        }

        if (rideKind < 0 && !player.on() && !away.on()) camera.setFocus(steady);

        // --- interface ---
        if (photo.on && !inMenu) {
            hud.setClock(current);
            if (photo.take) {
                photo.take = false; std::error_code ec; const std::filesystem::path dir = std::filesystem::u8path(savegame::folder()) / "photos";
                std::filesystem::create_directories(dir, ec);
                std::filesystem::path file; do file = dir / (city.name + " " + std::to_string(++picture) + ".png"); while (std::filesystem::exists(file, ec));
                hud.notify(platform->saveScreenshot(file.u8string(), superSample) ? "Picture saved in the photos folder" : "Could not save the picture", current);
            } else if (layers & 0x40) {
                HudInput in; in.mouseX = input.mouseX; in.mouseY = input.mouseY; in.clicked = input.pressed(MouseButton::Left); in.held = input.down(MouseButton::Left); in.next = input.pressed(Key::Tab) && !input.shift(); in.previous = input.pressed(Key::Tab) && input.shift(); in.activate = input.pressed(Key::Enter);
                ui.begin(w, h); hud.drawPhoto(ui, city, sim, registry, thumbnails, photo, in, float(superSample)); ui.end();
                if (!photo.on) endPhoto();
            }
        } else if (inMenu) {
            ui.begin(w, h);
            const MainMenu::Action act = menu.draw(ui, input, hud.settings(), float(current), float(superSample));
            if (act == MainMenu::Action::NewCity || act == MainMenu::Action::LoadCity) {
                pending = act;
                MainMenu::drawWait(ui, act == MainMenu::Action::NewCity ? "Shaping the land" : "Opening your city");
            }
            ui.end();
            if (act == MainMenu::Action::Demo || act == MainMenu::Action::Back) {
                inMenu = false;
                if (!cityBehind) { hud.reset(); worthSaving = act == MainMenu::Action::Demo; cityBehind = true; lastSaved = current; }
            }
            if (act == MainMenu::Action::SettingsChanged) hud.settings().save(kSettingsFile);
            if (act == MainMenu::Action::RegionChanged) moveTo(menu.region());
            if (act == MainMenu::Action::Quit) break;
        } else if (player.on() || away.on()) {
            if (layers & 0x40) {
                hud.setClock(current); HudInput in; in.mouseX = keys.mouseX; in.mouseY = keys.mouseY; in.clicked = keys.pressed(MouseButton::Left) && (player.choosing() || room.choosing()); in.held = keys.down(MouseButton::Left); in.next = keys.pressed(Key::Tab) && !keys.shift(); in.previous = keys.pressed(Key::Tab) && keys.shift(); in.activate = keys.pressed(Key::Enter) && player.choosing();
                ui.begin(w, h); const HudActions act = hud.drawPlayer(ui, city, sim, registry, thumbnails, away.on() ? away.view() : room.on() ? room.view() : player.view(), !away.on() && !room.on() && player.mode() == Player::Mode::Walk, away.on() || player.craft() != Player::Craft::Helicopter, in, float(superSample)); ui.end(); if (act.answer >= 0 && playerClick) *playerClick = act.answer;
            }
        } else if (layers & 0x40) {
            hud.setClock(current);
            HudInput hudInput;
            hudInput.mouseX   = input.mouseX;
            hudInput.mouseY   = input.mouseY;
            hudInput.clicked  = input.pressed(MouseButton::Left);
            hudInput.held     = input.down(MouseButton::Left);
            hudInput.next     = input.pressed(Key::Tab) && !input.shift();
            hudInput.previous = input.pressed(Key::Tab) && input.shift();
            hudInput.activate = input.pressed(Key::Enter);
            hudInput.wheel    = input.wheel;

            if (!forcedUi.empty()) {
                if (forcedUi == "budget")   hud.openWindow(Hud::Window::Budget);
                if (forcedUi == "person") for (int i = 0; i < agents.personCount(); ++i) if (agents.person(i).valid) { meet(i); break; }
                if (forcedUi == "match") for (const BuildingInstance& b : registry.buildings()) if (Matches::seats(b) > 200) { hud.inspect(b.id); break; }
                if (forcedUi == "time") hud.openWindow(Hud::Window::Time);
                if (forcedUi == "ages") hud.openWindow(Hud::Window::Ages);
                if (forcedUi == "weather") hud.openWindow(Hud::Window::Weather);
                if (forcedUi == "disasters") hud.openWindow(Hud::Window::Disasters);
                if (forcedUi == "junction") { Coord best = Coord::invalid(); float near = 1e9f; for (int z = 0; z < grid->depth(); ++z) for (int x = 0; x < grid->width(); ++x) if (roads.isSignalised({x, z})) { const float d = std::hypot(float(x) - camera.focus().x, float(z) - camera.focus().z); if (d < near) { near = d; best = {x, z}; } } if (best.valid()) { hud.junction().at = best; hud.openWindow(Hud::Window::Junction); } }
                if (forcedUi == "districts") hud.openWindow(Hud::Window::Districts);
                if (forcedUi == "lines") hud.openWindow(Hud::Window::Lines);
                if (forcedUi == "fair")
                    for (const BuildingInstance& b : registry.buildings()) if (Funfair::holds(b)) { hud.inspect(b.id); break; }
                if (forcedUi == "space")
                    for (const BuildingInstance& b : registry.buildings()) if (b.def && b.def->id == "space_centre") { hud.inspect(b.id); break; }
                if (forcedUi == "travel")   hud.openWindow(Hud::Window::Travel);
                if (forcedUi == "base")
                    for (const BuildingInstance& b : registry.buildings()) if (Forces::of(b) != Service::Count) { hud.inspect(b.id); break; }
                if (forcedUi == "bands")    hud.openWindow(Hud::Window::Bands);
                if (forcedUi == "arena")
                    for (const BuildingInstance& b : registry.buildings()) if (MusicScene::seats(b) > 0) { hud.inspect(b.id); if (b.def->id == "concert_arena") break; }
                if (forcedUi == "menu")     hud.openWindow(Hud::Window::Menu);
                if (forcedUi == "people")   hud.openWindow(Hud::Window::People);
                if (forcedUi == "graves") for (const BuildingInstance& b : registry.buildings()) if (Families::plots(b)) { hud.inspect(b.id); break; }
                if (forcedUi == "family") { int32_t best = -1; int flat = 0, most = -1; for (const BuildingInstance& b : registry.buildings()) if (b.def && b.occupants > 0) for (int k = 0; k < Families::homesIn(b); ++k) { const Household h = city.families.at(registry, b.id, k, city.elapsedDays + city.clockOffset); int score = std::min(4, int(h.members.size())) * 2 + (h.books.due >= 0) * 4 + h.books.behind() * 2; for (const Account::Note& n : h.books.diary) score += n.what != Moment::None; if (score > most) { most = score; best = b.id; flat = k; } } hud.visit(best, flat); }
                if (forcedUi == "home")
                    for (const BuildingInstance& b : registry.buildings())
                        if (b.def && b.occupants > 0) { hud.inspect(b.id); break; }
                if (forcedUi == "settings") hud.openWindow(Hud::Window::Settings);
                if (forcedUi == "graphics") hud.openWindow(Hud::Window::Graphics);
                if (forcedUi == "shop")
                    for (const BuildingInstance& b : registry.buildings())
                        if (b.isShop() && b.takingsYesterday > 0) { hud.inspect(b.id); break; }
                for (int i = 0; i < Hud::categoryCount(); ++i)
                    if (forcedUi == Hud::shortcutFor(i)) hud.openCategory(Hud::categoryAt(i));
                forcedUi.clear();
            }
            // Pins: emergencies first, then homes with something to say, then
            // anything without electricity.
            {
                std::vector<Hud::Pin> pins;
                const Mat4 vp = camera.viewProjection();
                auto pin = [&](const BuildingInstance& b, Hud::PinKind kind) {
                    const float top = float(std::max(1, b.def->floors)) * 1.05f + 1.0f;
                    const Vec4 c = vp * Vec4{bend::to(b.worldCentre) + Vec3{0.0f, top, 0.0f}, 1.0f};
                    if (c.w <= 0.1f || pins.size() >= 90) return;
                    pins.push_back({(c.x / c.w * 0.5f + 0.5f) * float(w), (0.5f - c.y / c.w * 0.5f) * float(h), kind});
                };
                const auto& all = registry.buildings();
                for (const BuildingInstance& b : all)
                    if (b.def && !b.hasPower && b.def->powerDemand > 0.01f && b.isComplete()) pin(b, Hud::PinKind::Power);
                const CityOpinion& mood = sim.opinion();
                for (int t = 1; t < kTopics; ++t)
                    if (mood.unhappy[t] > 0.05f && mood.home[t] >= 0 && all[size_t(mood.home[t])].def)
                        pin(all[size_t(mood.home[t])], Hud::PinKind::Complaint);
                for (const Incident& i : sim.emergencies().incidents())
                    if (all[size_t(i.building)].def)
                        pin(all[size_t(i.building)], i.kind == Trouble::Fire ? Hud::PinKind::Fire
                            : i.kind == Trouble::Crime ? Hud::PinKind::Crime : Hud::PinKind::Medical);
                hud.setPins(std::move(pins));
            }
            if (hud.window() == Hud::Window::Person)
                for (int i = 0; i < agents.personCount(); ++i) { const AgentManager::Person p = agents.person(i); if (p.seed != hud.citizenSeed() || !p.mind) continue; std::string likes; for (const Mind::Memory& m : p.mind->memory) if (m.place >= 0 && std::fabs(m.liked) > 0.25f) { likes = (m.liked > 0 ? "Likes the " : "Did not enjoy the ") + m.name; if (m.liked > 0) break; } hud.think(p.mind->doing(p.inside), p.mind->thought(city.hour, weather.state().precipitation > 0.25f), likes, p.mind->need); break; }
            if (hud.window() == Hud::Window::Junction) { auto& j = hud.junction(); if (!roads.isJunction(j.at)) hud.openWindow(Hud::Window::None); else { j.control = roads.controlAt(j.at); j.ways = roads.waysAt(j.at); j.lights = roads.isSignalised(j.at); j.jam = roads.congestionAt(j.at); } }
            hud.setStatusLine(placement.statusLine());

            ui.begin(w, h);
            const HudActions act = hud.draw(ui, city, sim, registry, thumbnails, placement.tool(),
                                            gameSpeed, hudInput, float(superSample));
            if (act.toolCleared) placement.setTool(nullptr);
            if (act.tool)        placement.setTool(act.tool);
            if (act.speed >= 0.0f) gameSpeed = act.speed;
            if (act.passYears > 0) wantPass = act.passYears;
            if (act.stopPassing) passUntil = city.elapsedDays;
            if (act.settingsChanged) { hud.settings().save(kSettingsFile); static std::string asked = hud.settings().card; if (asked != hud.settings().card) { asked = hud.settings().card; for (const gpu::Card& c : cards) if (c.name == asked && !gpu::prefer(&c)) hud.notify("This system would not take that choice", current); } }
            if (act.save) save(false);
            if (act.load || act.mainMenu) {
                if (worthSaving) save(true);
                inMenu = true;
                menu.open(act.load ? MainMenu::Screen::Load : MainMenu::Screen::Title, true);
            }
            if (act.photo) wantPhoto = true;
            if (act.voyage) { const int cost = act.voyage == 1 ? 8000 : 20000; if (city.funds >= cost) { city.funds -= cost; letGo(); fly(act.voyage); } }
            if (act.advance) {
                city.ages.advance(); city.level = std::max(city.level, std::array<int, 5>{1, 2, 3, 5, 8}[size_t(city.ages.age)]); placement.setTool(nullptr); hud.closeCategory(); dressFor(); roads.refresh(*grid);
                agents.initialise(*grid, roads, grid->seed() ^ 0x4A9E ^ city.ages.age); agents.follow(*grid, roads, trafficPlan()); shopsAt = -1.0; lightsAt = -1.0e9;
                sim.announce(city, std::string("Welcome to the ") + Ages::name(city.ages.age), Ages::info(city.ages.age).opens, 1, camera.focus()); if (city.ages.age == int(Age::Machine)) sim.announce(city, "Time for electricity", "Build a power station, and brick houses will replace the old ones a few at a time", 0, camera.focus()); sound.play(Sfx::Fanfare, float(hud.settings().soundPercent) / 100.0f); sound.play(Sfx::Cheer, 0.7f * float(hud.settings().soundPercent) / 100.0f);
            }
            if (act.walk) { Vec3 where = camera.focus(); if (act.walkAs) for (int i = 0; i < agents.personCount(); ++i) if (const AgentManager::Person p = agents.person(i); p.valid && p.seed == act.walkAs) { where = p.at; city.life.age = p.age; city.life.sex = p.look.woman ? 2 : 1; city.life.partner = 0; city.life.together = 0; city.life.close = 0; } letGo(); stepIn(where, act.walkAs); }
            if (act.junction) { roads.setControl(hud.junction().at, hud.junction().control); roads.refresh(*grid); agents.follow(*grid, roads, trafficPlan()); sound.play(Sfx::Road, 0.6f * float(hud.settings().soundPercent) / 100.0f); }
            if (act.disaster >= 0) { if (city.disasters.begin(Calamity(act.disaster), *grid, registry)) { hud.openWindow(Hud::Window::None); if (gameSpeed <= 0.0f || gameSpeed > 1.0f) gameSpeed = 1.0f; const Disasters& d = city.disasters; camera.setFocus(d.kind == Calamity::Tornado ? d.from + d.heading * 18.0f : d.at); camera.setDistance(std::clamp(camera.distance(), 26.0f, 45.0f)); sayDisaster = true; } else hud.notify("There is nowhere here for that to happen", current); }
            if (act.rebuild) { const int back = city.disasters.rebuild(*grid, roads, registry, city.funds); hud.notify(back == 1 ? "One building stands again" : std::to_string(back) + " buildings stand again", current); sound.play(Sfx::Build, 0.8f * float(hud.settings().soundPercent) / 100.0f); }
            if (act.followPerson) { letGo(); follow.kind = Follow::Person; follow.id = hud.citizenSeed(); camera.setDistance(std::min(camera.distance(), 3.2f)); hud.notify("Following " + hud.citizenName() + ". Press Escape to stop.", current); }
            if (act.ride >= 0) { letGo(); rideKind = act.ride; rideAt = act.rideAt; hud.openWindow(Hud::Window::None); hud.notify("Hold tight! Press Escape to get off.", current); }
            if (act.quit) { ui.end(); break; }
            if (act.goTo) { camera.setFocus(act.place); if (camera.distance() > 26.0f) camera.setDistance(26.0f); }
            ui.end();
        }

        if (filmPictures) {
            // One frame of picture, and exactly as much sound.
            filmFrame.resize(size_t(w) * size_t(h) * 3); gl::PixelStorei(gl::PACK_ALIGNMENT, 1); gl::ReadPixels(0, 0, w, h, gl::RGB, gl::UNSIGNED_BYTE, filmFrame.data());
            if (std::fwrite(filmFrame.data(), 1, filmFrame.size(), filmPictures) != filmFrame.size()) break;
            const double upTo = double(filmed + 1) / double(filmRate) * 44100.0; const int n = int(upTo - filmHeard); filmHeard += n; filmAudio.resize(size_t(n) * 2);
            sound.render(filmAudio.data(), n); std::fwrite(filmAudio.data(), sizeof(float), filmAudio.size(), filmSound);
            if (++filmed >= int(filmSeconds * float(filmRate))) break;
        }
        if (input.pressed(Key::F12)) platform->saveScreenshot("cityscape-screenshot.png");

        // --- recording what is on the screen, thirty pictures a second ---
        const auto endTape = [&](const char* why) {
            const bool fine = tape.close(); sound.tape(false); platform->setWindowTitle(cfg.title); std::printf("recorded : %s, %.1f seconds\n", tapePath.c_str(), tape.seconds());
            hud.notify(fine ? std::string(why) + "Recording saved in the films folder" : "The recording could not be finished. The disk may be full.", current);
            if (fine) squeezing = std::async(std::launch::async, [path = tapePath] { return toMp4(path); });
        };
        static int recordStep = 0; const bool timed = recordFor > 0.0 && ((recordStep == 0 && current > 1.0) || (recordStep == 1 && tape.seconds() >= recordFor)); if (timed) ++recordStep;
        if ((keys.pressed(Key::F10) || timed) && !filmPictures) {
            if (tape.on()) endTape("");
            else {
                std::error_code ec; const std::filesystem::path dir = std::filesystem::u8path(savegame::folder()) / "films"; std::filesystem::create_directories(dir, ec);
                int number = 1; std::filesystem::path file; do file = dir / ((city.name.empty() ? std::string("Cityscape") : city.name) + " film " + std::to_string(number++) + ".avi"); while (std::filesystem::exists(file, ec));
                // Bigger than full HD is halved: it keeps up, and nobody can tell on a phone.
                const int half = windowW > 2100 ? 2 : 1; tapeW = windowW / half & ~1; tapeH = windowH / half & ~1; tapePath = file.u8string();
                if (tape.open(tapePath, tapeW, tapeH, 30, 88)) { sound.tape(true); tapeFrom = platform->now(); platform->setWindowTitle(cfg.title + " - recording, F10 to stop"); hud.notify("Recording. Press F10 to stop.", current); }
                else hud.notify("Could not start a recording in " + dir.u8string(), current);
            }
        } else if (tape.on()) {
            const std::vector<float> heard = sound.taped(); tape.sound(heard.data(), int(heard.size() / 2));
            // As many pictures as have come due: none if the game is quicker than the film, two if it is slower.
            const int due = int((platform->now() - tapeFrom) * 30.0) + 1 - tape.pictures(); const int half = windowW / 2 >= tapeW ? 2 : 1;
            if (windowW / half < tapeW || windowH / half < tapeH) endTape("The window changed size. ");
            else if (due > 0) {
                tapeFrame.resize(size_t(windowW) * size_t(windowH) * 3); gl::PixelStorei(gl::PACK_ALIGNMENT, 1); gl::ReadPixels(0, 0, windowW, windowH, gl::RGB, gl::UNSIGNED_BYTE, tapeFrame.data());
                const size_t from = size_t(windowW) * 3, to = size_t(tapeW) * 3; uint8_t* d = tapeFrame.data();
                for (size_t y = 0; y < size_t(tapeH); ++y) for (size_t x = 0; x < to; ++x) { const size_t dot = x / 3, c = x % 3; d[y * to + x] = half == 1 ? d[y * from + x] : uint8_t((d[y * 2 * from + dot * 6 + c] + d[y * 2 * from + dot * 6 + 3 + c] + d[(y * 2 + 1) * from + dot * 6 + c] + d[(y * 2 + 1) * from + dot * 6 + 3 + c] + 2) / 4); }
                bool fine = tape.picture(d); for (int k = 1; k < due && fine; ++k) fine = tape.again();
                if (!fine || tape.full()) endTape(fine ? "That is as long as one film can be. " : "");
            }
        }
        if (squeezing.valid() && squeezing.wait_for(std::chrono::seconds(0)) == std::future_status::ready) { const std::string made = squeezing.get(); if (!made.empty()) { std::printf("recorded : %s\n", made.c_str()); hud.notify("A smaller .mp4 of it is ready too", current); } }

        if (recordStep == 2 && !squeezing.valid()) break;

        if (filmBuffer) {
            // Something to look at while it films.
            int ww = 0, wh = 0; platform->drawableSize(ww, wh); gl::BindFramebuffer(gl::READ_FRAMEBUFFER, filmBuffer); gl::BindFramebuffer(gl::DRAW_FRAMEBUFFER, 0); gl::BlitFramebuffer(0, 0, filmW, filmH, 0, 0, ww, wh, gl::COLOR_BUFFER_BIT, gl::LINEAR); gl::BindFramebuffer(gl::FRAMEBUFFER, filmBuffer);
        }
        platform->present();
    }

    if (tape.on()) { tape.close(); std::printf("recorded : %s\n", tapePath.c_str()); }
    if (filmPictures) { std::fclose(filmPictures); std::fclose(filmSound); std::printf("filmed   : %d frames\n", filmed); }

    if (work.size() > 30) {
        std::vector<double> w(work.begin() + 20, work.end()); std::sort(w.begin(), w.end());
        std::printf("pace     : the game takes %.1f ms a frame, %.1f at the slowest one in twenty, %.1f at worst, before any drawing\n         :", w[w.size() / 2], w[w.size() * 19 / 20], w.back());
        for (const auto& l : laps) std::printf(" %s %.1f,", l.first, l.second / double(work.size() - 20)); std::printf("\n         : %.0f draws and %.1f million triangles a frame\n", double(Mesh::tally.calls) / double(work.size()), double(Mesh::tally.triangles) * 1e-6 / double(work.size()));
    }

    // Closing the window should never cost anyone their city.
    if (worthSaving && shotPath.empty() && city.population > 0) save(true);

    if (agents.purchases() > 0)
        std::printf("shoppers : %d went in and bought something, %d inside now\n",
                    agents.purchases(), agents.shoppersInside());

    if (!shotPath.empty()) {
        if (platform->saveScreenshot(shotPath, superSample))
            std::printf("wrote %s\n", shotPath.c_str());
        else std::fprintf(stderr, "could not write %s\n", shotPath.c_str());
    }
    return 0;
}
