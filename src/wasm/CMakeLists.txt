add_executable(tod_skeleton skeleton.cpp)
target_link_libraries(tod_skeleton PRIVATE tod_sdl3)
tod_wasm_link_options(tod_skeleton)
set_target_properties(tod_skeleton PROPERTIES SUFFIX .html)
