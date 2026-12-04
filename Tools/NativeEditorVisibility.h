#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
// Measurement tool only, called on its message thread, never the audio callback.
bool nativeEditorForegroundVisible(juce::AudioProcessorEditor&,juce::String* diagnostic = nullptr);
void activateNativeEditor(juce::AudioProcessorEditor&);
