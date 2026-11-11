# JUCE's official native build path lives in the root CMakeLists.txt. This
# equivalent module build avoids executing Windows helper binaries when cross compiling.
set(ember_modules
    juce_core juce_events juce_data_structures juce_graphics juce_gui_basics
    juce_gui_extra juce_audio_basics juce_audio_processors juce_audio_formats juce_dsp)
add_library(EmberShared STATIC Source/PluginProcessor.cpp Source/PluginEditor.cpp)
add_library(EmberEQ MODULE
    "${JUCE_SOURCE_DIR}/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp")
target_link_libraries(EmberEQ PRIVATE EmberShared)
foreach(module IN LISTS ember_modules)
    target_sources(EmberShared PRIVATE "${JUCE_SOURCE_DIR}/modules/${module}/${module}.cpp")
    target_compile_definitions(EmberShared PUBLIC "JUCE_MODULE_AVAILABLE_${module}=1")
endforeach()
target_include_directories(EmberShared PUBLIC "${JUCE_SOURCE_DIR}/modules" "${CMAKE_CURRENT_SOURCE_DIR}/Source"
    "${JUCE_SOURCE_DIR}/modules/juce_audio_processors/format_types/VST3_SDK")
target_compile_definitions(EmberShared PUBLIC
    JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 JUCE_STANDALONE_APPLICATION=0
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_WINDOWS_MEDIA_FORMAT=0 JUCE_USE_FLAC=0 JUCE_USE_OGGVORBIS=0
    JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0
    JUCE_MODAL_LOOPS_PERMITTED=0 JUCE_STRICT_REFCOUNTEDPOINTER=1
    JucePlugin_Build_VST3=1 JucePlugin_Build_VST=0 JucePlugin_Build_AU=0
    JucePlugin_Build_AUv3=0 JucePlugin_Build_AAX=0 JucePlugin_Build_Standalone=0
    JucePlugin_Build_LV2=0 JucePlugin_Build_Unity=0
    JucePlugin_IsSynth=0 JucePlugin_IsMidiEffect=0 JucePlugin_WantsMidiInput=0
    JucePlugin_ProducesMidiOutput=0 JucePlugin_EditorRequiresKeyboardFocus=0
    JucePlugin_Enable_ARA=0 JucePlugin_VSTNumMidiInputs=0 JucePlugin_VSTNumMidiOutputs=0
    JucePlugin_VSTUniqueID=0x456d6272
    JucePlugin_ManufacturerCode=0x496e4175 JucePlugin_PluginCode=0x456d6272
    JucePlugin_Manufacturer="Independent\ Audio" JucePlugin_ManufacturerWebsite=""
    JucePlugin_ManufacturerEmail="" JucePlugin_Name="Ember\ EQ"
    JucePlugin_Desc="Saturation\ and\ parametric\ equalizer"
    JucePlugin_Version=1.0.0 JucePlugin_VersionString="1.0.0" JucePlugin_VersionCode=0x10000
    JucePlugin_Vst3Category="Fx|EQ|Distortion")
target_compile_options(EmberShared PUBLIC -O2 -Wno-multichar -Wa,-mbig-obj)
target_link_options(EmberShared PUBLIC -static-libgcc -static-libstdc++ -static -Wl,--exclude-all-symbols)
target_link_libraries(EmberShared PUBLIC uuid wsock32 wininet version ole32 ws2_32 oleaut32
    imm32 comdlg32 shlwapi rpcrt4 winmm dxgi dwrite d2d1 gdi32 user32 comctl32 shell32)
set(ember_bundle "${CMAKE_BINARY_DIR}/EmberEQ_artefacts/Release/VST3/Ember EQ.vst3")
set_target_properties(EmberEQ PROPERTIES PREFIX "" SUFFIX ".vst3" OUTPUT_NAME "Ember EQ"
    LIBRARY_OUTPUT_DIRECTORY "${ember_bundle}/Contents/x86_64-win"
    RUNTIME_OUTPUT_DIRECTORY "${ember_bundle}/Contents/x86_64-win")
if(EMBER_BUILD_TESTS)
    add_executable(EmberProcessorTests Tests/ProcessorTests.cpp)
    target_link_libraries(EmberProcessorTests PRIVATE EmberShared)
endif()
