#pragma once

// GLSL ES 1.00 sources of the GLES2 backend: hand ports of the base-game paths of kModelShaderHlsl / kSpriteShaderHlsl /
// kPresentShaderHlsl (hlsl_shaders.h). The optional modern paths (per-pixel lighting, soft particles, material maps,
// shadow maps, anisotropic point sampling) are not ported; the backend reports them unavailable.
//
// Matrices: the C++ side uploads row-major matrices for row vectors (HLSL mul(v, M)). Handed to GL as column-major
// data they become the transpose, so GLSL `M * v` equals HLSL `mul(v, M)`.
// Depth: the other backends use a reversed depth (clear 0, GREATER-style compares) in a D3D clip space (z in 0..w).
// Here the clip z is converted to GL's -w..w and un-reversed, `z_gl = w - 2 * z_reversed`, so depth is stored the
// original way (near 0, far 1) and the D3D compare functions map straight to GL.
// Our own shaders (no game code).

namespace port {

// The local-light loop indexes a uniform array dynamically, which is expensive per draw on the VideoCore IV's Mesa
// driver; the program is compiled twice (-DLOCAL_LIGHTS) and draws without local lights use the cheap one.
inline const char kGles2ModelVertex[] = R"(
attribute vec3 aPos;
attribute vec3 aNrm;
attribute vec2 aUv;
uniform mat4 viewProj;
uniform mat4 world;
uniform mat4 modelView;
uniform mat4 projection;
uniform vec4 lightDir;
uniform vec4 diffuse;
uniform vec4 flags;
uniform vec4 litDir;
uniform vec4 litDiffuse;
uniform vec4 litAmbient;
uniform vec4 fogParams;
uniform vec4 fogColor;
uniform vec4 localCount;
uniform vec4 matSpecular;
uniform vec4 litSpecular;
uniform vec4 eyePos;
#ifdef LOCAL_LIGHTS
uniform vec4 local[40];
#endif
varying vec3 vNrm;
varying vec2 vUv;
varying float vDepth;
varying vec4 vLit;
varying vec3 vSpec;
void main() {
    vec4 wp = world * vec4(aPos, 1.0);
    vec4 clip;
    if (localCount.z > 0.5) {
        vec4 eye = modelView * vec4(aPos, 1.0);
        clip = projection * eye;
    } else {
        clip = viewProj * wp;
    }
    gl_Position = vec4(clip.xy, clip.w - 2.0 * clip.z, clip.w);
    mat3 w3 = mat3(world);
    vec3 nrm = w3 * aNrm;
    vNrm = nrm;
    vUv = aUv;
    vDepth = clip.w;
    vLit = vec4(1.0);
    vSpec = vec3(0.0);
    if (litDir.w > 0.5) {
        vec3 n = normalize(nrm);
        if (localCount.y > 1.5) {
            vec3 c0 = cross(w3[1], w3[2]);
            vec3 c1 = cross(w3[2], w3[0]);
            vec3 c2 = cross(w3[0], w3[1]);
            float det = dot(w3[0], c0);
            n = (aNrm.x * c0 + aNrm.y * c1 + aNrm.z * c2) / det;
        } else if (localCount.y > 0.5) {
            n = nrm;
        }
        vec3 matAmbient = diffuse.rgb * litDiffuse.w;
        float ndl = dot(n, litDir.xyz);
        vec3 c = litAmbient.rgb * matAmbient + litDiffuse.rgb * diffuse.rgb * max(0.0, ndl);
        if (matSpecular.w > 0.0 && ndl > 0.0) {
            vec3 h = normalize(normalize(eyePos.xyz - wp.xyz) + litDir.xyz);
            vec3 specNormal = localCount.w > 0.5 ? normalize(n) : n;
            vSpec = clamp(matSpecular.rgb * litSpecular.rgb * pow(clamp(dot(specNormal, h), 0.0, 1.0), matSpecular.w), 0.0, 1.0);
        }
#ifdef LOCAL_LIGHTS
        for (int k = 0; k < 8; ++k) {
            if (float(k) >= localCount.x) break;
            vec4 p0 = local[k * 5];
            vec4 p1 = local[k * 5 + 1];
            vec4 p2 = local[k * 5 + 2];
            vec4 p3 = local[k * 5 + 3];
            vec4 p4 = local[k * 5 + 4];
            vec3 l = p0.xyz - wp.xyz;
            float d = length(l);
            if (d > p0.w) continue;
            l = l / max(d, 1e-6);
            float att = 1.0 / max(p3.x + p3.y * d + p3.z * d * d, 1e-6);
            float spot = 1.0;
            if (p2.w > 1.5) {
                float rho = dot(-l, normalize(p1.xyz));
                if (rho <= p4.x) spot = rho <= p4.y ? 0.0 : pow(clamp((rho - p4.y) / max(p4.x - p4.y, 1e-6), 0.0, 1.0), p1.w);
            }
            c += p2.rgb * diffuse.rgb * max(0.0, dot(n, l)) * att * spot;
        }
#endif
        vLit = vec4(clamp(c, 0.0, 1.0), 1.0);
    }
}
)";

inline const char kGles2ModelFragment[] = R"(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
uniform sampler2D tex;
uniform vec4 lightDir;
uniform vec4 diffuse;
uniform vec4 flags;
uniform vec4 litDir;
uniform vec4 fogParams;
uniform vec4 fogColor;
varying vec3 vNrm;
varying vec2 vUv;
varying float vDepth;
varying vec4 vLit;
varying vec3 vSpec;
void main() {
    vec4 t = flags.x > 0.5 ? texture2D(tex, vUv) : vec4(1.0);
    float a = flags.x > 0.5 ? (flags.w > 1.5 ? t.a : t.a * diffuse.a) : diffuse.a;
    if (flags.z >= 0.0 && a - flags.z < 0.0) discard;
    vec3 c;
    if (litDir.w > 0.5) {
        c = clamp(t.rgb * vLit.rgb + vSpec, 0.0, 1.0);
    } else {
        c = diffuse.rgb * t.rgb;
        float l = flags.y > 0.5 ? 1.0 : 0.35 + 0.65 * abs(dot(normalize(vNrm), lightDir.xyz));
        c *= l;
    }
    if (fogParams.z > 0.5) {
        float f = clamp((fogParams.y - vDepth) / (fogParams.y - fogParams.x), 0.0, 1.0);
        c = mix(fogColor.rgb, c, f);
    }
    gl_FragColor = vec4(c, a);
}
)";

// Lean model program for the dominant draw type (textured, D3D7-lit, split projection, cofactor normals, no specular, no
// local lights; about 95 % of the model draws of a stage). Everything the general program derives per vertex or per
// draw is folded on the CPU (normal . light direction into one vector, ambient / diffuse colour products, fog as
// a scale and offset), so the compiled shader has few uniforms and no branches (VideoCore IV: cost per draw is mostly
// the uniform stream). Same results as kGles2ModelVertex / Fragment for these draws.
inline const char kGles2LeanVertex[] = R"(
attribute vec3 aPos;
attribute vec3 aNrm;
attribute vec2 aUv;
uniform mat4 modelView;
uniform mat4 projection;
uniform vec4 nL;      // xyz: (cofactor normal matrix)^T * light direction
uniform vec4 lightA;  // rgb: ambient colour product
uniform vec4 lightD;  // rgb: diffuse colour product
varying vec2 vUv;
varying float vDepth;
varying vec3 vLit;
void main() {
    vec4 clip = projection * (modelView * vec4(aPos, 1.0));
    gl_Position = vec4(clip.xy, clip.w - 2.0 * clip.z, clip.w);
    vUv = aUv;
    vDepth = clip.w;
    vLit = clamp(lightA.rgb + lightD.rgb * max(0.0, dot(aNrm, nL.xyz)), 0.0, 1.0);
}
)";

inline const char kGles2LeanFragment[] = R"(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
uniform sampler2D tex;
uniform vec4 fog;       // x, y: fog factor = depth * x + y; z: alpha-test threshold (negative = off); w: alpha multiplier
uniform vec4 fogColor;
varying vec2 vUv;
varying float vDepth;
varying vec3 vLit;
void main() {
    vec4 t = texture2D(tex, vUv);
    float a = t.a * fog.w;
    if (a - fog.z < 0.0) discard;
    vec3 c = clamp(t.rgb * vLit, 0.0, 1.0);
    c = mix(fogColor.rgb, c, clamp(vDepth * fog.x + fog.y, 0.0, 1.0));
    gl_FragColor = vec4(c, a);
}
)";

inline const char kGles2SpriteVertex[] = R"(
attribute vec4 aPos;
attribute vec4 aCol;
attribute vec2 aUv;
varying vec4 vCol;
varying vec2 vUv;
void main() {
    float w = 1.0 / aPos.w;
    // +0.5: the D3D9 pixel centre convention, so an integer sprite edge lies exactly ON a pixel centre. That is a tie the rasteriser decides, and
    // the Pi's VC4 decides it differently from Mesa's llvmpipe (a 1 px sprite shifted a pixel, one pixel row missing in a tiled edge: the tutorial's
    // green box). Leaning the edges 1/16 px inwards (VC4 snaps vertices to a 1/16 px grid, so anything smaller rounds back onto the tie) settles every tie the way the top-left rule does, on every GPU.
    float x = (aPos.x + 0.5 - 0.0625) / 320.0 - 1.0;
    float y = 1.0 - (aPos.y + 0.5 - 0.0625) / 240.0;
    gl_Position = vec4(x * w, y * w, (2.0 * aPos.z - 1.0) * w, w);  // un-reversed depth, see the file comment
    vCol = aCol.zyxw;  // the ARGB dword's bytes arrive as B, G, R, A
    vUv = aUv;
}
)";

inline const char kGles2SpriteFragment[] = R"(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
uniform sampler2D tex;
uniform vec4 screen;
varying vec4 vCol;
varying vec2 vUv;
void main() {
    vec4 c = vCol;
    if (screen.w > 0.5) c *= texture2D(tex, vUv);
    if (screen.z >= 0.0 && c.a - screen.z < 0.0) discard;
    gl_FragColor = c;
}
)";

inline const char kGles2PresentVertex[] = R"(
attribute vec2 aUv;
varying vec2 vUv;
void main() {
    vUv = aUv;
    gl_Position = vec4(aUv * 2.0 - 1.0, 0.0, 1.0);
}
)";

// Sharp bilinear scaling of the off-screen frame into the window (kPresentShaderHlsl's SharpSample), with the
// scanline option reduced to the plain row darkening. The frame texture is stored bottom row first, which is what
// GL's texture space expects, so no flip is needed.
inline const char kGles2PresentFragment[] = R"(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
uniform sampler2D tex;
uniform vec4 src;  // x, y: source size (texels); z, w: 1 / size
uniform vec4 dst;  // x, y: destination rectangle size (pixels); z: crt strength; w: game rows
varying vec2 vUv;
void main() {
    vec2 texel = vUv * src.xy;
    vec2 scale = dst.xy / src.xy;
    vec2 f = fract(texel);
    vec2 snapped = floor(texel) + 0.5 + clamp((f - 0.5) * scale, -0.5, 0.5);
    vec3 c = texture2D(tex, snapped * src.zw).rgb;
    if (dst.z > 0.5) {
        float row = (1.0 - vUv.y) * dst.w;
        float gap = 0.5 + 0.5 * cos(6.283185 * (row - 0.25));
        float amp = clamp(dst.y / dst.w - 1.0, 0.0, 1.0);
        c *= 1.0 - 0.18 * dst.z * gap * amp;
        c *= 1.0 + 0.06 * dst.z * amp;
    }
    gl_FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";

}  // namespace port
