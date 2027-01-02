cmake_minimum_required(VERSION 3.20)
# The version can come from a release tag: cmake -DAE_VERSION=1.1.0 (tag v1.1.0).
set(AE_VERSION "1.6.2" CACHE STRING "Version of the program and of the portable ZIP")
# PowerShell (default shell of the Windows runners) splits an unquoted 1.1.0 at
# the dots, so CMake would only see "1": refuse anything but X.Y.Z.
if(NOT AE_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "AE_VERSION must be X.Y.Z, got '${AE_VERSION}'. In PowerShell, quote it: \"-DAE_VERSION=1.1.0\"")
endif()
project(ArcadeEnhanced VERSION ${AE_VERSION} LANGUAGES C CXX)

# Windows: link the C++ runtime statically, so the exe runs without the
# Visual C++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(AE_BUILD_APP "Build the SDL3 application" ON)
option(AE_BUILD_TOOLS "Build the headless runner and CPU tests" ON)

# Visual Studio builds the projects in parallel (--parallel), but the files of
# one project one after the other, unless the compiler is given /MP. Before the
# dependencies, so that SDL gets it too.
if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/MP>)
    set(AE_PCH_DEFAULT ON)
else()
    set(AE_PCH_DEFAULT OFF) # Ninja is quick enough, and checks our includes
endif()
option(AE_PCH "Precompile the headers most files include" ${AE_PCH_DEFAULT})

include(FetchContent)
# miniz 3.0.2 asks for CMake 3.0, which CMake 4 no longer accepts: keep the old
# policies for it (read by CMake 3.31 and later only).
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

# miniz: reads the user's ROM zip (MIT licence).
FetchContent_Declare(miniz
    GIT_REPOSITORY https://github.com/richgel999/miniz.git
    GIT_TAG 3.0.2
    GIT_SHALLOW TRUE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_FUZZERS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(miniz)

add_library(ae_core STATIC
    src/core/i8080.cpp
    src/core/z80.cpp
    src/core/m6502.cpp
    src/core/pokey.cpp
    src/core/vector.cpp
    src/core/vector_text.cpp
    src/core/vector_render.cpp
    src/core/parallel.cpp
    src/core/asteroids_sound.cpp
    src/core/astdelux.cpp
    src/core/astdelux_fx.cpp
    src/core/astdelux_rocks.cpp
    src/core/lander_sound.cpp
    src/core/llander.cpp
    src/core/llander_fx.cpp
    src/core/pacman.cpp
    src/core/galaxian.cpp
    src/core/galaxian_sound.cpp
    src/core/galaxian_motion.cpp
    src/core/galaxian_poses.cpp
    src/core/galaxian_fx.cpp
    src/core/mooncrst_fx.cpp
    src/core/mooncrst_plate.cpp
    src/core/spill.cpp
    src/core/galaga_motion.cpp
    src/core/galaga_fx.cpp
    src/core/mb88.cpp
    src/core/galaga.cpp
    src/core/s14001a.cpp
    src/core/berzerk.cpp
    src/core/berzerk_fx.cpp
    src/core/berzerk_motion.cpp
    src/core/berzerk_poses.cpp
    src/core/mcs48.cpp
    src/core/dkong_sound.cpp
    src/core/dkong.cpp
    src/core/dkong_motion.cpp
    src/core/paced_axis.cpp
    src/core/dkong_fx.cpp
    src/core/dkong_belts.cpp
    src/core/dkong_beat.cpp
    src/core/dkong_kong.cpp
    src/core/dkong_mario.cpp
    src/core/dkong_things.cpp
    src/core/pose_morph.cpp
    src/core/astrocade.cpp
    src/core/clear_speech.cpp
    src/core/sc01.cpp
    src/core/gorf.cpp
    src/core/gorf_motion.cpp
    src/core/gorf_poses.cpp
    src/core/gorf_fx.cpp
    src/core/gorf_text.cpp
    src/core/bezel_light.cpp
    src/core/bezel_mirror.cpp
    src/core/bezel_walls.cpp
    src/core/gorf_panel.cpp
    src/core/berzerk_bezel.cpp
    src/core/dkong_bezel.cpp
    src/core/llander_panel.cpp
    src/core/phoenix_bezel.cpp
    src/core/galaga_bezel.cpp
    src/core/galaxian_bezel.cpp
    src/core/mooncrst_bezel.cpp
    src/core/astdelux_bezel.cpp
    src/core/pacman_bezel.cpp
    src/core/m6809.cpp
    src/core/m6800.cpp
    src/core/ay8910.cpp
    src/core/shollow.cpp
    src/core/konami_sound.cpp
    src/core/cave_echo.cpp
    src/core/full_sound.cpp
    src/core/scramble.cpp
    src/core/defender.cpp
    src/core/defender_text.cpp
    src/core/defender_motion.cpp
    src/core/defender_poses.cpp
    src/core/defender_fx.cpp
    src/core/defender_alert.cpp
    src/core/defender_panel.cpp
    src/core/defender_warp.cpp
    src/core/defender_scene.cpp
    src/core/frogger.cpp
    src/core/frogger_motion.cpp
    src/core/frogger_home.cpp
    src/core/frogger_fx.cpp
    src/core/frogger_garden.cpp
    src/core/frogger_night.cpp
    src/core/frogger_poses.cpp
    src/core/frogger_rain.cpp
    src/core/rain_sound.cpp
    src/core/frogger_scene.cpp
    src/core/frogger_sign.cpp
    src/core/sign_letters.cpp
    src/core/frogger_splash.cpp
    src/core/frogger_text.cpp
    src/core/konami_letters.cpp
    src/core/scramble_motion.cpp
    src/core/scramble_poses.cpp
    src/core/scramble_fx.cpp
    src/core/scramble_sky.cpp
    src/core/scramble_text.cpp
    src/core/scramble_bezel.cpp
    src/core/shollow_motion.cpp
    src/core/shollow_scene.cpp
    src/core/shollow_fire.cpp
    src/core/shollow_bezel.cpp
    src/core/shollow_flames.cpp
    src/core/shollow_fx.cpp
    src/core/spiders_sound.cpp
    src/core/spiders_motion.cpp
    src/core/spiders_fx.cpp
    src/core/spiders_giant.cpp
    src/core/spiders_poses.cpp
    src/core/spiders_text.cpp
    src/core/shollow_text.cpp
    src/core/spiders.cpp
    src/core/bezel_spider.cpp
    src/core/bezel_spider_look.cpp
    src/core/bezel_frog.cpp
    src/core/bezel_frog_look.cpp
    src/core/phoenix.cpp
    src/core/phoenix_sound.cpp
    src/core/phoenix_fx.cpp
    src/core/phoenix_motion.cpp
    src/core/phoenix_sky.cpp
    src/core/starfield.cpp
    src/core/machine.cpp
    src/core/games.cpp
    src/core/rom.cpp
    src/core/sound.cpp
    src/core/stereo.cpp
    src/core/sha1.cpp
    src/core/scale.cpp
    src/core/persistence.cpp
    src/core/layout.cpp
    src/core/motion.cpp
    src/core/pacman_motion.cpp
    src/core/pacman_poses.cpp
    src/core/launcher.cpp
    src/core/attract_demo.cpp
    src/core/game_text.cpp
    src/core/game_text_tables.cpp
    src/core/scoreboard.cpp
    src/core/achievements.cpp
    src/core/look_ahead.cpp
    src/core/late_start.cpp
    src/core/rewind.cpp
    src/core/replay.cpp
    src/core/state_file.cpp
    src/core/atomic_file.cpp
    src/core/path_utf8.cpp
    src/core/zip_reader.cpp)
target_include_directories(ae_core PUBLIC src)
find_package(Threads REQUIRED)
target_link_libraries(ae_core PRIVATE miniz)
target_link_libraries(ae_core PUBLIC Threads::Threads) # the vector renderer's workers
if(WIN32)
    target_link_libraries(ae_core PUBLIC shell32) # CommandLineToArgvW
endif()
if(AE_PCH)
    target_precompile_headers(ae_core PRIVATE src/core/pch.h)
endif()
if(MSVC)
    target_compile_options(ae_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(ae_core PRIVATE -Wall -Wextra)
endif()

if(AE_BUILD_TOOLS)
    add_executable(ae_headless tools/headless.cpp)
    target_link_libraries(ae_headless PRIVATE ae_core)

    add_executable(ae_cpu_tests tests/cpu_tests.cpp)
    target_link_libraries(ae_cpu_tests PRIVATE ae_core)

    add_executable(ae_z80_tests tests/z80_tests.cpp)
    target_link_libraries(ae_z80_tests PRIVATE ae_core)

    add_executable(ae_m6502_tests tests/m6502_tests.cpp)
    target_link_libraries(ae_m6502_tests PRIVATE ae_core)

    add_executable(ae_regress tests/regress.cpp src/app/lang.cpp src/app/lang_text.cpp)
    target_link_libraries(ae_regress PRIVATE ae_core miniz)

    add_executable(ae_replay_tests tests/replay_tests.cpp)
    target_link_libraries(ae_replay_tests PRIVATE ae_core)
    if(MSVC)
        # The sources are in UTF-8, which it does not guess.
        foreach(tool ae_headless ae_cpu_tests ae_z80_tests ae_m6502_tests ae_regress ae_replay_tests)
            target_compile_options(${tool} PRIVATE /utf-8)
        endforeach()
    endif()

    enable_testing()
    add_test(NAME regress COMMAND ae_regress)
    set(AE_ROM "" CACHE FILEPATH "The user's invaders.zip, for the game regression tests (never committed)")
    if(AE_ROM)
        add_test(NAME regress_game COMMAND ae_regress ${AE_ROM})
    endif()
    set(AE_PACMAN_ROM "" CACHE FILEPATH "The user's pacman.zip (or puckman.zip), for the Pac-Man tests (never committed)")
    if(AE_PACMAN_ROM)
        add_test(NAME regress_pacman COMMAND ae_regress --pacman=${AE_PACMAN_ROM})
    endif()
    set(AE_GALAXIAN_ROM "" CACHE FILEPATH "The user's galaxian.zip, for the Galaxian tests (never committed)")
    if(AE_GALAXIAN_ROM)
        add_test(NAME regress_galaxian COMMAND ae_regress --galaxian=${AE_GALAXIAN_ROM})
    endif()
    set(AE_GALAGA_ROM "" CACHE FILEPATH "The user's galaga.zip, for the Galaga tests (never committed)")
    if(AE_GALAGA_ROM)
        add_test(NAME regress_galaga COMMAND ae_regress --galaga=${AE_GALAGA_ROM})
    endif()
    set(AE_ASTDELUX_ROM "" CACHE FILEPATH "The user's astdelux.zip, for the Asteroids Deluxe tests (never committed)")
    if(AE_ASTDELUX_ROM)
        add_test(NAME regress_astdelux COMMAND ae_regress --astdelux=${AE_ASTDELUX_ROM})
    endif()
    set(AE_BERZERK_ROM "" CACHE FILEPATH "The user's berzerkf.zip (or berzerk.zip), for the Berzerk tests (never committed)")
    if(AE_BERZERK_ROM)
        add_test(NAME regress_berzerk COMMAND ae_regress --berzerk=${AE_BERZERK_ROM})
    endif()
    set(AE_MOONCRST_ROM "" CACHE FILEPATH "The user's mouncrst.zip (or mooncrst.zip), for the Moon Cresta tests (never committed)")
    if(AE_MOONCRST_ROM)
        add_test(NAME regress_mooncrst COMMAND ae_regress --mooncrst=${AE_MOONCRST_ROM})
    endif()
    set(AE_PHOENIX_ROM "" CACHE FILEPATH "The user's phoenix.zip, for the Phoenix tests (never committed)")
    if(AE_PHOENIX_ROM)
        add_test(NAME regress_phoenix COMMAND ae_regress --phoenix=${AE_PHOENIX_ROM})
    endif()
    set(AE_DKONG_ROM "" CACHE FILEPATH "The user's dkong.zip, for the Donkey Kong tests (never committed)")
    if(AE_DKONG_ROM)
        add_test(NAME regress_dkong COMMAND ae_regress --dkong=${AE_DKONG_ROM})
    endif()
    set(AE_GORF_ROM "" CACHE FILEPATH "The user's gorf.zip, for the Gorf tests (never committed)")
    if(AE_GORF_ROM)
        add_test(NAME regress_gorf COMMAND ae_regress --gorf=${AE_GORF_ROM})
    endif()
    set(AE_SPIDERS_ROM "" CACHE FILEPATH "The user's spiders.zip, for the Spiders tests (never committed)")
    if(AE_SPIDERS_ROM)
        add_test(NAME regress_spiders COMMAND ae_regress --spiders=${AE_SPIDERS_ROM})
    endif()
    set(AE_SHOLLOW_ROM "" CACHE FILEPATH "The user's shollow.zip, for the Satan's Hollow tests (never committed)")
    if(AE_SHOLLOW_ROM)
        add_test(NAME regress_shollow COMMAND ae_regress --shollow=${AE_SHOLLOW_ROM})
    endif()
    set(AE_SCRAMBLE_ROM "" CACHE FILEPATH "The user's scramblebf.zip or scramble.zip, for the Scramble tests (never committed)")
    if(AE_SCRAMBLE_ROM)
        add_test(NAME regress_scramble COMMAND ae_regress --scramble=${AE_SCRAMBLE_ROM})
    endif()
    set(AE_DEFENDER_ROM "" CACHE FILEPATH "The user's defender.zip, for the Defender tests (never committed)")
    if(AE_DEFENDER_ROM)
        add_test(NAME regress_defender COMMAND ae_regress --defender=${AE_DEFENDER_ROM})
    endif()
    set(AE_FROGGER_ROM "" CACHE FILEPATH "The user's frogger.zip, for the Frogger tests (never committed)")
    if(AE_FROGGER_ROM)
        add_test(NAME regress_frogger COMMAND ae_regress --frogger=${AE_FROGGER_ROM})
    endif()
    set(AE_LLANDER_ROM "" CACHE FILEPATH "The user's llander.zip, for the Lunar Lander tests (never committed)")
    if(AE_LLANDER_ROM)
        add_test(NAME regress_llander COMMAND ae_regress --llander=${AE_LLANDER_ROM})
    endif()
    # Replays: an invented board always, then every game whose ROM is given.
    add_test(NAME replay COMMAND ae_replay_tests)
    foreach(game ROM=invaders PACMAN_ROM=pacman GALAXIAN_ROM=galaxian GALAGA_ROM=galaga ASTDELUX_ROM=astdelux
                 BERZERK_ROM=berzerkf MOONCRST_ROM=mouncrst PHOENIX_ROM=phoenix DKONG_ROM=dkong GORF_ROM=gorf SPIDERS_ROM=spiders SHOLLOW_ROM=shollow SCRAMBLE_ROM=scramble FROGGER_ROM=frogger DEFENDER_ROM=defender LLANDER_ROM=llander)
        string(REPLACE "=" ";" game ${game})
        list(GET game 0 var)
        list(GET game 1 id)
        if(AE_${var})
            add_test(NAME replay_${id} COMMAND ae_replay_tests ${id} ${AE_${var}})
        endif()
    endforeach()
    set(AE_CPU_TEST_DIR "" CACHE PATH "Directory holding TST8080.COM, 8080PRE.COM, CPUTEST.COM, 8080EXM.COM")
    if(AE_CPU_TEST_DIR)
        add_test(NAME cpu_quick COMMAND ae_cpu_tests ${AE_CPU_TEST_DIR} --quick)
        add_test(NAME cpu_full COMMAND ae_cpu_tests ${AE_CPU_TEST_DIR})
    endif()
    set(AE_Z80_TEST_DIR "" CACHE PATH "Directory holding zexdoc.com and zexall.com (Z80 instruction exercisers)")
    if(AE_Z80_TEST_DIR)
        add_test(NAME z80_zexdoc COMMAND ae_z80_tests ${AE_Z80_TEST_DIR} --quick)
        add_test(NAME z80_zexall COMMAND ae_z80_tests ${AE_Z80_TEST_DIR})
    endif()
    # 6502: the cycle counts always, Klaus Dormann's functional test when given.
    add_test(NAME m6502_cycles COMMAND ae_m6502_tests)
    set(AE_6502_TEST_DIR "" CACHE PATH "Directory holding 6502_functional_test.bin (Klaus Dormann's 6502 test)")
    if(AE_6502_TEST_DIR)
        add_test(NAME m6502_functional COMMAND ae_m6502_tests ${AE_6502_TEST_DIR})
    endif()
endif()

if(AE_BUILD_APP)
    find_package(SDL3 CONFIG QUIET)
    if(NOT SDL3_FOUND)
        message(STATUS "SDL3 not found on the system: downloading it")
        FetchContent_Declare(SDL3
            GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
            GIT_TAG release-3.4.8
            GIT_SHALLOW TRUE)
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
        set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
        FetchContent_MakeAvailable(SDL3)
    endif()

    # SDL3_ttf draws the menu text (zlib licence), with its bundled FreeType.
    FetchContent_Declare(SDL3_ttf
        GIT_REPOSITORY https://github.com/libsdl-org/SDL_ttf.git
        GIT_TAG release-3.2.2
        GIT_SHALLOW TRUE
        GIT_SUBMODULES external/freetype)
    set(SDLTTF_VENDORED ON CACHE BOOL "" FORCE)
    set(SDLTTF_HARFBUZZ OFF CACHE BOOL "" FORCE)
    set(SDLTTF_PLUTOSVG OFF CACHE BOOL "" FORCE)
    set(SDLTTF_SAMPLES OFF CACHE BOOL "" FORCE)
    set(SDLTTF_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(SDL3_ttf)

    # Fonts (SIL OFL 1.1) embedded in the executable.
    set(AE_FONTS
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Orbitron-ExtraBold.ttf
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Rajdhani-SemiBold.ttf
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/BebasNeue-Regular.ttf
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Teko-SemiBold.ttf
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/PressStart2P-Regular.ttf
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/VT323-Regular.ttf
        # Fallbacks in the same spirit for Cyrillic, Polish and Turkish letters.
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/RussoOne-Regular.ttf
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Exo2-SemiBold.ttf
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Oswald-Medium.ttf
        # The author's photo in the About window, as in Swarm Attack.
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/about/about_author.png)
    # Without ae_core: the application waits for this tool, which would
    # otherwise wait for the whole core, and run again each time it changes.
    add_executable(ae_embed tools/embed.cpp src/core/path_utf8.cpp)
    target_include_directories(ae_embed PRIVATE src)
    if(WIN32)
        target_link_libraries(ae_embed PRIVATE shell32) # CommandLineToArgvW
    endif()
    if(MSVC)
        target_compile_options(ae_embed PRIVATE /utf-8)
    endif()
    set(AE_EMBEDDED ${CMAKE_CURRENT_BINARY_DIR}/embedded_assets.cpp)
    add_custom_command(OUTPUT ${AE_EMBEDDED}
        COMMAND ae_embed ${AE_EMBEDDED} ${AE_FONTS}
        DEPENDS ae_embed ${AE_FONTS}
        COMMENT "Embedding fonts and pictures")

    # Videos: the encoder of the system.
    if(WIN32)
        set(AE_VIDEO_ENCODER src/app/video_encoder_mf.cpp)
        set(AE_VIDEO_LIBS mfplat mfreadwrite mfuuid ole32)
    else()
        set(AE_VIDEO_ENCODER src/app/video_encoder_ffmpeg.cpp)
        set(AE_VIDEO_LIBS)
    endif()
    # Windows "N" has no Media Foundation: its DLLs are only loaded for a video.
    if(MSVC)
        list(APPEND AE_VIDEO_LIBS delayimp)
        set(AE_VIDEO_LINK /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll)
    endif()

    set(AE_APP_SOURCES src/app/main.cpp src/app/app_prelude.cpp src/app/app_capture.cpp src/app/app_test_input.cpp src/app/app_paths.cpp src/app/app_messages.cpp src/app/app_layout.cpp src/app/app_screen.cpp src/app/app_artwork.cpp src/app/app_phoenix_sky.cpp src/app/app_shollow_scene.cpp src/app/app_defender_scene.cpp src/app/app_shollow_bezel.cpp src/app/app_gorf_bezel.cpp src/app/app_dkong_bezel.cpp src/app/app_lander_bezel.cpp src/app/app_phoenix_bezel.cpp src/app/app_galaga_bezel.cpp src/app/app_galaxian_bezel.cpp src/app/app_mooncrst_bezel.cpp src/app/app_astdelux_bezel.cpp src/app/app_pacman_bezel.cpp src/app/app_scramble_bezel.cpp src/app/app_bezel_walls.cpp src/app/app_berzerk_bezel.cpp src/app/app_bezel_spider.cpp src/app/app_bezel_frog.cpp src/app/app_pacing.cpp src/app/app_input.cpp src/app/app_game_select.cpp src/app/app_menu.cpp src/app/app_menu_build.cpp src/app/app_draw_game.cpp src/app/app_draw_panel.cpp src/app/app_draw_screens.cpp src/app/app_draw_selector.cpp src/app/app_demo.cpp src/app/app_events.cpp src/app/app_stats.cpp src/app/app_draw_stats.cpp src/app/app_replay.cpp src/app/app_film.cpp src/app/video_file.cpp ${AE_VIDEO_ENCODER} src/app/app_game.cpp src/app/app_rewind.cpp src/app/app_video.cpp src/app/settings.cpp src/app/lang.cpp src/app/lang_text.cpp src/app/ui.cpp src/app/theme.cpp src/app/crt.cpp src/app/artwork.cpp ${AE_EMBEDDED})
    if(WIN32)
        set(AE_ICON ${CMAKE_CURRENT_SOURCE_DIR}/assets/windows/arcade_enhanced.ico)
        configure_file(assets/windows/arcade_enhanced.rc.in ${CMAKE_CURRENT_BINARY_DIR}/arcade_enhanced.rc @ONLY)
        list(APPEND AE_APP_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/arcade_enhanced.rc)
        if(MSVC)
            # Application manifest (UTF-8 code page, long paths). A .manifest
            # among the sources is merged by the linker with the manifest it
            # generates; a RT_MANIFEST resource in the .rc would clash with it.
            list(APPEND AE_APP_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/assets/windows/arcade_enhanced.manifest)
        endif()
    endif()
    add_executable(arcade_enhanced WIN32 ${AE_APP_SOURCES})
    target_include_directories(arcade_enhanced PRIVATE src)
    target_compile_definitions(arcade_enhanced PRIVATE AE_VERSION="${PROJECT_VERSION}")
    target_link_libraries(arcade_enhanced PRIVATE ae_core SDL3_ttf::SDL3_ttf SDL3::SDL3 ${AE_VIDEO_LIBS})
    target_link_options(arcade_enhanced PRIVATE ${AE_VIDEO_LINK})
    if(AE_PCH)
        # app.h as a whole: most files start with it, and are rebuilt when it
        # changes anyway. Not the others, which do not depend on it.
        target_precompile_headers(arcade_enhanced PRIVATE src/app/app.h)
        set_source_files_properties(${AE_EMBEDDED}
            src/app/app_prelude.cpp
            src/app/artwork.cpp
            src/app/crt.cpp
            src/app/lang.cpp
            src/app/lang_text.cpp
            src/app/settings.cpp
            src/app/theme.cpp
            src/app/ui.cpp
            src/app/video_encoder_ffmpeg.cpp
            src/app/video_encoder_mf.cpp
            src/app/video_file.cpp
            PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
    endif()
    if(MSVC)
        target_compile_options(arcade_enhanced PRIVATE /W4 /utf-8)
    else()
        target_compile_options(arcade_enhanced PRIVATE -Wall -Wextra)
    endif()

    # Settings file tests: no window, SDL only for its key and button names.
    add_executable(ae_settings_tests tests/settings_tests.cpp src/app/settings.cpp src/app/lang.cpp
                   src/app/lang_text.cpp src/app/theme.cpp)
    target_include_directories(ae_settings_tests PRIVATE src)
    target_link_libraries(ae_settings_tests PRIVATE ae_core SDL3::SDL3)
    if(MSVC)
        target_compile_options(ae_settings_tests PRIVATE /W4 /utf-8)
    else()
        target_compile_options(ae_settings_tests PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME settings COMMAND ae_settings_tests)

    # Videos: two seconds written with the system's encoder, then read again.
    add_executable(ae_video_tests tests/video_tests.cpp src/app/video_file.cpp ${AE_VIDEO_ENCODER})
    target_include_directories(ae_video_tests PRIVATE src)
    target_link_libraries(ae_video_tests PRIVATE ae_core SDL3::SDL3 ${AE_VIDEO_LIBS})
    target_link_options(ae_video_tests PRIVATE ${AE_VIDEO_LINK})
    if(MSVC)
        target_compile_options(ae_video_tests PRIVATE /W4 /utf-8)
    else()
        target_compile_options(ae_video_tests PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME video COMMAND ae_video_tests ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(video PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120) # 77: no encoder on this machine

    # UI tests: the program driven by a script (AE_TEST_INPUT), its log
    # checked (tests/ui). They open a window: off by default, on in CI (Linux
    # under Xvfb, Windows).
    option(AE_UI_TESTS "Run the UI tests (they open a window)" OFF)
    if(AE_UI_TESTS)
        file(GLOB AE_UI_SCRIPTS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/ui/*.txt)
        foreach(script ${AE_UI_SCRIPTS})
            get_filename_component(name ${script} NAME_WE)
            add_test(NAME ui_${name}
                COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:arcade_enhanced> -DSCRIPT=${script}
                        -DWORK=${CMAKE_CURRENT_BINARY_DIR}/ui_tests/${name}
                        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/ui/run_ui_test.cmake)
            set_tests_properties(ui_${name} PROPERTIES TIMEOUT 120 LABELS ui RUN_SERIAL ON) # one window at a time
        endforeach()
    endif()
endif()

# ---------------------------------------------------------------- package
# A portable ZIP: the program keeps its roms and save folders next to the
# executable, so it is not installed under Program Files.
#   cmake --build build --config Release --target package
if(AE_BUILD_APP)
    install(TARGETS arcade_enhanced RUNTIME DESTINATION .)
    # The wide 21:9 bezels, one folder a game.
    install(FILES
        artwork/berzerkf/default.lay
        artwork/berzerkf/berzerk_bezel_21x9.png
        DESTINATION artwork/berzerkf)
    install(FILES
        artwork/dkong/default.lay
        artwork/dkong/dkong_bezel_21x9.png
        DESTINATION artwork/dkong)
    install(FILES
        artwork/galaxian/default.lay
        artwork/galaxian/galaxian_bezel_wide.png
        DESTINATION artwork/galaxian)
    install(FILES
        artwork/galaga/default.lay
        artwork/galaga/galaga_bezel_21x9.png
        DESTINATION artwork/galaga)
    install(FILES
        artwork/gorf/default.lay
        artwork/gorf/gorf_bezel_21x9.png
        artwork/gorf/light_avenger.png
        artwork/gorf/light_cadet.png
        artwork/gorf/light_captain.png
        artwork/gorf/light_colonel.png
        artwork/gorf/light_general.png
        artwork/gorf/light_warrior.png
        DESTINATION artwork/gorf)
    install(FILES
        artwork/invaders/default.lay
        artwork/invaders/bezel_m_wide.png
        artwork/invaders/invaders_backdrop.png
        artwork/invaders/invaders_moon_midway.png
        artwork/invaders/mask_m.png
        artwork/invaders/midway_1000.png
        artwork/invaders/midway_1500.png
        DESTINATION artwork/invaders)
    # What the effects of the vector games need: the backdrop, the lamps.
    install(FILES
        artwork/astdelux/default.lay
        artwork/astdelux/astdelux_backdrop.png
        artwork/astdelux/astdelux_bezel.png
        DESTINATION artwork/astdelux)
    install(FILES
        artwork/llander/default.lay
        artwork/llander/llander_bezel_21x9.png
        artwork/llander/light_instructions.png
        artwork/llander/light_training.png
        artwork/llander/light_cadet.png
        artwork/llander/light_prime.png
        artwork/llander/light_command.png
        artwork/llander/lunaroff_v.png
        artwork/llander/lunaron_v.png
        artwork/llander/lunarins_v.png
        artwork/llander/lunartrn_v.png
        artwork/llander/lunarcad_v.png
        artwork/llander/lunarprm_v.png
        artwork/llander/lunarcom_v.png
        DESTINATION artwork/llander)
    install(FILES
        artwork/mouncrst/default.lay
        artwork/mouncrst/MoonCresta-21x9.png
        DESTINATION artwork/mouncrst)
    install(FILES
        artwork/pacman/default.lay
        artwork/pacman/pacman_bezel_wide.png
        DESTINATION artwork/pacman)
    install(FILES artwork/phoenix/default.lay artwork/phoenix/phoenix219.png
        DESTINATION artwork/phoenix)
    install(FILES
        artwork/phoenix_sky/01-fond.png
        artwork/phoenix_sky/02-etoiles.png
        artwork/phoenix_sky/03-planetes-cometes.png
        DESTINATION artwork/phoenix_sky)
    install(FILES
        artwork/shollow_hd/vallee-soleil.png
        artwork/shollow_hd/vallee-ambiance.png
        artwork/shollow_hd/vallee-lave.png
        artwork/shollow_hd/vallee-masques.png
        artwork/shollow_hd/vallee-zones.png
        artwork/shollow_hd/vallee-ciel.png
        artwork/shollow_hd/vallee-lave-2.png
        artwork/shollow_hd/vallee-lave-3.png
        artwork/shollow_hd/pont.png
        artwork/shollow_hd/satan-soleil.png
        artwork/shollow_hd/satan-ambiance.png
        artwork/shollow_hd/satan-lave.png
        artwork/shollow_hd/satan-masques.png
        artwork/shollow_hd/satan-zones.png
        artwork/shollow_hd/satan-ciel.png
        artwork/shollow_hd/cadre-coins.png
        artwork/shollow_hd/cadre-cote.png
        artwork/shollow_hd/cadre-bas.png
        artwork/shollow_hd/cadre-haut.png
        artwork/shollow_hd/cadre-parois.png
        DESTINATION artwork/shollow_hd)
    install(FILES
        artwork/gorf_hd/tableau-cote.png
        artwork/gorf_hd/tableau-bas.png
        artwork/gorf_hd/tableau-haut.png
        artwork/gorf_hd/tableau-allume.png
        artwork/gorf_hd/cadre-parois.png
        DESTINATION artwork/gorf_hd)
    install(FILES
        artwork/berzerk_hd/cadre-cote.png
        artwork/berzerk_hd/cadre-bas.png
        artwork/berzerk_hd/cadre-haut.png
        artwork/berzerk_hd/cadre-lueur.png
        artwork/berzerk_hd/cadre-parois.png
        DESTINATION artwork/berzerk_hd)
    install(FILES
        artwork/scramble_hd/cadre-cote.png
        artwork/scramble_hd/cadre-bas.png
        artwork/scramble_hd/cadre-haut.png
        artwork/scramble_hd/cadre-lueur.png
        artwork/scramble_hd/cadre-parois.png
        DESTINATION artwork/scramble_hd)
    install(DIRECTORY artwork/defender_hd DESTINATION artwork FILES_MATCHING PATTERN "*.png")
    install(FILES artwork/frogger_hd/cadre-parois.png DESTINATION artwork/frogger_hd)
    install(FILES artwork/spiders_hd/cadre-parois.png DESTINATION artwork/spiders_hd)
    install(FILES
        artwork/dkong_hd/cadre-pieces.png
        artwork/dkong_hd/cadre-fond.png
        artwork/dkong_hd/cadre-cote.png
        artwork/dkong_hd/cadre-bas.png
        artwork/dkong_hd/cadre-haut.png
        artwork/dkong_hd/cadre-parois.png
        DESTINATION artwork/dkong_hd)
    install(FILES
        artwork/llander_hd/tableau-nu.png
        artwork/llander_hd/tableau-allume.png
        artwork/llander_hd/tableau-cote.png
        artwork/llander_hd/tableau-bas.png
        artwork/llander_hd/tableau-haut.png
        artwork/llander_hd/boule.png
        artwork/llander_hd/lune.png
        artwork/llander_hd/pieces.png
        artwork/llander_hd/cadre-parois.png
        DESTINATION artwork/llander_hd)
    install(FILES
        artwork/phoenix_hd/pieces.png
        artwork/phoenix_hd/cadre-cote.png
        artwork/phoenix_hd/cadre-bas.png
        artwork/phoenix_hd/cadre-haut.png
        artwork/phoenix_hd/cadre-parois.png
        DESTINATION artwork/phoenix_hd)
    install(FILES
        artwork/galaga_hd/pieces.png
        artwork/galaga_hd/fond.png
        artwork/galaga_hd/cadre-cote.png
        artwork/galaga_hd/cadre-bas.png
        artwork/galaga_hd/cadre-haut.png
        artwork/galaga_hd/cadre-parois.png
        DESTINATION artwork/galaga_hd)
    install(FILES
        artwork/galaxian_hd/planetes.png
        artwork/galaxian_hd/cometes.png
        artwork/galaxian_hd/creux.png
        artwork/galaxian_hd/creux-cote.png
        artwork/galaxian_hd/creux-bas.png
        artwork/galaxian_hd/creux-haut.png
        artwork/galaxian_hd/cadre-parois.png
        DESTINATION artwork/galaxian_hd)
    install(FILES
        artwork/mouncrst_hd/dehors.png
        artwork/mouncrst_hd/cockpit.png
        artwork/mouncrst_hd/pieces.png
        artwork/mouncrst_hd/lumiere.png
        artwork/mouncrst_hd/cadre-parois.png
        DESTINATION artwork/mouncrst_hd)
    install(FILES
        artwork/astdelux_hd/cadre.png
        DESTINATION artwork/astdelux_hd)
    install(FILES
        artwork/pacman_hd/fond.png
        artwork/pacman_hd/pieces.png
        DESTINATION artwork/pacman_hd)
    install(FILES
        artwork/frogger/default.lay
        artwork/frogger/frogger_bezel_21x9.png
        DESTINATION artwork/frogger)
    install(FILES
        artwork/scramble/default.lay
        artwork/scramble/scramble_bezel_21x9.png
        DESTINATION artwork/scramble)
    install(FILES
        artwork/shollow/default.lay
        artwork/shollow/shollow_bezel_21x9.png
        DESTINATION artwork/shollow)
    install(FILES
        artwork/spiders/default.lay
        artwork/spiders/spiders_bezel_21x9.png
        DESTINATION artwork/spiders)
    install(FILES README.md DESTINATION . RENAME LISEZMOI.md)
    install(FILES assets/fonts/LICENCES-POLICES.txt DESTINATION licences)
    install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/assets/packaging/roms/LISEZMOI.txt DESTINATION roms)
    install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/assets/packaging/artwork/LISEZMOI.txt DESTINATION artwork)
    install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/assets/packaging/THIRD-PARTY.txt DESTINATION licences)

    set(CPACK_PACKAGE_NAME "ArcadeEnhanced")
    set(CPACK_PACKAGE_VENDOR "Kraran")
    set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
    if(WIN32)
        set(CPACK_SYSTEM_NAME "windows-x64")
    else()
        string(TOLOWER "${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}" CPACK_SYSTEM_NAME)
    endif()
    set(CPACK_GENERATOR "ZIP")
    set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
    set(CPACK_PACKAGE_FILE_NAME "ArcadeEnhanced-${PROJECT_VERSION}-${CPACK_SYSTEM_NAME}")
    include(CPack)
endif()
