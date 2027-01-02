cmake_minimum_required(VERSION 3.24)
project(todi18n LANGUAGES C CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)   # compile_commands.json for clang-tidy (tools/static-analysis)
enable_testing()   # the add_test() entries below; ctest (tools/static-analysis/sanitize.sh)

# WebAssembly (docs/WASM-PORT.md): configure with `cmake --preset build-wasm` after sourcing emsdk_env.sh.
option(TOD_WASM "Build for the browser with Emscripten (no Windows / D3D / SDL_GPU / hidapi targets)" OFF)
if(TOD_WASM AND NOT EMSCRIPTEN)
  message(FATAL_ERROR "TOD_WASM needs the Emscripten toolchain: cmake --preset build-wasm")
endif()

option(TOD_WASM_NODE "With TOD_WASM: build the unit tests to run under Node (-sNODERAWFS) instead of for the browser" OFF)
option(TOD_ALLOW_64BIT "Experimental: allow a 64-bit build (port / tests only, no hook; the old platform note (removed))" OFF)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4 AND NOT TOD_ALLOW_64BIT)
  message(FATAL_ERROR "todi18n must be built as 32-bit: cmake -A Win32 ...")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# All sources are UTF-8 (words in many scripts); MSVC otherwise reads them in the system code page (a multi-byte 'x' literal fails with C2015).
if(MSVC)
  add_compile_options(/utf-8)
endif()

# Lock-step network play (docs/NETWORK-DETERMINISM.md): both machines must compute the same floats. A compiler that fuses a * b + c into one
# FMA (GCC by default, Clang within a statement, on any target with FMA: ARM64, x86-64 with -march=haswell) rounds differently from one that
# does not, and a two-player game then drifts apart within about a minute (tools/check_determinism.sh). Never fuse.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-ffp-contract=off)
endif()

# SDL assertions may otherwise embed absolute build-machine source paths.
# Apply before FetchContent so the bundled SDL library gets the same settings.
# Keep function names and line numbers for diagnostics, without local filenames.
add_compile_definitions("$<$<CONFIG:Release>:SDL_FILE=\"\">"
                        "$<$<CONFIG:Release>:SDL_ASSERT_FILE=\"\">")

# SDL3: platform layer of the native port (window, events, clock, keyboard, audio, SDL_GPU renderer).
# Default: FetchContent of the pinned official release tarball. Offline: -DFETCHCONTENT_SOURCE_DIR_SDL3=<SDL3 source dir>
# (an extracted SDL3-3.4.18 release), or -DTOD_SDL3_SYSTEM=ON to use an installed SDL3 (find_package CONFIG).
option(TOD_SDL3 "Build the SDL3 platform layer and the port tools that need it (play)" ON)
option(TOD_SDL3_SYSTEM "Use an installed SDL3 (find_package) instead of fetching the pinned release" OFF)
if(ANDROID)   # Android: the OpenGL ES 2.0 renderer only (docs/ANDROID-PORT.md); SDLActivity loads SDL3 as a shared library
  option(TOD_SDL_GPU "Build the SDL_GPU renderer backend (play / viewers: --renderer sdlgpu)" OFF)
else()
  option(TOD_SDL_GPU "Build the SDL_GPU renderer backend (play / viewers: --renderer sdlgpu)" ON)
endif()
if(TOD_SDL3)
  if(TOD_SDL3_SYSTEM)
    find_package(SDL3 REQUIRED CONFIG)
    if(TARGET SDL3::SDL3-static)
      add_library(tod_sdl3 ALIAS SDL3::SDL3-static)
    else()
      add_library(tod_sdl3 ALIAS SDL3::SDL3)
    endif()
  else()
    include(FetchContent)
    if(ANDROID)
      set(SDL_SHARED ON CACHE BOOL "" FORCE)
      set(SDL_STATIC OFF CACHE BOOL "" FORCE)
    else()
      set(SDL_SHARED OFF CACHE BOOL "" FORCE)
      set(SDL_STATIC ON CACHE BOOL "" FORCE)
    endif()
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3
      URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-3.4.18.tar.gz
      URL_HASH SHA256=9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(SDL3)
    if(ANDROID)
      add_library(tod_sdl3 ALIAS SDL3-shared)
    else()
      add_library(tod_sdl3 ALIAS SDL3-static)
    endif()
  endif()
  # HarfBuzz (MIT): shapes words the player edits in Configuration Mode (conjuncts, joined forms) with the fonts in lang/fonts.
  # Built from its single-file amalgamation (src/harfbuzz.cc), no FreeType / ICU / GLib. Offline: -DFETCHCONTENT_SOURCE_DIR_HARFBUZZ=<dir>.
  include(FetchContent)
  FetchContent_Declare(harfbuzz
    URL https://github.com/harfbuzz/harfbuzz/releases/download/11.2.1/harfbuzz-11.2.1.tar.xz
    URL_HASH SHA256=093714c8548a285094685f0bdc999e202d666b59eeb3df2ff921ab68b8336a49
    SOURCE_SUBDIR no-cmake-build   # only the source is wanted (src/harfbuzz.cc below), not HarfBuzz's own CMake project
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(harfbuzz)
  add_library(tod_harfbuzz STATIC ${harfbuzz_SOURCE_DIR}/src/harfbuzz.cc)
  target_include_directories(tod_harfbuzz SYSTEM PUBLIC ${harfbuzz_SOURCE_DIR}/src)
  target_compile_definitions(tod_harfbuzz PRIVATE HB_NO_PRAGMA_GCC_DIAGNOSTIC_ERROR)
endif()

if(TOD_WASM)   # docs/WASM-PORT.md: the skeleton, and the unit tests under Node (preset build-wasm-node, ctest)
  include(cmake/emscripten.cmake)
  if(NOT TOD_WASM_NODE)
    add_subdirectory(src/wasm)
  endif()
endif()

if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 4)
# Microsoft Detours, built from the submodule as a static lib (hook only).
set(DETOURS_SRC ${CMAKE_SOURCE_DIR}/src/hook/third_party/Detours/src)
endif()

# Rewritten game code shared by the hook DLL and the port.
add_library(game STATIC src/game/prs.cpp src/game/texture.cpp src/game/exe_image.cpp src/game/palette_bank.cpp src/game/model.cpp src/game/anim.cpp src/game/camera.cpp src/game/event.cpp src/game/stage.cpp src/game/environment.cpp src/game/sprite.cpp src/game/enemy.cpp src/game/rng.cpp src/game/effects.cpp src/game/task.cpp src/game/props.cpp src/game/event_runner.cpp src/game/skin.cpp src/game/shoot_camera.cpp src/game/mstack.cpp src/game/world.cpp src/game/world_enemy.cpp src/game/world_enemy_ai.cpp src/game/world_civilian.cpp src/game/world_player.cpp src/game/world_gameover.cpp src/game/world_actors.cpp src/game/world_collision.cpp src/game/world_scene1.cpp src/game/world_st2.cpp src/game/world_st2_actors.cpp src/game/world_st2_enemy.cpp src/game/world_st2_actor31.cpp src/game/world_st2_bats.cpp src/game/world_st2_komono.cpp src/game/world_st2_misc.cpp src/game/world_npc.cpp src/game/world_st1b.cpp src/game/world_routes.cpp src/game/world_routes_fish.cpp src/game/world_st1b_bats.cpp src/game/world_st1b_held.cpp src/game/world_st1b_civ.cpp src/game/world_st1b_boss.cpp src/game/world_enemy_beh.cpp src/game/menu_text.cpp)
target_sources(game PRIVATE src/game/world_st3.cpp src/game/world_st3_actors.cpp src/game/world_st3_enemy.cpp src/game/world_st3_fish.cpp src/game/world_st3_vehicle.cpp src/game/world_st3_birds.cpp)  # stage 3 (the old stage3 note (removed))
target_sources(game PRIVATE src/game/world_st3_boss.cpp)  # stage-3 boss, continues (the old stage3b note (removed))
target_sources(game PRIVATE src/game/world_st4_enemy.cpp src/game/world_st4_birds.cpp src/game/world_st4_actors.cpp)  # stage 4 (the old stage4 note (removed))
target_sources(game PRIVATE src/game/world_st5_actors.cpp src/game/world_st5_car.cpp src/game/world_st5_enemy.cpp src/game/world_st5_boss.cpp)  # stage 5 (the old stage5 note (removed))
target_sources(game PRIVATE src/game/world_st4_boss.cpp src/game/world_st4_held.cpp src/game/world_st4_vehicle.cpp)  # stage-4 boss (the old stage4b note (removed))
target_sources(game PRIVATE src/game/world_st6.cpp src/game/world_st6_enemy.cpp src/game/world_st6_boss.cpp src/game/world_ending.cpp)  # stage 6, final boss, ending (the old stage6 note (removed))
target_sources(game PRIVATE src/game/world_config_io.cpp)  # WorldConfig file: world_test --save-config / play --config (the old routes note (removed))
target_sources(game PRIVATE src/game/world_front.cpp src/game/world_front_tut.cpp)  # boot / title / attract / mode select (the old frontend note (removed))
target_sources(game PRIVATE src/game/world_tod_menu.cpp src/game/world_tod_front.cpp src/game/world_tod_password.cpp src/game/world_tod_network.cpp)
# Platform-independent sin / cos / tan / atan / atan2 / acos / hypot for the simulation (lock-step play): src/game/dmath.h, fdlibm from SDL
target_sources(game PRIVATE src/game/world_digest.cpp src/game/dmath.cpp src/game/fdlibm/s_atan.c src/game/fdlibm/e_atan2.c src/game/fdlibm/s_sin.c src/game/fdlibm/s_cos.c src/game/fdlibm/s_tan.c
  src/game/fdlibm/k_sin.c src/game/fdlibm/k_cos.c src/game/fdlibm/k_tan.c src/game/fdlibm/e_rem_pio2.c src/game/fdlibm/k_rem_pio2.c src/game/fdlibm/s_fabs.c
  src/game/fdlibm/s_floor.c src/game/fdlibm/s_scalbn.c src/game/fdlibm/s_copysign.c)
target_sources(game PRIVATE src/game/typing_mode.cpp src/game/typing_words.cpp src/game/typing_language.cpp src/game/world_typing.cpp src/game/world_typing_vscpu.cpp src/game/world_tod_vscpu_select.cpp src/game/config_ui_draw.cpp src/game/config_ui_layout.cpp src/game/config_ui_text.cpp src/game/glyph_mip.cpp src/game/ui_label.cpp src/game/world_config_menu.cpp src/game/language_menu.cpp src/game/typing_sound_groups.cpp src/game/world_language_settings.cpp src/game/world_keyboard_setup.cpp src/game/world_typing_pause.cpp src/game/json_mini.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/typing_catalogue.cpp src/game/config_editor.cpp src/game/tutorial_text.cpp)
target_sources(game PRIVATE src/game/typing_profile.cpp)
target_sources(game PRIVATE src/game/world_typing_choice.cpp)
target_sources(game PRIVATE src/game/world_typing_coins.cpp)
target_sources(game PRIVATE src/game/typing_reference.cpp)
target_sources(game PRIVATE src/game/world_typing_challenge.cpp src/game/world_tutorial.cpp src/game/world_training.cpp)
target_sources(game PRIVATE src/game/world_typing_audio.cpp)
target_sources(game PRIVATE src/game/world_typing_hud.cpp src/game/chapter_card.cpp)
target_sources(game PRIVATE src/game/world_typing_results.cpp)
target_sources(game PRIVATE src/game/world_typing_report.cpp src/game/credits_roll.cpp)
target_sources(game PRIVATE src/game/world_typing_score_ui.cpp)
target_sources(game PRIVATE src/game/typing_drill.cpp src/game/world_typing_drill.cpp)
target_sources(game PRIVATE src/game/world_typing_drill_visuals.cpp src/game/world_typing_drill_scene.cpp src/game/world_typing_drill_result_visuals.cpp)
target_sources(game PRIVATE src/game/world_typing_drill_game.cpp src/game/world_typing_drill_runtime.cpp)
target_sources(game PRIVATE src/game/world_typing_drill_name.cpp)
target_sources(game PRIVATE src/game/world_typing_original.cpp)
add_executable(dmath_test tests/dmath_test.cpp src/game/dmath.cpp src/game/fdlibm/s_atan.c src/game/fdlibm/e_atan2.c src/game/fdlibm/s_sin.c src/game/fdlibm/s_cos.c src/game/fdlibm/s_tan.c src/game/fdlibm/k_sin.c src/game/fdlibm/k_cos.c src/game/fdlibm/k_tan.c src/game/fdlibm/e_rem_pio2.c src/game/fdlibm/k_rem_pio2.c src/game/fdlibm/s_fabs.c src/game/fdlibm/s_floor.c src/game/fdlibm/s_scalbn.c src/game/fdlibm/s_copysign.c)
target_include_directories(dmath_test PRIVATE src)
add_test(NAME dmath_test COMMAND dmath_test)
# Network session layer (two todi18n clients, lock-step): src/net, docs/NETWORK.md
add_library(tod_net STATIC src/net/socket.cpp src/net/discovery.cpp src/net/native_transport.cpp src/net/memory_transport.cpp src/net/session.cpp)
target_include_directories(tod_net PUBLIC src)
if(EMSCRIPTEN AND NOT TOD_WASM_NODE)
  # the browser's transport: WebRTC data channels (docs/NETWORK-WASM.md); every program that links tod_net gets the JavaScript side
  target_sources(tod_net PRIVATE src/net/webrtc_transport.cpp)
  target_link_options(tod_net PUBLIC --js-library ${CMAKE_CURRENT_SOURCE_DIR}/src/net/webrtc_library.js)
  set_property(TARGET tod_net APPEND PROPERTY INTERFACE_LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/net/webrtc_library.js)
  add_executable(webrtc_transport_test tests/webrtc_transport_test.cpp)
  target_link_libraries(webrtc_transport_test PRIVATE tod_net)
  target_link_options(webrtc_transport_test PRIVATE -pthread -fwasm-exceptions)
  target_compile_options(webrtc_transport_test PRIVATE -pthread)
  set_target_properties(webrtc_transport_test PROPERTIES SUFFIX ".html")
endif()
if(WIN32)
  target_link_libraries(tod_net PUBLIC ws2_32)
endif()
add_executable(net_test tests/net_test.cpp)
target_link_libraries(net_test PRIVATE tod_net)
add_test(NAME net_test COMMAND net_test)
add_executable(typing_dictionary_test tests/typing_dictionary_test.cpp src/game/typing_catalogue.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
target_include_directories(typing_dictionary_test PRIVATE src)
add_test(NAME typing_dictionary_test COMMAND typing_dictionary_test ${CMAKE_SOURCE_DIR}/lang)
# helper of tools/check_edited_*.py, check_config_fit.py, check_editor_hotkeys.py and tools/pi/check_config_pi.py (not a ctest)
add_executable(dictionary_markers tests/dictionary_markers_tool.cpp src/game/typing_catalogue.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
target_include_directories(dictionary_markers PRIVATE src)
# Developer tool (not installed): bakes an accepted translations file into lang/CODE.bank. docs/DICTIONARY-KEYS.md, "Shipping a translation".
add_executable(bake_translations tools/bake_translations.cpp src/game/typing_catalogue.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
target_include_directories(bake_translations PRIVATE src)
add_test(NAME bake_translations COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/check_bake_translations.py $<TARGET_FILE:bake_translations> ${CMAKE_SOURCE_DIR}/lang)
add_executable(typing_nfc_test tests/typing_nfc_test.cpp src/game/typing_catalogue.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
target_include_directories(typing_nfc_test PRIVATE src)
add_test(NAME typing_nfc_test COMMAND typing_nfc_test ${CMAKE_SOURCE_DIR}/lang)
add_executable(typing_keys_test tests/typing_keys_test.cpp src/game/typing_keys.cpp src/game/typing_catalogue.cpp src/game/typing_dictionary.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
target_include_directories(typing_keys_test PRIVATE src)
add_test(NAME typing_keys_test COMMAND typing_keys_test ${CMAKE_SOURCE_DIR}/lang)
add_executable(typing_translations_test tests/typing_translations_test.cpp src/game/typing_translations.cpp src/game/typing_keys.cpp src/game/typing_catalogue.cpp src/game/typing_dictionary.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
target_include_directories(typing_translations_test PRIVATE src)
add_test(NAME typing_translations_test COMMAND typing_translations_test ${CMAKE_SOURCE_DIR}/lang)
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME key_registry_test COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tests/key_registry_test.py)
endif()
add_executable(config_editor_test tests/config_editor_test.cpp src/game/config_editor.cpp src/game/typing_catalogue.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
target_include_directories(config_editor_test PRIVATE src)
add_test(NAME config_editor_test COMMAND config_editor_test ${CMAKE_SOURCE_DIR}/lang)
add_executable(config_keys_test tests/config_keys_test.cpp src/game/config_editor.cpp src/game/typing_catalogue.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
target_include_directories(config_keys_test PRIVATE src)
add_test(NAME config_keys_test COMMAND config_keys_test ${CMAKE_SOURCE_DIR}/lang)
add_executable(typing_symbol_test tests/typing_symbol_test.cpp src/game/typing_language.cpp)
target_include_directories(typing_symbol_test PRIVATE src)
add_test(NAME typing_symbol_test COMMAND typing_symbol_test ${CMAKE_SOURCE_DIR}/lang)
add_executable(language_menu_test tests/language_menu_test.cpp src/game/language_menu.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
target_include_directories(language_menu_test PRIVATE src)
add_test(NAME language_menu_test COMMAND language_menu_test ${CMAKE_SOURCE_DIR}/lang)
add_executable(typing_sound_groups_test tests/typing_sound_groups_test.cpp src/game/typing_sound_groups.cpp)
target_include_directories(typing_sound_groups_test PRIVATE src)
add_test(NAME typing_sound_groups_test COMMAND typing_sound_groups_test)
add_executable(config_ui_fit_test tests/config_ui_fit_test.cpp src/game/tutorial_text.cpp src/game/config_ui_text.cpp src/game/config_ui_layout.cpp src/game/glyph_mip.cpp src/game/config_editor.cpp src/game/typing_catalogue.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
target_include_directories(config_ui_fit_test PRIVATE src)
add_test(NAME config_ui_fit_test COMMAND config_ui_fit_test ${CMAKE_SOURCE_DIR}/lang)
add_executable(config_ui_test tests/config_ui_test.cpp)
target_include_directories(config_ui_test PRIVATE src)
add_test(NAME config_ui_test COMMAND config_ui_test)
add_executable(typing_language_test tests/typing_language_test.cpp src/game/typing_language.cpp)
target_include_directories(typing_language_test PRIVATE src)
add_test(NAME typing_language_test COMMAND typing_language_test ${CMAKE_SOURCE_DIR}/lang)
target_sources(game PRIVATE src/game/typing_rules.cpp src/game/key_layout.cpp)
add_executable(editor_hotkey_test tests/editor_hotkey_test.cpp src/game/key_layout.cpp src/game/typing_rules.cpp src/game/typing_language.cpp)
target_include_directories(editor_hotkey_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME editor_hotkey_test COMMAND editor_hotkey_test ${CMAKE_SOURCE_DIR}/lang)
target_sources(game PRIVATE src/game/typing_boss_rules.cpp)
target_sources(game PRIVATE src/game/typing_vscpu_brain.cpp src/game/typing_vscpu_driver.cpp src/game/typing_vscpu_progress.cpp)
add_executable(typing_vscpu_brain_test tests/typing_vscpu_brain_test.cpp src/game/typing_vscpu_brain.cpp)
add_test(NAME typing_vscpu_brain_test COMMAND typing_vscpu_brain_test)
add_executable(typing_vscpu_driver_test tests/typing_vscpu_driver_test.cpp src/game/typing_vscpu_driver.cpp src/game/typing_vscpu_brain.cpp)
add_test(NAME typing_vscpu_driver_test COMMAND typing_vscpu_driver_test)
add_executable(typing_vscpu_progress_test tests/typing_vscpu_progress_test.cpp src/game/typing_vscpu_progress.cpp)
target_include_directories(typing_vscpu_progress_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME typing_vscpu_progress_test COMMAND typing_vscpu_progress_test)
target_sources(game PRIVATE src/game/world_light.cpp)  # env interpolator, light globals, light table (the old lighting note (removed))
target_sources(game PRIVATE src/game/world_st2c_enemy.cpp src/game/world_st2c_boss.cpp src/game/world_thrown.cpp)  # stage 2 continued (the old stage2c note (removed))
target_sources(game PRIVATE src/game/save_data.cpp src/game/world_modes_menu.cpp src/game/world_modes_boss.cpp src/game/world_modes_end.cpp src/game/world_modes_train.cpp src/game/world_modes_items.cpp src/game/world_modes_story.cpp src/game/world_st2_water.cpp)  # game types / menu modes (the old modes note (removed))
target_sources(game PRIVATE src/game/stage_results.cpp src/game/world_stage_results.cpp)
target_include_directories(game PUBLIC ${CMAKE_SOURCE_DIR}/src)

# Sound tables + channel logic (Snd_PlayGameSound / Snd_PlayFile).
add_library(game_sound STATIC src/game/sound_table.cpp src/game/sound_driver.cpp)
target_link_libraries(game_sound PUBLIC game)

add_subdirectory(src/port)

# Port menus and settings.
add_library(port_play STATIC src/port/play/settings.cpp src/port/play/net_bridge.cpp)
target_sources(port_play PRIVATE src/port/play/menu_panels.cpp src/port/play/attract_preview.cpp)
target_sources(port_play PRIVATE src/port/play/menu_logo.cpp)
target_sources(port_play PRIVATE src/port/play/pack_preview.cpp)
target_link_libraries(port_play PUBLIC game port_input_core tod_net)

# Gameplay 2D layer (HUD, credits, continue, game over, subtitles); tests/hud_test.cpp.
add_library(game_hud STATIC src/game/hud.cpp)
target_link_libraries(game_hud PUBLIC game)

# play.exe's raw-input join logic with scripted reports (fake device handles), through the world front end.

add_executable(config_symbols_test tests/config_symbols_test.cpp src/game/config_editor.cpp src/game/typing_catalogue.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
add_executable(dictionary_network_test tests/dictionary_network_test.cpp src/game/typing_catalogue.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
target_include_directories(dictionary_network_test PRIVATE src)
add_test(NAME dictionary_network_test COMMAND dictionary_network_test ${CMAKE_SOURCE_DIR}/lang)
target_include_directories(config_symbols_test PRIVATE src)
add_test(NAME config_symbols_test COMMAND config_symbols_test ${CMAKE_SOURCE_DIR}/lang)
add_executable(typing_duplicates_test tests/typing_duplicates_test.cpp src/game/config_editor.cpp src/game/typing_catalogue.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
target_include_directories(typing_duplicates_test PRIVATE src)
add_test(NAME typing_duplicates_test COMMAND typing_duplicates_test ${CMAKE_SOURCE_DIR}/lang)

# Configuration Mode text layout: every symbol of the symbol languages in small lines gives exactly its own glyph (s41)
add_executable(config_ui_layout_test tests/config_ui_layout_test.cpp src/game/config_ui_layout.cpp src/game/glyph_mip.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
target_include_directories(config_ui_layout_test PRIVATE src)
add_test(NAME config_ui_layout_test COMMAND config_ui_layout_test ${CMAKE_SOURCE_DIR}/lang)

# Glyph atlas re-packing with gutters and per-cell filtering (s49: white specks around Configuration Mode text on the Pi)
add_executable(glyph_pack_test tests/glyph_pack_test.cpp src/game/glyph_mip.cpp src/game/typing_language.cpp)
target_include_directories(glyph_pack_test PRIVATE src)
add_test(NAME glyph_pack_test COMMAND glyph_pack_test ${CMAKE_SOURCE_DIR}/lang)

add_executable(typing_edited_arcade_test tests/typing_edited_arcade_test.cpp src/game/typing_mode.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp src/game/typing_rules.cpp src/game/typing_profile.cpp src/game/typing_catalogue.cpp)   # edited banks reach Arcade's word picker (run with LANGDIR [codes])
target_include_directories(typing_edited_arcade_test PRIVATE src)
add_test(NAME typing_edited_arcade_test COMMAND typing_edited_arcade_test ${CMAKE_SOURCE_DIR}/lang)
add_executable(typing_race_test tests/typing_race_test.cpp src/game/typing_mode.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp src/game/typing_rules.cpp src/game/typing_profile.cpp src/game/typing_catalogue.cpp)   # the network race for a contested word
target_include_directories(typing_race_test PRIVATE src)
add_test(NAME typing_race_test COMMAND typing_race_test)
add_executable(typing_boss_words_test tests/typing_boss_words_test.cpp src/game/typing_catalogue.cpp src/game/typing_dictionary.cpp src/game/typing_keys.cpp src/game/typing_translations.cpp src/game/json_mini.cpp src/game/typing_words.cpp src/game/typing_language.cpp)
target_include_directories(typing_boss_words_test PRIVATE src)
add_test(NAME typing_boss_words_test COMMAND typing_boss_words_test ${CMAKE_SOURCE_DIR}/lang)

add_executable(install_config_test tests/install_config_test.cpp)   # todi18n.ini written by the installer
target_include_directories(install_config_test PRIVATE src)
add_test(NAME install_config_test COMMAND install_config_test)

# The installer's tool: verifies a game folder against the pristine manifest and writes typing_reference.bank natively
# (src/setup; the custom-action DLL of the MSI is built from the same sources, see docs/PACKAGING.md).
add_library(setup_core STATIC src/setup/verify.cpp src/setup/mkbank.cpp src/game/prs.cpp)
target_include_directories(setup_core PUBLIC src src/setup)
add_executable(todi18n-setup src/setup/todi18n_setup.cpp)
target_link_libraries(todi18n-setup PRIVATE setup_core)
if(TOD_WASM AND NOT TOD_WASM_NODE)   # the page's import step (src/wasm/index.html): a module that runs `setup /game` on the user's files
  tod_wasm_link_options(todi18n-setup)
  target_link_options(todi18n-setup PRIVATE -sMODULARIZE=1 -sEXPORT_NAME=createSetup -sINVOKE_RUN=0 -sEXIT_RUNTIME=0 -sEXPORTED_RUNTIME_METHODS=FS,IDBFS,callMain)
  set_target_properties(todi18n-setup PROPERTIES OUTPUT_NAME setup SUFFIX .js)
endif()
if(WIN32)
  # The MSI's custom actions (immediate: paths, verification, folder picker; deferred: bank + todi18n.ini). Static CRT (see above).
  add_library(todi18n_ca SHARED src/setup/setup_ca.cpp src/setup/setup_ca.def)
  target_link_libraries(todi18n_ca PRIVATE setup_core msi shell32 ole32 uuid)
endif()
add_executable(setup_sha256_test tests/setup_sha256_test.cpp)
target_include_directories(setup_sha256_test PRIVATE src)
add_test(NAME setup_sha256_test COMMAND setup_sha256_test)
if(MSVC)
  target_link_options(todi18n-setup PRIVATE /ENTRY:wmainCRTStartup)
endif()

include(tools/static-analysis/StaticAnalysis.cmake)   # targets: tidy, scan-build
add_executable(tod_tables_test tests/tod_tables_test.cpp src/game/exe_image.cpp)
target_include_directories(tod_tables_test PRIVATE src)
set(TOD_EXE "" CACHE FILEPATH "pristine Tod_e.exe for tod_tables_test")
if(TOD_EXE)
    add_test(NAME tod_tables_test COMMAND tod_tables_test ${TOD_EXE})
endif()

if(TOD_WASM)   # no raw sockets in the browser (docs/NETWORK-WASM.md); the bake check runs the tool as a native program from Python
  set_tests_properties(net_test bake_translations PROPERTIES DISABLED TRUE)
endif()
