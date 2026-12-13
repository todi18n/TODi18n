#pragma once

// Shared by color, depth and motion shaders.
#define TOD_MATERIAL_OPACITY_HLSL R"(
float SourceMaterialAlpha(float sampledAlpha, float faceAlpha, float code, bool textured) {
    return textured ? (code > 1.5 ? sampledAlpha : sampledAlpha * faceAlpha) : faceAlpha;
}
)"
