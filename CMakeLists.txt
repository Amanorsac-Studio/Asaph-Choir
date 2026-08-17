cmake_minimum_required(VERSION 3.28)
project(AsaphChoir VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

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

# ---- plugin (Phase 3+, Windows + JUCE) -------------------------------------
if(ASAPH_BUILD_PLUGIN)
    add_subdirectory(plugin)
endif()
