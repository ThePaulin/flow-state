#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Synthetic host metadata, never a claim of real DAW timing validation.
struct TestPlayHead final : juce::AudioPlayHead {
    juce::Optional<PositionInfo> position;
    juce::Optional<PositionInfo> getPosition() const override { return position; }
    void set(double bpm, int numerator, int denominator, bool playing = true) {
        PositionInfo value;
        value.setBpm(bpm); value.setTimeSignature(TimeSignature{numerator,denominator});
        value.setPpqPosition(1.0); value.setPpqPositionOfLastBarStart(0.0); value.setIsPlaying(playing);
        position = value;
    }
};
