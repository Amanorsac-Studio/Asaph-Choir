# Asaph Choir VST3 + Standalone. Configure with -DASAPH_BUILD_PLUGIN=ON after
# building the editor (cd ui && npm ci && npm run build).
set(ASAPH_JUCE_DIR "" CACHE PATH "Path to a local JUCE 8.0.4 checkout (downloaded if empty)")
if(ASAPH_JUCE_DIR)
    add_subdirectory(${ASAPH_JUCE_DIR} juce EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 51d11a2be6d5c97ccf12b4e5e827006e19f0555a   # 8.0.4
        GIT_SHALLOW TRUE EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(JUCE)
endif()

set(UI ${CMAKE_SOURCE_DIR}/ui/dist)
if(NOT EXISTS ${UI}/index.html)
    message(FATAL_ERROR "Build the editor first: cd ui && npm ci && npm run build")
endif()

juce_add_plugin(AsaphChoir
    COMPANY_NAME "Aquarii Audio"
    BUNDLE_ID "com.aquariiaudio.asaphchoir"
    PLUGIN_MANUFACTURER_CODE Aqua
    PLUGIN_CODE Asph
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    VST3_CATEGORIES Instrument Synth
    NEEDS_WEBVIEW2 TRUE
    NEEDS_WEB_BROWSER TRUE
    PRODUCT_NAME "Asaph Choir")

juce_add_binary_data(AsaphAssets SOURCES
    ${UI}/index.html ${UI}/app.js ${UI}/app.css
    ${CMAKE_SOURCE_DIR}/data/lexicon/en_lexicon.txt)

target_sources(AsaphChoir PRIVATE src/PluginProcessor.cpp src/PluginEditor.cpp)
target_compile_definitions(AsaphChoir PUBLIC
    JUCE_WEB_BROWSER=1 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1)
target_link_libraries(AsaphChoir
    PRIVATE asaph-core AsaphAssets juce::juce_audio_utils juce::juce_gui_extra
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# Drives the processor the way a DAW does: transport, bounce, stems, sessions.
add_executable(AsaphHostTest tests/host_test.cpp)
target_include_directories(AsaphHostTest PRIVATE src $<TARGET_PROPERTY:AsaphChoir,INCLUDE_DIRECTORIES>)
target_link_libraries(AsaphHostTest PRIVATE AsaphChoir asaph-core)
target_compile_definitions(AsaphHostTest PRIVATE $<TARGET_PROPERTY:AsaphChoir,COMPILE_DEFINITIONS>
    ASAPH_DEMO="${CMAKE_SOURCE_DIR}/ui/src/demo.json")
add_test(NAME host COMMAND AsaphHostTest)

if(WIN32)
    add_executable(AsaphCheck WIN32 installer/check.cpp)
    set_target_properties(AsaphCheck PROPERTIES OUTPUT_NAME "Check Asaph Choir")
    target_compile_definitions(AsaphCheck PRIVATE UNICODE _UNICODE NOMINMAX)
    target_link_libraries(AsaphCheck PRIVATE shell32 ole32 version user32)
endif()
