#pragma once
#include "../Plugin/PluginProcessor.h"
#include "PianoRoll.h"
#include "MidiDragButton.h"
namespace voice_midi {
class PluginEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit PluginEditor(PluginProcessor&);
    ~PluginEditor() override { stopTimer(); }
    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
private:
    void timerCallback() override;
    void record();
    void refreshControls();
    void persistCapture();
    void chooseNote(std::uint64_t);
    void editSelected(const std::function<bool(Session&,std::uint64_t)>&);
    void confirmReset();
    void saveMidi();
    PluginProcessor& owner_;
    juce::TooltipWindow tooltip_{this,700};
    juce::Label title_, status_, routing_, timing_, next_, suggestions_, handoff_;
    juce::TextButton record_{"Record"}, stop_{"Stop"}, keep_{"Keep and analyze"}, discard_{"Discard"};
    juce::TextButton reanalyze_{"Reanalyze voice"}, audition_{"Audition"}, undo_{"Undo"}, redo_{"Redo"}, reset_{"Reset"}, split_{"Split midpoint"}, delete_{"Delete note"};
    juce::TextButton save_{"Save MIDI..."};
    juce::TextButton measured_{"Measured dynamics"}, fixed_{"Velocity 100"}, normalize_{"Normalize dynamics"};
    juce::TextButton clearVoices_{"Clear mute / solo"};
    std::array<juce::ToggleButton,4> mute_, solo_;
    juce::ToggleButton below_{"Below melody"}, open_{"Open (drop-2)"};
    MidiDragButton drag_;
    juce::ToggleButton type0_{"Type 0"}, tempoMeta_{"Tempo in MIDI"}, meterMeta_{"Meter"}, keyMeta_{"Key"};
    std::unique_ptr<juce::FileChooser> chooser_;
    bool saveWhenReady_{};
    juce::String handoffMessage_;
    juce::ToggleButton liveMidi_{"Live MIDI"};
    juce::ToggleButton monitor_{"Monitor (headphones)"}, sync_{"Host next bar"}, countIn_{"Manual bar count-in"}, fit_{"Scale fit"}, keepPitch_{"Keep pitch (chromatic lock)"}, loop_{"Loop"};
    juce::ComboBox bars_, meter_, input_, key_, grid_, view_, selected_, speed_, zoom_, creative_, inversion_, exportVoices_;
    juce::Slider bpm_, strength_, pitch_, start_, duration_, velocity_, previewDb_, monitorDb_, registerLow_, registerHigh_;
    juce::Viewport rollViewport_, detailsViewport_;
    juce::Component details_;
    PianoRoll roll_;
    std::vector<std::uint64_t> noteIds_;
    std::uint64_t displayedRevision_{};
    std::uint64_t displayedTakeId_{};
    bool refreshing_{};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};
}
