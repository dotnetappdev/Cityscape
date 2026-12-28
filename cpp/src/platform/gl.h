// ---------------------------------------------------------------------------
//  Minimal OpenGL 3.3 Core loader.
//
//  The system GL headers only ever declare OpenGL 1.1 on Windows, and on
//  macOS they declare a deprecated subset, so every project ends up resolving
//  modern entry points at runtime. Rather than pull in GLEW or glad we keep
//  the handful of functions the renderer actually uses in one table below.
//
//  To use a new GL function: add a line to CITYSCAPE_GL_FUNCTIONS and it is
//  declared, defined and loaded automatically.
// ---------------------------------------------------------------------------
#pragma once

#include <cstddef>
#include <cstdint>

namespace cityscape::gl {

// --- Types ---------------------------------------------------------------
using GLenum     = unsigned int;
using GLboolean  = unsigned char;
using GLbitfield = unsigned int;
using GLbyte     = signed char;
using GLubyte    = unsigned char;
using GLshort    = short;
using GLushort   = unsigned short;
using GLint      = int;
using GLuint     = unsigned int;
using GLsizei    = int;
using GLfloat    = float;
using GLdouble   = double;
using GLchar     = char;
using GLintptr   = std::ptrdiff_t;
using GLsizeiptr = std::ptrdiff_t;
using GLsync     = struct __GLsync*;

// --- Constants -----------------------------------------------------------
// Only the ones the renderer references; grouped the way they are used.
constexpr GLenum FALSE_                       = 0;
constexpr GLenum TRUE_                        = 1;
constexpr GLenum NO_ERROR_                    = 0;

constexpr GLenum COLOR_BUFFER_BIT             = 0x00004000;
constexpr GLenum DEPTH_BUFFER_BIT             = 0x00000100;
constexpr GLenum STENCIL_BUFFER_BIT           = 0x00000400;

constexpr GLenum POINTS                       = 0x0000;
constexpr GLenum LINES                        = 0x0001;
constexpr GLenum LINE_STRIP                   = 0x0003;
constexpr GLenum TRIANGLES                    = 0x0004;
constexpr GLenum TRIANGLE_STRIP               = 0x0005;

constexpr GLenum DEPTH_TEST                   = 0x0B71;
constexpr GLenum CULL_FACE                    = 0x0B44;
constexpr GLenum BLEND                        = 0x0BE2;
constexpr GLenum SCISSOR_TEST                 = 0x0C11;
constexpr GLenum MULTISAMPLE                  = 0x809D;
constexpr GLenum FRAMEBUFFER_SRGB             = 0x8DB9;

constexpr GLenum BACK                         = 0x0405;
constexpr GLenum FRONT                        = 0x0404;
constexpr GLenum CCW                          = 0x0901;
constexpr GLenum CW                           = 0x0900;

constexpr GLenum LESS                         = 0x0201;
constexpr GLenum LEQUAL                       = 0x0203;
constexpr GLenum ALWAYS                       = 0x0207;

constexpr GLenum SRC_ALPHA                    = 0x0302;
constexpr GLenum ONE_MINUS_SRC_ALPHA          = 0x0303;
constexpr GLenum ONE                          = 1;
constexpr GLenum ZERO                         = 0;
constexpr GLenum SRC_COLOR                    = 0x0300;
constexpr GLenum RGBA16F                      = 0x881A;
constexpr GLenum HALF_FLOAT                   = 0x140B;
constexpr GLenum R32F                         = 0x822E;
constexpr GLenum READ_FRAMEBUFFER             = 0x8CA8;
constexpr GLenum DRAW_FRAMEBUFFER             = 0x8CA9;
constexpr GLenum MAX_SAMPLES                  = 0x8D57;

constexpr GLenum BYTE                         = 0x1400;
constexpr GLenum UNSIGNED_BYTE                = 0x1401;
constexpr GLenum SHORT                        = 0x1402;
constexpr GLenum UNSIGNED_SHORT               = 0x1403;
constexpr GLenum INT                          = 0x1404;
constexpr GLenum UNSIGNED_INT                 = 0x1405;
constexpr GLenum FLOAT                        = 0x1406;

constexpr GLenum ARRAY_BUFFER                 = 0x8892;
constexpr GLenum ELEMENT_ARRAY_BUFFER         = 0x8893;
constexpr GLenum UNIFORM_BUFFER               = 0x8A11;
constexpr GLenum STATIC_DRAW                  = 0x88E4;
constexpr GLenum DYNAMIC_DRAW                 = 0x88E8;
constexpr GLenum STREAM_DRAW                  = 0x88E0;
constexpr GLbitfield MAP_WRITE_BIT             = 0x0002;
constexpr GLbitfield MAP_INVALIDATE_BUFFER_BIT = 0x0008;

constexpr GLenum VERTEX_SHADER                = 0x8B31;
constexpr GLenum FRAGMENT_SHADER              = 0x8B30;
constexpr GLenum COMPILE_STATUS               = 0x8B81;
constexpr GLenum LINK_STATUS                  = 0x8B82;
constexpr GLenum INFO_LOG_LENGTH              = 0x8B84;

constexpr GLenum TEXTURE_2D                   = 0x0DE1;
constexpr GLenum TEXTURE_2D_ARRAY             = 0x8C1A;
constexpr GLenum COMPRESSED_RGBA_S3TC_DXT1    = 0x83F1;
constexpr GLenum COMPRESSED_RED_RGTC1         = 0x8DBB;
constexpr GLenum COMPRESSED_RG_RGTC2          = 0x8DBD;
constexpr GLenum TEXTURE_MAX_LEVEL            = 0x813D;
constexpr GLenum TEXTURE0                     = 0x84C0;
constexpr GLenum TEXTURE_MIN_FILTER           = 0x2801;
constexpr GLenum TEXTURE_MAG_FILTER           = 0x2800;
constexpr GLenum TEXTURE_WRAP_S               = 0x2802;
constexpr GLenum TEXTURE_WRAP_T               = 0x2803;
constexpr GLenum NEAREST                      = 0x2600;
constexpr GLenum LINEAR                       = 0x2601;
constexpr GLenum LINEAR_MIPMAP_LINEAR         = 0x2703;
constexpr GLenum NEAREST_MIPMAP_NEAREST       = 0x2700;
constexpr GLenum CLAMP_TO_EDGE                = 0x812F;
constexpr GLenum REPEAT                       = 0x2901;

constexpr GLenum RED                          = 0x1903;
constexpr GLenum RG                           = 0x8227;
constexpr GLenum RGB                          = 0x1907;
constexpr GLenum RGBA                         = 0x1908;
constexpr GLenum RGBA8                        = 0x8058;
constexpr GLenum SRGB8_ALPHA8                 = 0x8C43;
constexpr GLenum R8                           = 0x8229;
constexpr GLenum DEPTH_COMPONENT              = 0x1902;
constexpr GLenum DEPTH_COMPONENT24            = 0x81A6;
constexpr GLenum CLAMP_TO_BORDER              = 0x812D;
constexpr GLenum TEXTURE_BORDER_COLOR         = 0x1004;
constexpr GLenum NONE_                        = 0x0000;
constexpr GLenum TEXTURE1                     = 0x84C1;
constexpr GLenum DEPTH_ATTACHMENT             = 0x8D00;
constexpr GLenum FRAMEBUFFER_COMPLETE         = 0x8CD5;

constexpr GLenum FRAMEBUFFER                  = 0x8D40;
constexpr GLenum RENDERBUFFER                 = 0x8D41;
constexpr GLenum COLOR_ATTACHMENT0            = 0x8CE0;
constexpr GLenum VENDOR                       = 0x1F00;
constexpr GLenum RENDERER                     = 0x1F01;
constexpr GLenum VERSION                      = 0x1F02;
constexpr GLenum SHADING_LANGUAGE_VERSION     = 0x8B8C;
constexpr GLenum MAX_TEXTURE_SIZE             = 0x0D33;

constexpr GLenum PACK_ALIGNMENT               = 0x0D05;
constexpr GLenum UNPACK_ALIGNMENT             = 0x0CF5;

// --- Entry point table ---------------------------------------------------
// X(return type, name, parameter list)
#define CITYSCAPE_GL_FUNCTIONS                                                                    \
    X(const GLubyte*, GetString,            (GLenum))                                             \
    X(GLenum,         GetError,             ())                                                   \
    X(void,           GetIntegerv,          (GLenum, GLint*))                                     \
    X(void,           Viewport,             (GLint, GLint, GLsizei, GLsizei))                     \
    X(void,           Scissor,              (GLint, GLint, GLsizei, GLsizei))                     \
    X(void,           ClearColor,           (GLfloat, GLfloat, GLfloat, GLfloat))                 \
    X(void,           ClearDepth,           (GLdouble))                                           \
    X(void,           Clear,                (GLbitfield))                                         \
    X(void,           Enable,               (GLenum))                                             \
    X(void,           Disable,              (GLenum))                                             \
    X(void,           DepthFunc,            (GLenum))                                             \
    X(void,           DepthMask,            (GLboolean))                                          \
    X(void,           CullFace,             (GLenum))                                             \
    X(void,           FrontFace,            (GLenum))                                             \
    X(void,           BlendFunc,            (GLenum, GLenum))                                     \
    X(void,           PixelStorei,          (GLenum, GLint))                                      \
    X(void,           ReadPixels,           (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*)) \
    X(void,           Finish,               ())                                                   \
    /* buffers and vertex arrays */                                                               \
    X(void,           GenBuffers,           (GLsizei, GLuint*))                                   \
    X(void,           DeleteBuffers,        (GLsizei, const GLuint*))                             \
    X(void,           BindBuffer,           (GLenum, GLuint))                                     \
    X(void,           BufferData,           (GLenum, GLsizeiptr, const void*, GLenum))            \
    X(void*,          MapBufferRange,       (GLenum, GLintptr, GLsizeiptr, GLbitfield))           \
    X(GLboolean,      UnmapBuffer,          (GLenum))                                             \
    X(void,           BufferSubData,        (GLenum, GLintptr, GLsizeiptr, const void*))          \
    X(void,           GenVertexArrays,      (GLsizei, GLuint*))                                   \
    X(void,           DeleteVertexArrays,   (GLsizei, const GLuint*))                             \
    X(void,           BindVertexArray,      (GLuint))                                             \
    X(void,           VertexAttribPointer,  (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*)) \
    X(void,           VertexAttribIPointer, (GLuint, GLint, GLenum, GLsizei, const void*))        \
    X(void,           EnableVertexAttribArray,  (GLuint))                                         \
    X(void,           DisableVertexAttribArray, (GLuint))                                         \
    X(void,           DrawArrays,           (GLenum, GLint, GLsizei))                             \
    X(void,           DrawElements,         (GLenum, GLsizei, GLenum, const void*))               \
    /* shaders */                                                                                 \
    X(GLuint,         CreateShader,         (GLenum))                                             \
    X(void,           DeleteShader,         (GLuint))                                             \
    X(void,           ShaderSource,         (GLuint, GLsizei, const GLchar* const*, const GLint*))\
    X(void,           CompileShader,        (GLuint))                                             \
    X(void,           GetShaderiv,          (GLuint, GLenum, GLint*))                             \
    X(void,           GetShaderInfoLog,     (GLuint, GLsizei, GLsizei*, GLchar*))                 \
    X(GLuint,         CreateProgram,        ())                                                   \
    X(void,           DeleteProgram,        (GLuint))                                             \
    X(void,           AttachShader,         (GLuint, GLuint))                                     \
    X(void,           LinkProgram,          (GLuint))                                             \
    X(void,           GetProgramiv,         (GLuint, GLenum, GLint*))                             \
    X(void,           GetProgramInfoLog,    (GLuint, GLsizei, GLsizei*, GLchar*))                 \
    X(void,           UseProgram,           (GLuint))                                             \
    X(GLint,          GetUniformLocation,   (GLuint, const GLchar*))                              \
    X(void,           BindAttribLocation,   (GLuint, GLuint, const GLchar*))                      \
    X(void,           Uniform1i,            (GLint, GLint))                                       \
    X(void,           Uniform1f,            (GLint, GLfloat))                                     \
    X(void,           Uniform2f,            (GLint, GLfloat, GLfloat))                            \
    X(void,           Uniform3f,            (GLint, GLfloat, GLfloat, GLfloat))                   \
    X(void,           Uniform4f,            (GLint, GLfloat, GLfloat, GLfloat, GLfloat))          \
    X(void,           Uniform1fv,           (GLint, GLsizei, const GLfloat*))                     \
    X(void,           Uniform3fv,           (GLint, GLsizei, const GLfloat*))                     \
    X(void,           Uniform4fv,           (GLint, GLsizei, const GLfloat*))                     \
    X(void,           UniformMatrix4fv,     (GLint, GLsizei, GLboolean, const GLfloat*))          \
    /* textures */                                                                                \
    X(void,           GenTextures,          (GLsizei, GLuint*))                                   \
    X(void,           DeleteTextures,       (GLsizei, const GLuint*))                             \
    X(void,           BindTexture,          (GLenum, GLuint))                                     \
    X(void,           ActiveTexture,        (GLenum))                                             \
    X(void,           TexParameteri,        (GLenum, GLenum, GLint))                              \
    X(void,           TexImage2D,           (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
    X(void,           TexSubImage2D,        (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*)) \
    X(void,           CopyTexImage2D,       (GLenum, GLint, GLenum, GLint, GLint, GLsizei, GLsizei, GLint)) \
    X(void,           GenerateMipmap,       (GLenum))                                             \
    X(void,           CompressedTexImage3D, (GLenum, GLint, GLenum, GLsizei, GLsizei, GLsizei, GLint, GLsizei, const void*)) \
    /* framebuffers */                                                                            \
    X(void,           GenFramebuffers,      (GLsizei, GLuint*))                                   \
    X(void,           DeleteFramebuffers,   (GLsizei, const GLuint*))                             \
    X(void,           BindFramebuffer,      (GLenum, GLuint))                                     \
    X(void,           FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))              \
    X(GLenum,         CheckFramebufferStatus, (GLenum))                                           \
    X(void,           GenRenderbuffers,     (GLsizei, GLuint*))                                   \
    X(void,           DeleteRenderbuffers,  (GLsizei, const GLuint*))                             \
    X(void,           BindRenderbuffer,     (GLenum, GLuint))                                     \
    X(void,           RenderbufferStorage,  (GLenum, GLenum, GLsizei, GLsizei))                   \
    X(void,           FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint))             \
    X(void,           RenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei)) \
    X(void,           BlitFramebuffer,      (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) \
    X(void,           DrawBuffer,           (GLenum))                                             \
    X(void,           ReadBuffer,           (GLenum))

// Declare one function pointer per entry, named after the GL function.
#define X(ret, name, params) extern ret (*name) params;
CITYSCAPE_GL_FUNCTIONS
#undef X

// What the picture is being drawn into: a buffer, or 0 for the window itself.
inline uint32_t screenTarget = 0;
// Where a finished picture goes: 0 for the window, or a buffer while filming, so
// that the size of the film does not depend on what fits on the screen.
inline uint32_t windowTarget = 0;

// Resolve every entry point. `loader` is the platform's GetProcAddress.
// Returns false and fills `missing` with the first unavailable name.
using ProcLoader = void* (*)(const char*);
bool load(ProcLoader loader, const char** missing);

// Logs any pending GL error with the given tag. Returns true if clean.
bool checkError(const char* tag);

} // namespace cityscape::gl
