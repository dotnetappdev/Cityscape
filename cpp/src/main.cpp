// ---------------------------------------------------------------------------
//  Cityscape entry point.
// ---------------------------------------------------------------------------
#include "platform/platform.h"
#include "platform/gl.h"
#include "render/camera.h"
#include "render/shader.h"
#include "render/shaders.h"
#include "world/terrain.h"
#include "world/terrain_renderer.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

using namespace cityscape;

namespace {

struct Lighting {
    Vec3  sunDirection{0.42f, 0.78f, 0.46f};   // towards the sun
    Color sunColor   = palette::hex("FFE9C4");
    Color skyColor   = palette::hex("5E7E9E");
    Color groundColor= palette::hex("3C3A33");
    Color fogColor   = palette::hex("A8BBCB");
    float fogDensity = 0.0032f;
};

void applyLighting(const Shader& shader, const Lighting& light, const Camera& camera) {
    shader.set("uSunDirection", light.sunDirection.normalised());
    shader.set("uSunColor",     Vec3{light.sunColor.r, light.sunColor.g, light.sunColor.b});
    shader.set("uSkyColor",     Vec3{light.skyColor.r, light.skyColor.g, light.skyColor.b});
    shader.set("uGroundColor",  Vec3{light.groundColor.r, light.groundColor.g, light.groundColor.b});
    shader.set("uFogColor",     Vec3{light.fogColor.r, light.fogColor.g, light.fogColor.b});
    shader.set("uFogDensity",   light.fogDensity);
    shader.set("uCameraPos",    camera.eye());
    shader.set("uViewProjection", camera.viewProjection());
    shader.set("uModel",          Mat4::identity());
}

} // namespace

int main(int argc, char** argv) {
    WindowConfig cfg;
    cfg.title = "Cityscape";

    TerrainSettings terrainSettings;
    std::string shotPath;

    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        if      (!std::strcmp(a, "--shot")   && i + 1 < argc) shotPath = argv[++i];
        else if (!std::strcmp(a, "--width")  && i + 1 < argc) cfg.width  = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--height") && i + 1 < argc) cfg.height = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--seed")   && i + 1 < argc) terrainSettings.seed = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--map")    && i + 1 < argc) {
            terrainSettings.width = terrainSettings.depth = std::atoi(argv[++i]);
        }
        else if (!std::strcmp(a, "--no-vsync"))   cfg.vsync = false;
        else if (!std::strcmp(a, "--fullscreen")) cfg.fullscreen = true;
    }

    std::string error;
    auto platform = Platform::create(cfg, error);
    if (!platform) {
        std::fprintf(stderr, "Cityscape could not start: %s\n", error.c_str());
        return 1;
    }

    std::printf("backend  : %s\n", platform->backendName());
    std::printf("renderer : %s\n", reinterpret_cast<const char*>(gl::GetString(gl::RENDERER)));
    std::printf("GL       : %s\n", reinterpret_cast<const char*>(gl::GetString(gl::VERSION)));

    Shader groundShader, waterShader;
    if (!groundShader.build("vertex-color-lit", shaders::kVertexColorLitVS,
                            shaders::kVertexColorLitFS, error) ||
        !waterShader.build("water", shaders::kWaterVS, shaders::kWaterFS, error)) {
        std::fprintf(stderr, "shader build failed:\n%s\n", error.c_str());
        return 2;
    }

    GenerationReport report;
    auto grid = terrain::generate(terrainSettings, &report);
    std::printf("map      : %dx%d seed %d, %d rivers, %d%% water\n",
                grid->width(), grid->depth(), terrainSettings.seed,
                report.riversCarved, int(report.waterShare * 100.0f + 0.5f));

    TerrainRenderer terrainView;
    terrainView.build(*grid);

    Camera camera;
    const Coord start = report.startingSite;
    camera.setFocus({float(start.x) + 0.5f,
                     grid->sampleHeight(float(start.x) + 0.5f, float(start.z) + 0.5f),
                     float(start.z) + 0.5f});
    camera.setDistance(110.0f);
    camera.setYaw(35.0f);
    camera.setPitch(34.0f);

    const Lighting light;

    gl::Enable(gl::DEPTH_TEST);
    gl::DepthFunc(gl::LEQUAL);
    gl::Enable(gl::CULL_FACE);
    gl::CullFace(gl::BACK);
    gl::FrontFace(gl::CCW);

    InputState input;
    double previous = platform->now();

    while (platform->pumpEvents(input)) {
        const double current = platform->now();
        const float dt = float(current - previous);
        previous = current;

        if (input.pressed(Key::Escape)) break;

        // --- camera controls ---
        const float panSpeed = 900.0f * dt;
        if (input.down(Key::W) || input.down(Key::Up))    camera.pan(0.0f,  panSpeed);
        if (input.down(Key::S) || input.down(Key::Down))  camera.pan(0.0f, -panSpeed);
        if (input.down(Key::A) || input.down(Key::Left))  camera.pan(-panSpeed, 0.0f);
        if (input.down(Key::D) || input.down(Key::Right)) camera.pan( panSpeed, 0.0f);
        if (input.down(Key::Q)) camera.orbit(-90.0f * dt, 0.0f);
        if (input.down(Key::E)) camera.orbit( 90.0f * dt, 0.0f);
        if (input.wheel != 0.0f) camera.zoom(input.wheel);
        if (input.down(MouseButton::Right))
            camera.orbit(float(input.mouseDX) * 0.25f, float(-input.mouseDY) * 0.2f);
        camera.clampFocus(0.0f, float(grid->width()), 0.0f, float(grid->depth()));

        int w = 0, h = 0;
        platform->drawableSize(w, h);
        camera.setViewport(w, h);
        gl::Viewport(0, 0, w, h);

        gl::ClearColor(light.fogColor.r, light.fogColor.g, light.fogColor.b, 1.0f);
        gl::Clear(gl::COLOR_BUFFER_BIT | gl::DEPTH_BUFFER_BIT);

        // Opaque ground first, so the blended water has something to sit on.
        gl::Disable(gl::BLEND);
        gl::DepthMask(gl::TRUE_);
        groundShader.bind();
        applyLighting(groundShader, light, camera);
        terrainView.drawGround();

        if (terrainView.hasWater()) {
            gl::Enable(gl::BLEND);
            gl::BlendFunc(gl::SRC_ALPHA, gl::ONE_MINUS_SRC_ALPHA);
            // Water still tests depth but does not write it, so overlapping
            // surfaces blend instead of punching holes in each other.
            gl::DepthMask(gl::FALSE_);
            waterShader.bind();
            applyLighting(waterShader, light, camera);
            waterShader.set("uTime", float(current));
            terrainView.drawWater();
            gl::DepthMask(gl::TRUE_);
            gl::Disable(gl::BLEND);
        }

        if (input.pressed(Key::F12)) platform->saveScreenshot("cityscape-screenshot.png");

        platform->present();
    }

    if (!shotPath.empty()) {
        if (platform->saveScreenshot(shotPath)) std::printf("wrote %s\n", shotPath.c_str());
        else std::fprintf(stderr, "could not write %s\n", shotPath.c_str());
    }
    return 0;
}
