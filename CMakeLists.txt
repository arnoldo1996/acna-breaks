cmake_minimum_required(VERSION 3.22)

project(ACNABreaks VERSION 0.7.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if (MSVC)
    add_compile_options(/utf-8)
endif()

# ---------------------------------------------------------------------------
# JUCE
#   Preferred: configure with -DJUCE_DIR="C:/path/to/JUCE"
#   Fallback : CMake downloads the pinned JUCE tag with FetchContent.
# ---------------------------------------------------------------------------
set(ACNABREAKS_JUCE_TAG "8.0.6" CACHE STRING "JUCE git tag used by FetchContent")

if (DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(STATUS "ACNA BREAKS: using local JUCE at ${JUCE_DIR}")
    add_subdirectory("${JUCE_DIR}" JUCE)
elseif (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    message(STATUS "ACNA BREAKS: using bundled JUCE checkout")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    message(STATUS "ACNA BREAKS: fetching JUCE ${ACNABREAKS_JUCE_TAG} (set -DJUCE_DIR to use a local copy)")
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${ACNABREAKS_JUCE_TAG}
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

option(ACNABREAKS_COPY_PLUGIN_AFTER_BUILD "Copy the VST3 bundle into the system VST3 folder after building" OFF)

juce_add_plugin(ACNABreaks
    VERSION 0.7.1
    COMPANY_NAME "ACNA Audio"
    BUNDLE_ID "audio.acna.breaks"
    PLUGIN_MANUFACTURER_CODE Acna
    PLUGIN_CODE AcBr
    PRODUCT_NAME "ACNA BREAKS"
    PLUGIN_CATEGORY "Instrument"
    VST3_CATEGORIES "Instrument"
    DESCRIPTION "Jungle break sampler, tracker, tape machine, mutation lab and performance station."
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD ${ACNABREAKS_COPY_PLUGIN_AFTER_BUILD}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/acna-icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/acna-icon.png"
    )

juce_generate_juce_header(ACNABreaks)

target_sources(ACNABreaks PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/Parameters.cpp
    Source/Parameters.h
    Source/dsp/BreakSample.cpp
    Source/dsp/BreakSample.h
    Source/dsp/PerformanceFx.cpp
    Source/dsp/PerformanceFx.h
    Source/dsp/SamplerEngine.cpp
    Source/dsp/SamplerEngine.h
    Source/dsp/SongModel.h
    Source/dsp/SpectralEngine.cpp
    Source/dsp/SpectralEngine.h
    Source/dsp/SubBass.cpp
    Source/dsp/SubBass.h
    Source/dsp/TapeEngine.cpp
    Source/dsp/TapeEngine.h
    Source/dsp/TrackerModel.cpp
    Source/dsp/TrackerModel.h
    Source/dsp/VintageSampler.h
    Source/ui/LookAndFeel.cpp
    Source/ui/LookAndFeel.h
    Source/ui/Theme.h
    Source/ui/WaveformLab.cpp
    Source/ui/WaveformLab.h
    Source/ui/TrackerGrid.cpp
    Source/ui/TrackerGrid.h)

target_include_directories(ACNABreaks PRIVATE Source)

target_compile_definitions(ACNABreaks PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_MODAL_LOOPS_PERMITTED=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1)

target_link_libraries(ACNABreaks
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Headless smoke test and editor preview
# ---------------------------------------------------------------------------
option(ACNABREAKS_BUILD_TESTS "Build the ACNA BREAKS headless smoke test" ON)

if (ACNABREAKS_BUILD_TESTS)
    juce_add_console_app(ACNABREAKS_SmokeTest PRODUCT_NAME "ACNA BREAKS Smoke Test")
    target_sources(ACNABREAKS_SmokeTest PRIVATE Tests/SmokeTest.cpp)
    target_include_directories(ACNABREAKS_SmokeTest PRIVATE
        Source
        "${CMAKE_CURRENT_BINARY_DIR}/ACNABreaks_artefacts/JuceLibraryCode")
    target_compile_definitions(ACNABREAKS_SmokeTest PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=0)
    target_link_libraries(ACNABREAKS_SmokeTest
        PRIVATE ACNABreaks juce::juce_audio_utils juce::juce_audio_processors juce::juce_audio_formats juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

    juce_add_console_app(ACNABREAKS_EDITOR_PREVIEW PRODUCT_NAME "ACNA BREAKS Editor Preview")
    target_sources(ACNABREAKS_EDITOR_PREVIEW PRIVATE Tests/EditorPreview.cpp)
    target_include_directories(ACNABREAKS_EDITOR_PREVIEW PRIVATE
        Source
        "${CMAKE_CURRENT_BINARY_DIR}/ACNABreaks_artefacts/JuceLibraryCode")
    target_compile_definitions(ACNABREAKS_EDITOR_PREVIEW PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=0)
    target_link_libraries(ACNABREAKS_EDITOR_PREVIEW
        PRIVATE ACNABreaks juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_extra
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

# ---------------------------------------------------------------------------
# Explicit system VST3 install
# ---------------------------------------------------------------------------
if (APPLE)
    set(ACNABREAKS_SYSTEM_VST3_DIR "$ENV{HOME}/Library/Audio/Plug-Ins/VST3")
elseif (WIN32)
    if (CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(ACNABREAKS_SYSTEM_VST3_DIR "$ENV{CommonProgramW6432}/VST3")
    else()
        set(ACNABREAKS_SYSTEM_VST3_DIR "$ENV{CommonProgramFiles(x86)}/VST3")
    endif()
else()
    set(ACNABREAKS_SYSTEM_VST3_DIR "$ENV{HOME}/.vst3")
endif()

if (TARGET ACNABreaks_VST3)
    add_custom_target(install_vst3
        COMMAND ${CMAKE_COMMAND} -E make_directory "${ACNABREAKS_SYSTEM_VST3_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "$<TARGET_GENEX_EVAL:ACNABreaks_VST3,$<TARGET_PROPERTY:ACNABreaks_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>"
                "${ACNABREAKS_SYSTEM_VST3_DIR}/ACNA BREAKS.vst3"
        DEPENDS ACNABreaks_VST3
        COMMENT "Installing ACNA BREAKS.vst3 to ${ACNABREAKS_SYSTEM_VST3_DIR}"
        VERBATIM)
endif()
