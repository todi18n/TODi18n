// Phase 1 of docs/WASM-PORT.md: a window that clears to a colour, driven by SDL's main callbacks (route A).
#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_opengles2.h>

static SDL_Window* g_window;
static SDL_GLContext g_gl;
static Uint64 g_frames;

SDL_AppResult SDL_AppInit(void**, int, char**) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return SDL_APP_FAILURE;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    g_window = SDL_CreateWindow("todi18n", 640, 480, SDL_WINDOW_OPENGL);
    if (!g_window) return SDL_APP_FAILURE;
    g_gl = SDL_GL_CreateContext(g_window);
    if (!g_gl) return SDL_APP_FAILURE;
    SDL_Log("GL_VERSION %s  sizeof(void*)=%d", (const char*)glGetString(GL_VERSION), (int)sizeof(void*));
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void*, SDL_Event* e) { return e->type == SDL_EVENT_QUIT ? SDL_APP_SUCCESS : SDL_APP_CONTINUE; }

SDL_AppResult SDL_AppIterate(void*) {
    glClearColor(0.8f, 0.1f, 0.1f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    SDL_GL_SwapWindow(g_window);
    if (++g_frames == 3) SDL_Log("frames running");
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void*, SDL_AppResult) {}
