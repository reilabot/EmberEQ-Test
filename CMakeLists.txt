cmake_minimum_required(VERSION 3.22)
project(EmberEQ VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(EMBER_CROSS_BUILD "Build JUCE modules directly for Linux-to-Windows MinGW builds" OFF)
option(EMBER_BUILD_TESTS "Build Ember EQ tests" OFF)
set(JUCE_SOURCE_DIR "" CACHE PATH "Optional path to JUCE 7.0.12")
if(NOT JUCE_SOURCE_DIR)
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 4f43011b96eb0636104cb3e433894cda98243626
        GIT_SHALLOW FALSE
        SOURCE_SUBDIR ember-populate-only)
    FetchContent_MakeAvailable(juce)
    set(JUCE_SOURCE_DIR "${juce_SOURCE_DIR}")
endif()

if(EMBER_CROSS_BUILD)
    if(NOT MINGW)
        message(FATAL_ERROR "EMBER_CROSS_BUILD requires the MinGW toolchain")
    endif()
    include(cmake/EmberCrossBuild.cmake)
    set(ember_vst3_target EmberEQ)
else()
    add_subdirectory("${JUCE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
    juce_add_plugin(EmberEQ
        COMPANY_NAME "Independent Audio"
        BUNDLE_ID "audio.independent.ember-eq"
        PLUGIN_MANUFACTURER_CODE InAu
        PLUGIN_CODE Embr
        FORMATS VST3
        PRODUCT_NAME "Ember EQ"
        DESCRIPTION "Saturation and parametric equalizer"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        VST3_CATEGORIES Fx EQ Distortion
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(EmberEQ PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_link_libraries(EmberEQ PRIVATE juce::juce_audio_processors juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    target_compile_definitions(EmberEQ PUBLIC
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    set(ember_vst3_target EmberEQ_VST3)
    if(EMBER_BUILD_TESTS)
        add_executable(EmberProcessorTests Tests/ProcessorTests.cpp)
        target_link_libraries(EmberProcessorTests PRIVATE EmberEQ)
        target_include_directories(EmberProcessorTests PRIVATE
            Source "$<TARGET_PROPERTY:EmberEQ,INCLUDE_DIRECTORIES>")
        target_compile_definitions(EmberProcessorTests PRIVATE
            "$<TARGET_PROPERTY:EmberEQ,COMPILE_DEFINITIONS>")
    endif()
endif()

if(EMBER_BUILD_TESTS)
    enable_testing()
    add_executable(EmberDSPTests Tests/DSPTests.cpp)
    add_test(NAME EmberDSP COMMAND EmberDSPTests)
    add_test(NAME EmberProcessor COMMAND EmberProcessorTests)

    if(WIN32)
        set(ember_vst3_sdk "${JUCE_SOURCE_DIR}/modules/juce_audio_processors/format_types/VST3_SDK")
        add_executable(EmberVST3Smoke
            Tests/VST3Smoke.cpp
            "${ember_vst3_sdk}/pluginterfaces/base/coreiids.cpp"
            "${ember_vst3_sdk}/pluginterfaces/base/funknown.cpp"
            "${ember_vst3_sdk}/public.sdk/source/vst/vstinitiids.cpp")
        target_include_directories(EmberVST3Smoke PRIVATE "${ember_vst3_sdk}")
        target_link_libraries(EmberVST3Smoke PRIVATE ole32)
        add_dependencies(EmberVST3Smoke ${ember_vst3_target})
        add_test(NAME EmberVST3 COMMAND EmberVST3Smoke "$<TARGET_FILE:${ember_vst3_target}>")
    endif()
endif()
