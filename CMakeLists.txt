cmake_minimum_required(VERSION 3.22)

project(ResonatorDeck VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# No WebKit/CURL — keeps the binary light and host-sandbox friendly.
add_compile_definitions(JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0)

# --- JUCE: use a local checkout (../JUCE) if present, otherwise FetchContent ---
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../JUCE/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../JUCE" "${CMAKE_BINARY_DIR}/JUCE")
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.15
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# ============================================================================
# ResonatorDeck — VST3/AU shimmer-reverb + resonatorbank bygd på
# teip-deck-arkitektur (samme rammeverk og DSP-stil som tapedeck-vst /
# Transformators tape deck): hver deck er en sirkulær buffer med skrivehode,
# lesehode med varispeed, feedbacksløyfe med demping + teipmetning, båndpass
# stemt mot deltonen, wow/flutter/hiss, og én LFO per deck.
# ============================================================================
set(PLUGIN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PLUGIN_FORMATS AU)
else()
    list(APPEND PLUGIN_FORMATS LV2)
endif()

juce_add_plugin(ResonatorDeck
    PRODUCT_NAME "Resonator Deck"
    BUNDLE_ID    "com.ketile.resonatordeck"
    PLUGIN_CODE  "Rsn1"
    VERSION      0.1.0
    COMPANY_NAME "Ketile"
    PLUGIN_MANUFACTURER_CODE "Ktle"
    FORMATS      ${PLUGIN_FORMATS}
    LV2URI       "https://ketilepetil.github.io/resonator-deck"
    IS_SYNTH     FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

target_sources(ResonatorDeck PRIVATE
    Source/plugin/PluginProcessor.cpp
    Source/plugin/PluginEditor.cpp
    Source/plugin/PluginLookAndFeel.cpp
    Source/core/ResonatorDeck.cpp
    Source/core/Presets.cpp
)

target_include_directories(ResonatorDeck PRIVATE Source)

target_compile_definitions(ResonatorDeck PRIVATE
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)

target_link_libraries(ResonatorDeck PRIVATE
    juce::juce_audio_processors
    juce::juce_audio_devices
    juce::juce_audio_utils
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_dsp
    juce::juce_recommended_config_flags
)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(ResonatorDeck PRIVATE -Wall -Wextra)
endif()

# ============================================================================
# resonator_tests — headless tester for kjernen (ingen GUI):
#   1. enhetstester (pitchforhold, stabilitet ved høy feedback, klikkfrihet
#      ved hodemøte, NaN-sjekk)
#   2. CPU-benchmark: 8 aktive decker ved 96 kHz
#   3. hørbar test: rendrer en WAV med alle 8 presetter (impuls + akkord),
#      skrevet til build/ResonatorDeck_AudibleTest.wav
# ============================================================================
option(RESONATOR_BUILD_TESTS "Bygg headless-tester for kjernen" ON)
if(RESONATOR_BUILD_TESTS)
    add_executable(resonator_tests
        tests/resonator_tests.cpp
        Source/core/ResonatorDeck.cpp
        Source/core/Presets.cpp
    )
    target_compile_features(resonator_tests PRIVATE cxx_std_20)
    target_include_directories(resonator_tests PRIVATE Source)
    target_compile_definitions(resonator_tests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(resonator_tests PRIVATE
        juce::juce_core
        juce::juce_audio_basics
        juce::juce_audio_formats
    )
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(resonator_tests PRIVATE -Wall -Wextra -O2)
    endif()
endif()

# ============================================================================
# resonator_gui_smoke — offscreen GUI-smoke-test: lager processor + editor,
# maler editoren til et PNG og sjekker at kontrollene faktisk tegnes
# (f.eks. WET/DRY-fader i topp-raden) og at parametre når DSP-en.
# ============================================================================
option(RESONATOR_BUILD_GUI_TEST "Bygg offscreen GUI-smoke-test" ON)
if(RESONATOR_BUILD_GUI_TEST)
    add_executable(resonator_gui_smoke
        tests/gui_smoke.cpp
        Source/plugin/PluginProcessor.cpp
        Source/plugin/PluginEditor.cpp
        Source/plugin/PluginLookAndFeel.cpp
        Source/core/ResonatorDeck.cpp
        Source/core/Presets.cpp
    )
    target_compile_features(resonator_gui_smoke PRIVATE cxx_std_20)
    target_include_directories(resonator_gui_smoke PRIVATE Source)
    target_compile_definitions(resonator_gui_smoke PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(resonator_gui_smoke PRIVATE
        juce::juce_core
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_gui_basics
        juce::juce_gui_extra
        juce::juce_dsp
    )
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(resonator_gui_smoke PRIVATE -Wall -Wextra -O2)
    endif()
endif()

