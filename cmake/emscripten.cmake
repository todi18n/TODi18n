# WebAssembly build (docs/WASM-PORT.md). Use: source ~/emsdk/emsdk_env.sh; cmake --preset build-wasm; cmake --build build-wasm
# Pinned toolchain: Emscripten 7.0.5 (emsdk install 7.0.5).
# Link flags shared by every wasm executable.
function(tod_wasm_link_options target)
  target_link_options(${target} PRIVATE -sUSE_WEBGL2=1 -sFULL_ES2=1 -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=2gb -sSTACK_SIZE=1048576
    -lidbfs.js "-sEXPORTED_RUNTIME_METHODS=FS,addRunDependency,removeRunDependency,HEAPU8,IDBFS,ENV")
endfunction()

# The game code throws and catches C++ exceptions (a missing data file, for one): native wasm exceptions, everywhere.
add_compile_options(-fwasm-exceptions)
add_link_options(-fwasm-exceptions)
