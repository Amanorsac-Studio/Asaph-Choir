cmake_minimum_required(VERSION 3.28)
project(AsaphChoir VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # no redistributable to install
    add_compile_options(/utf-8)
endif()

option(ASAPH_BUILD_PLUGIN "Build the JUCE plugin/standalone (requires JUCE)" OFF)

enable_testing()

# ---- engine-theory (pure, no audio deps) -----------------------------------
add_library(asaph-theory STATIC engine-theory/src/asaph_theory.cpp)
target_include_directories(asaph-theory PUBLIC engine-theory/src)

add_executable(test-theory engine-theory/tests/test_theory.cpp)
target_link_libraries(test-theory PRIVATE asaph-theory)
add_test(NAME theory COMMAND test-theory)

# ---- engine-dsp (pure, offline DSP) ----------------------------------------
add_library(asaph-dsp STATIC
    engine-dsp/src/ensemble/ensemble.cpp
    engine-dsp/src/multitude/multitude.cpp)
target_include_directories(asaph-dsp PUBLIC engine-dsp/src)

add_executable(test-dsp engine-dsp/tests/test_dsp.cpp)
target_link_libraries(test-dsp PRIVATE asaph-dsp)
add_test(NAME dsp COMMAND test-dsp)

# ---- engine-core: lyrics, placeholder singer, rendering, playback -----------
find_package(Threads REQUIRED)
add_library(asaph-core STATIC
    engine-core/src/g2p.cpp engine-core/src/score.cpp engine-core/src/tempo.cpp engine-core/src/voice.cpp engine-core/src/singers.cpp
    engine-core/src/renderer.cpp engine-core/src/player.cpp engine-core/src/service.cpp
    engine-core/src/commands.cpp engine-core/src/wav.cpp)
target_include_directories(asaph-core PUBLIC engine-core/src)
target_include_directories(asaph-core SYSTEM PUBLIC third_party)
target_link_libraries(asaph-core PUBLIC asaph-theory asaph-dsp Threads::Threads ${CMAKE_DL_LIBS})

add_executable(asaph-render engine-core/tools/render_main.cpp)
target_link_libraries(asaph-render PRIVATE asaph-core)
target_compile_definitions(asaph-render PRIVATE ASAPH_LEXICON="${CMAKE_SOURCE_DIR}/data/lexicon/en_lexicon.txt")

add_executable(test-core engine-core/tests/test_core.cpp)
target_link_libraries(test-core PRIVATE asaph-core)
target_compile_definitions(test-core PRIVATE ASAPH_LEXICON="${CMAKE_SOURCE_DIR}/data/lexicon/en_lexicon.txt")
add_test(NAME core COMMAND test-core)

# ---- plugin (Phase 3+, Windows + JUCE) -------------------------------------
if(ASAPH_BUILD_PLUGIN)
    add_subdirectory(plugin)
endif()
