// ---------------------------------------------------------------------------
//  Offscreen EGL backend.
//
//  Renders into a pbuffer with no display attached, so the game can be drawn
//  and screenshotted on a build machine. Used by tools/render_test to catch
//  visual regressions; not part of the shipping build.
//
//  EGL headers are not required: the handful of entry points used here are
//  declared locally and resolved with dlsym, which keeps this backend from
//  adding a build dependency on any platform.
// ---------------------------------------------------------------------------
#include "platform/platform.h"
#include "platform/gl.h"

#include <dlfcn.h>

#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <type_traits>

namespace cityscape {
namespace {

using EGLDisplay = void*;
using EGLConfig  = void*;
using EGLContext = void*;
using EGLSurface = void*;
using EGLint     = int;
using EGLenum    = unsigned int;
using EGLBoolean = unsigned int;

constexpr EGLenum EGL_OPENGL_API                      = 0x30A2;
constexpr EGLenum EGL_OPENGL_ES_API                   = 0x30A0;
constexpr EGLint  EGL_OPENGL_BIT                      = 0x0008;
constexpr EGLint  EGL_OPENGL_ES3_BIT                  = 0x0040;
constexpr EGLint  EGL_RENDERABLE_TYPE                 = 0x3040;
constexpr EGLint  EGL_SURFACE_TYPE                    = 0x3033;
constexpr EGLint  EGL_PBUFFER_BIT                     = 0x0001;
constexpr EGLint  EGL_RED_SIZE                        = 0x3024;
constexpr EGLint  EGL_GREEN_SIZE                      = 0x3023;
constexpr EGLint  EGL_BLUE_SIZE                       = 0x3022;
constexpr EGLint  EGL_ALPHA_SIZE                      = 0x3021;
constexpr EGLint  EGL_DEPTH_SIZE                      = 0x3025;
constexpr EGLint  EGL_NONE                            = 0x3038;
constexpr EGLint  EGL_WIDTH                           = 0x3057;
constexpr EGLint  EGL_HEIGHT                          = 0x3056;
constexpr EGLint  EGL_CONTEXT_MAJOR_VERSION           = 0x3098;
constexpr EGLint  EGL_CONTEXT_MINOR_VERSION           = 0x30FB;
constexpr EGLint  EGL_CONTEXT_OPENGL_PROFILE_MASK     = 0x30FD;
constexpr EGLint  EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT = 0x0001;

struct Egl {
    void* lib = nullptr;
    EGLDisplay (*GetDisplay)(void*) = nullptr;
    EGLBoolean (*Initialize)(EGLDisplay, EGLint*, EGLint*) = nullptr;
    EGLBoolean (*Terminate)(EGLDisplay) = nullptr;
    EGLBoolean (*ChooseConfig)(EGLDisplay, const EGLint*, EGLConfig*, EGLint, EGLint*) = nullptr;
    EGLBoolean (*BindAPI)(EGLenum) = nullptr;
    EGLContext (*CreateContext)(EGLDisplay, EGLConfig, EGLContext, const EGLint*) = nullptr;
    EGLBoolean (*DestroyContext)(EGLDisplay, EGLContext) = nullptr;
    EGLSurface (*CreatePbufferSurface)(EGLDisplay, EGLConfig, const EGLint*) = nullptr;
    EGLBoolean (*DestroySurface)(EGLDisplay, EGLSurface) = nullptr;
    EGLBoolean (*MakeCurrent)(EGLDisplay, EGLSurface, EGLSurface, EGLContext) = nullptr;
    EGLint     (*GetError)() = nullptr;
    void*      (*GetProcAddress)(const char*) = nullptr;

    bool open(std::string& error) {
        lib = dlopen("libEGL.so.1", RTLD_LAZY | RTLD_GLOBAL);
        if (!lib) lib = dlopen("libEGL.so", RTLD_LAZY | RTLD_GLOBAL);
        if (!lib) { error = "libEGL could not be loaded"; return false; }

        auto sym = [&](auto& fn, const char* name) {
            fn = reinterpret_cast<std::decay_t<decltype(fn)>>(dlsym(lib, name));
            return fn != nullptr;
        };
        const bool ok =
            sym(GetDisplay, "eglGetDisplay") && sym(Initialize, "eglInitialize") &&
            sym(Terminate, "eglTerminate") && sym(ChooseConfig, "eglChooseConfig") &&
            sym(BindAPI, "eglBindAPI") && sym(CreateContext, "eglCreateContext") &&
            sym(DestroyContext, "eglDestroyContext") &&
            sym(CreatePbufferSurface, "eglCreatePbufferSurface") &&
            sym(DestroySurface, "eglDestroySurface") && sym(MakeCurrent, "eglMakeCurrent") &&
            sym(GetError, "eglGetError") && sym(GetProcAddress, "eglGetProcAddress");
        if (!ok) error = "libEGL is missing required entry points";
        return ok;
    }
};

class HeadlessPlatform final : public Platform {
public:
    HeadlessPlatform(Egl egl, EGLDisplay dpy, EGLContext ctx, EGLSurface surf,
                     int w, int h, bool desktopGl)
        : egl_(egl), display_(dpy), context_(ctx), surface_(surf),
          width_(w), height_(h), desktopGl_(desktopGl) {
        // Render tests say how long to run via the environment, so the same
        // binary can produce a single frame or a short sequence.
        if (const char* n = std::getenv("CITYSCAPE_FRAMES")) {
            const long long parsed = std::strtoll(n, nullptr, 10);
            if (parsed > 0) maxFrames_ = parsed;
        }
    }

    ~HeadlessPlatform() override {
        if (display_) {
            egl_.MakeCurrent(display_, nullptr, nullptr, nullptr);
            if (surface_) egl_.DestroySurface(display_, surface_);
            if (context_) egl_.DestroyContext(display_, context_);
            egl_.Terminate(display_);
        }
    }

    // There is nobody at the keyboard, so the frame counter decides when to
    // stop. tools/render_test sets the number of frames it wants.
    bool pumpEvents(InputState& in) override {
        in.textInput.clear();
        in.wheel = 0.0f;
        in.mouseDX = in.mouseDY = 0;
        std::fill(std::begin(in.keyPressed),  std::end(in.keyPressed),  false);
        std::fill(std::begin(in.keyReleased), std::end(in.keyReleased), false);
        std::fill(std::begin(in.mousePressed),  std::end(in.mousePressed),  false);
        std::fill(std::begin(in.mouseReleased), std::end(in.mouseReleased), false);
        return ++frame_ <= maxFrames_;
    }

    void present() override { gl::Finish(); simulatedTime_ += 1.0 / 60.0; }

    // Wall-clock time would make screenshots differ run to run, so the clock
    // advances by exactly one frame each present instead.
    double now() const override { return simulatedTime_; }

    void drawableSize(int& w, int& h) const override { w = width_; h = height_; }

    void setWindowTitle(const std::string&) override {}
    void setFullscreen(bool) override {}
    void setRelativeMouse(bool) override {}
    bool startAudio(AudioCallback, void*, int) override { return false; }
    void stopAudio() override {}

    const char* backendName() const override {
        return desktopGl_ ? "EGL offscreen (desktop GL)" : "EGL offscreen (GLES)";
    }

    void setMaxFrames(long long n) { maxFrames_ = n; }

private:
    Egl        egl_;
    EGLDisplay display_ = nullptr;
    EGLContext context_ = nullptr;
    EGLSurface surface_ = nullptr;
    int        width_   = 0;
    int        height_  = 0;
    bool       desktopGl_ = false;
    long long  frame_     = 0;
    long long  maxFrames_ = 1;
    double     simulatedTime_ = 0.0;
};

} // namespace

#ifdef CITYSCAPE_HEADLESS

std::unique_ptr<Platform> Platform::create(const WindowConfig& cfg, std::string& error) {
    Egl egl;
    if (!egl.open(error)) return nullptr;

    EGLDisplay dpy = egl.GetDisplay(nullptr);
    EGLint major = 0, minor = 0;
    if (!egl.Initialize(dpy, &major, &minor)) {
        error = "eglInitialize failed -- try EGL_PLATFORM=surfaceless";
        return nullptr;
    }

    // Desktop GL keeps the shader dialect identical to the shipping build, so
    // prefer it and only fall back to ES where the driver has no desktop GL.
    struct Attempt { EGLenum api; EGLint bit; int major; int minor; bool desktop; };
    const Attempt attempts[] = {
        { EGL_OPENGL_API,    EGL_OPENGL_BIT,     3, 3, true  },
        { EGL_OPENGL_ES_API, EGL_OPENGL_ES3_BIT, 3, 0, false },
    };

    for (const Attempt& a : attempts) {
        if (!egl.BindAPI(a.api)) continue;

        const EGLint configAttribs[] = {
            EGL_SURFACE_TYPE,    EGL_PBUFFER_BIT,
            EGL_RENDERABLE_TYPE, a.bit,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
            EGL_DEPTH_SIZE, 24,
            EGL_NONE
        };
        EGLConfig config = nullptr;
        EGLint matched = 0;
        if (!egl.ChooseConfig(dpy, configAttribs, &config, 1, &matched) || matched == 0)
            continue;

        EGLint contextAttribs[9];
        int n = 0;
        contextAttribs[n++] = EGL_CONTEXT_MAJOR_VERSION; contextAttribs[n++] = a.major;
        contextAttribs[n++] = EGL_CONTEXT_MINOR_VERSION; contextAttribs[n++] = a.minor;
        if (a.desktop) {
            contextAttribs[n++] = EGL_CONTEXT_OPENGL_PROFILE_MASK;
            contextAttribs[n++] = EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT;
        }
        contextAttribs[n++] = EGL_NONE;

        EGLContext ctx = egl.CreateContext(dpy, config, nullptr, contextAttribs);
        if (!ctx) continue;

        const EGLint surfaceAttribs[] = {
            EGL_WIDTH, cfg.width, EGL_HEIGHT, cfg.height, EGL_NONE
        };
        EGLSurface surf = egl.CreatePbufferSurface(dpy, config, surfaceAttribs);
        if (!surf) { egl.DestroyContext(dpy, ctx); continue; }

        if (!egl.MakeCurrent(dpy, surf, surf, ctx)) {
            egl.DestroySurface(dpy, surf);
            egl.DestroyContext(dpy, ctx);
            continue;
        }

        const char* missing = nullptr;
        if (!gl::load(reinterpret_cast<gl::ProcLoader>(egl.GetProcAddress), &missing)) {
            error = std::string("offscreen context is missing ") +
                    (missing ? missing : "a GL function");
            egl.MakeCurrent(dpy, nullptr, nullptr, nullptr);
            egl.DestroySurface(dpy, surf);
            egl.DestroyContext(dpy, ctx);
            continue;
        }

        std::fprintf(stderr, "[headless] EGL %d.%d, %s, %s\n", major, minor,
                     a.desktop ? "desktop GL 3.3 core" : "GLES 3.0",
                     reinterpret_cast<const char*>(gl::GetString(gl::VERSION)));
        return std::make_unique<HeadlessPlatform>(egl, dpy, ctx, surf,
                                                  cfg.width, cfg.height, a.desktop);
    }

    error = "no offscreen GL context could be created";
    egl.Terminate(dpy);
    return nullptr;
}

#endif // CITYSCAPE_HEADLESS

} // namespace cityscape
