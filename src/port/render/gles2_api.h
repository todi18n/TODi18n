#pragma once

// The OpenGL ES 2.0 entry points the GLES2 backend uses, declared here (types and constants) and loaded at run time
// with SDL_GL_GetProcAddress, so neither the build nor the target needs GL headers or a link-time GL library (the
// Raspberry Pi 1 cross build has no GLES sysroot). Only core ES 2.0 plus the extensions queried by name.
// Our own header (no Khronos code); values are from the public ES 2.0 specification.

#include <cstddef>
#include <cstdint>

namespace port::gl {

using GLenum = unsigned int;
using GLboolean = unsigned char;
using GLbitfield = unsigned int;
using GLint = int;
using GLuint = unsigned int;
using GLsizei = int;
using GLfloat = float;
using GLchar = char;
using GLubyte = unsigned char;
using GLintptr = ptrdiff_t;
using GLsizeiptr = ptrdiff_t;

enum : GLenum {
    GL_FALSE = 0, GL_TRUE = 1,
    GL_DEPTH_BUFFER_BIT = 0x100, GL_COLOR_BUFFER_BIT = 0x4000,
    GL_TRIANGLES = 4, GL_TRIANGLE_STRIP = 5,
    GL_ZERO = 0, GL_ONE = 1, GL_SRC_COLOR = 0x300, GL_ONE_MINUS_SRC_COLOR = 0x301, GL_SRC_ALPHA = 0x302,
    GL_ONE_MINUS_SRC_ALPHA = 0x303, GL_DST_ALPHA = 0x304, GL_ONE_MINUS_DST_ALPHA = 0x305, GL_DST_COLOR = 0x306,
    GL_ONE_MINUS_DST_COLOR = 0x307,
    GL_FRONT = 0x404, GL_BACK = 0x405, GL_CW = 0x900, GL_CCW = 0x901,
    GL_CULL_FACE = 0xB44, GL_DEPTH_TEST = 0xB71, GL_BLEND = 0xBE2, GL_DITHER = 0xBD0, GL_SCISSOR_TEST = 0xC11,
    GL_NEVER = 0x200, GL_LESS = 0x201, GL_EQUAL = 0x202, GL_LEQUAL = 0x203, GL_GREATER = 0x204, GL_NOTEQUAL = 0x205,
    GL_GEQUAL = 0x206, GL_ALWAYS = 0x207,
    GL_UNPACK_ALIGNMENT = 0xCF5, GL_PACK_ALIGNMENT = 0xD05, GL_MAX_TEXTURE_SIZE = 0xD33,
    GL_UNSIGNED_BYTE = 0x1401, GL_FLOAT = 0x1406,
    GL_RGBA = 0x1908, GL_RGB = 0x1907,
    GL_VENDOR = 0x1F00, GL_RENDERER = 0x1F01, GL_VERSION = 0x1F02, GL_EXTENSIONS = 0x1F03,
    GL_NEAREST = 0x2600, GL_LINEAR = 0x2601, GL_NEAREST_MIPMAP_NEAREST = 0x2700, GL_LINEAR_MIPMAP_NEAREST = 0x2701,
    GL_NEAREST_MIPMAP_LINEAR = 0x2702, GL_LINEAR_MIPMAP_LINEAR = 0x2703,
    GL_TEXTURE_MAG_FILTER = 0x2800, GL_TEXTURE_MIN_FILTER = 0x2801, GL_TEXTURE_WRAP_S = 0x2802, GL_TEXTURE_WRAP_T = 0x2803,
    GL_TEXTURE_2D = 0xDE1, GL_TEXTURE0 = 0x84C0, GL_REPEAT = 0x2901, GL_CLAMP_TO_EDGE = 0x812F, GL_MIRRORED_REPEAT = 0x8370,
    GL_ARRAY_BUFFER = 0x8892, GL_STATIC_DRAW = 0x88E4, GL_DYNAMIC_DRAW = 0x88E8, GL_STREAM_DRAW = 0x88E0,
    GL_FRAGMENT_SHADER = 0x8B30, GL_VERTEX_SHADER = 0x8B31, GL_COMPILE_STATUS = 0x8B81, GL_LINK_STATUS = 0x8B82,
    GL_INFO_LOG_LENGTH = 0x8B84,
    GL_FRAMEBUFFER = 0x8D40, GL_RENDERBUFFER = 0x8D41, GL_COLOR_ATTACHMENT0 = 0x8CE0, GL_DEPTH_ATTACHMENT = 0x8D00,
    GL_FRAMEBUFFER_COMPLETE = 0x8CD5,
    GL_DEPTH_COMPONENT16 = 0x81A5, GL_DEPTH_COMPONENT24_OES = 0x81A6, GL_RGBA8_OES = 0x8058,
    GL_MAX_VERTEX_UNIFORM_VECTORS = 0x8DFB, GL_MAX_VARYING_VECTORS = 0x8DFC, GL_MAX_FRAGMENT_UNIFORM_VECTORS = 0x8DFD,
};

// X macro: R name, return type, parameter list.
#define HOTD2_GLES2_FUNCTIONS(X) \
    X(glGetString, const GLubyte*, (GLenum)) \
    X(glGetError, GLenum, ()) \
    X(glGetIntegerv, void, (GLenum, GLint*)) \
    X(glViewport, void, (GLint, GLint, GLsizei, GLsizei)) \
    X(glClearColor, void, (GLfloat, GLfloat, GLfloat, GLfloat)) \
    X(glClearDepthf, void, (GLfloat)) \
    X(glClear, void, (GLbitfield)) \
    X(glEnable, void, (GLenum)) \
    X(glDisable, void, (GLenum)) \
    X(glDepthFunc, void, (GLenum)) \
    X(glDepthMask, void, (GLboolean)) \
    X(glBlendFuncSeparate, void, (GLenum, GLenum, GLenum, GLenum)) \
    X(glCullFace, void, (GLenum)) \
    X(glFrontFace, void, (GLenum)) \
    X(glPixelStorei, void, (GLenum, GLint)) \
    X(glGenTextures, void, (GLsizei, GLuint*)) \
    X(glDeleteTextures, void, (GLsizei, const GLuint*)) \
    X(glBindTexture, void, (GLenum, GLuint)) \
    X(glActiveTexture, void, (GLenum)) \
    X(glTexImage2D, void, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
    X(glTexParameteri, void, (GLenum, GLenum, GLint)) \
    X(glCreateShader, GLuint, (GLenum)) \
    X(glShaderSource, void, (GLuint, GLsizei, const GLchar* const*, const GLint*)) \
    X(glCompileShader, void, (GLuint)) \
    X(glGetShaderiv, void, (GLuint, GLenum, GLint*)) \
    X(glGetShaderInfoLog, void, (GLuint, GLsizei, GLsizei*, GLchar*)) \
    X(glDeleteShader, void, (GLuint)) \
    X(glCreateProgram, GLuint, ()) \
    X(glAttachShader, void, (GLuint, GLuint)) \
    X(glBindAttribLocation, void, (GLuint, GLuint, const GLchar*)) \
    X(glLinkProgram, void, (GLuint)) \
    X(glGetProgramiv, void, (GLuint, GLenum, GLint*)) \
    X(glGetProgramInfoLog, void, (GLuint, GLsizei, GLsizei*, GLchar*)) \
    X(glUseProgram, void, (GLuint)) \
    X(glDeleteProgram, void, (GLuint)) \
    X(glGetUniformLocation, GLint, (GLuint, const GLchar*)) \
    X(glUniform1i, void, (GLint, GLint)) \
    X(glUniform4fv, void, (GLint, GLsizei, const GLfloat*)) \
    X(glUniformMatrix4fv, void, (GLint, GLsizei, GLboolean, const GLfloat*)) \
    X(glGenBuffers, void, (GLsizei, GLuint*)) \
    X(glDeleteBuffers, void, (GLsizei, const GLuint*)) \
    X(glBindBuffer, void, (GLenum, GLuint)) \
    X(glBufferData, void, (GLenum, GLsizeiptr, const void*, GLenum)) \
    X(glBufferSubData, void, (GLenum, GLintptr, GLsizeiptr, const void*)) \
    X(glEnableVertexAttribArray, void, (GLuint)) \
    X(glDisableVertexAttribArray, void, (GLuint)) \
    X(glVertexAttribPointer, void, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*)) \
    X(glDrawArrays, void, (GLenum, GLint, GLsizei)) \
    X(glGenFramebuffers, void, (GLsizei, GLuint*)) \
    X(glDeleteFramebuffers, void, (GLsizei, const GLuint*)) \
    X(glBindFramebuffer, void, (GLenum, GLuint)) \
    X(glFramebufferTexture2D, void, (GLenum, GLenum, GLenum, GLuint, GLint)) \
    X(glFramebufferRenderbuffer, void, (GLenum, GLenum, GLenum, GLuint)) \
    X(glCheckFramebufferStatus, GLenum, (GLenum)) \
    X(glGenRenderbuffers, void, (GLsizei, GLuint*)) \
    X(glDeleteRenderbuffers, void, (GLsizei, const GLuint*)) \
    X(glBindRenderbuffer, void, (GLenum, GLuint)) \
    X(glRenderbufferStorage, void, (GLenum, GLenum, GLsizei, GLsizei)) \
    X(glReadPixels, void, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*)) \
    X(glFinish, void, ())

struct Api {
#define X(name, ret, params) ret(*name) params = nullptr;
    HOTD2_GLES2_FUNCTIONS(X)
#undef X
};

}  // namespace port::gl
