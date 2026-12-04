#pragma once
#include "Plugin/ExportWorker.h"
#include <juce_gui_basics/juce_gui_basics.h>
namespace voice_midi {
class MidiDragButton final : public juce::TextButton {
public:
    MidiDragButton() : TextButton("Drag MIDI") {
        setTitle("Drag MIDI to your DAW"); setDescription("Drag a completed MIDI file to an instrument track. Keyboard users can use Save MIDI instead.");
    }
    std::function<std::shared_ptr<const ExportArtifact>()> artifact;
    std::function<void(bool)> started;
    void mouseDown(const juce::MouseEvent& event) override { dragging_ = false; TextButton::mouseDown(event); }
    void mouseDrag(const juce::MouseEvent& event) override {
        TextButton::mouseDrag(event);
        if (dragging_ || event.getDistanceFromDragStart() < 5 || !artifact) return;
        auto file = artifact(); if (!file) return;
        file->retained.store(true); // Native completion is not the end of host reads.
        dragging_ = juce::DragAndDropContainer::performExternalDragDropOfFiles({file->file.getFullPathName()},false,this);
        if (started) started(dragging_);
    }
private:
    bool dragging_{};
};
}
