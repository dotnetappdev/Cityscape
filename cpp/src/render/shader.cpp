#include "render/shader.h"
#include "platform/gl.h"

#include <cstdio>
#include <utility>
#include <vector>

namespace cityscape {
namespace {

bool compileStage(gl::GLenum type, const char* source, const char* name,
                  const char* stageLabel, uint32_t& outShader, std::string& error) {
    const uint32_t shader = gl::CreateShader(type);
    gl::ShaderSource(shader, 1, &source, nullptr);
    gl::CompileShader(shader);

    gl::GLint ok = 0;
    gl::GetShaderiv(shader, gl::COMPILE_STATUS, &ok);
    if (!ok) {
        gl::GLint length = 0;
        gl::GetShaderiv(shader, gl::INFO_LOG_LENGTH, &length);
        std::vector<char> log(size_t(length > 1 ? length : 1), '\0');
        gl::GetShaderInfoLog(shader, gl::GLsizei(log.size()), nullptr, log.data());
        error = std::string(name) + " (" + stageLabel + " shader):\n" + log.data();
        gl::DeleteShader(shader);
        return false;
    }
    outShader = shader;
    return true;
}

} // namespace

Shader::~Shader() { release(); }

Shader::Shader(Shader&& o) noexcept
    : program_(o.program_), name_(std::move(o.name_)), locations_(std::move(o.locations_)) {
    o.program_ = 0;
}

Shader& Shader::operator=(Shader&& o) noexcept {
    if (this != &o) {
        release();
        program_   = o.program_;
        name_      = std::move(o.name_);
        locations_ = std::move(o.locations_);
        o.program_ = 0;
    }
    return *this;
}

void Shader::release() {
    if (program_) { gl::DeleteProgram(program_); program_ = 0; }
    locations_.clear();
}

bool Shader::build(const char* name, const char* vertexSource, const char* fragmentSource,
                   std::string& error) {
    release();
    name_ = name;

    uint32_t vs = 0, fs = 0;
    if (!compileStage(gl::VERTEX_SHADER, vertexSource, name, "vertex", vs, error))
        return false;
    if (!compileStage(gl::FRAGMENT_SHADER, fragmentSource, name, "fragment", fs, error)) {
        gl::DeleteShader(vs);
        return false;
    }

    const uint32_t program = gl::CreateProgram();
    gl::AttachShader(program, vs);
    gl::AttachShader(program, fs);
    // Bound explicitly so the vertex layout does not depend on the driver
    // happening to assign attributes in declaration order.
    gl::BindAttribLocation(program, 0, "aPosition");
    gl::BindAttribLocation(program, 1, "aNormal");
    gl::BindAttribLocation(program, 2, "aColor");
    gl::BindAttribLocation(program, 3, "aSurface");
    gl::LinkProgram(program);

    gl::GLint linked = 0;
    gl::GetProgramiv(program, gl::LINK_STATUS, &linked);
    // The shaders are owned by the program once linked, so they can go now
    // whether or not the link succeeded.
    gl::DeleteShader(vs);
    gl::DeleteShader(fs);

    if (!linked) {
        gl::GLint length = 0;
        gl::GetProgramiv(program, gl::INFO_LOG_LENGTH, &length);
        std::vector<char> log(size_t(length > 1 ? length : 1), '\0');
        gl::GetProgramInfoLog(program, gl::GLsizei(log.size()), nullptr, log.data());
        error = std::string(name) + " (link):\n" + log.data();
        gl::DeleteProgram(program);
        return false;
    }

    program_ = program;
    return true;
}

static const Shader* gBound = nullptr;
void Shader::bind() const { if (program_) { gl::UseProgram(program_); gBound = this; } }
const Shader* Shader::bound() { return gBound; }

int Shader::location(const char* uniform) const {
    if (!program_) return -1;
    const auto it = locations_.find(uniform);
    if (it != locations_.end()) return it->second;
    // Misses are cached too: an unused uniform is optimised away by the
    // compiler and would otherwise be looked up on every draw.
    const int loc = gl::GetUniformLocation(program_, uniform);
    locations_.emplace(uniform, loc);
    return loc;
}

void Shader::set(const char* u, int value) const {
    const int l = location(u); if (l >= 0) gl::Uniform1i(l, value);
}
void Shader::set(const char* u, float value) const {
    const int l = location(u); if (l >= 0) gl::Uniform1f(l, value);
}
void Shader::set(const char* u, const Vec2& v) const {
    const int l = location(u); if (l >= 0) gl::Uniform2f(l, v.x, v.y);
}
void Shader::set(const char* u, const Vec3& v) const {
    const int l = location(u); if (l >= 0) gl::Uniform3f(l, v.x, v.y, v.z);
}
void Shader::set(const char* u, const float* fours, int many) const {
    const int l = location(u); if (l >= 0 && many > 0) gl::Uniform4fv(l, many, fours);
}
void Shader::set(const char* u, const Vec4& v) const {
    const int l = location(u); if (l >= 0) gl::Uniform4f(l, v.x, v.y, v.z, v.w);
}
void Shader::set(const char* u, const Color& c) const {
    const int l = location(u); if (l >= 0) gl::Uniform4f(l, c.r, c.g, c.b, c.a);
}
void Shader::set(const char* u, const Mat4& m) const {
    const int l = location(u); if (l >= 0) gl::UniformMatrix4fv(l, 1, gl::FALSE_, m.m);
}

} // namespace cityscape
