cmake_minimum_required(VERSION 3.22)
project(VoiceMidiHostProbe VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(voice_midi_root "../.." ABSOLUTE BASE_DIR "${CMAKE_CURRENT_LIST_DIR}")
include("${voice_midi_root}/cmake/JuceDependency.cmake")
juce_add_gui_app(VoiceMidiHostProbe
    PRODUCT_NAME "VoiceMidi Host Probe"
    BUNDLE_ID dev.flowstate.hostprobe
    PLUGINHOST_AU ${APPLE}
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)
target_sources(VoiceMidiHostProbe PRIVATE HostMain.cpp)
target_compile_definitions(VoiceMidiHostProbe PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=$<BOOL:${APPLE}>)
target_link_libraries(VoiceMidiHostProbe PRIVATE juce::juce_audio_processors juce::juce_recommended_warning_flags)
