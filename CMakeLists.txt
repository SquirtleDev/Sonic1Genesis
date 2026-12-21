cmake_minimum_required(VERSION 3.20)
project(Sonic1Genesis C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
# Engine/title/shell use GNU extensions (typeof) and POSIX decls
# (popen/readlink/clock_gettime/strdup) that strict -std=c11 hides;
# modern Xcode clang errors on the implicit declarations.
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_EXTENSIONS ON)
add_compile_definitions(_DARWIN_C_SOURCE=1)
add_library(sonic_shell STATIC src/sonic_shell.c)
target_include_directories(sonic_shell PUBLIC src)

if(APPLE AND CMAKE_SYSTEM_NAME STREQUAL "iOS")
  enable_language(OBJC)
  # Fetched engine/title root (scripts/fetch-engine.sh + patch-engine-ios.py
  # run before configure in CI). Interpreter-only: LLE execution profile,
  # empty dispatch/layout stubs instead of ROM-generated code, stock Z80
  # sound driver (no clone-driver ROM preparation), no recomp-ui launcher
  # (desktop OpenGL/ImGui). The player imports their REV00 ROM on device.
  set(SONIC_ENGINE_DIR "" CACHE PATH
      "Fetched SonicTheHedgehogRecomp root (contains segagenesisrecomp/)")
  if(NOT EXISTS "${SONIC_ENGINE_DIR}/segagenesisrecomp/cmake/GenesisRecompRunner.cmake")
    message(FATAL_ERROR
      "SONIC_ENGINE_DIR missing/invalid: '${SONIC_ENGINE_DIR}'. "
      "Run: sh scripts/fetch-engine.sh engine && "
      "python3 scripts/patch-engine-ios.py engine, then configure with "
      "-DSONIC_ENGINE_DIR=$PWD/engine")
  endif()
  get_filename_component(SONIC_ENGINE_DIR "${SONIC_ENGINE_DIR}" ABSOLUTE)
  set(ENGINE "${SONIC_ENGINE_DIR}/segagenesisrecomp")
  set(RUNNER "${ENGINE}/runner")

  # Execution/build profiles must be set before the runner module reads
  # them: LLE = 68K+Z80 interpreters (no generated code needed).
  set(GENESIS_EXECUTION_PROFILE lle CACHE STRING "" FORCE)
  set(GENESIS_BUILD_PROFILE release CACHE STRING "" FORCE)
  set(GENESIS_NATIVE_IPO OFF CACHE STRING "" FORCE)
  set(GENESIS_GAME_VERSION "1.2.5")

  # SDL2 static from the engine's pinned submodule (iOS: Metal renderer,
  # SDL2main owns UIApplicationMain -> our SDL_main in ios/sonic_overlay.m).
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST OFF CACHE BOOL "" FORCE)
  set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
  add_subdirectory("${ENGINE}/external/SDL2" "${CMAKE_BINARY_DIR}/SDL2"
                   EXCLUDE_FROM_ALL)
  # Runner/title include <SDL2/SDL.h>; stage public headers like Android.
  file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sdl-include/SDL2")
  file(COPY "${ENGINE}/external/SDL2/include/"
       DESTINATION "${CMAKE_BINARY_DIR}/sdl-include/SDL2")

  include("${ENGINE}/cmake/GenesisRecompRunner.cmake")
  genesisrecomp_runner_sources(RUNNER_SOURCES)

  add_executable(Sonic1Genesis MACOSX_BUNDLE
    ios/sonic_overlay.m
    ${RUNNER_SOURCES}
    # Title sources (upstream title.json, minus clone-driver prep)
    "${SONIC_ENGINE_DIR}/game/sonic1_spec.c"
    "${SONIC_ENGINE_DIR}/game/sonic1_audio.c"
    "${SONIC_ENGINE_DIR}/game/sonic1_debug.c"
    "${SONIC_ENGINE_DIR}/game/sonic1_sound_driver.c"
    "${SONIC_ENGINE_DIR}/game/sonic1_sound_assets.c"
    "${SONIC_ENGINE_DIR}/game/sonic1_sound_mods.c"
    "${SONIC_ENGINE_DIR}/game/sonic1_video.c"
    "${SONIC_ENGINE_DIR}/game/sonic_extras.c"
    "${ENGINE}/components/sonic/frame_data.c"
    "${SONIC_ENGINE_DIR}/recomp-ui/src/common/sha256.c"
    # Interpreter-only stubs replacing ROM-generated dispatch/layout
    src/sonic_dispatch_stub.c
    src/sonic_layout_stub.c)
  genesisrecomp_runner_target(Sonic1Genesis)

  target_include_directories(Sonic1Genesis PRIVATE
    src ios
    "${CMAKE_BINARY_DIR}/sdl-include" "${CMAKE_BINARY_DIR}/sdl-include/SDL2"
    "${ENGINE}/components"
    "${SONIC_ENGINE_DIR}/game"
    "${RUNNER}" "${RUNNER}/include" "${RUNNER}/video" "${RUNNER}/audio"
    "${RUNNER}/external/ymfm/src" "${RUNNER}/external/superzazu"
    "${RUNNER}/external/clowncommon" "${ENGINE}/recompiler/src"
    "${SONIC_ENGINE_DIR}/recomp-ui/src/common")
  target_compile_definitions(Sonic1Genesis PRIVATE
    SONIC_IOS_OVERLAY=1
    SONIC_ENGINE_HEADERS=1
    INCLUDE_GENERATED_CODE=1 ENABLE_RECOMPILED_CODE=1 OWN_BACKEND=1
    DEFAULT_DEBUG_PORT=4378
    GENESIS_GAME_VERSION="1.2.5"
    SONIC1_STATE_BUILD_ID="sonic1-ios-lle-1")
  target_link_libraries(Sonic1Genesis PRIVATE
    sonic_shell SDL2::SDL2-static
    "-framework UIKit" "-framework Foundation"
    "-framework UniformTypeIdentifiers" "-framework Metal"
    "-framework QuartzCore" "-framework CoreGraphics"
    "-framework AudioToolbox" "-framework AVFoundation"
    "-framework GameController" "-framework CoreHaptics"
    "-framework OpenGLES" m)
  if(TARGET SDL2::SDL2main)
    target_link_libraries(Sonic1Genesis PRIVATE SDL2::SDL2main)
  endif()
  set_target_properties(Sonic1Genesis PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/ios/Info.plist
    MACOSX_BUNDLE_BUNDLE_NAME Sonic1Genesis
    MACOSX_BUNDLE_GUI_IDENTIFIER com.sonic1.genesis
    MACOSX_BUNDLE_BUNDLE_VERSION 1
    MACOSX_BUNDLE_SHORT_VERSION_STRING 1.0
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER com.sonic1.genesis
    XCODE_ATTRIBUTE_EXECUTABLE_NAME Sonic1Genesis
    XCODE_ATTRIBUTE_GENERATE_INFOPLIST_FILE NO
    XCODE_ATTRIBUTE_INFOPLIST_FILE ${CMAKE_SOURCE_DIR}/ios/Info.plist
    XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO
    XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED NO
    XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")
else()
  enable_testing()
  add_executable(test_shell tests/test_shell.c)
  target_link_libraries(test_shell sonic_shell m)
  add_test(NAME shell COMMAND test_shell /tmp/sonic-docs)
endif()
