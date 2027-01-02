# Native port. Layers (the old platform note (removed)):
#   platform-free:  port_render (assets, ModelRenderer front end, scenes), port_input_core (display image fitting), port_play (menus, top level)
#   backends:       port_gpu_d3d11 (Windows), port_gpu_sdl (SDL_GPU), port_audio (XAudio2, Windows), port_audio_sdl
#   platform layer: port_platform (SDL3: window, events, clock, device / audio creation, PNG)

add_library(port_input_core STATIC input/aim_map.cpp)
target_include_directories(port_input_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
  target_compile_definitions(port_input_core PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
  # ws2_32: the Keychron LED sink (tools/led_sink.h) streams on loopback TCP and talks to a Keychron over HID (hid, setupapi)
  target_link_libraries(port_input_core PUBLIC ws2_32 hid setupapi)
endif()

# Optional asset pack lookup (TOD_ASSET_DIR; the old remaster note (removed)), shared by the renderer and the audio backends.
add_library(port_assets STATIC assets/asset_override.cpp render/png_read.cpp)
target_include_directories(port_assets PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/src)

# Asset loading + the backend-neutral model / sprite renderer on top of the native decoders in src/game.
add_library(port_render STATIC render/asset_store.cpp render/model_renderer.cpp render/render_pose.cpp scene/scene.cpp
                               render/ui_font.cpp render/key_label_font.cpp render/prefetch_plan.cpp)
target_include_directories(port_render PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(port_render PUBLIC game port_assets)
add_executable(prefetch_plan_test ${CMAKE_SOURCE_DIR}/tests/prefetch_plan_test.cpp)
target_link_libraries(prefetch_plan_test PRIVATE port_render)
add_test(NAME prefetch_plan_test COMMAND prefetch_plan_test)

if(WIN32)
  target_link_libraries(port_render PUBLIC gdi32)
  add_library(port_gpu_d3d11 STATIC render/d3d11_device.cpp)
  target_compile_definitions(port_gpu_d3d11 PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(port_gpu_d3d11 PUBLIC port_render)

  # Sound output (XAudio2) for game::SoundDriver.
  add_library(port_audio STATIC audio/xaudio_backend.cpp)
  target_include_directories(port_audio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_definitions(port_audio PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(port_audio PUBLIC game_sound port_assets xaudio2 ole32)

endif()

if(TOD_SDL3)
  add_library(port_audio_sdl STATIC audio/sdl_audio_backend.cpp audio/worklet_audio_backend.cpp)
  target_include_directories(port_audio_sdl PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(port_audio_sdl PUBLIC game_sound port_assets tod_sdl3)

  add_library(port_platform STATIC platform/platform_sdl.cpp)
  target_include_directories(port_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
  if(UNIX AND NOT APPLE)  # per-keyboard identity on X11 (SDL reports every keyboard as 0 there): XInput2 raw key events
    find_package(X11)
    if(X11_FOUND AND X11_Xi_FOUND)
      target_sources(port_platform PRIVATE platform/x11_keyboards.cpp)
      target_include_directories(port_platform PRIVATE ${X11_INCLUDE_DIR} ${X11_Xi_INCLUDE_PATH})
      target_link_libraries(port_platform PUBLIC ${X11_LIBRARIES} ${X11_Xi_LIB})
      target_compile_definitions(port_platform PRIVATE TOD_HAVE_X11_KEYBOARDS)
    endif()
  endif()
  target_link_libraries(port_platform PUBLIC port_render port_input_core port_audio_sdl tod_sdl3)
  if(WIN32)
    target_compile_definitions(port_platform PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(port_platform PUBLIC port_gpu_d3d11 port_audio)
  endif()
  if(TOD_SDL_GPU)
    add_library(port_gpu_sdl STATIC render/sdl_gpu_device.cpp)
    target_link_libraries(port_gpu_sdl PUBLIC port_render tod_sdl3)
    if(WIN32)
      target_compile_definitions(port_gpu_sdl PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    endif()
    target_compile_definitions(port_platform PRIVATE TOD_HAVE_SDL_GPU)
    target_link_libraries(port_platform PUBLIC port_gpu_sdl)
  endif()

  option(TOD_GLES2 "Build the OpenGL ES 2.0 renderer backend (--renderer gles2; Raspberry Pi 1/3, docs/RASPBERRY-PI-1-PORT.md)" ON)
  if(TOD_GLES2)
    add_library(port_gpu_gles2 STATIC render/gles2_device.cpp)
    target_link_libraries(port_gpu_gles2 PUBLIC port_render tod_sdl3)
    target_compile_definitions(port_platform PRIVATE TOD_HAVE_GLES2)
    target_link_libraries(port_platform PUBLIC port_gpu_gles2)
  endif()

  # Shaper for words the player edits in glyph languages (HarfBuzz outlines, stb_truetype coverage; root CMakeLists fetches HarfBuzz).
  add_library(port_text STATIC text/typing_shaper.cpp)
  target_include_directories(port_text PUBLIC ${CMAKE_SOURCE_DIR}/src)
  target_link_libraries(port_text PUBLIC tod_harfbuzz)
  add_executable(typing_shaper_test ${CMAKE_SOURCE_DIR}/tests/typing_shaper_test.cpp ${CMAKE_SOURCE_DIR}/src/game/typing_language.cpp)
  target_link_libraries(typing_shaper_test PRIVATE port_text)
  add_test(NAME typing_shaper_test COMMAND typing_shaper_test ${CMAKE_SOURCE_DIR}/lang)

  # tod - the Typing of the Dead build: the same program without anything online (src/port/tod, root CMakeLists).
  if(ANDROID)   # the APK's native library: SDLActivity loads libmain.so and calls SDL_main (android/, docs/ANDROID-PORT.md)
    add_library(tod SHARED tools/play.cpp tools/android_data.cpp)
    set_target_properties(tod PROPERTIES OUTPUT_NAME main)
    target_link_libraries(tod PRIVATE log android setup_core)
  else()
    add_executable(tod tools/play.cpp)
  endif()
  add_executable(model_viewer tools/model_viewer.cpp)  # isolated model / posed character viewer (screenshot or interactive)
  target_link_libraries(model_viewer PRIVATE port_platform)
  # A single-language build: -DTOD_ONLY_LANGUAGE=de offers only that language (Options > Language settings, Configuration Mode).
  set(TOD_ONLY_LANGUAGE "" CACHE STRING "tod: build for one todi18n language only (code, e.g. de); empty = all languages")
  if(TOD_ONLY_LANGUAGE)
    target_compile_definitions(tod PRIVATE TOD_ONLY_LANGUAGE="${TOD_ONLY_LANGUAGE}")
  endif()
  target_link_libraries(tod PRIVATE port_platform game_hud port_play port_text)
  if(EMSCRIPTEN AND NOT TOD_WASM_NODE)   # the browser build (docs/WASM-PORT.md): page shell; play.cpp's loop runs from requestAnimationFrame (no Asyncify)
    tod_wasm_link_options(tod)
    # main() never returns here: emscripten_set_main_loop_arg unwinds out of it and keeps its frame for the frame callback. With
    # exceptions enabled that unwind would run main's destructors, so play.cpp (which has no try/catch) is built without them.
    set_source_files_properties(tools/play.cpp PROPERTIES COMPILE_OPTIONS "-fno-exceptions")
    option(TOD_WASM_PROFILING "wasm tod: keep function names for the browser's profiler (browser_run.mjs CPU_PROFILE)" OFF)
    if(TOD_WASM_PROFILING)
      target_link_options(tod PRIVATE --profiling-funcs)
    endif()
    target_link_options(tod PRIVATE -sSTACK_SIZE=2097152 -sINITIAL_MEMORY=256mb)   # tod.js is started by src/wasm/index.html
  endif()

  # todi18n.exe - the same program as a Windows GUI app (no console window when double-clicked). tod stays a console
  # program for scripts and headless runs (callers wait for it and read its output).
  if(WIN32)
    set(TOD_ICON "${CMAKE_CURRENT_SOURCE_DIR}/resources/todi18n.ico")
    set(TOD_RC "${CMAKE_CURRENT_BINARY_DIR}/todi18n.rc")
    file(GENERATE OUTPUT "${TOD_RC}" CONTENT "1 ICON \"${TOD_ICON}\"\n")
    set_property(SOURCE "${TOD_RC}" PROPERTY OBJECT_DEPENDS "${TOD_ICON}")
    add_executable(todi18n WIN32 tools/play.cpp "${TOD_RC}")
    target_link_libraries(todi18n PRIVATE port_platform game_hud port_play port_text)
    target_compile_definitions(todi18n PRIVATE PLAY_GUI=1)
    if(MSVC)
      # The GUI subsystem's own entry (WinMain in play.cpp forwards to main): a GUI exe entered through the console
      # CRT's mainCRTStartup trips Defender's heuristics. 4 GB address space as tod.
      target_link_options(todi18n PRIVATE /LARGEADDRESSAWARE)
    endif()
  endif()
endif()
