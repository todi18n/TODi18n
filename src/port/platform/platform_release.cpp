// Platform::OpenReleasePage: linked into `play` only. The TOD build (target `tod`) has no update check and must not carry
// the release address, so it lives outside platform_sdl.cpp, which both executables link.
#include "port/platform/platform.h"

#include <SDL3/SDL_misc.h>

namespace platform {

bool Platform::OpenReleasePage() {
    return SDL_OpenURL("https://github.com/GitFist/hotd2-re/releases/latest");
}

}  // namespace platform
