cmake_minimum_required(VERSION 3.22)
project(Chunky VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.8
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Chunky
    COMPANY_NAME "Chunky"
    PLUGIN_MANUFACTURER_CODE Chnk
    PLUGIN_CODE Chk1
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "Chunky"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Chunky records audio from your input into the sampler."
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Chunky PRIVATE
    Source/dsp/Sampler.h
    Source/dsp/Recorder.h
    Source/dsp/Effects.h
    Source/dsp/Looper.h
    Source/dsp/SlotSettings.h
    Source/state/SlotStore.h
    Source/engine/ParameterIDs.h
    Source/engine/MidiLearn.h
    Source/engine/MidiLearn.cpp
    Source/engine/PluginProcessor.h
    Source/engine/PluginProcessor.cpp
    Source/ui/MappableKnob.h
    Source/ui/KeyPad.h
    Source/ui/SlotStrip.h
    Source/ui/Encoder.h
    Source/ui/PluginEditor.h
    Source/ui/PluginEditor.cpp)

target_compile_definitions(Chunky PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(Chunky
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Plain C++ unit tests for the MIDI-learn map (no JUCE audio device needed)
enable_testing()
juce_add_console_app(ChunkyTests PRODUCT_NAME "ChunkyTests")
target_sources(ChunkyTests PRIVATE tests/MidiLearnTests.cpp Source/engine/MidiLearn.cpp)
target_include_directories(ChunkyTests PRIVATE Source)
target_link_libraries(ChunkyTests PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
add_test(NAME MidiLearn COMMAND ChunkyTests)

juce_add_console_app(ChunkySamplerTests PRODUCT_NAME "ChunkySamplerTests")
target_sources(ChunkySamplerTests PRIVATE tests/SamplerTests.cpp)
target_include_directories(ChunkySamplerTests PRIVATE Source)
target_link_libraries(ChunkySamplerTests PRIVATE juce::juce_core juce::juce_recommended_config_flags)
add_test(NAME Sampler COMMAND ChunkySamplerTests)
