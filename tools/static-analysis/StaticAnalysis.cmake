# Static analysis targets (tools/static-analysis/README.md):
#   cmake --build <dir> --target tidy        clang-tidy over src / tools / tests with the repository's .clang-tidy
#   cmake --build <dir> --target scan-build  the clang static analyzer over a separate clang build tree (<dir>-scan)
#   cmake --build <dir> --target sanitize    AddressSanitizer + UBSan: an instrumented build tree (<dir>-asan), then ctest over it
# tidy and scan-build need LLVM tools (apt install clang clang-tidy clang-tools); without them those targets are simply not defined.
find_program(HOTD2_RUN_CLANG_TIDY NAMES run-clang-tidy run-clang-tidy-19 run-clang-tidy-18 run-clang-tidy-20)
find_program(HOTD2_SCAN_BUILD NAMES scan-build scan-build-19 scan-build-18 scan-build-20)
set(HOTD2_SA_DIR "${CMAKE_CURRENT_LIST_DIR}")
if(HOTD2_RUN_CLANG_TIDY AND NOT TARGET tidy)
  add_custom_target(tidy
    COMMAND "${HOTD2_SA_DIR}/tidy.sh" "${CMAKE_BINARY_DIR}"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    COMMENT "clang-tidy (.clang-tidy) over src, tools and tests"
    USES_TERMINAL VERBATIM)
endif()
if(HOTD2_SCAN_BUILD AND TARGET hotd2_sdl3 AND sdl3_SOURCE_DIR AND harfbuzz_SOURCE_DIR AND NOT TARGET scan-build)
  add_custom_target(scan-build
    COMMAND "${HOTD2_SA_DIR}/scan.sh" "${CMAKE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}-scan" "${CMAKE_BINARY_DIR}-scan-reports"
            "${sdl3_SOURCE_DIR}" "${harfbuzz_SOURCE_DIR}"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    COMMENT "clang static analyzer (scan-build) over a separate clang build"
    USES_TERMINAL VERBATIM)
endif()
if(TARGET hotd2_sdl3 AND sdl3_SOURCE_DIR AND harfbuzz_SOURCE_DIR AND NOT TARGET sanitize)
  add_custom_target(sanitize
    COMMAND "${HOTD2_SA_DIR}/sanitize.sh" "${CMAKE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}-asan" "${sdl3_SOURCE_DIR}" "${harfbuzz_SOURCE_DIR}"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    COMMENT "AddressSanitizer + UBSan build and ctest"
    USES_TERMINAL VERBATIM)
endif()
