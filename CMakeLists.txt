cmake_minimum_required(VERSION 3.20)
project(ArcadeEnhanced VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(AE_BUILD_APP "Build the SDL3 application" ON)
option(AE_BUILD_TOOLS "Build the headless runner and CPU tests" ON)

include(FetchContent)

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
    src/core/machine.cpp
    src/core/rom.cpp
    src/core/sound.cpp
    src/core/sha1.cpp)
target_include_directories(ae_core PUBLIC src)
target_link_libraries(ae_core PRIVATE miniz)
if(MSVC)
    target_compile_options(ae_core PRIVATE /W4)
else()
    target_compile_options(ae_core PRIVATE -Wall -Wextra)
endif()

if(AE_BUILD_TOOLS)
    add_executable(ae_headless tools/headless.cpp)
    target_link_libraries(ae_headless PRIVATE ae_core)

    add_executable(ae_cpu_tests tests/cpu_tests.cpp)
    target_link_libraries(ae_cpu_tests PRIVATE ae_core)

    enable_testing()
    set(AE_CPU_TEST_DIR "" CACHE PATH "Directory holding TST8080.COM, 8080PRE.COM, CPUTEST.COM, 8080EXM.COM")
    if(AE_CPU_TEST_DIR)
        add_test(NAME cpu_quick COMMAND ae_cpu_tests ${AE_CPU_TEST_DIR} --quick)
        add_test(NAME cpu_full COMMAND ae_cpu_tests ${AE_CPU_TEST_DIR})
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
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/PressStart2P-Regular.ttf)
    add_executable(ae_embed tools/embed.cpp)
    set(AE_EMBEDDED ${CMAKE_CURRENT_BINARY_DIR}/embedded_assets.cpp)
    add_custom_command(OUTPUT ${AE_EMBEDDED}
        COMMAND ae_embed ${AE_EMBEDDED} ${AE_FONTS}
        DEPENDS ae_embed ${AE_FONTS}
        COMMENT "Embedding fonts")

    add_executable(arcade_enhanced WIN32 src/app/main.cpp src/app/settings.cpp src/app/ui.cpp src/app/crt.cpp ${AE_EMBEDDED})
    target_include_directories(arcade_enhanced PRIVATE src)
    target_compile_definitions(arcade_enhanced PRIVATE AE_VERSION="${PROJECT_VERSION}")
    target_link_libraries(arcade_enhanced PRIVATE ae_core SDL3_ttf::SDL3_ttf SDL3::SDL3)
    if(MSVC)
        target_compile_options(arcade_enhanced PRIVATE /W4 /utf-8)
    else()
        target_compile_options(arcade_enhanced PRIVATE -Wall -Wextra)
    endif()
endif()
