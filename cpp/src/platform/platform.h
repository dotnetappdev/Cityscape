// ---------------------------------------------------------------------------
//  Platform abstraction.
//
//  Two backends implement this:
//    platform_sdl.cpp       -- the shipping build (Windows, macOS, Linux)
//    platform_headless.cpp  -- offscreen EGL, used for screenshot tests
//
//  Nothing above this layer includes SDL or EGL, so the renderer and the game
//  are identical in both builds.
// ---------------------------------------------------------------------------
#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace cityscape {

// Logical keys the game cares about. Backends map their own codes onto these.
enum class Key : uint8_t {
    Unknown = 0,
    A, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Left, Right, Up, Down,
    Space, Enter, Escape, Tab, Backspace, Delete,
    LeftShift, RightShift, LeftCtrl, RightCtrl, LeftAlt, RightAlt,
    Minus, Equals, LeftBracket, RightBracket, Comma, Period, Slash, Grave,
    Count
};

enum class MouseButton : uint8_t { Left = 0, Middle, Right, Count };

struct InputState {
    bool  keyDown[static_cast<size_t>(Key::Count)]     = {};
    bool  keyPressed[static_cast<size_t>(Key::Count)]  = {};  // this frame only
    bool  keyReleased[static_cast<size_t>(Key::Count)] = {};

    bool  mouseDown[static_cast<size_t>(MouseButton::Count)]     = {};
    bool  mousePressed[static_cast<size_t>(MouseButton::Count)]  = {};
    bool  mouseReleased[static_cast<size_t>(MouseButton::Count)] = {};

    int   mouseX = 0, mouseY = 0;         // window pixels, top-left origin
    int   mouseDX = 0, mouseDY = 0;       // movement since last frame
    float wheel = 0.0f;                   // notches, positive is away from user

    std::string textInput;                // UTF-8 typed this frame

    bool down(Key k)        const { return keyDown[static_cast<size_t>(k)]; }
    bool pressed(Key k)     const { return keyPressed[static_cast<size_t>(k)]; }
    bool released(Key k)    const { return keyReleased[static_cast<size_t>(k)]; }
    bool down(MouseButton b)    const { return mouseDown[static_cast<size_t>(b)]; }
    bool pressed(MouseButton b) const { return mousePressed[static_cast<size_t>(b)]; }
    bool released(MouseButton b)const { return mouseReleased[static_cast<size_t>(b)]; }

    bool shift() const { return down(Key::LeftShift) || down(Key::RightShift); }
    bool ctrl()  const { return down(Key::LeftCtrl)  || down(Key::RightCtrl);  }
    bool alt()   const { return down(Key::LeftAlt)   || down(Key::RightAlt);   }
};

struct WindowConfig {
    std::string title      = "Cityscape";
    int         width      = 1600;
    int         height     = 900;
    bool        resizable  = true;
    bool        vsync      = true;
    int         msaa       = 4;      // 0 disables multisampling
    bool        fullscreen = false;
};

// Audio is generated procedurally, so the backend only needs to pull samples.
// Called on the audio thread: interleaved stereo float, range -1..1.
using AudioCallback = void (*)(float* out, int frames, void* user);

class Platform {
public:
    virtual ~Platform() = default;

    // Creates the window and a GL 3.3 Core context, and loads GL entry points.
    // Returns null on failure, with the reason written to `error`.
    static std::unique_ptr<Platform> create(const WindowConfig& cfg, std::string& error);

    // Drains events into `input`. Returns false once the user asks to quit.
    virtual bool pumpEvents(InputState& input) = 0;

    // Presents the frame just rendered.
    virtual void present() = 0;

    // Seconds since startup, monotonic and high resolution.
    virtual double now() const = 0;

    virtual void drawableSize(int& width, int& height) const = 0;

    virtual void setWindowTitle(const std::string& title) = 0;
    virtual void setFullscreen(bool on) = 0;
    virtual void setRelativeMouse(bool on) = 0;   // for drag-to-rotate

    // Whether this is the window being used, and whether any of it can be seen.
    virtual bool focused() const { return true; }
    virtual bool hidden() const { return false; }

    // Starts procedural audio. Returns false if no device is available, which
    // is not fatal -- the game runs silently.
    virtual bool startAudio(AudioCallback cb, void* user, int sampleRate = 44100) = 0;
    virtual void stopAudio() = 0;

    // Reads the current framebuffer back and writes a PNG. Used by the
    // screenshot key in the game and by the headless render tests.
    // `downsample` > 1 box-filters the frame down by that factor, for
    // supersampled stills.
    bool saveScreenshot(const std::string& path, int downsample = 1);

    virtual const char* backendName() const = 0;
};

// Writes an 8-bit RGBA image as a PNG. No external dependency: the deflate
// stream uses stored blocks, which every decoder accepts.
bool writePng(const std::string& path, const uint8_t* rgba, int width, int height);

} // namespace cityscape
