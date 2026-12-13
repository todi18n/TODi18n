#pragma once

// The display configuration of a run. There is no settings page: these are built-in defaults, changed only by the
// command line (--fullscreen, --width, --height, --blood, --renderer).

#include "port/render/blood_color.h"
#include "port/render/graphics_options.h"

namespace play {

struct DisplaySettings {
    bool fullscreen = false;
    int windowScale = 2;    // the window opens at this multiple of 640x480
    bool stretch = false;   // false: the 4:3 image centred with bars
    int viewport = 0;       // 0 original 4:3
    port::BloodColor bloodColor = port::BloodColor::Red;
    int crt = 0;            // 0 off
    int renderScale = 2;    // internal resolution of the frame: x 640x480 (the 2x window's own pixels)
    port::GraphicsOptions graphics;
    bool integerScale = false;
    int frameCap = 60;  // presentation only; the simulation stays at 60 Hz
    int resolutionMode = 0;
    bool operator==(const DisplaySettings&) const = default;
    bool operator!=(const DisplaySettings& o) const { return !(*this == o); }
};

inline port::GraphicsOptions SupportedGraphicsOptions(port::GraphicsOptions g, const port::GraphicsCapabilities& caps) {
    if (g.msaa == 4 && !caps.msaa4) g.msaa = caps.msaa2 ? 2 : 1;
    if (g.msaa == 2 && !caps.msaa2) g.msaa = 1;
    if (!caps.msaa2 && !caps.msaa4) g.alphaToCoverage = false;
    int af = 1;
    for (int value : {2, 4, 8, 16})
        if (value <= caps.maxAnisotropy && value <= g.anisotropy) af = value;
    g.anisotropy = af;
    if ((g.postAA == 2 && !caps.smaa) || (g.postAA == 3 && !caps.cmaa2)) g.postAA = 0;
    if (!caps.temporalAA) g.temporalAA = false;
    if (!caps.spatialFSR1) g.spatialUpscaler = 0;
    if (!caps.outputResolutionHud) g.outputResolutionHud = false;
    if (!caps.softParticles) g.softParticles = 0;
    if (!caps.materialMaps) g.materialMaps = false;
    if (!caps.ambientOcclusion) g.ambientOcclusion = 0;
    if (!caps.shadowMaps) g.shadowMaps = 0;
    if (!caps.sceneEffects) g.volumetricFog = g.reflections = g.cinematicFocus = 0;
    if (!caps.hdrOutput) g.hdrOutput = false;
    if (!caps.tearing) g.allowTearing = false;
    if (!caps.lowLatency) g.lowLatency = false;
    return g;
}

// Keep unsupported requests in the saved profile. Only device failures on
// supported features may change a choice; switching renderers is temporary.
inline port::GraphicsOptions PreserveGraphicsPreferences(const port::GraphicsOptions& requested,
                                                        const port::GraphicsOptions& applied,
                                                        const port::GraphicsCapabilities& caps) {
    auto saved = applied;
    const auto supported = SupportedGraphicsOptions(requested, caps);
    if (supported.msaa != requested.msaa) saved.msaa = requested.msaa;
    if (supported.alphaToCoverage != requested.alphaToCoverage) saved.alphaToCoverage = requested.alphaToCoverage;
    if (supported.anisotropy != requested.anisotropy) saved.anisotropy = requested.anisotropy;
    if (supported.postAA != requested.postAA) saved.postAA = requested.postAA;
    if (supported.temporalAA != requested.temporalAA) saved.temporalAA = requested.temporalAA;
    if (supported.spatialUpscaler != requested.spatialUpscaler) saved.spatialUpscaler = requested.spatialUpscaler;
    if (supported.outputResolutionHud != requested.outputResolutionHud) saved.outputResolutionHud = requested.outputResolutionHud;
    if (supported.softParticles != requested.softParticles) saved.softParticles = requested.softParticles;
    if (supported.materialMaps != requested.materialMaps) saved.materialMaps = requested.materialMaps;
    if (supported.ambientOcclusion != requested.ambientOcclusion) saved.ambientOcclusion = requested.ambientOcclusion;
    if (supported.shadowMaps != requested.shadowMaps) saved.shadowMaps = requested.shadowMaps;
    if (supported.volumetricFog != requested.volumetricFog) saved.volumetricFog = requested.volumetricFog;
    if (supported.reflections != requested.reflections) saved.reflections = requested.reflections;
    if (supported.cinematicFocus != requested.cinematicFocus) saved.cinematicFocus = requested.cinematicFocus;
    if (supported.hdrOutput != requested.hdrOutput) saved.hdrOutput = requested.hdrOutput;
    if (supported.allowTearing != requested.allowTearing) saved.allowTearing = requested.allowTearing;
    if (supported.lowLatency != requested.lowLatency) saved.lowLatency = requested.lowLatency;
    return saved;
}

}  // namespace play
