#include "platform/gl.h"

#include <cstdio>

namespace cityscape::gl {

// One definition per entry point, initialised to null until load() runs.
#define X(ret, name, params) ret (*name) params = nullptr;
CITYSCAPE_GL_FUNCTIONS
#undef X

bool load(ProcLoader loader, const char** missing) {
    if (!loader) {
        if (missing) *missing = "<null loader>";
        return false;
    }

    // Drivers vary in how they spell the entry points they export. Core
    // functions are usually plain, extension-era ones sometimes only exist
    // with an ARB or EXT suffix, so try each spelling before giving up.
    auto resolve = [&](const char* name) -> void* {
        char buf[128];
        if (void* p = loader(name)) return p;
        std::snprintf(buf, sizeof buf, "%sARB", name);
        if (void* p = loader(buf)) return p;
        std::snprintf(buf, sizeof buf, "%sEXT", name);
        if (void* p = loader(buf)) return p;
        return nullptr;
    };

#define X(ret, name, params)                                            \
    {                                                                   \
        void* proc = resolve("gl" #name);                               \
        if (!proc) { if (missing) *missing = "gl" #name; return false; }\
        name = reinterpret_cast<ret (*) params>(proc);                  \
    }
    CITYSCAPE_GL_FUNCTIONS
#undef X

    if (missing) *missing = nullptr;
    return true;
}

bool checkError(const char* tag) {
    if (!GetError) return true;
    bool clean = true;
    // The spec allows several errors to be queued, so drain the whole flag set.
    for (int guard = 0; guard < 16; ++guard) {
        const GLenum err = GetError();
        if (err == NO_ERROR_) break;
        clean = false;
        const char* name;
        switch (err) {
            case 0x0500: name = "GL_INVALID_ENUM";      break;
            case 0x0501: name = "GL_INVALID_VALUE";     break;
            case 0x0502: name = "GL_INVALID_OPERATION"; break;
            case 0x0503: name = "GL_STACK_OVERFLOW";    break;
            case 0x0504: name = "GL_STACK_UNDERFLOW";   break;
            case 0x0505: name = "GL_OUT_OF_MEMORY";     break;
            case 0x0506: name = "GL_INVALID_FRAMEBUFFER_OPERATION"; break;
            default:     name = "GL_UNKNOWN_ERROR";     break;
        }
        std::fprintf(stderr, "[gl] %s after %s (0x%04X)\n", name, tag, err);
    }
    return clean;
}

} // namespace cityscape::gl
