# Our part of the game's program, for the port's own CMakeLists.txt (../metalslugxx, not in here: README.md). It has to
#   include this file, add ${XX_SOURCES} to its sources, and call xx_setup(TARGET) once the target is there.
#   SLUG, from build.sh, is the folder with the other games' sources.
set(XX "${CMAKE_CURRENT_LIST_DIR}")
file(GLOB XX_SOURCES CONFIGURE_DEPENDS "${XX}/game/*.cpp")
list(APPEND XX_SOURCES "${XX}/menu/menu.cpp" "${XX}/menu/settings.cpp" "${XX}/shade/slug_border.cpp"
  "${XX}/attack/slug_attack.cpp" "${XX}/capture/slug_capture.cpp")
if(NOT WIN32)
  list(REMOVE_ITEM XX_SOURCES "${XX}/game/metalslugxx_proof.cpp")	# (tests, Windows only; linux_game.cpp stands in)
  list(APPEND XX_SOURCES "${XX}/linux/game/linux_game.cpp")
endif()

# The recorder's encoders, other projects' code as it is (ready/objects.py has the same list for the other games)
enable_language(C)
set(XX_FAAC "${XX}/capture/encoders/faac")
foreach(f bitstream blockswitch channels cpu_compute faac fft filtbank frame huff2 huffdata quantize ratecontrol
    resample sbr sbr_analysis sbr_bitstream sbr_tables stereo tns util)
  list(APPEND XX_ENCODERS "${XX_FAAC}/libfaac/${f}.c")
endforeach()
add_library(xx_encoders STATIC "${XX}/capture/encoders/encoders.c" "${XX}/capture/encoders/encoders_mp4.c"
  ${XX_ENCODERS})
target_include_directories(xx_encoders PRIVATE "${XX}/capture" "${XX_FAAC}/include" "${XX_FAAC}/libfaac")
target_compile_definitions(xx_encoders PRIVATE H264E_SVC_API=0 H264E_VUI_BT709=1 NDEBUG)
target_compile_options(xx_encoders PRIVATE -O3 -w -include "${XX}/capture/encoders/faac_config.h")

# The player's own music: the other games' player (ms6/build.sh has the same three files), with XX's songs
if(NOT EXISTS "${SLUG}/shared/slug_music.h")
  message(FATAL_ERROR "SLUG=${SLUG}: the other games' sources are not there. SLUG=FOLDER says where they are")
endif()
set(XX_NEO "${SLUG}/lib/neogecomp")
add_library(xx_music STATIC "${XX_NEO}/port/soundtrack.cpp" "${XX_NEO}/machine/soundtrack.cpp"
  "${XX_NEO}/port/decoders.cpp")
target_compile_features(xx_music PRIVATE cxx_std_20)
target_include_directories(xx_music PRIVATE "${XX_NEO}/recomp-common")
target_compile_definitions(xx_music PRIVATE "SLUG_GAME_HEADER=\"${XX}/game/songs/game.h\"" NDEBUG)
target_compile_options(xx_music PRIVATE -O2 -w)

function(xx_setup target)
  if(NOT WIN32)
    # (its windows.h and metalslugxx_test.h come first)
    target_include_directories(${target} BEFORE PRIVATE "${XX}/linux")
  endif()
  target_include_directories(${target} PRIVATE "${XX}/game" "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${REXSDK_DIR}/thirdparty/sdl3/include")
  # (last, because some names are here and there)
  target_compile_options(${target} PRIVATE "SHELL:-idirafter \"${SLUG}/shared\"")
  target_link_libraries(${target} PRIVATE xx_encoders xx_music)
endfunction()
