# Asaph Choir JUCE plugin + standalone (PROJECT_BRIEF.md Phase 3/4).
# Built only with -DASAPH_BUILD_PLUGIN=ON on a machine with the JUCE checkout
# (Phase 0 step 2). Set ASAPH_JUCE_DIR or let FetchContent pull JUCE 8.
option(ASAPH_FETCH_JUCE "Download JUCE via FetchContent if ASAPH_JUCE_DIR unset" ON)
set(ASAPH_JUCE_DIR "" CACHE PATH "Path to a local JUCE 8 checkout")

if(ASAPH_JUCE_DIR)
    add_subdirectory(${ASAPH_JUCE_DIR} juce)
elseif(ASAPH_FETCH_JUCE)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
else()
    message(FATAL_ERROR "Set ASAPH_JUCE_DIR or enable ASAPH_FETCH_JUCE")
endif()

juce_add_plugin(AsaphChoir
    COMPANY_NAME "Aquarii Audio"
    PLUGIN_MANUFACTURER_CODE Aqua
    PLUGIN_CODE Asph
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    PRODUCT_NAME "Asaph Choir")

target_sources(AsaphChoir PRIVATE
    src/audio/PluginProcessor.cpp
    src/state/ProjectState.cpp)

target_compile_features(AsaphChoir PRIVATE cxx_std_20)
target_include_directories(AsaphChoir PRIVATE src)

target_link_libraries(AsaphChoir PRIVATE
    asaph-theory
    asaph-dsp
    juce::juce_audio_utils
    juce::juce_dsp
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
