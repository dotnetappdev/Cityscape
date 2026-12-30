// ---------------------------------------------------------------------------
//  GLSL program wrapper. Shader sources live in C++ string literals rather
//  than loose files so a built game is a single executable.
// ---------------------------------------------------------------------------
#pragma once

#include "math/vec.h"
#include "render/color.h"

#include <string>
#include <unordered_map>

namespace cityscape {

class Shader {
public:
    Shader() = default;
    ~Shader();
    Shader(const Shader&)            = delete;
    Shader& operator=(const Shader&) = delete;
    Shader(Shader&& o) noexcept;
    Shader& operator=(Shader&& o) noexcept;

    // Compiles and links. On failure `error` holds the compiler log and the
    // program is left unusable rather than silently drawing nothing.
    bool build(const char* name, const char* vertexSource, const char* fragmentSource,
               std::string& error);

    void bind() const;
    static const Shader* bound();                       // the last one to be
    bool valid() const { return program_ != 0; }
    const std::string& name() const { return name_; }

    void set(const char* uniform, int value) const;
    void set(const char* uniform, float value) const;
    void set(const char* uniform, const Vec2& value) const;
    void set(const char* uniform, const Vec3& value) const;
    void set(const char* uniform, const Vec4& value) const;
    void set(const char* uniform, const float* fours, int many) const;
    void set(const char* uniform, const Color& value) const;
    void set(const char* uniform, const Mat4& value) const;

    void release();

private:
    int location(const char* uniform) const;

    uint32_t    program_ = 0;
    std::string name_;
    // Uniform lookups are cached: glGetUniformLocation is a string hash on
    // most drivers and the renderer sets uniforms every draw call.
    mutable std::unordered_map<std::string, int> locations_;
};

} // namespace cityscape
