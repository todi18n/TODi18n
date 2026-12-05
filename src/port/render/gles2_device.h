#pragma once

// OpenGL ES 2.0 GpuDevice (SDL3 creates the context: EGL on Linux / KMSDRM, so the same code runs on the desktop and on
// a Raspberry Pi 1's VideoCore IV, which has no Vulkan). desc.nativeWindow = an SDL_Window created with
// SDL_WINDOW_OPENGL and the ES 2.0 context attributes (platform::Options::gles), or null + desc.offscreen for headless
// rendering with readback (the device then makes its own hidden window). The frame is rendered into an off-screen
// target of desc.width x desc.height and scaled into the window by the present pass.
//
// Base game only: the two pipelines with D3D7 fixed-function state. The optional modern graphics (post effects, TAA,
// ambient occlusion, shadows, scene effects) are reported unavailable. No GL headers or link-time GL: gles2_api.h.
// The device and all its textures belong to the thread that created it. Details: docs/RASPBERRY-PI-1-PORT.md.

#include <memory>
#include <string>

#include "gpu_device.h"

namespace port {

std::unique_ptr<GpuDevice> CreateGles2Device(const GpuDeviceDesc& desc, std::string* error);

}  // namespace port
