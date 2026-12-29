# The PC tool translate_games.sh uses (game_programs.cpp): the engine with no translated code
cmake_minimum_required(VERSION 3.20)
project(gunrun-tools LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
find_package(ZLIB REQUIRED)
get_filename_component(REPO "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(NEOGECOMP "${REPO}/lib/neogecomp")
set(GEN "${CMAKE_CURRENT_BINARY_DIR}/gen")
execute_process(COMMAND python3 "${REPO}/switch/gen_assets.py" "${REPO}" "${GEN}" COMMAND_ERROR_IS_FATAL ANY)
file(GLOB LZMA "${NEOGECOMP}/recomp-common/lzma/*.c")
file(GLOB YMFM "${NEOGECOMP}/third_party/ymfm_*.cpp")
add_executable(game_programs game_programs.cpp
  "${NEOGECOMP}/machine/m68k.cpp" "${NEOGECOMP}/machine/neogeo.cpp" "${NEOGECOMP}/machine/neogeo_cart.cpp"
  "${NEOGECOMP}/machine/neogeo_video.cpp" "${NEOGECOMP}/machine/neogeo_sound.cpp" "${NEOGECOMP}/machine/soundtrack.cpp"
  "${NEOGECOMP}/machine/z80.cpp" ${YMFM}
  "${NEOGECOMP}/runtime/romset.cpp" "${NEOGECOMP}/runtime/recomp68k.cpp" "${NEOGECOMP}/runtime/recomp_z80.cpp"
  "${NEOGECOMP}/runtime/no_blocks68k.cpp" "${NEOGECOMP}/runtime/no_bios68k.cpp" "${NEOGECOMP}/runtime/no_z80_blocks.cpp"
  "${NEOGECOMP}/runtime/game_config.cpp" "${NEOGECOMP}/recomp-common/archive.cpp" ${LZMA})
target_compile_definitions(game_programs PRIVATE NEOGECOMP_68K Z7_EXTRACT_ONLY Z7_PPMD_SUPPORT NDEBUG)
target_include_directories(game_programs PRIVATE "${GEN}" "${NEOGECOMP}/machine" "${NEOGECOMP}/runtime"
  "${NEOGECOMP}/recomp-common" "${NEOGECOMP}/third_party")
target_compile_options(game_programs PRIVATE -O2 -w)
target_link_libraries(game_programs PRIVATE ZLIB::ZLIB)
