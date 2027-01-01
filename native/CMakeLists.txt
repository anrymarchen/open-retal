cmake_minimum_required(VERSION 3.21)
project(openretal VERSION 0.7.7 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT MSVC)
  # The same numbers as the JavaScript: no fused multiply-add.
  add_compile_options(-ffp-contract=off)
endif()

add_library(warnings INTERFACE)
if(MSVC)
  target_compile_options(warnings INTERFACE /W4)
else()
  target_compile_options(warnings INTERFACE -Wall -Wextra -Wshadow -Wconversion)
endif()

# The game's rules and file reading. No SDL here: tests run it without a window.
add_library(openretal_core STATIC
  src/scale.c src/util.c src/jsmath.c src/retal.c src/world.c src/mesh.c src/files.c src/load.c src/text.c src/flight.c src/flight_advanced.c
  src/pace.c src/visible.c src/combat/rules.c src/combat/threat.c src/combat/routes.c src/combat/core.c src/combat/ai.c src/combat/planes.c src/combat/breakup.c src/breaks.c src/combat/mission.c src/combat/campaign.c src/menu/menu.c src/menu/art.c src/launcher/settings.c src/outcome.c src/assist.c src/highres/scene.c src/highres/clouds.c src/view.c src/draw.c src/hint.c src/hud.c src/views.c src/panel.c src/camera.c src/frame.c
  src/sound/logic.c src/sound/watch.c src/sound/driver.c src/sound/i8086.c src/sound/opl.c)
target_include_directories(openretal_core PUBLIC src)
target_link_libraries(openretal_core PRIVATE warnings)
if(NOT WIN32)
  target_link_libraries(openretal_core PUBLIC m)
  target_compile_definitions(openretal_core PRIVATE _DEFAULT_SOURCE)
endif()

# Writes what was read from the game files, for native/tools/dump.js to compare.
add_executable(openretal_dump tools/dump.c)
target_link_libraries(openretal_dump PRIVATE openretal_core warnings)

# Runs the flight model for native/tools/flight.js to compare.
add_executable(openretal_flight tools/flightrun.c)
target_link_libraries(openretal_flight PRIVATE openretal_core warnings)

# Runs the C fight on the frames of native/tools/combat.js.
add_executable(openretal_combat tools/combatrun.c)
target_link_libraries(openretal_combat PRIVATE openretal_core warnings)

# Draws the menu screens for native/tools/menus.js to compare.
add_executable(openretal_menus tools/menus.c)
target_link_libraries(openretal_menus PRIVATE openretal_core warnings)

# Draws the pictures for native/tools/frames.js to compare.
add_executable(openretal_frames tools/frames.c)
target_link_libraries(openretal_frames PRIVATE openretal_core warnings)

find_package(SDL3 REQUIRED CONFIG)
# Drawing with the graphics card.
add_library(openretal_gfx STATIC src/gl/gfx.c)
target_link_libraries(openretal_gfx PUBLIC openretal_core SDL3::SDL3 PRIVATE warnings)

# The MT-32, with the emulator Munt (mt32emu) if its source is there: toolchain/munt, or -DMUNT=folder.
add_library(openretal_roland STATIC src/sound/roland.c)
target_include_directories(openretal_roland PUBLIC src/sound)
target_link_libraries(openretal_roland PUBLIC SDL3::SDL3 PRIVATE warnings)
set(MUNT "" CACHE PATH "Munt's source, the folder that holds mt32emu")
if(NOT MUNT)
  set(MUNT_FROM "${CMAKE_CURRENT_SOURCE_DIR}/../toolchain/munt")
else()
  set(MUNT_FROM "${MUNT}")
endif()
if(EXISTS "${MUNT_FROM}/mt32emu/CMakeLists.txt")
  enable_language(CXX)
  set(libmt32emu_SHARED OFF CACHE BOOL "" FORCE)
  set(libmt32emu_BUILD_TESTING OFF CACHE BOOL "" FORCE)
  add_subdirectory("${MUNT_FROM}/mt32emu" munt EXCLUDE_FROM_ALL)
  target_link_libraries(openretal_roland PRIVATE mt32emu)
  target_compile_definitions(openretal_roland PRIVATE ORT_MT32)
  if(MINGW)
    # Nothing more to ship beside the program.
    target_link_options(openretal_roland INTERFACE -static-libgcc -static-libstdc++ $<$<CONFIG:Release>:-s>)
  endif()
else()
  message(STATUS "Munt is not there: no MT-32 music")
endif()

add_executable(openretal src/main.c src/menubar.c src/menu/front.c src/launcher/window.c src/sound/audio.c src/stick.c)
target_link_libraries(openretal PRIVATE openretal_gfx openretal_roland warnings)
target_compile_definitions(openretal PRIVATE OPENRETAL="OpenRetal v${PROJECT_VERSION}")
if(WIN32)
  enable_language(RC)
  target_sources(openretal PRIVATE src/launcher/openretal.rc)
  target_link_libraries(openretal PRIVATE comctl32)
endif()

# Draws the enhanced pictures for native/tools/looks.js to compare.
add_executable(openretal_looks tools/looks.c)
target_link_libraries(openretal_looks PRIVATE openretal_gfx warnings)
if(WIN32)
  # Windows looks for SDL3.dll next to the program.
  add_custom_command(TARGET openretal POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:openretal>)
endif()

enable_testing()
add_executable(test_sound tests/test_sound.c)
target_link_libraries(test_sound PRIVATE openretal_core warnings)
add_test(NAME sound COMMAND test_sound ${CMAKE_CURRENT_SOURCE_DIR}/../game-data)
add_executable(test_roland tests/test_roland.c)
target_link_libraries(test_roland PRIVATE openretal_core openretal_roland warnings)
add_test(NAME roland COMMAND test_roland ${CMAKE_CURRENT_SOURCE_DIR}/../game-data ${CMAKE_CURRENT_SOURCE_DIR}/../mt32)
add_executable(test_stick tests/test_stick.c src/stick.c)
target_include_directories(test_stick PRIVATE src)
target_link_libraries(test_stick PRIVATE SDL3::SDL3 warnings)
add_test(NAME stick COMMAND test_stick)
add_executable(test_settings tests/test_settings.c)
target_link_libraries(test_settings PRIVATE openretal_core warnings)
add_test(NAME settings COMMAND test_settings)
add_executable(test_menu tests/test_menu.c)
target_link_libraries(test_menu PRIVATE openretal_core warnings)
add_test(NAME menu COMMAND test_menu)
add_executable(test_scale tests/test_scale.c)
target_link_libraries(test_scale PRIVATE openretal_core warnings)
add_test(NAME scale COMMAND test_scale)
add_executable(test_files tests/test_files.c)
target_link_libraries(test_files PRIVATE openretal_core warnings)
add_test(NAME files COMMAND test_files)
add_executable(test_flight tests/test_flight.c)
target_link_libraries(test_flight PRIVATE openretal_core warnings)
add_test(NAME flight COMMAND test_flight ${CMAKE_CURRENT_SOURCE_DIR}/..)
add_executable(test_flight_advanced tests/test_flight_advanced.c)
target_link_libraries(test_flight_advanced PRIVATE openretal_core warnings)
add_test(NAME flight_advanced COMMAND test_flight_advanced ${CMAKE_CURRENT_SOURCE_DIR}/..)
add_executable(test_missions tests/test_missions.c)
target_link_libraries(test_missions PRIVATE openretal_core warnings)
add_test(NAME missions COMMAND test_missions ${CMAKE_CURRENT_SOURCE_DIR}/..)
# Other releases, when they are kept beside the project.
file(GLOB ORIGINALS "${CMAKE_CURRENT_SOURCE_DIR}/../../*-originals/versions")
if(NOT ORIGINALS)
  set(ORIGINALS none)
endif()
add_executable(test_releases tests/test_releases.c)
target_link_libraries(test_releases PRIVATE openretal_core warnings)
add_test(NAME releases COMMAND test_releases ${CMAKE_CURRENT_SOURCE_DIR}/../game-data ${ORIGINALS})
add_executable(test_picture tests/test_picture.c)
target_link_libraries(test_picture PRIVATE openretal_core warnings)
add_test(NAME picture COMMAND test_picture)
add_executable(test_combat tests/test_combat.c)
target_link_libraries(test_combat PRIVATE openretal_core warnings)
add_test(NAME combat COMMAND test_combat)
