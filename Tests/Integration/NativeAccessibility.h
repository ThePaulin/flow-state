#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
enum class NativeFocusReadiness { PendingActivation, Ready, DesktopLocked };
void checkNativeAccessibilityBridge(juce::AudioProcessorEditor&,bool dynamicActions,bool checkKeyboardFocus);
NativeFocusReadiness prepareNativeAccessibilityWindow(juce::AudioProcessorEditor&);
void checkNativeUncertaintyValue(juce::AudioProcessorEditor&,juce::Component& selector);
