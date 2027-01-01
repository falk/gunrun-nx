cmake_minimum_required(VERSION 3.28)
project(gunrun-nx VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(NEOGECOMP "${REPO_ROOT}/lib/neogecomp")
set(LAUNCHER_DIR "${REPO_ROOT}/launcher")
set(GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/gen")
file(MAKE_DIRECTORY "${GEN_DIR}")

# ---- 1. Add Arisa UI Framework (native Switch deko3d + audren) ----
set(ARISA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ARISA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(ARISA_BUILD_CONFORMANCE_NRO OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/arisa EXCLUDE_FROM_ALL)

# ---- 2. Generate all_games.inc and game_cfg.inc ----
add_custom_command(
  OUTPUT "${GEN_DIR}/all_games.inc" "${GEN_DIR}/game_cfg.inc" "${GEN_DIR}/gunrun_font.cpp"
  COMMAND python3 "${CMAKE_CURRENT_SOURCE_DIR}/gen_assets.py" "${REPO_ROOT}" "${GEN_DIR}"
  DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/gen_assets.py"
    "${LAUNCHER_DIR}/games/mslug/game.cfg"
    "${LAUNCHER_DIR}/games/mslug2/game.cfg"
    "${LAUNCHER_DIR}/games/mslugx/game.cfg"
    "${LAUNCHER_DIR}/games/mslug3/game.cfg"
    "${LAUNCHER_DIR}/games/mslug4/game.cfg"
    "${LAUNCHER_DIR}/games/mslug5/game.cfg"
  VERBATIM
)

set(GUNRUN_PGO "OFF" CACHE STRING "Engine profile feedback: OFF, GENERATE or USE")
set_property(CACHE GUNRUN_PGO PROPERTY STRINGS OFF GENERATE USE)

# ---- 3. neogecomp Neo Geo engine static library ----
set(NEOGECOMP_SOURCES
  "${NEOGECOMP}/machine/m68k.cpp"
  "${NEOGECOMP}/machine/neogeo.cpp"
  "${NEOGECOMP}/machine/neogeo_cart.cpp"
  "${NEOGECOMP}/machine/neogeo_video.cpp"
  "${NEOGECOMP}/machine/neogeo_sound.cpp"
  "${NEOGECOMP}/machine/soundtrack.cpp"
  "${NEOGECOMP}/machine/z80.cpp"
  "${NEOGECOMP}/third_party/ymfm_opn.cpp"
  "${NEOGECOMP}/third_party/ymfm_ssg.cpp"
  "${NEOGECOMP}/third_party/ymfm_adpcm.cpp"
  "${NEOGECOMP}/runtime/romset.cpp"
  "${NEOGECOMP}/runtime/recomp68k.cpp"
  "${NEOGECOMP}/runtime/slot_scan.cpp"
  "${NEOGECOMP}/runtime/recomp_z80.cpp"
  "${NEOGECOMP}/runtime/game_config.cpp"
  "${NEOGECOMP}/recomp-common/archive.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/neogeo_test_rom.cpp"
  "${GEN_DIR}/all_games.inc"
  "${GEN_DIR}/game_cfg.inc"
)

set(LZMA_SOURCES
  "${NEOGECOMP}/recomp-common/lzma/7zAlloc.c"
  "${NEOGECOMP}/recomp-common/lzma/7zArcIn.c"
  "${NEOGECOMP}/recomp-common/lzma/7zBuf.c"
  "${NEOGECOMP}/recomp-common/lzma/7zCrc.c"
  "${NEOGECOMP}/recomp-common/lzma/7zCrcOpt.c"
  "${NEOGECOMP}/recomp-common/lzma/7zDec.c"
  "${NEOGECOMP}/recomp-common/lzma/7zStream.c"
  "${NEOGECOMP}/recomp-common/lzma/Bcj2.c"
  "${NEOGECOMP}/recomp-common/lzma/Bra.c"
  "${NEOGECOMP}/recomp-common/lzma/Bra86.c"
  "${NEOGECOMP}/recomp-common/lzma/BraIA64.c"
  "${NEOGECOMP}/recomp-common/lzma/CpuArch.c"
  "${NEOGECOMP}/recomp-common/lzma/Delta.c"
  "${NEOGECOMP}/recomp-common/lzma/Lzma2Dec.c"
  "${NEOGECOMP}/recomp-common/lzma/LzmaDec.c"
  "${NEOGECOMP}/recomp-common/lzma/Ppmd7.c"
  "${NEOGECOMP}/recomp-common/lzma/Ppmd7Dec.c"
)

# The games' programs as native code (translate_games.sh); without it the interpreters run them
set(GUNRUN_NATIVE_DIR "" CACHE PATH "the folder translate_games.sh wrote")
if(GUNRUN_NATIVE_DIR AND EXISTS "${GUNRUN_NATIVE_DIR}/games.cpp")
  file(GLOB NATIVE_SOURCES CONFIGURE_DEPENDS "${GUNRUN_NATIVE_DIR}/*.cpp" "${GUNRUN_NATIVE_DIR}/*/*.cpp")
  message(STATUS "GunRun: native code from ${GUNRUN_NATIVE_DIR}")
  add_library(gunrun_native OBJECT ${NATIVE_SOURCES})
  target_compile_definitions(gunrun_native PRIVATE NEOGECOMP_MANY_GAMES)
  target_include_directories(gunrun_native PRIVATE "${NEOGECOMP}/machine" "${NEOGECOMP}/runtime")
  target_compile_options(gunrun_native PRIVATE
    -O2 -march=armv8-a+crc+crypto -mtune=cortex-a57 -fno-exceptions -fno-rtti -w)
  list(APPEND NEOGECOMP_SOURCES $<TARGET_OBJECTS:gunrun_native>)
else()
  message(WARNING "GunRun: no native code (GUNRUN_NATIVE_DIR): the games run on the interpreters, slowly")
  list(APPEND NEOGECOMP_SOURCES
    "${NEOGECOMP}/runtime/no_blocks68k.cpp"
    "${NEOGECOMP}/runtime/no_bios68k.cpp"
    "${NEOGECOMP}/runtime/no_z80_blocks.cpp")
endif()

add_library(gunrun_neogeo STATIC ${NEOGECOMP_SOURCES} ${LZMA_SOURCES})
set_target_properties(gunrun_neogeo PROPERTIES CXX_EXTENSIONS ON)
target_compile_definitions(gunrun_neogeo PUBLIC
  NEOGECOMP_68K
  Z7_EXTRACT_ONLY
  Z7_PPMD_SUPPORT
  NDEBUG
  $<$<BOOL:${NATIVE_SOURCES}>:NEOGECOMP_MANY_GAMES>
)
target_include_directories(gunrun_neogeo PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${GEN_DIR}"
  "${NEOGECOMP}/machine"
  "${NEOGECOMP}/runtime"
  "${NEOGECOMP}/recomp-common"
  "${NEOGECOMP}/third_party"
  "${REPO_ROOT}/lib/zlib"
)
target_compile_options(gunrun_neogeo PRIVATE
  -O3 -march=armv8-a+crc+crypto -mtune=cortex-a57
  -fno-math-errno -fno-trapping-math -fno-exceptions $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti> $<$<NOT:$<STREQUAL:${GUNRUN_PGO},USE>>:-w>
)

# ---- 4. GunRun Switch executable (Arisa UI + deko3d + audren) ----
add_executable(gunrun
  "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/game_picture.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/audio_audren.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/gunrun_state.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/gunrun_screen.cpp"
)

# (Arisa sets these for its own directory only)
set(ARISA_EMBED_SHADERS_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/arisa/cmake/scripts/embed_shaders.cmake")
set(ARISA_HORIZON_DEKO3D ON)
find_program(ARISA_DKSH_COMPILER NAMES uam HINTS "$ENV{DEVKITPRO}/tools/bin" /opt/devkitpro/tools/bin REQUIRED)
arisa_add_shaders(gunrun_picture_shaders
  HEADER picture_shaders.hpp
  NAMESPACE gunrun_nx
  CLASS PictureShaders
  INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}"
  SHADERS
    vertex=shaders/picture_vsh.vert
    sharp=shaders/picture_sharp.frag
    smooth=shaders/picture_smooth.frag
    crt=shaders/picture_crt.frag
)

target_compile_definitions(gunrun PRIVATE $<$<CONFIG:Debug,Profile>:GUNRUN_SD_LOGGING>)

target_compile_options(gunrun PRIVATE
  -O3 -march=armv8-a+crc+crypto -mtune=cortex-a57
  -fno-math-errno -fno-trapping-math -fno-exceptions -fno-rtti
  -Wno-unused-parameter -Wno-missing-field-initializers
)

target_link_libraries(gunrun PRIVATE
  gunrun_neogeo
  gunrun_picture_shaders
  arisa_components
  arisa_controls
  arisa_runtime
  arisa_theme
  arisa_text
  arisa_appearance
  arisa_provider_horizon
  deko3d
  z
  m
)

# Keep the translated games and UI dependencies out of the LTO partition.
option(GUNRUN_LTO "Link-time optimization for the engine and Switch front end" ON)
if(GUNRUN_LTO AND CMAKE_BUILD_TYPE STREQUAL "Release" AND NOT GUNRUN_PGO STREQUAL "GENERATE")
  target_compile_options(gunrun_neogeo PRIVATE -flto=auto)
  target_compile_options(gunrun PRIVATE -flto=auto)
  target_link_options(gunrun PRIVATE -flto=auto -O3)
endif()

if(GUNRUN_PGO STREQUAL "GENERATE" OR GUNRUN_PGO STREQUAL "USE")
  # Only the frame loop and chips. Counters in the generated games would
  # dominate both training time and memory, and distort the workload.
  set(profile_sources
    machine/neogeo.cpp machine/neogeo_sound.cpp machine/neogeo_video.cpp
    machine/m68k.cpp machine/z80.cpp runtime/recomp68k.cpp runtime/recomp_z80.cpp
    third_party/ymfm_opn.cpp third_party/ymfm_ssg.cpp third_party/ymfm_adpcm.cpp)
  list(TRANSFORM profile_sources PREPEND "${NEOGECOMP}/")
  if(GUNRUN_PGO STREQUAL "GENERATE")
    set(profile_flags -fprofile-generate=pgo)
    target_sources(gunrun PRIVATE pgo.cpp)
    target_compile_definitions(gunrun PRIVATE GUNRUN_PGO_GENERATE)
    target_link_options(gunrun PRIVATE -Wl,--wrap=__gcov_init,--wrap=__gcov_exit)
    target_link_libraries(gunrun PRIVATE gcov)
  else()
    if(NOT EXISTS "${CMAKE_CURRENT_BINARY_DIR}/pgo/complete")
      message(FATAL_ERROR "Run switch/import_pgo.py on a completed training log first")
    endif()
    set(profile_flags "-fprofile-use=${CMAKE_CURRENT_BINARY_DIR}/pgo" -fprofile-correction -Werror=missing-profile)
    set_property(SOURCE ${profile_sources} APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/pgo/complete")
  endif()
  # devkitA64 libgcov uses incompatible TLS for indirect-call profiling.
  # Collect branch counts only, with the same counter layout on both passes.
  set_property(SOURCE ${profile_sources} APPEND PROPERTY COMPILE_OPTIONS
    "-fprofile-prefix-path=${CMAKE_CURRENT_BINARY_DIR}" ${profile_flags} -fno-profile-values -fno-vpt)
elseif(NOT GUNRUN_PGO STREQUAL "OFF")
  message(FATAL_ERROR "GUNRUN_PGO must be OFF, GENERATE or USE")
endif()

nx_generate_nacp(
  OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/gunrun.nacp"
  NAME "GunRun"
  AUTHOR "GunRun NX"
  VERSION "${PROJECT_VERSION}"
)

set(GUNRUN_ROMFS "${CMAKE_BINARY_DIR}/gunrun_romfs")
file(MAKE_DIRECTORY "${GUNRUN_ROMFS}/arisa")
file(COPY "${CMAKE_BINARY_DIR}/romfs/arisa/fonts" DESTINATION "${GUNRUN_ROMFS}/arisa")
file(COPY "${CMAKE_BINARY_DIR}/romfs/arisa/themes" DESTINATION "${GUNRUN_ROMFS}/arisa")

nx_create_nro(gunrun
  NACP "${CMAKE_CURRENT_BINARY_DIR}/gunrun.nacp"
  ROMFS "${GUNRUN_ROMFS}"
)
