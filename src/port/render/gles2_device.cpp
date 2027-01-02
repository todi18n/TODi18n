#include "gles2_device.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <map>
#include <cstring>
#include <thread>
#include <vector>

#include "asset_store.h"
#include "gles2_api.h"
#include "gles2_shaders.h"
#include "texture_mips.h"

namespace port {

namespace {

using namespace gl;

// D3D7 D3DBLEND -> GL. ES 2.0 has separate colour / alpha factors; the colour-only factors map to their alpha
// counterparts for the alpha channel, as the other backends do.
GLenum ToBlend(int d3d7, bool alpha) {
    switch (d3d7) {
    case 1: return GL_ZERO;
    case 2: return GL_ONE;
    case 3: return alpha ? GL_SRC_ALPHA : GL_SRC_COLOR;
    case 4: return alpha ? GL_ONE_MINUS_SRC_ALPHA : GL_ONE_MINUS_SRC_COLOR;
    case 5: return GL_SRC_ALPHA;
    case 6: return GL_ONE_MINUS_SRC_ALPHA;
    case 7: return GL_DST_ALPHA;
    case 8: return GL_ONE_MINUS_DST_ALPHA;
    case 9: return alpha ? GL_DST_ALPHA : GL_DST_COLOR;
    case 10: return alpha ? GL_ONE_MINUS_DST_ALPHA : GL_ONE_MINUS_DST_COLOR;
    default: return GL_ONE;
    }
}

// D3DCMPFUNC 1..8. The frame is rendered with the original (non-reversed) depth, see gles2_shaders.h.
GLenum ToCompare(int d3d7) {
    static const GLenum table[9] = {GL_LESS, GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS};
    return d3d7 >= 1 && d3d7 <= 8 ? table[d3d7] : GL_LEQUAL;
}

GLint ToWrap(int d3d7) {
    return d3d7 == 2 ? GL_MIRRORED_REPEAT : d3d7 == 3 ? GL_CLAMP_TO_EDGE : GL_REPEAT;
}

bool IsPow2(int v) { return v > 0 && (v & (v - 1)) == 0; }

class Gles2Device final : public GpuDevice {
public:
    ~Gles2Device() override;
    bool Init(const GpuDeviceDesc& desc, std::string* error);
    const char* Name() const override { return "gles2"; }
    GpuTexture CreateTexture(const RgbaImage& img, bool alphaWeighted = false) override;
    GpuTexture CreateTextureDeferred(const RgbaImage& img, bool alphaWeighted = false) override;
    void ClearTextures() override;
    void SetStaticVertices(const game::ModelVertex* v, size_t count) override;
    void SetDynamicVertices(const game::ModelVertex* v, size_t count) override;
    void SetSpriteVertices(const game::TLVertex* v, size_t count) override;
    bool BeginFrame(const float clear[4]) override;
    void Submit(const GpuDrawList& list) override;
    void EndFrame() override;
    bool ReadPixels(std::vector<uint8_t>* rgba) override;
    int TargetWidth() const override { return width_; }
    int TargetHeight() const override { return height_; }
    void SetPresent(const PresentParams& p) override { present_ = p; }
    bool ResizeTarget(int w, int h) override;
    void RequestFrameCapture() override { captureWanted_ = true; captured_.clear(); }
    bool TakeFrameCapture(std::vector<uint8_t>* rgba, int* width, int* height) override {
        if (captured_.empty()) return false;
        *rgba = std::move(captured_);
        captured_.clear();
        *width = capW_;
        *height = capH_;
        return true;
    }
    bool WindowSizePixels(int* w, int* h) const override;

private:
    struct Uniform {
        GLint loc = -1;
        size_t offset = 0;  // float offset in ModelConstants / SpriteConstants
        bool matrix = false;
        float last[16];
        bool valid = false;
    };
    struct Program {
        GLuint id = 0;
        std::vector<Uniform> uniforms;
        GLint texLoc = -1;
        GLint localLoc = -1;
        std::vector<float> localLast;
    };
    struct Tex {
        GLuint id = 0;
        int width = 0, height = 0;
        bool mips = false;      // a full mip chain was uploaded
        bool npotLimited = false;  // non-power-of-two without OES_texture_npot: clamp, no mips
        GLint minF = 0, magF = 0, wrapS = 0, wrapT = 0;
        const RgbaImage* pending = nullptr;  // not uploaded yet (deferred creation); the image outlives the handle
        bool pendingWeighted = false;
    };
    bool UploadTexture(Tex& t, const RgbaImage& img, bool alphaWeighted);

    bool CompileProgram(Program& p, const char* vs, const char* fs, const char* const* attribs, int attribCount,
                        std::string* error, const char* define = nullptr);
    bool CreateTargets(int w, int h);
    void DestroyTargets();
    void BindTarget();
    void ApplySampler(Tex& t, const GpuState& s);
    void SetState(const GpuState& s, bool sprite);
    void BindStream(GpuDraw::Stream stream, bool sprite);
    void Upload(Program& p, const void* constants, size_t localFloats);
    void ClearIfNeeded();
    void Run(const GpuDrawList& list, double t0);
    void DrawPresent(int x, int y, int w, int h, int crt);
    bool ThreadOk();

    Api gl_;
    SDL_Window* window_ = nullptr;
    bool ownWindow_ = false;
    SDL_GLContext ctx_ = nullptr;
    std::thread::id thread_;
    bool follow_ = false;
    int width_ = 0, height_ = 0;
    PresentParams present_;
    bool npot_ = false, depth24_ = false;

    // Folded constants of the lean program (see kGles2LeanVertex).
    struct LeanConstants {
        float modelView[16], projection[16], nL[4], lightA[4], lightD[4], fog[4], fogColor[4];
    };
    static bool LeanEligible(const ModelConstants& c);
    static void FoldLean(const ModelConstants& c, LeanConstants* l);
    bool leanAllowed_ = true;  // TOD_GLES2_LEAN=0 turns the lean program off
    Program lean_;
    Program model_, modelPlain_, modelTiny_, sprite_, present_prog_;  // modelPlain_: no local lights
    GLuint fbo_ = 0, colorTex_ = 0, depthRb_ = 0;
    bool captureWanted_ = false;
    std::vector<uint8_t> captured_;
    int capW_ = 0, capH_ = 0;
    bool directAllowed_ = true;  // TOD_GLES2_DIRECT=0 forces the off-screen target + present pass
    bool direct_ = false;        // this frame renders straight into the window's back buffer (no present pass)
    GLuint staticVb_ = 0, dynVb_ = 0, spriteVb_ = 0, fullscreenVb_ = 0;
    size_t staticCount_ = 0;
    std::vector<uint8_t> dynData_, spriteData_;
    bool dynPending_ = false, spritePending_ = false;
    std::vector<Tex> textures_;
    int uploadedThisFrame_ = 0;
    double uploadDeadline_ = 0;
    Tex white_;
    bool needClear_ = false;
    float clear_[4] = {};

    // GL state cache (everything is set explicitly, but redundant calls are expensive on a VideoCore IV).
    GLuint curProgram_ = 0;
    GLuint curVb_ = 0;
    GLuint curTex_ = 0;
    GpuState curState_;
    bool curSprite_ = false, stateValid_ = false;
    bool warnedThread_ = false;

    // TOD_GLES2_STATS=1: per-frame timing printed every 120 frames. glFinish after each stage separates the CPU cost
    // of issuing GL calls from the GPU time (this changes pacing; use it for measurements only).
    bool tiny_ = false, stats_ = false, bench_ = false, benchDone_ = false, forceLocal_ = false;
    double tUpload_ = 0, tState_ = 0, tTex_ = 0, tDraw_ = 0, tBind_ = 0;
    double tSubmitCpu_ = 0, tSubmitGpu_ = 0, tPresentCpu_ = 0, tPresentGpu_ = 0, tSwap_ = 0;
    uint64_t statSameState_ = 0, statMergeable_ = 0;
    uint64_t statDraws_ = 0, statFrames_ = 0, statSubmits_ = 0;
    static double Now() { return double(SDL_GetPerformanceCounter()) * 1000.0 / double(SDL_GetPerformanceFrequency()); }
    void StatsFrameEnd();
};

void Gles2Device::StatsFrameEnd() {
    if (++statFrames_ % 120) return;
    const double n = 120.0;
    SDL_Log("gles2 stats/frame: submit cpu %.2f ms (uniforms %.2f, state %.2f, texture %.2f, stream %.2f, drawcall %.2f) + gpu-wait %.2f ms | present cpu %.2f + gpu-wait %.2f ms | swap %.2f ms | %.0f draws (%.0f same-state as previous, %.0f also contiguous), %.1f submits",
            tSubmitCpu_ / n, tUpload_ / n, tState_ / n, tTex_ / n, tBind_ / n, tDraw_ / n, tSubmitGpu_ / n, tPresentCpu_ / n, tPresentGpu_ / n, tSwap_ / n, statDraws_ / n, statSameState_ / n, statMergeable_ / n, statSubmits_ / n);
    tSubmitCpu_ = tSubmitGpu_ = tPresentCpu_ = tPresentGpu_ = tSwap_ = tUpload_ = tState_ = tTex_ = tDraw_ = tBind_ = 0;
    statDraws_ = statSubmits_ = statSameState_ = statMergeable_ = 0;
}

Gles2Device::~Gles2Device() {
    if (ctx_ && gl_.glDeleteTextures) {
        DestroyTargets();
        ClearTextures();
        if (white_.id) gl_.glDeleteTextures(1, &white_.id);
        for (GLuint b : {staticVb_, dynVb_, spriteVb_, fullscreenVb_}) if (b) gl_.glDeleteBuffers(1, &b);
        for (Program* p : {&model_, &modelPlain_, &lean_, &sprite_, &present_prog_}) if (p->id) gl_.glDeleteProgram(p->id);
    }
    if (ctx_) SDL_GL_DestroyContext(ctx_);
    if (window_ && ownWindow_) SDL_DestroyWindow(window_);
}

bool Gles2Device::ThreadOk() {
    if (std::this_thread::get_id() == thread_) return true;
    if (!warnedThread_) {
        warnedThread_ = true;
        SDL_Log("gles2: GPU device used from a second thread; call ignored");
    }
    return false;
}

bool Gles2Device::CompileProgram(Program& p, const char* vsSource, const char* fsSource, const char* const* attribs,
                                 int attribCount, std::string* error, const char* define) {
    auto compile = [&](GLenum type, const char* src) -> GLuint {
        GLuint s = gl_.glCreateShader(type);
        const std::string text = std::string(define ? define : "") + src;  // #version-less ES 1.00: a #define may lead
        const char* srcs[1] = {text.c_str()};
        gl_.glShaderSource(s, 1, srcs, nullptr);
        gl_.glCompileShader(s);
        GLint ok = 0;
        gl_.glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[2048] = {};
            gl_.glGetShaderInfoLog(s, sizeof(log) - 1, nullptr, log);
            if (error) *error = std::string(type == GL_VERTEX_SHADER ? "vertex shader: " : "fragment shader: ") + log;
            gl_.glDeleteShader(s);
            return 0;
        }
        return s;
    };
    GLuint vs = compile(GL_VERTEX_SHADER, vsSource);
    if (!vs) return false;
    GLuint fs = compile(GL_FRAGMENT_SHADER, fsSource);
    if (!fs) {
        gl_.glDeleteShader(vs);
        return false;
    }
    p.id = gl_.glCreateProgram();
    gl_.glAttachShader(p.id, vs);
    gl_.glAttachShader(p.id, fs);
    for (int i = 0; i < attribCount; ++i) gl_.glBindAttribLocation(p.id, static_cast<GLuint>(i), attribs[i]);
    gl_.glLinkProgram(p.id);
    gl_.glDeleteShader(vs);
    gl_.glDeleteShader(fs);
    GLint ok = 0;
    gl_.glGetProgramiv(p.id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048] = {};
        gl_.glGetProgramInfoLog(p.id, sizeof(log) - 1, nullptr, log);
        if (error) *error = std::string("program link: ") + log;
        return false;
    }
    p.texLoc = gl_.glGetUniformLocation(p.id, "tex");
    return true;
}

bool Gles2Device::Init(const GpuDeviceDesc& desc, std::string* error) {
    thread_ = std::this_thread::get_id();
    bench_ = SDL_getenv("TOD_GLES2_BENCH") != nullptr;
    forceLocal_ = SDL_getenv("TOD_GLES2_FORCE_LOCAL") != nullptr;
    tiny_ = SDL_getenv("TOD_GLES2_TINY") != nullptr;  // bench only: a one-matrix constant-colour shader for every model draw
    directAllowed_ = !(SDL_getenv("TOD_GLES2_DIRECT") && SDL_getenv("TOD_GLES2_DIRECT")[0] == '0');
    leanAllowed_ = !(SDL_getenv("TOD_GLES2_LEAN") && SDL_getenv("TOD_GLES2_LEAN")[0] == '0');
    stats_ = bench_ || SDL_getenv("TOD_GLES2_STATS") != nullptr;
    width_ = desc.width;
    height_ = desc.height;
    follow_ = desc.followWindowSize;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    window_ = static_cast<SDL_Window*>(desc.nativeWindow);
    if (!window_) {
        window_ = SDL_CreateWindow("todi18n gles2", std::max(1, desc.width), std::max(1, desc.height),
                                   SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        ownWindow_ = true;
        if (!window_) {
            if (error) *error = std::string("SDL_CreateWindow (OpenGL ES): ") + SDL_GetError();
            return false;
        }
    }
    ctx_ = SDL_GL_CreateContext(window_);
    if (!ctx_) {
        if (error) *error = std::string("SDL_GL_CreateContext (OpenGL ES 2.0): ") + SDL_GetError();
        return false;
    }
    SDL_GL_MakeCurrent(window_, ctx_);
    SDL_GL_SetSwapInterval(desc.offscreen ? 0 : desc.syncInterval);

    bool missing = false;
#define X(name, ret, params)                                                                              \
    gl_.name = reinterpret_cast<ret(*) params>(SDL_GL_GetProcAddress(#name));                              \
    if (!gl_.name) {                                                                                       \
        if (error && !missing) *error = std::string("OpenGL ES function missing: ") + #name;               \
        missing = true;                                                                                    \
    }
    TOD_GLES2_FUNCTIONS(X)
#undef X
    if (missing) return false;

    const char* ext = reinterpret_cast<const char*>(gl_.glGetString(GL_EXTENSIONS));
    if (!ext) ext = "";
    npot_ = std::strstr(ext, "GL_OES_texture_npot") || std::strstr(ext, "GL_ARB_texture_non_power_of_two");
    depth24_ = std::strstr(ext, "GL_OES_depth24") != nullptr;
    SDL_Log("gles2: %s | %s | %s (npot %d, depth24 %d)", gl_.glGetString(GL_VENDOR), gl_.glGetString(GL_RENDERER),
            gl_.glGetString(GL_VERSION), npot_ ? 1 : 0, depth24_ ? 1 : 0);

    static const char* const modelAttribs[] = {"aPos", "aNrm", "aUv"};
    static const char* const spriteAttribs[] = {"aPos", "aCol", "aUv"};
    static const char* const presentAttribs[] = {"aUv"};
    std::string err;
    if (!CompileProgram(model_, kGles2ModelVertex, kGles2ModelFragment, modelAttribs, 3, &err, "#define LOCAL_LIGHTS 1\n") ||
        !CompileProgram(modelPlain_, kGles2ModelVertex, kGles2ModelFragment, modelAttribs, 3, &err) ||
        !CompileProgram(lean_, kGles2LeanVertex, kGles2LeanFragment, modelAttribs, 3, &err) ||
        !CompileProgram(sprite_, kGles2SpriteVertex, kGles2SpriteFragment, spriteAttribs, 3, &err) ||
        !CompileProgram(present_prog_, kGles2PresentVertex, kGles2PresentFragment, presentAttribs, 1, &err)) {
        if (error) *error = "gles2 shaders: " + err;
        return false;
    }
    if (tiny_) {
        static const char* const tinyVs = "attribute vec3 aPos; attribute vec3 aNrm; attribute vec2 aUv; uniform mat4 viewProj; void main() { gl_Position = viewProj * vec4(aPos, 1.0); }";
        static const char* const tinyFs = "precision mediump float; void main() { gl_FragColor = vec4(0.5); }";
        if (!CompileProgram(modelTiny_, tinyVs, tinyFs, modelAttribs, 3, &err)) { if (error) *error = "tiny: " + err; return false; }
        Uniform u; u.loc = gl_.glGetUniformLocation(modelTiny_.id, "viewProj"); u.offset = offsetof(ModelConstants, viewProj) / sizeof(float); u.matrix = true;
        modelTiny_.uniforms.push_back(u);
    }
    // Uniform tables: the model program takes the whole ModelConstants; vec4 names map to struct offsets.
    auto addUniform = [&](Program& p, const char* name, size_t offsetBytes, bool matrix) {
        GLint loc = gl_.glGetUniformLocation(p.id, name);
        if (loc < 0) return;
        Uniform u;
        u.loc = loc;
        u.offset = offsetBytes / sizeof(float);
        u.matrix = matrix;
        p.uniforms.push_back(u);
    };
#define M4(f) addUniform(model_, #f, offsetof(ModelConstants, f), true)
#define V4(f) addUniform(model_, #f, offsetof(ModelConstants, f), false)
    M4(viewProj); M4(world); M4(modelView); M4(projection);
    V4(lightDir); V4(diffuse); V4(flags); V4(litDir); V4(litDiffuse); V4(litAmbient); V4(fogParams); V4(fogColor);
    V4(localCount); V4(matSpecular); V4(litSpecular); V4(eyePos);
#undef M4
#undef V4
    model_.localLoc = gl_.glGetUniformLocation(model_.id, "local[0]");
    for (const char* name : {"viewProj", "world", "modelView", "projection"}) {
        const size_t off = std::strcmp(name, "viewProj") == 0 ? offsetof(ModelConstants, viewProj)
                         : std::strcmp(name, "world") == 0 ? offsetof(ModelConstants, world)
                         : std::strcmp(name, "modelView") == 0 ? offsetof(ModelConstants, modelView)
                                                               : offsetof(ModelConstants, projection);
        addUniform(modelPlain_, name, off, true);
    }
#define V4P(f) addUniform(modelPlain_, #f, offsetof(ModelConstants, f), false)
    V4P(lightDir); V4P(diffuse); V4P(flags); V4P(litDir); V4P(litDiffuse); V4P(litAmbient); V4P(fogParams); V4P(fogColor);
    V4P(localCount); V4P(matSpecular); V4P(litSpecular); V4P(eyePos);
#undef V4P
#define LM4(f) addUniform(lean_, #f, offsetof(LeanConstants, f), true)
#define LV4(f) addUniform(lean_, #f, offsetof(LeanConstants, f), false)
    LM4(modelView); LM4(projection); LV4(nL); LV4(lightA); LV4(lightD); LV4(fog); LV4(fogColor);
#undef LM4
#undef LV4
    addUniform(sprite_, "screen", offsetof(SpriteConstants, screen), false);

    // 1x1 white texture for untextured draws; the three vertex streams; the present triangle.
    {
        const uint8_t white[4] = {255, 255, 255, 255};
        gl_.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        gl_.glGenTextures(1, &white_.id);
        gl_.glBindTexture(GL_TEXTURE_2D, white_.id);
        gl_.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
        gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);  // the default mip filter would be incomplete
        gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        white_.width = white_.height = 1;
        white_.npotLimited = false;
        curTex_ = 0;
        const float tri[6] = {0, 0, 2, 0, 0, 2};
        gl_.glGenBuffers(1, &fullscreenVb_);
        gl_.glBindBuffer(GL_ARRAY_BUFFER, fullscreenVb_);
        gl_.glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
        gl_.glGenBuffers(1, &staticVb_);
        gl_.glGenBuffers(1, &dynVb_);
        gl_.glGenBuffers(1, &spriteVb_);
        curVb_ = 0;
    }
    if (!CreateTargets(width_, height_)) {
        if (error) *error = "gles2: cannot create the render target (framebuffer incomplete)";
        return false;
    }
    gl_.glDisable(GL_DITHER);
    gl_.glDisable(GL_SCISSOR_TEST);
    gl_.glFrontFace(GL_CW);
    return true;
}

bool Gles2Device::CreateTargets(int w, int h) {
    DestroyTargets();
    width_ = w;
    height_ = h;
    gl_.glGenTextures(1, &colorTex_);
    gl_.glBindTexture(GL_TEXTURE_2D, colorTex_);
    gl_.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    curTex_ = 0;
    gl_.glGenRenderbuffers(1, &depthRb_);
    gl_.glBindRenderbuffer(GL_RENDERBUFFER, depthRb_);
    gl_.glRenderbufferStorage(GL_RENDERBUFFER, depth24_ ? GL_DEPTH_COMPONENT24_OES : GL_DEPTH_COMPONENT16, w, h);
    gl_.glGenFramebuffers(1, &fbo_);
    gl_.glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    gl_.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex_, 0);
    gl_.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRb_);
    if (gl_.glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
    needClear_ = true;
    return true;
}

void Gles2Device::DestroyTargets() {
    if (fbo_) gl_.glDeleteFramebuffers(1, &fbo_);
    if (colorTex_) gl_.glDeleteTextures(1, &colorTex_);
    if (depthRb_) gl_.glDeleteRenderbuffers(1, &depthRb_);
    fbo_ = colorTex_ = depthRb_ = 0;
    curTex_ = 0;
}

bool Gles2Device::ResizeTarget(int w, int h) {
    if (!ThreadOk() || w <= 0 || h <= 0) return false;
    if (w == width_ && h == height_) return true;
    return CreateTargets(w, h);
}

bool Gles2Device::WindowSizePixels(int* w, int* h) const {
    if (!window_ || ownWindow_) return false;
    return SDL_GetWindowSizeInPixels(window_, w, h);
}

void Gles2Device::ClearTextures() {
    if (!ctx_) return;
    for (Tex& t : textures_) if (t.id) gl_.glDeleteTextures(1, &t.id);
    textures_.clear();
    curTex_ = 0;
}

static double UploadBudgetMs() {
    static const double ms = [] {
        if (const char* v = getenv("TOD_UPLOAD_BUDGET_MS")) return atof(v);
#ifdef __EMSCRIPTEN__
        return 4.0;   // the page's main thread also mixes the audio: a scene change must not upload hundreds of textures in one frame
#else
        return 0.0;
#endif
    }();
    return ms;
}

bool Gles2Device::UploadTexture(Tex& t, const RgbaImage& img, bool alphaWeighted) {
    t.npotLimited = !npot_ && (!IsPow2(img.width) || !IsPow2(img.height));
    gl_.glGenTextures(1, &t.id);
    gl_.glBindTexture(GL_TEXTURE_2D, t.id);
    gl_.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl_.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, img.width, img.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.pixels.data());
    if (!t.npotLimited) {
        std::vector<RgbaImage> builtMips;
        const auto& mips = TextureMipsFor(img, alphaWeighted, builtMips);
        int level = 1;
        for (const auto& m : mips)
            gl_.glTexImage2D(GL_TEXTURE_2D, level++, GL_RGBA, m.width, m.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, m.pixels.data());
        t.mips = !mips.empty();
    }
    curTex_ = 0;  // the bind above changed the cached binding
    t.minF = t.magF = t.wrapS = t.wrapT = 0;
    t.pending = nullptr;
    return true;
}

GpuTexture Gles2Device::CreateTexture(const RgbaImage& img, bool alphaWeighted) {
    if (!ThreadOk()) return 0;
    if (img.width <= 0 || img.height <= 0 || img.pixels.size() != static_cast<size_t>(img.width) * img.height * 4) return 0;
    Tex t;
    t.width = img.width;
    t.height = img.height;
    UploadTexture(t, img, alphaWeighted);
    textures_.push_back(t);
    return textures_.size();
}

GpuTexture Gles2Device::CreateTextureDeferred(const RgbaImage& img, bool alphaWeighted) {
    if (UploadBudgetMs() <= 0 || ownWindow_) return CreateTexture(img, alphaWeighted);   // headless captures need every texture at once
    if (!ThreadOk()) return 0;
    if (img.width <= 0 || img.height <= 0 || img.pixels.size() != static_cast<size_t>(img.width) * img.height * 4) return 0;
    Tex t;
    t.width = img.width;
    t.height = img.height;
    t.pending = &img;
    t.pendingWeighted = alphaWeighted;
    textures_.push_back(t);
    return textures_.size();
}

void Gles2Device::ApplySampler(Tex& t, const GpuState& s) {
    GLint mag = s.linear ? GL_LINEAR : GL_NEAREST;
    GLint min = mag;
    if (s.mipmapped && t.mips) min = (s.mipmapped == 2 && !s.linear) ? GL_NEAREST_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_LINEAR;
    GLint wrapS = t.npotLimited ? GL_CLAMP_TO_EDGE : ToWrap(s.addrU);
    GLint wrapT = t.npotLimited ? GL_CLAMP_TO_EDGE : ToWrap(s.addrV);
    if (t.minF != min) { gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min); t.minF = min; }
    if (t.magF != mag) { gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag); t.magF = mag; }
    if (t.wrapS != wrapS) { gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrapS); t.wrapS = wrapS; }
    if (t.wrapT != wrapT) { gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrapT); t.wrapT = wrapT; }
}

void Gles2Device::SetStaticVertices(const game::ModelVertex* v, size_t count) {
    if (!ThreadOk()) return;
    staticCount_ = count;
    gl_.glBindBuffer(GL_ARRAY_BUFFER, staticVb_);
    curVb_ = staticVb_;
    gl_.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(count * sizeof(game::ModelVertex)), count ? v : nullptr, GL_STATIC_DRAW);
}

void Gles2Device::SetDynamicVertices(const game::ModelVertex* v, size_t count) {
    dynData_.assign(reinterpret_cast<const uint8_t*>(v), reinterpret_cast<const uint8_t*>(v + count));
    dynPending_ = count > 0;
}

void Gles2Device::SetSpriteVertices(const game::TLVertex* v, size_t count) {
    spriteData_.assign(reinterpret_cast<const uint8_t*>(v), reinterpret_cast<const uint8_t*>(v + count));
    spritePending_ = count > 0;
}

bool Gles2Device::BeginFrame(const float clear[4]) {
    if (!ThreadOk()) return false;
    if (follow_ && window_ && !ownWindow_) {
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window_, &w, &h);
        if (w > 0 && h > 0 && (w != width_ || h != height_)) CreateTargets(w, h);
    }
    // The present pass is a 1:1 copy when the frame fills the window and no scanlines are on: draw into the window then.
    direct_ = false;
    if (directAllowed_ && window_ && !ownWindow_ && present_.crt == 0) {
        int winW = 0, winH = 0;
        SDL_GetWindowSizeInPixels(window_, &winW, &winH);
        const PresentParams& p = present_;
        const bool full = (p.w <= 0 || p.h <= 0) || (p.x == 0 && p.y == 0 && p.w == winW && p.h == winH);
        direct_ = full && winW == width_ && winH == height_;
        if (stats_ && !direct_) SDL_Log("gles2: no direct (win %dx%d target %dx%d present %d,%d %dx%d)", winW, winH, width_, height_, p.x, p.y, p.w, p.h);
    }
    std::memcpy(clear_, clear, sizeof(clear_));
    needClear_ = true;
    return true;
}

void Gles2Device::BindTarget() {
    gl_.glBindFramebuffer(GL_FRAMEBUFFER, direct_ ? 0 : fbo_);
    gl_.glViewport(0, 0, width_, height_);
}

void Gles2Device::ClearIfNeeded() {
    if (!needClear_) return;
    gl_.glDisable(GL_SCISSOR_TEST);
    gl_.glDepthMask(GL_TRUE);
    stateValid_ = false;  // the mask above is outside the state cache
    gl_.glClearColor(clear_[0], clear_[1], clear_[2], clear_[3]);
    gl_.glClearDepthf(1.0f);
    gl_.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    needClear_ = false;
}

void Gles2Device::SetState(const GpuState& s, bool sprite) {
    const GpuState& c = curState_;
    const bool all = !stateValid_;
    if (all || c.blendEnable != s.blendEnable) {
        if (s.blendEnable) gl_.glEnable(GL_BLEND); else gl_.glDisable(GL_BLEND);
    }
    if (s.blendEnable && (all || !c.blendEnable || c.srcBlend != s.srcBlend || c.dstBlend != s.dstBlend))
        gl_.glBlendFuncSeparate(ToBlend(s.srcBlend, false), ToBlend(s.dstBlend, false), ToBlend(s.srcBlend, true), ToBlend(s.dstBlend, true));
    if (all) gl_.glEnable(GL_DEPTH_TEST);
    if (all || c.zfunc != s.zfunc) gl_.glDepthFunc(ToCompare(s.zfunc));
    if (all || c.zwrite != s.zwrite) gl_.glDepthMask(s.zwrite ? GL_TRUE : GL_FALSE);
    // D3DCULL 1 none / 2 CW / 3 CCW with clockwise front faces: CW culled = front faces, CCW culled = back faces.
    const int cullNew = sprite || s.cull <= 1 ? 0 : s.cull;
    const int cullOld = all ? -1 : (curSprite_ || c.cull <= 1 ? 0 : c.cull);
    if (cullNew != cullOld) {
        if (cullNew == 0) gl_.glDisable(GL_CULL_FACE);
        else {
            gl_.glEnable(GL_CULL_FACE);
            gl_.glCullFace(cullNew == 2 ? GL_FRONT : GL_BACK);
        }
    }
    curState_ = s;
    curSprite_ = sprite;
    stateValid_ = true;
}

void Gles2Device::BindStream(GpuDraw::Stream stream, bool sprite) {
    GLuint vb = stream == GpuDraw::Stream::Static ? staticVb_ : stream == GpuDraw::Stream::Dynamic ? dynVb_ : spriteVb_;
    gl_.glBindBuffer(GL_ARRAY_BUFFER, vb);
    curVb_ = vb;
    if (sprite) {
        const GLsizei pitch = sizeof(game::TLVertex);
        gl_.glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, pitch, reinterpret_cast<const void*>(0));
        gl_.glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, pitch, reinterpret_cast<const void*>(16));
        gl_.glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, pitch, reinterpret_cast<const void*>(24));
    } else {
        const GLsizei pitch = sizeof(game::ModelVertex);
        gl_.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, pitch, reinterpret_cast<const void*>(0));
        gl_.glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, pitch, reinterpret_cast<const void*>(12));
        gl_.glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, pitch, reinterpret_cast<const void*>(24));
    }
}

void Gles2Device::Upload(Program& p, const void* constants, size_t localFloats) {
    const float* base = static_cast<const float*>(constants);
    for (Uniform& u : p.uniforms) {
        const float* src = base + u.offset;
        const size_t n = u.matrix ? 16 : 4;
        if (u.valid && std::memcmp(u.last, src, n * sizeof(float)) == 0) continue;
        std::memcpy(u.last, src, n * sizeof(float));
        u.valid = true;
        if (u.matrix) gl_.glUniformMatrix4fv(u.loc, 1, GL_FALSE, src);
        else gl_.glUniform4fv(u.loc, 1, src);
    }
    if (localFloats && p.localLoc >= 0) {
        const float* local = base + offsetof(ModelConstants, local) / sizeof(float);
        if (p.localLast.size() != localFloats || std::memcmp(p.localLast.data(), local, localFloats * sizeof(float)) != 0) {
            p.localLast.assign(local, local + localFloats);
            gl_.glUniform4fv(p.localLoc, static_cast<GLsizei>(localFloats / 4), local);
        }
    }
}

void Gles2Device::Submit(const GpuDrawList& list) {
    if (!ThreadOk()) return;
    const double t0 = stats_ ? Now() : 0;
    uploadedThisFrame_ = 0;
    uploadDeadline_ = captureWanted_ ? 1e300 : Now() + UploadBudgetMs();   // a capture must show every texture
    if (dynPending_) {
        gl_.glBindBuffer(GL_ARRAY_BUFFER, dynVb_);
        gl_.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(dynData_.size()), dynData_.data(), GL_STREAM_DRAW);
        dynPending_ = false;
    }
    if (spritePending_) {
        gl_.glBindBuffer(GL_ARRAY_BUFFER, spriteVb_);
        gl_.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(spriteData_.size()), spriteData_.data(), GL_STREAM_DRAW);
        spritePending_ = false;
    }
    BindTarget();
    ClearIfNeeded();
    Run(list, t0);
    // TOD_GLES2_BENCH=1: the first list with 140+ draws is drawn 60 more times and the stage costs of those identical
    // repeats are printed (a deterministic A/B for shader and state changes; TOD_GLES2_FORCE_LOCAL=1 uses the
    // local-light program for every draw).
    if (bench_ && !benchDone_ && list.draws.size() >= 140) {
        benchDone_ = true;
        {  // which feature combinations do the model draws use? (guides shader specialisation)
            std::map<std::string, int> hist;
            for (const GpuDraw& d : list.draws) {
                char k[160];
                if (d.pipeline == GpuDraw::Pipeline::Sprite) { std::snprintf(k, sizeof(k), "sprite"); }
                else {
                    const ModelConstants& c = list.model[d.constants];
                    std::snprintf(k, sizeof(k), "model tex%d lit%d unlit%d split%d nrm%d spec%d fog%d atest%d locals%d aSrc%d",
                                  c.flags[0] > 0.5f, c.litDir[3] > 0.5f, c.flags[1] > 0.5f, c.localCount[2] > 0.5f,
                                  c.localCount[1] > 1.5f ? 2 : c.localCount[1] > 0.5f, c.matSpecular[3] > 0.0f, c.fogParams[2] > 0.5f,
                                  c.flags[2] >= 0.0f, int(c.localCount[0]), c.flags[3] > 1.5f);
                }
                ++hist[k];
            }
            for (auto& [k, v] : hist) SDL_Log("gles2 combo %3d x %s", v, k.c_str());
        }
        tSubmitCpu_ = tSubmitGpu_ = tUpload_ = tState_ = tTex_ = tDraw_ = tBind_ = 0;
        statDraws_ = statSubmits_ = 0;
        for (int i = 0; i < 60; ++i) Run(list, Now());
        const double n = 60.0;
        SDL_Log("gles2 bench (%zu draws, identical repeats): cpu %.2f ms (uniforms %.2f, state %.2f, texture %.2f, stream %.2f, drawcall %.2f) + gpu %.2f ms%s",
                list.draws.size(), tSubmitCpu_ / n, tUpload_ / n, tState_ / n, tTex_ / n, tBind_ / n, tDraw_ / n, tSubmitGpu_ / n,
                forceLocal_ ? " [forced local-light program]" : "");
        tSubmitCpu_ = tSubmitGpu_ = tUpload_ = tState_ = tTex_ = tDraw_ = tBind_ = 0;
        statDraws_ = statSubmits_ = 0;
    }
}

bool Gles2Device::LeanEligible(const ModelConstants& c) {
    return c.flags[0] > 0.5f && c.litDir[3] > 0.5f && c.localCount[2] > 0.5f && c.localCount[1] > 1.5f &&
           c.matSpecular[3] <= 0.0f && c.localCount[0] < 0.5f;
}

void Gles2Device::FoldLean(const ModelConstants& c, LeanConstants* l) {
    std::memcpy(l->modelView, c.modelView, sizeof(l->modelView));
    std::memcpy(l->projection, c.projection, sizeof(l->projection));
    // mat3(world) as GL reads it: column j = world[4j .. 4j+2]. n = (x*c0 + y*c1 + z*c2) / det, c0 = w1 x w2 ...
    const float* w = c.world;
    auto col = [&](int j, float* v) { v[0] = w[4 * j]; v[1] = w[4 * j + 1]; v[2] = w[4 * j + 2]; };
    auto cross = [](const float* a, const float* b, float* r) {
        r[0] = a[1] * b[2] - a[2] * b[1];
        r[1] = a[2] * b[0] - a[0] * b[2];
        r[2] = a[0] * b[1] - a[1] * b[0];
    };
    auto dot = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    float w0[3], w1[3], w2[3], c0[3], c1[3], c2[3];
    col(0, w0); col(1, w1); col(2, w2);
    cross(w1, w2, c0); cross(w2, w0, c1); cross(w0, w1, c2);
    const float det = dot(w0, c0);
    const float* L = c.litDir;
    l->nL[0] = dot(c0, L) / det;
    l->nL[1] = dot(c1, L) / det;
    l->nL[2] = dot(c2, L) / det;
    l->nL[3] = 0;
    for (int i = 0; i < 3; ++i) {
        l->lightA[i] = c.litAmbient[i] * c.diffuse[i] * c.litDiffuse[3];
        l->lightD[i] = c.litDiffuse[i] * c.diffuse[i];
        l->fogColor[i] = c.fogColor[i];
    }
    l->lightA[3] = l->lightD[3] = l->fogColor[3] = 0;
    if (c.fogParams[2] > 0.5f) {
        const float span = c.fogParams[1] - c.fogParams[0];
        l->fog[0] = -1.0f / span;
        l->fog[1] = c.fogParams[1] / span;
    } else {
        l->fog[0] = 0.0f;
        l->fog[1] = 1.0f;
    }
    l->fog[2] = c.flags[2] >= 0.0f ? c.flags[2] : -1.0f;
    l->fog[3] = c.flags[3] > 1.5f ? 1.0f : c.diffuse[3];
}

void Gles2Device::Run(const GpuDrawList& list, double t0) {
    gl_.glViewport(0, 0, list.width > 0 ? list.width : width_, list.height > 0 ? list.height : height_);
    for (GLuint i : {0u, 1u, 2u}) gl_.glEnableVertexAttribArray(i);
    curProgram_ = 0;
    curVb_ = 0;
    stateValid_ = false;
    bool boundSprite = false, boundValid = false;
    GpuDraw::Stream boundStream = GpuDraw::Stream::Static;
    const GpuDraw* prevDraw = nullptr;
    for (const GpuDraw& d : list.draws) {
        if (stats_ && prevDraw) {
            const GpuDraw& q = *prevDraw;
            const bool sameMat = q.pipeline == d.pipeline && q.stream == d.stream && q.texture == d.texture &&
                                 std::memcmp(&q.state, &d.state, sizeof(GpuState)) == 0;
            const bool sameConst = q.constants == d.constants ||
                (d.pipeline == GpuDraw::Pipeline::Model
                     ? std::memcmp(&list.model[q.constants], &list.model[d.constants], sizeof(ModelConstants)) == 0
                     : std::memcmp(&list.sprite[q.constants], &list.sprite[d.constants], sizeof(SpriteConstants)) == 0);
            if (sameMat && sameConst) {
                ++statSameState_;
                if (q.first + q.count == d.first) ++statMergeable_;
            }
        }
        prevDraw = &d;
        const bool sprite = d.pipeline == GpuDraw::Pipeline::Sprite;
        Program* progp = &sprite_;
        if (!sprite && tiny_) progp = &modelTiny_;
        else if (!sprite && leanAllowed_ && !forceLocal_ && LeanEligible(list.model[d.constants])) progp = &lean_;
        else if (!sprite) progp = forceLocal_ || list.model[d.constants].localCount[0] >= 0.5f ? &model_ : &modelPlain_;
        Program& prog = *progp;
        const GLuint vb = d.stream == GpuDraw::Stream::Static ? staticVb_ : d.stream == GpuDraw::Stream::Dynamic ? dynVb_ : spriteVb_;
        if (!vb || d.count == 0) continue;
        if (prog.id != curProgram_) {
            gl_.glUseProgram(prog.id);
            curProgram_ = prog.id;
            if (prog.texLoc >= 0) gl_.glUniform1i(prog.texLoc, 0);
            boundValid = false;
        }
        double m0 = stats_ ? Now() : 0, m1;
        SetState(d.state, sprite);
        if (stats_) { m1 = Now(); tState_ += m1 - m0; m0 = m1; }
        if (!boundValid || curVb_ != vb || boundSprite != sprite || boundStream != d.stream) {
            BindStream(d.stream, sprite);
            boundSprite = sprite;
            boundStream = d.stream;
            boundValid = true;
        }
        if (stats_) { m1 = Now(); tBind_ += m1 - m0; m0 = m1; }
        // Texture: 1-based handle, 0 = none (white).
        Tex* t = d.texture && d.texture <= textures_.size() ? &textures_[d.texture - 1] : &white_;
        if (t->pending) {   // deferred upload: a few per frame (at least one); the draws of the others wait for a later frame
            if (uploadedThisFrame_ > 0 && Now() > uploadDeadline_) continue;
            UploadTexture(*t, *t->pending, t->pendingWeighted);
            ++uploadedThisFrame_;
        }
        if (curTex_ != t->id) {
            gl_.glBindTexture(GL_TEXTURE_2D, t->id);
            curTex_ = t->id;
        }
        if (t != &white_) {
            GpuState s = d.state;
            ApplySampler(*t, s);
        }
        if (stats_) { m1 = Now(); tTex_ += m1 - m0; m0 = m1; }
        if (sprite) {
            Upload(prog, &list.sprite[d.constants], 0);
        } else if (progp == &lean_) {
            LeanConstants lc;
            FoldLean(list.model[d.constants], &lc);
            Upload(prog, &lc, 0);
        } else {
            const ModelConstants& c = list.model[d.constants];
            const size_t lights = std::min<size_t>(kMaxLocalLights, static_cast<size_t>(std::max(0.0f, c.localCount[0])));
            Upload(prog, &c, lights * 5 * 4);
        }
        if (stats_) { m1 = Now(); tUpload_ += m1 - m0; m0 = m1; }
        gl_.glDrawArrays(sprite ? GL_TRIANGLE_STRIP : GL_TRIANGLES, static_cast<GLint>(d.first), static_cast<GLsizei>(d.count));
        if (stats_) tDraw_ += Now() - m0;
    }
    if (stats_) {
        const double t1 = Now();
        gl_.glFinish();
        const double t2 = Now();
        tSubmitCpu_ += t1 - t0;
        tSubmitGpu_ += t2 - t1;
        statDraws_ += list.draws.size();
        ++statSubmits_;
    }
}

void Gles2Device::DrawPresent(int x, int y, int w, int h, int crt) {
    Program& p = present_prog_;
    gl_.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    int winW = 0, winH = 0;
    SDL_GetWindowSizeInPixels(window_, &winW, &winH);
    gl_.glDisable(GL_DEPTH_TEST);
    gl_.glDisable(GL_BLEND);
    gl_.glDisable(GL_CULL_FACE);
    gl_.glDisable(GL_SCISSOR_TEST);
    stateValid_ = false;
    gl_.glViewport(0, 0, winW, winH);
    gl_.glClearColor(0, 0, 0, 1);
    gl_.glClear(GL_COLOR_BUFFER_BIT);
    gl_.glViewport(x, winH - (y + h), w, h);  // GL's origin is the bottom left
    gl_.glUseProgram(p.id);
    curProgram_ = p.id;
    gl_.glUniform1i(p.texLoc, 0);
    gl_.glBindTexture(GL_TEXTURE_2D, colorTex_);
    curTex_ = colorTex_;
    const float src[4] = {float(width_), float(height_), 1.0f / width_, 1.0f / height_};
    const float dst[4] = {float(w), float(h), float(crt), 480.0f};
    gl_.glUniform4fv(gl_.glGetUniformLocation(p.id, "src"), 1, src);
    gl_.glUniform4fv(gl_.glGetUniformLocation(p.id, "dst"), 1, dst);
    gl_.glBindBuffer(GL_ARRAY_BUFFER, fullscreenVb_);
    curVb_ = fullscreenVb_;
    gl_.glDisableVertexAttribArray(1);
    gl_.glDisableVertexAttribArray(2);
    gl_.glEnableVertexAttribArray(0);
    gl_.glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    gl_.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl_.glEnable(GL_DEPTH_TEST);
}

void Gles2Device::EndFrame() {
    if (!ThreadOk()) return;
    if (needClear_) {
        BindTarget();
        ClearIfNeeded();
    }
    if (window_ && !ownWindow_) {
        int winW = 0, winH = 0;
        SDL_GetWindowSizeInPixels(window_, &winW, &winH);
        PresentParams p = present_;
        if (p.w <= 0 || p.h <= 0) {
            p.x = p.y = 0;
            p.w = winW;
            p.h = winH;
        }
        const double t0 = stats_ ? Now() : 0;
        if (!direct_) DrawPresent(p.x, p.y, p.w, p.h, p.crt);
        if (captureWanted_) {  // the frame as it is about to be shown (back buffer, bottom row first in GL)
            captureWanted_ = false;
            std::vector<uint8_t> px(size_t(winW) * winH * 4);
            gl_.glBindFramebuffer(GL_FRAMEBUFFER, 0);
            gl_.glPixelStorei(GL_PACK_ALIGNMENT, 1);
            gl_.glFinish();
            gl_.glReadPixels(0, 0, winW, winH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
            captured_.resize(px.size());
            for (int y = 0; y < winH; ++y)
                std::memcpy(&captured_[size_t(y) * winW * 4], &px[size_t(winH - 1 - y) * winW * 4], size_t(winW) * 4);
            for (size_t i = 3; i < captured_.size(); i += 4) captured_[i] = 255;
            capW_ = winW;
            capH_ = winH;
        }
        if (const char* dump = SDL_getenv("TOD_GLES2_DUMP")) {  // debug: write frame 300 of the window back buffer as a PPM
            static int n = 0;
            if (++n == 300) {
                std::vector<uint8_t> px(size_t(winW) * winH * 4);
                gl_.glBindFramebuffer(GL_FRAMEBUFFER, 0);
                gl_.glPixelStorei(GL_PACK_ALIGNMENT, 1);
                gl_.glFinish();
                gl_.glReadPixels(0, 0, winW, winH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
                if (FILE* f = std::fopen(dump, "wb")) {
                    std::fprintf(f, "P6 %d %d 255\n", winW, winH);
                    for (int y = winH - 1; y >= 0; --y)
                        for (int x = 0; x < winW; ++x) std::fwrite(&px[(size_t(y) * winW + x) * 4], 1, 3, f);
                    std::fclose(f);
                }
            }
        }
        if (stats_) {
            const double t1 = Now();
            gl_.glFinish();
            const double t2 = Now();
            SDL_GL_SwapWindow(window_);
            const double t3 = Now();
            tPresentCpu_ += t1 - t0;
            tPresentGpu_ += t2 - t1;
            tSwap_ += t3 - t2;
            StatsFrameEnd();
        } else {
            SDL_GL_SwapWindow(window_);
        }
    }
}

bool Gles2Device::ReadPixels(std::vector<uint8_t>* rgba) {
    if (!ThreadOk()) return false;
    BindTarget();
    ClearIfNeeded();
    const size_t stride = static_cast<size_t>(width_) * 4;
    std::vector<uint8_t> raw(stride * height_);
    gl_.glPixelStorei(GL_PACK_ALIGNMENT, 1);
    gl_.glFinish();
    gl_.glReadPixels(0, 0, width_, height_, GL_RGBA, GL_UNSIGNED_BYTE, raw.data());
    rgba->resize(raw.size());
    for (int y = 0; y < height_; ++y)  // GL reads the bottom row first; callers expect the top row first
        std::memcpy(rgba->data() + y * stride, raw.data() + static_cast<size_t>(height_ - 1 - y) * stride, stride);
    return true;
}

}  // namespace

std::unique_ptr<GpuDevice> CreateGles2Device(const GpuDeviceDesc& desc, std::string* error) {
    auto d = std::make_unique<Gles2Device>();
    if (!d->Init(desc, error)) return nullptr;
    return d;
}

}  // namespace port
