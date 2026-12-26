cmake_minimum_required(VERSION 3.24)

project(FarmingGame VERSION 1.0 LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF) # Enforces strict standard C++

option(FARMINGGAME_RELEASE_LTO "Enable link-time optimization for release packaging" OFF)

# ccache cannot reliably reuse PCH-dependent objects with its default settings.
# Apply this before configuring SDL too. Honour explicit overrides from the user.
if(CMAKE_CXX_COMPILER_LAUNCHER STREQUAL "ccache" AND NOT DEFINED CMAKE_DISABLE_PRECOMPILE_HEADERS)
    set(CMAKE_DISABLE_PRECOMPILE_HEADERS ON)
endif()

# We disable parts of SDL3 we don't need to speed up the initial build.
set(SDL_TEST_LIBRARY    OFF CACHE BOOL "Disable SDL test library" FORCE)
set(SDL_TESTS           OFF CACHE BOOL "Disable SDL tests" FORCE)
set(SDL_HAPTIC          OFF CACHE BOOL "Disable SDL haptic subsystem" FORCE)
set(SDL_SENSOR          OFF CACHE BOOL "Disable SDL sensor subsystem" FORCE)
set(SDL_AUDIO           ON  CACHE BOOL "Build SDL audio support" FORCE)
set(SDL_CAMERA          OFF CACHE BOOL "Build SDL camera support")

# Desktop packages ship just the game and its assets. Only Android loads SDL via JNI.
if(NOT ANDROID)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build shared libraries" FORCE)
    set(SDL_SHARED         OFF CACHE BOOL "Build Shared Library" FORCE)
    set(SDL_STATIC         ON  CACHE BOOL "Build Static Library" FORCE)
else()
    set(BUILD_SHARED_LIBS ON  CACHE BOOL "Build shared libraries" FORCE)
    set(SDL_SHARED         ON  CACHE BOOL "Build Shared Library" FORCE)
    set(SDL_STATIC         OFF CACHE BOOL "Build Static Library" FORCE)
endif()

# Download and build SDL3
include(FetchContent)

message(STATUS "Fetching SDL3...")

FetchContent_Declare(
        SDL3
        URL      https://github.com/libsdl-org/SDL/releases/download/release-3.4.4/SDL3-3.4.4.zip
        FIND_PACKAGE_ARGS 3.4
)

FetchContent_MakeAvailable(SDL3)

message(STATUS "Fetching SDL3_image...")

FetchContent_Declare(
        SDL3_image
        URL      https://github.com/libsdl-org/SDL_image/releases/download/release-3.4.2/SDL3_image-3.4.2.zip
)

# Disable vendoring so SDL_image uses its built-in, header-only STB image backend
set(SDLIMAGE_VENDORED OFF CACHE BOOL "Use vendored third-party libraries" FORCE)
# Bundled artwork is PNG. The built-in PNG decoder needs no external codecs.
set(SDLIMAGE_PNG_LIBPNG OFF)
foreach(format AVIF JXL TIF WEBP)
    set(SDLIMAGE_${format} OFF)
endforeach()

FetchContent_MakeAvailable(SDL3_image)

# Source Files
set(SOURCES
        src/main.cpp

        # Engine
        src/engine/input/mouse.h
        src/engine/ui/button.h
        src/engine/ui/text.h
        src/engine/utils/helper.h
        src/engine/utils/PerlinNoise.hpp

        # Game
        src/game/core/consts.h
        src/game/model/entities/player.h
        src/game/model/world_model.h
        src/game/view/world_renderer.h
        src/game/core/types.h
        src/engine/view/camera.h
        src/engine/ui/ui_manager.h
        src/engine/view/character_animation.h
        src/engine/input/keyboard.h
        src/engine/input/camera_pan.h
        src/game/view/forest.h
        src/game/model/tile_model.h
        src/game/view/tile_renderer.h
        src/game/controller/scene.h
        src/game/controller/scene_manager.h
        src/game/controller/world_scene.h
        src/game/controller/capture.cpp
        src/game/controller/application.cpp
        src/game/controller/application.h
        src/game/controller/strategy_scene.cpp
        src/game/controller/tile_scene.h
        src/engine/input/virtual_joystick.h
)

if(ANDROID)
    # Android needs a Shared Library
    add_library(FarmingGame SHARED ${SOURCES})
    set_target_properties(FarmingGame PROPERTIES OUTPUT_NAME "main")
    target_compile_definitions(FarmingGame PRIVATE GL_GLEXT_PROTOTYPES)
else()
    # Desktop needs an Executable
    # WIN32: Hides the console window on Windows
    # MACOSX_BUNDLE: Creates a FarmingGame.app folder on macOS
    add_executable(FarmingGame WIN32 MACOSX_BUNDLE ${SOURCES})
endif()

# Compiler settings
target_include_directories(FarmingGame PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
# Build the shared gameplay sources once for the game and tests.
add_library(FarmingGameScenes STATIC
        src/game/audio/game_music.cpp
        src/game/model/entities/player.cpp
        src/game/model/entities/skeleton_encounter.cpp
        src/game/model/entities/village_defence.cpp
        src/game/model/village_upgrades.cpp
        src/game/model/rail_traffic.cpp
        src/game/model/exploration.cpp
        src/game/model/tile_model.cpp
        src/game/model/solo_world.cpp
        src/game/controller/world_scene.cpp
        src/game/controller/region_load.cpp
        src/game/controller/lan_session.cpp
        src/game/controller/start_menu.cpp
        src/game/controller/world_menu.cpp
        src/game/controller/village_story.cpp
        src/game/i18n/language.cpp
        src/game/model/game_settings.cpp
        src/game/model/village_builders.cpp
        src/game/controller/tutorial.cpp
        src/game/controller/tile_scene.cpp
        src/game/controller/tactical_map.cpp
        src/game/controller/village_construction.cpp
        src/game/controller/village_repairs.cpp
        src/game/controller/village_trade.cpp
        src/game/controller/village_levels.cpp
        src/game/view/friendly_gestures.cpp
        src/game/view/upgrade_menu.cpp
        src/game/view/strategy_atlas.cpp
        src/game/view/tile_renderer.cpp
        src/game/view/village_light.cpp
        src/game/view/sunrise.cpp
        src/game/view/mountain_range.cpp
        src/game/view/water_surface.cpp
)
set_target_properties(FarmingGameScenes PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(FarmingGameScenes PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

# Share expensive, stable includes within the two large C++ targets.
# Keep gameplay headers out so edits only rebuild files that use them.
set(GAME_PCH
        <SDL3/SDL.h> <SDL3_image/SDL_image.h>
        <algorithm> <array> <chrono> <cmath> <cstdint> <filesystem> <fstream>
        <memory> <optional> <random> <set> <sstream> <string> <string_view>
        <unordered_map> <unordered_set> <vector>
)
target_precompile_headers(FarmingGameScenes PRIVATE ${GAME_PCH})
target_link_libraries(FarmingGame PRIVATE FarmingGameScenes)
if(WIN32)
    enable_language(RC)
    target_sources(FarmingGame PRIVATE platform/windows/morgenhain.rc)
    target_link_libraries(FarmingGameScenes PUBLIC ws2_32)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set_target_properties(FarmingGame PROPERTIES
            MACOSX_BUNDLE_GUI_IDENTIFIER "com.farminggame.test"
            MACOSX_BUNDLE_BUNDLE_NAME "FarmingGame"
            XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""
            XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO"
            XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
    )
endif()

foreach(target FarmingGame FarmingGameScenes)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /MP)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
        if(NOT ANDROID AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS" AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
            target_compile_options(${target} PRIVATE -march=native)
        endif()
    endif()
endforeach()

if(ANDROID)
    target_link_libraries(FarmingGameScenes PUBLIC SDL3::SDL3)
else()
    target_link_libraries(FarmingGameScenes PUBLIC SDL3::SDL3-static)
endif()
target_link_libraries(FarmingGameScenes PUBLIC SDL3_image::SDL3_image)

if(FARMINGGAME_RELEASE_LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT supported OUTPUT reason LANGUAGES CXX)
    if(supported)
        set_target_properties(FarmingGame FarmingGameScenes PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    else()
        message(WARNING "Link-time optimization unavailable: ${reason}")
    endif()
endif()

# --- Assets Packaging Pipeline ---

# Define the source assets directory
set(ASSETS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets")
file(GLOB ROSTER_ASSETS CONFIGURE_DEPENDS "${ASSETS_DIR}/roster_*_[123].png")
set(GAME_ASSETS
        "${ASSETS_DIR}/morgentau.wav"
        "${ASSETS_DIR}/glutwacht.wav"
        ${ROSTER_ASSETS}
        "${ASSETS_DIR}/roster_petals.png"
        "${ASSETS_DIR}/roster_hits.png"
        "${ASSETS_DIR}/roster_volley.png"
        "${ASSETS_DIR}/mine_switch.png"
        "${ASSETS_DIR}/village_walls.png"
        "${ASSETS_DIR}/command.png"
        "${ASSETS_DIR}/menu.png"
        "${ASSETS_DIR}/world_icons.png"
        "${ASSETS_DIR}/journey.png"
        "${ASSETS_DIR}/morgenhain.png"
        "${ASSETS_DIR}/morgenhain_crest.png"
        "${ASSETS_DIR}/morgenhain_icon.png"
        "${ASSETS_DIR}/sunrise.png"
        "${ASSETS_DIR}/village_actions.png"
        "${ASSETS_DIR}/tutorial_pointer.png"
        "${ASSETS_DIR}/village_builder_hut.png"
        "${ASSETS_DIR}/village_hut_smoke.png"
        "${ASSETS_DIR}/village_builders.png"
        "${ASSETS_DIR}/village_trees.png"
        "${ASSETS_DIR}/village_light.png"
        "${ASSETS_DIR}/water_light.png"
        "${ASSETS_DIR}/builder_lamp.png"
        "${ASSETS_DIR}/figure_shadows.png"
        "${ASSETS_DIR}/story_works.png"
        "${ASSETS_DIR}/story_beat.png"
        "${ASSETS_DIR}/story_override.png"
        "${ASSETS_DIR}/story_shaft.png"
        "${ASSETS_DIR}/chronicle.png"
        "${ASSETS_DIR}/village_axes.png"
        "${ASSETS_DIR}/terrain_ledge_side.png"
        "${ASSETS_DIR}/terrain_frost_side.png"
        "${ASSETS_DIR}/tactical_pins.png"
        "${ASSETS_DIR}/village_embers.png"
        "${ASSETS_DIR}/village_wake_1.png"
        "${ASSETS_DIR}/village_wake_2.png"
        "${ASSETS_DIR}/village_wake_3.png"
        "${ASSETS_DIR}/village_hall_impact.png"
        "${ASSETS_DIR}/village_trade_1.png"
        "${ASSETS_DIR}/village_trade_2.png"
        "${ASSETS_DIR}/village_trade_3.png"
        "${ASSETS_DIR}/terrain_stairs.png"
        "${ASSETS_DIR}/terrain_ledge.png"
        "${ASSETS_DIR}/terrain_frost.png"
        "${ASSETS_DIR}/village_motion.png"
        "${ASSETS_DIR}/village_wind.png"
        "${ASSETS_DIR}/village_depot.png"
        "${ASSETS_DIR}/village_posts.png"
        "${ASSETS_DIR}/health_bars.png"
        "${ASSETS_DIR}/marshal_cracks_native.png"
        "${ASSETS_DIR}/marshal_swim_cracks_native.png"
        "${ASSETS_DIR}/marshal_vines.png"
        "${ASSETS_DIR}/electric_bee.png"
        "${ASSETS_DIR}/bee_specials.png"
        "${ASSETS_DIR}/dragonfly_sprites.png"
        "${ASSETS_DIR}/dragonfly_laser.png"
        "${ASSETS_DIR}/dragonfly_clips.json"
        "${ASSETS_DIR}/character_animation.png"
        "${ASSETS_DIR}/scout_combat.png"
        "${ASSETS_DIR}/scout_side_idle.png"
)

foreach(level RANGE 1 20)
    list(APPEND GAME_ASSETS "${ASSETS_DIR}/mine_cart_${level}.png")
endforeach()

if(APPLE)
    # macOS/iOS: Gather all files and register them as Apple Bundle resources.
    # This automatically packages them inside FarmingGame.app/Contents/Resources/
    set(APPLE_RESOURCES ${GAME_ASSETS})
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        set(APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/platform/ios/Assets.xcassets")
        set_target_properties(FarmingGame PROPERTIES XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon)
    else()
        set(APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/platform/macos/morgenhain.icns")
        set_target_properties(FarmingGame PROPERTIES MACOSX_BUNDLE_ICON_FILE morgenhain.icns)
    endif()
    target_sources(FarmingGame PRIVATE "${APP_ICON}")
    set_source_files_properties("${APP_ICON}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

    # Associate resources with the binary
    target_sources(FarmingGame PRIVATE ${APPLE_RESOURCES})

    set_target_properties(FarmingGame PROPERTIES
            RESOURCE "${APPLE_RESOURCES}"
            MACOSX_BUNDLE TRUE
    )

    # Ensure folder structure is preserved inside the Resources bundle
    foreach(resource_file ${APPLE_RESOURCES})
        file(RELATIVE_PATH relative_path "${ASSETS_DIR}" "${resource_file}")
        get_filename_component(relative_dir "${relative_path}" DIRECTORY)
        set_source_files_properties("${resource_file}" PROPERTIES
                MACOSX_PACKAGE_LOCATION "Resources/assets/${relative_dir}"
        )
    endforeach()

elseif(WIN32 OR LINUX)
    set(asset_stamp "${CMAKE_CURRENT_BINARY_DIR}/assets-$<CONFIG>.stamp")
    add_custom_command(OUTPUT "${asset_stamp}"
            COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_FILE_DIR:FarmingGame>/assets"
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:FarmingGame>/assets"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${GAME_ASSETS} "$<TARGET_FILE_DIR:FarmingGame>/assets"
            COMMAND ${CMAKE_COMMAND} -E touch "${asset_stamp}"
            DEPENDS ${GAME_ASSETS} "${CMAKE_CURRENT_LIST_FILE}"
            COMMENT "Deploying assets to build output directory..."
            VERBATIM
    )
    add_custom_target(FarmingGameAssets DEPENDS "${asset_stamp}")
    add_dependencies(FarmingGame FarmingGameAssets)
endif()

# The animation and multitouch checks run with SDL's headless software renderer.
include(CTest)
if(BUILD_TESTING AND NOT ANDROID AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_executable(character_animation_tests
            tests/character_animation_tests.cpp
            tests/world_movement_tests.cpp
            tests/terrain_height_tests.cpp
    )
    target_link_libraries(character_animation_tests PRIVATE FarmingGameScenes)
    add_test(NAME character_animation COMMAND character_animation_tests)
    add_executable(scene_transition_tests
            tests/scene_transition_tests.cpp
    )
    target_link_libraries(scene_transition_tests PRIVATE FarmingGameScenes)
    add_executable(roster_tests
            tests/roster_tests.cpp
            tests/base_layout_tests.cpp
            tests/ally_attack_tests.cpp
            tests/friendly_interaction_tests.cpp
            tests/attack_art_tests.cpp
            tests/village_combat_tests.cpp
            tests/level_combat_tests.cpp
            tests/level_economy_tests.cpp
            tests/village_upgrade_tests.cpp
            tests/village_economy_tests.cpp
            tests/rail_traffic_tests.cpp
    )
    target_link_libraries(roster_tests PRIVATE FarmingGameScenes)
    target_precompile_headers(roster_tests PRIVATE ${GAME_PCH})
    add_test(NAME roster COMMAND roster_tests)
    add_executable(world_water_tests tests/world_water_tests.cpp)
    target_link_libraries(world_water_tests PRIVATE FarmingGameScenes)
    add_executable(start_menu_tests tests/start_menu_tests.cpp)
    target_link_libraries(start_menu_tests PRIVATE FarmingGameScenes)
    add_test(NAME start_menu COMMAND start_menu_tests)
    add_executable(music_tests tests/music_tests.cpp)
    target_link_libraries(music_tests PRIVATE FarmingGameScenes)
    add_test(NAME music COMMAND music_tests)
    foreach(target character_animation_tests scene_transition_tests roster_tests world_water_tests start_menu_tests music_tests)
        if(TARGET FarmingGameAssets)
            add_dependencies(${target} FarmingGameAssets)
        else()
            add_custom_command(TARGET ${target} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${target}>/assets"
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${GAME_ASSETS} "$<TARGET_FILE_DIR:${target}>/assets"
            )
        endif()
    endforeach()
    add_test(NAME scene_transition COMMAND scene_transition_tests)

    add_test(NAME world_water COMMAND world_water_tests)

    add_executable(mountain_range_tests tests/mountain_range_tests.cpp)
    target_link_libraries(mountain_range_tests PRIVATE FarmingGameScenes)
    add_test(NAME mountain_range COMMAND mountain_range_tests)

    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME language_catalogs
                COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/language_catalogs.py")
        add_test(NAME character_pixel_source
                COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/export_original_characters.py" --check)
        add_test(NAME health_bar_source
                COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/draw_health_bars.py" --check)
        add_test(NAME mine_cart_source
                COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/draw_mine_cart.py" --check)
        add_test(NAME village_trade_source
                COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/draw_village_trade.py" --check)
        add_test(NAME village_level_art
                COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_level_art.py" village)
        add_test(NAME roster_level_art
                COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_level_art.py" roster)
        add_test(NAME friendly_gestures_source
                COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/draw_friendly_gestures.py" --check)
        add_test(NAME marshal_vine_source
                COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/draw_marshal_vines.py" --check)
        add_test(NAME hero_growth_source
                COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/draw_hero_growth.py" --check)
        add_test(NAME electric_bee_source
                COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/draw_electric_bee.py" --check)
        add_test(NAME figure_pack_source
                COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/export_pack_graphics.py" --check)
        add_test(NAME scout_combat_source
                COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/draw_scout_combat.py" --check)
        add_test(NAME capture_camera
                COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tests/capture_camera_test.py" "$<TARGET_FILE:FarmingGame>")
    endif()
endif()
