cmake_minimum_required(VERSION 3.22)

project(AcoGujjio VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# Get JUCE. By default this downloads JUCE 8.0.12 via FetchContent.
# If you already have JUCE locally, comment out the FetchContent block and
# instead do:  add_subdirectory(/path/to/JUCE JUCE)
# ---------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.12
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------------------
# Plugin target
# ---------------------------------------------------------------------------
juce_add_plugin(AcoGujjio
    PLUGIN_MANUFACTURER_CODE  Gzzo          # 4 chars, one uppercase
    PLUGIN_CODE               Acgj          # 4 chars, one uppercase
    COMPANY_NAME              "Gzzio"
    BUNDLE_ID                 "com.gzzio.acogzzio"
    FORMATS                   VST3 Standalone
    PRODUCT_NAME              "AcoGzzio"
    VST3_CATEGORIES           Fx EQ
    IS_SYNTH                  FALSE
    NEEDS_MIDI_INPUT          FALSE
    NEEDS_MIDI_OUTPUT         FALSE)

# Embed the mascot image as binary data (-> BinaryData::character_jpg)
juce_add_binary_data(AcoGujjioAssets
    SOURCES Resources/character.jpg)

target_sources(AcoGujjio PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(AcoGujjio PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(AcoGujjio PRIVATE
    AcoGujjioAssets
    juce::juce_audio_utils
    juce::juce_dsp
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
