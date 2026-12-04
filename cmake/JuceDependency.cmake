include(FetchContent)
# JUCE 8.0.17-security; exact commit and archive digest, never a moving tag.
set(VOICE_MIDI_JUCE_COMMIT dabd5ad13cd869cba41046947fffc8e5ce5cd662)
set(voice_midi_juce_archive "${CMAKE_CURRENT_LIST_DIR}/../.deps/juce-dabd5ad.tar.gz")
if(EXISTS "${voice_midi_juce_archive}")
    set(voice_midi_juce_url "${voice_midi_juce_archive}")
else()
    set(voice_midi_juce_url "https://codeload.github.com/juce-framework/JUCE/tar.gz/${VOICE_MIDI_JUCE_COMMIT}")
endif()
FetchContent_Declare(JUCE
    URL "${voice_midi_juce_url}"
    URL_HASH SHA256=302949ee39f8fce798ee2bbd30445f8f31a4ecf4643463c68c54882020e16c13
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE)
FetchContent_MakeAvailable(JUCE)
include("${CMAKE_CURRENT_LIST_DIR}/JuceAuZeroFrames.cmake")
