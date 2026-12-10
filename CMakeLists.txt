cmake_minimum_required(VERSION 3.22)

if(POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

foreach(_gh_path_var CMAKE_C_COMPILER CMAKE_RC_COMPILER)
    if(DEFINED ${_gh_path_var})
        file(TO_CMAKE_PATH "${${_gh_path_var}}" ${_gh_path_var})
    endif()
endforeach()

project(GlassHop VERSION 1.0.0 LANGUAGES C RC)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(GH_BUILD_TESTS "Build pure C unit tests" ON)

if(MSVC)
    add_compile_options(/utf-8 /W4 /wd4100 /wd4201 /wd4204 /wd4996)
    add_compile_options("$<$<CONFIG:Release>:/O2>")
elseif(CMAKE_C_COMPILER_ID STREQUAL "GNU")
    add_compile_options(
        -finput-charset=UTF-8
        -fexec-charset=UTF-8
        -Wall
        -Wextra
        -Wno-unused-parameter
        -Wno-missing-field-initializers
    )
    add_compile_options(
        "$<$<CONFIG:Release>:-O2>"
        "$<$<CONFIG:Release>:-ffunction-sections>"
        "$<$<CONFIG:Release>:-fdata-sections>"
    )
    add_link_options(
        -static-libgcc
        "$<$<CONFIG:Release>:-Wl,--gc-sections>"
        "$<$<CONFIG:Release>:-s>"
    )
endif()

add_compile_definitions(
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00
)

set(GH_CORE_SOURCES
    src/core/gh_math.c
    src/core/gh_storage.c
    src/game/gh_board.c
    src/game/gh_rules.c
    src/game/gh_ai.c
    src/game/gh_session.c
    src/audio/gh_synth.c
)

add_library(glass_hop_core STATIC ${GH_CORE_SOURCES})
target_include_directories(glass_hop_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")

set(GH_APP_SOURCES
    src/audio/gh_audio.c
    src/render/gh_d3d11.c
    src/render/gh_scene.c
    src/render/gh_hud.c
    src/app/gh_app.c
    src/app/main.c
    src/app/app.rc
)

add_executable(glass_hop WIN32 ${GH_APP_SOURCES})
target_link_libraries(glass_hop PRIVATE
    glass_hop_core
    d3d11
    dxgi
    $<IF:$<C_COMPILER_ID:MSVC>,d3dcompiler,d3dcompiler_47>
    d2d1
    dwrite
    windowscodecs
    ole32
    uuid
    user32
    gdi32
    shell32
    avrt
    winmm
)

if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
    target_link_options(glass_hop PRIVATE -municode)
elseif(MSVC)
    target_link_options(glass_hop PRIVATE /MANIFEST:NO)
endif()

if(GH_BUILD_TESTS)
    enable_testing()
    add_executable(glass_hop_tests tests/test_main.c)
    target_link_libraries(glass_hop_tests PRIVATE glass_hop_core)
    add_test(NAME glass_hop_unit_tests COMMAND glass_hop_tests)
endif()
