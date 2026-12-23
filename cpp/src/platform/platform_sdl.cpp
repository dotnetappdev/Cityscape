// ---------------------------------------------------------------------------
//  SDL2 platform backend -- the shipping build on Windows, macOS and Linux.
// ---------------------------------------------------------------------------
#include "platform/platform.h"
#include "platform/gl.h"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <cstdio>

namespace cityscape {
namespace {

// SDL scancode -> logical Key. Built once; anything unlisted stays Unknown.
const std::array<Key, SDL_NUM_SCANCODES>& scancodeTable() {
    static std::array<Key, SDL_NUM_SCANCODES> table = [] {
        std::array<Key, SDL_NUM_SCANCODES> t{};
        t.fill(Key::Unknown);
        auto set = [&t](SDL_Scancode sc, Key k) { t[sc] = k; };

        set(SDL_SCANCODE_A, Key::A); set(SDL_SCANCODE_B, Key::B); set(SDL_SCANCODE_C, Key::C);
        set(SDL_SCANCODE_D, Key::D); set(SDL_SCANCODE_E, Key::E); set(SDL_SCANCODE_F, Key::F);
        set(SDL_SCANCODE_G, Key::G); set(SDL_SCANCODE_H, Key::H); set(SDL_SCANCODE_I, Key::I);
        set(SDL_SCANCODE_J, Key::J); set(SDL_SCANCODE_K, Key::K); set(SDL_SCANCODE_L, Key::L);
        set(SDL_SCANCODE_M, Key::M); set(SDL_SCANCODE_N, Key::N); set(SDL_SCANCODE_O, Key::O);
        set(SDL_SCANCODE_P, Key::P); set(SDL_SCANCODE_Q, Key::Q); set(SDL_SCANCODE_R, Key::R);
        set(SDL_SCANCODE_S, Key::S); set(SDL_SCANCODE_T, Key::T); set(SDL_SCANCODE_U, Key::U);
        set(SDL_SCANCODE_V, Key::V); set(SDL_SCANCODE_W, Key::W); set(SDL_SCANCODE_X, Key::X);
        set(SDL_SCANCODE_Y, Key::Y); set(SDL_SCANCODE_Z, Key::Z);

        set(SDL_SCANCODE_0, Key::Num0); set(SDL_SCANCODE_1, Key::Num1);
        set(SDL_SCANCODE_2, Key::Num2); set(SDL_SCANCODE_3, Key::Num3);
        set(SDL_SCANCODE_4, Key::Num4); set(SDL_SCANCODE_5, Key::Num5);
        set(SDL_SCANCODE_6, Key::Num6); set(SDL_SCANCODE_7, Key::Num7);
        set(SDL_SCANCODE_8, Key::Num8); set(SDL_SCANCODE_9, Key::Num9);

        set(SDL_SCANCODE_F1, Key::F1); set(SDL_SCANCODE_F2, Key::F2);
        set(SDL_SCANCODE_F3, Key::F3); set(SDL_SCANCODE_F4, Key::F4);
        set(SDL_SCANCODE_F5, Key::F5); set(SDL_SCANCODE_F6, Key::F6);
        set(SDL_SCANCODE_F7, Key::F7); set(SDL_SCANCODE_F8, Key::F8);
        set(SDL_SCANCODE_F9, Key::F9); set(SDL_SCANCODE_F10, Key::F10);
        set(SDL_SCANCODE_F11, Key::F11); set(SDL_SCANCODE_F12, Key::F12);

        set(SDL_SCANCODE_LEFT, Key::Left);   set(SDL_SCANCODE_RIGHT, Key::Right);
        set(SDL_SCANCODE_UP, Key::Up);       set(SDL_SCANCODE_DOWN, Key::Down);

        set(SDL_SCANCODE_SPACE, Key::Space);         set(SDL_SCANCODE_RETURN, Key::Enter);
        set(SDL_SCANCODE_KP_ENTER, Key::Enter);      set(SDL_SCANCODE_ESCAPE, Key::Escape);
        set(SDL_SCANCODE_TAB, Key::Tab);             set(SDL_SCANCODE_BACKSPACE, Key::Backspace);
        set(SDL_SCANCODE_DELETE, Key::Delete);

        set(SDL_SCANCODE_LSHIFT, Key::LeftShift);    set(SDL_SCANCODE_RSHIFT, Key::RightShift);
        set(SDL_SCANCODE_LCTRL, Key::LeftCtrl);      set(SDL_SCANCODE_RCTRL, Key::RightCtrl);
        set(SDL_SCANCODE_LALT, Key::LeftAlt);        set(SDL_SCANCODE_RALT, Key::RightAlt);

        set(SDL_SCANCODE_MINUS, Key::Minus);         set(SDL_SCANCODE_EQUALS, Key::Equals);
        set(SDL_SCANCODE_LEFTBRACKET, Key::LeftBracket);
        set(SDL_SCANCODE_RIGHTBRACKET, Key::RightBracket);
        set(SDL_SCANCODE_COMMA, Key::Comma);         set(SDL_SCANCODE_PERIOD, Key::Period);
        set(SDL_SCANCODE_SLASH, Key::Slash);         set(SDL_SCANCODE_GRAVE, Key::Grave);
        return t;
    }();
    return table;
}

size_t mouseIndex(Uint8 sdlButton) {
    switch (sdlButton) {
        case SDL_BUTTON_LEFT:   return size_t(MouseButton::Left);
        case SDL_BUTTON_MIDDLE: return size_t(MouseButton::Middle);
        case SDL_BUTTON_RIGHT:  return size_t(MouseButton::Right);
        default:                return size_t(MouseButton::Count);
    }
}

class SdlPlatform final : public Platform {
public:
    SdlPlatform(SDL_Window* win, SDL_GLContext ctx)
        : window_(win), context_(ctx), start_(SDL_GetPerformanceCounter()),
          freq_(double(SDL_GetPerformanceFrequency())) {}

    ~SdlPlatform() override {
        stopAudio();
        if (context_) SDL_GL_DeleteContext(context_);
        if (window_)  SDL_DestroyWindow(window_);
        SDL_Quit();
    }

    bool pumpEvents(InputState& in) override {
        // Edge flags describe one frame only; levels persist.
        std::fill(std::begin(in.keyPressed),  std::end(in.keyPressed),  false);
        std::fill(std::begin(in.keyReleased), std::end(in.keyReleased), false);
        std::fill(std::begin(in.mousePressed),  std::end(in.mousePressed),  false);
        std::fill(std::begin(in.mouseReleased), std::end(in.mouseReleased), false);
        in.textInput.clear();
        in.wheel = 0.0f;
        in.mouseDX = in.mouseDY = 0;

        bool running = true;
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
                case SDL_QUIT:
                    running = false;
                    break;

                case SDL_KEYDOWN:
                case SDL_KEYUP: {
                    if (ev.key.repeat) break;   // held keys are read from keyDown
                    const SDL_Scancode sc = ev.key.keysym.scancode;
                    if (sc < 0 || sc >= SDL_NUM_SCANCODES) break;
                    const Key k = scancodeTable()[sc];
                    if (k == Key::Unknown) break;
                    const size_t i = size_t(k);
                    const bool isDown = (ev.type == SDL_KEYDOWN);
                    if (isDown && !in.keyDown[i]) in.keyPressed[i]  = true;
                    if (!isDown && in.keyDown[i]) in.keyReleased[i] = true;
                    in.keyDown[i] = isDown;
                    break;
                }

                case SDL_MOUSEBUTTONDOWN:
                case SDL_MOUSEBUTTONUP: {
                    const size_t i = mouseIndex(ev.button.button);
                    if (i >= size_t(MouseButton::Count)) break;
                    const bool isDown = (ev.type == SDL_MOUSEBUTTONDOWN);
                    if (isDown && !in.mouseDown[i]) in.mousePressed[i]  = true;
                    if (!isDown && in.mouseDown[i]) in.mouseReleased[i] = true;
                    in.mouseDown[i] = isDown;
                    break;
                }

                case SDL_MOUSEMOTION:
                {
                    // The interface is laid out in drawable pixels, which on a
                    // high-density screen are not the pixels SDL reports.
                    int ww = 1, wh = 1, dw = 1, dh = 1;
                    SDL_GetWindowSize(window_, &ww, &wh);
                    SDL_GL_GetDrawableSize(window_, &dw, &dh);
                    in.mouseX = ev.motion.x * dw / std::max(1, ww);
                    in.mouseY = ev.motion.y * dh / std::max(1, wh);
                }
                    in.mouseDX += ev.motion.xrel;
                    in.mouseDY += ev.motion.yrel;
                    break;

                case SDL_MOUSEWHEEL: {
                    float amount = ev.wheel.preciseY;
                    if (ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) amount = -amount;
                    in.wheel += amount;
                    break;
                }

                case SDL_TEXTINPUT:
                    in.textInput += ev.text.text;
                    break;

                case SDL_WINDOWEVENT:
                    if (ev.window.event == SDL_WINDOWEVENT_CLOSE &&
                        ev.window.windowID == SDL_GetWindowID(window_))
                        running = false;
                    break;

                default:
                    break;
            }
        }
        return running;
    }

    void present() override { SDL_GL_SwapWindow(window_); }

    double now() const override {
        return double(SDL_GetPerformanceCounter() - start_) / freq_;
    }

    void drawableSize(int& w, int& h) const override {
        SDL_GL_GetDrawableSize(window_, &w, &h);
    }

    void setWindowTitle(const std::string& title) override {
        SDL_SetWindowTitle(window_, title.c_str());
    }

    void setFullscreen(bool on) override {
        SDL_SetWindowFullscreen(window_, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    }

    bool focused() const override { return (SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) != 0; }
    bool hidden() const override { return (SDL_GetWindowFlags(window_) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0; }

    void setRelativeMouse(bool on) override {
        SDL_SetRelativeMouseMode(on ? SDL_TRUE : SDL_FALSE);
    }

    bool startAudio(AudioCallback cb, void* user, int sampleRate) override {
        if (audioDevice_) stopAudio();
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            std::fprintf(stderr, "[audio] %s\n", SDL_GetError());
            return false;
        }
        callback_ = cb;
        callbackUser_ = user;

        SDL_AudioSpec want{};
        want.freq     = sampleRate;
        want.format   = AUDIO_F32SYS;
        want.channels = 2;
        want.samples  = 1024;
        want.userdata = this;
        want.callback = [](void* self, Uint8* stream, int bytes) {
            auto* p = static_cast<SdlPlatform*>(self);
            auto* out = reinterpret_cast<float*>(stream);
            const int frames = bytes / int(sizeof(float) * 2);
            if (p->callback_) p->callback_(out, frames, p->callbackUser_);
            else              std::memset(stream, 0, size_t(bytes));
        };

        SDL_AudioSpec got{};
        audioDevice_ = SDL_OpenAudioDevice(nullptr, 0, &want, &got,
                                           SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
        if (!audioDevice_) {
            std::fprintf(stderr, "[audio] open failed: %s\n", SDL_GetError());
            return false;
        }
        SDL_PauseAudioDevice(audioDevice_, 0);
        return true;
    }

    void stopAudio() override {
        if (!audioDevice_) return;
        SDL_CloseAudioDevice(audioDevice_);
        audioDevice_ = 0;
        callback_ = nullptr;
    }

    const char* backendName() const override { return "SDL2"; }

private:
    SDL_Window*       window_  = nullptr;
    SDL_GLContext     context_ = nullptr;
    Uint64            start_   = 0;
    double            freq_    = 1.0;
    SDL_AudioDeviceID audioDevice_ = 0;
    AudioCallback     callback_     = nullptr;
    void*             callbackUser_ = nullptr;
};

} // namespace

#ifndef CITYSCAPE_HEADLESS

std::unique_ptr<Platform> Platform::create(const WindowConfig& cfg, std::string& error) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        error = std::string("SDL_Init failed: ") + SDL_GetError();
        return nullptr;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    // macOS only grants 3.2+ to a forward-compatible core context.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    if (cfg.msaa > 1) {
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, cfg.msaa);
    }

    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI;
    if (cfg.resizable)  flags |= SDL_WINDOW_RESIZABLE;
    if (cfg.fullscreen) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;

    SDL_Window* win = SDL_CreateWindow(cfg.title.c_str(),
                                       SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       cfg.width, cfg.height, flags);
    if (!win && cfg.msaa > 1) {
        // Some drivers refuse the requested sample count; retry without it
        // rather than failing to start at all.
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
        win = SDL_CreateWindow(cfg.title.c_str(),
                               SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               cfg.width, cfg.height, flags);
    }
    if (!win) {
        error = std::string("SDL_CreateWindow failed: ") + SDL_GetError();
        SDL_Quit();
        return nullptr;
    }

    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) {
        error = std::string("could not create an OpenGL 3.3 Core context: ") + SDL_GetError();
        SDL_DestroyWindow(win);
        SDL_Quit();
        return nullptr;
    }
    SDL_GL_MakeCurrent(win, ctx);
    SDL_GL_SetSwapInterval(cfg.vsync ? 1 : 0);

    const char* missing = nullptr;
    if (!gl::load(reinterpret_cast<gl::ProcLoader>(SDL_GL_GetProcAddress), &missing)) {
        error = std::string("this driver is missing ") + (missing ? missing : "a GL function") +
                " -- OpenGL 3.3 or newer is required";
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return nullptr;
    }

    SDL_StartTextInput();
    return std::make_unique<SdlPlatform>(win, ctx);
}

#endif // !CITYSCAPE_HEADLESS

} // namespace cityscape
