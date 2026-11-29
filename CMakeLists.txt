cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  endif()
endif()

project(vita_music_player CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(vita_music_player
  src/main.cpp
  src/player.cpp
  src/library.cpp
  src/playlists.cpp
  src/tags.cpp
  src/ui.cpp
  src/screens.cpp
  src/ime.cpp
)

target_include_directories(vita_music_player PRIVATE src)

if(CMAKE_CROSSCOMPILING)
  # ==================== PS Vita build ====================
  include("${VITASDK}/share/vita.cmake" REQUIRED)

  set(VITA_APP_NAME "Vita Music")
  set(VITA_TITLEID  "MUSC00001")
  set(VITA_VERSION  "01.00")

  target_compile_definitions(vita_music_player PRIVATE __VITA__)

  # SDL2 / SDL2_ttf / SDL2_image — via pkg-config when the .pc files are
  # shipped, otherwise link the libs and the stubs they depend on manually.
  find_package(PkgConfig QUIET)
  if(PKG_CONFIG_FOUND AND EXISTS "${VITASDK}/arm-vita-eabi/lib/pkgconfig/sdl2.pc")
    pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
    pkg_check_modules(SDL2_TTF REQUIRED IMPORTED_TARGET SDL2_ttf)
    pkg_check_modules(SDL2_IMAGE REQUIRED IMPORTED_TARGET SDL2_image)
    target_link_libraries(vita_music_player PRIVATE
      PkgConfig::SDL2
      PkgConfig::SDL2_TTF
      PkgConfig::SDL2_IMAGE
    )
  else()
    target_link_libraries(vita_music_player PRIVATE
      SDL2 SDL2_ttf SDL2_image
      SceDisplay_stub SceGxm_stub SceCtrl_stub SceTouch_stub
      SceMotion_stub SceAppMgr_stub ScePower_stub SceHid_stub
    )
  endif()

  # SoLoud audio engine (MP3/OGG/FLAC/WAV) + Vita system stubs
  target_link_libraries(vita_music_player PRIVATE
    soloud
    SceAudio_stub
    SceKernelThreadMgr_stub
    SceCommonDialog_stub
    SceAppMgr_stub
    pthread
  )

  vita_create_self(vita_music_player.self vita_music_player)
  vita_create_vpk(vita_music_player.vpk ${VITA_TITLEID} vita_music_player.self
    VERSION ${VITA_VERSION}
    NAME ${VITA_APP_NAME}
    FILE ${CMAKE_SOURCE_DIR}/assets/sce_sys sce_sys
    FILE ${CMAKE_SOURCE_DIR}/assets/fonts assets/fonts
  )

else()
  # ==================== Host build (macOS/Linux) for testing ====================
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
  pkg_check_modules(SDL2_TTF REQUIRED IMPORTED_TARGET SDL2_ttf)
  pkg_check_modules(SDL2_IMAGE REQUIRED IMPORTED_TARGET SDL2_image)

  target_link_libraries(vita_music_player PRIVATE
    PkgConfig::SDL2
    PkgConfig::SDL2_TTF
    PkgConfig::SDL2_IMAGE
  )

  # SDL2_mixer's .pc can be broken (requires.private chain), so find the lib directly.
  find_library(SDL2_MIXER_LIBRARY NAMES SDL2_mixer)
  if(SDL2_MIXER_LIBRARY)
    target_link_libraries(vita_music_player PRIVATE ${SDL2_MIXER_LIBRARY})
    target_compile_definitions(vita_music_player PRIVATE HAVE_SDL2_MIXER)
    message(STATUS "Host audio backend: SDL2_mixer")
  else()
    message(STATUS "Host audio backend: stub (no sound, UI testing only)")
  endif()

  # keep the binary self-contained: assets next to the executable,
  # so it runs from any working directory
  add_custom_command(TARGET vita_music_player POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      ${CMAKE_SOURCE_DIR}/assets ${CMAKE_BINARY_DIR}/assets)
endif()
