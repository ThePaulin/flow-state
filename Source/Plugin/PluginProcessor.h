#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Capture/CaptureController.h"
#include "DSP/AnalysisWorker.h"
#include "DSP/LiveMidiEngine.h"
#include "State/CompositionWorker.h"
#include "Midi/PreviewEngine.h"
#include "ExportWorker.h"
#include <condition_variable>
#include <mutex>
#include <thread>
#include <functional>

namespace voice_midi {
struct HostTimingDisplay {
    std::optional<double> bpm;
    std::optional<Meter> meter;
    bool playing{}, canSync{};
};
class PluginProcessor final : public juce::AudioProcessor {
public:
    PluginProcessor();
    ~PluginProcessor() override;
    const juce::String getName() const override { return "Voice-to-MIDI"; }
    void prepareToPlay(double, int) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    using AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlockBypassed;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.02; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Composition"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    CaptureController& capture() noexcept { return capture_; }
    void setInputChannel(int channel) noexcept { inputChannel_.store(channel == 1 ? 1 : 0); capture_.setInputChannel(channel); }
    void setMonitor(bool enabled) { monitorEnabled_->setValueNotifyingHost(enabled ? 1.0f : 0.0f); }
    bool monitorEnabled() const noexcept { return monitorEnabled_->get(); }
    // Live monitoring is intentionally opt-in after every project load.
    void setLiveMidi(bool enabled) { liveEnabled_->setValueNotifyingHost(enabled ? 1.f : 0.f); if (!enabled) live_.requestReset(); }
    bool liveMidiEnabled() const noexcept { return liveEnabled_->get(); }
    bool liveMidiOverloaded() const noexcept { return live_.overloaded(); }
    bool armCapture(CaptureConfig);
    bool readyForCapture() const;
    bool recordQueued() const noexcept { return recordRequested_.load(); }
    bool callbacksSuspended() const noexcept { return callbacksSuspended_.load(); }
    HostTimingDisplay hostTimingDisplay() const noexcept;
    void updateApplication(); // Serialized non-real-time control service; no editor required.
    void analyzePending();
    void discardPending();
    void cancelAnalysis();
    void reanalyze();
    bool analyzing() const noexcept { return worker_.busy() || compositionPending_.load(); }
    bool finalizingCapture() const noexcept { return captureFinalizing_.load(); }
    bool applicationFailed() const noexcept { return applicationFailed_.load(); }
    float analysisProgress() const noexcept { return worker_.progress(); }
    AnalysisError analysisError() const noexcept { return worker_.error(); }
    std::shared_ptr<const AnalysisResult> analysisResult() const;
    std::shared_ptr<const PreparedComposition> composition() const;
    bool changeSession(const std::function<bool(Session&)>&, bool undoable = true, bool musical = true);
    void beginEditGesture() { std::lock_guard lock(applicationMutex_); if (!gestureBaseline_) gestureBaseline_ = desired_; }
    void endEditGesture() { std::lock_guard lock(applicationMutex_); if (gestureBaseline_ && gestureBaseline_->revision != desired_.revision) history_.commit(*gestureBaseline_); gestureBaseline_.reset(); }
    bool undo();
    bool redo();
    void resetSession();
    bool audioAvailable() const noexcept { return audioAvailable_.load(); }
    bool stateRejected() const noexcept { return stateRejected_.load(); }
    bool canUndo() const noexcept { std::lock_guard lock(applicationMutex_); return !analyzing() && history_.canUndo(); }
    bool canRedo() const noexcept { std::lock_guard lock(applicationMutex_); return !analyzing() && history_.canRedo(); }
    bool previewPlaying() const noexcept { return preview_->playing(); }
    double previewPosition() const noexcept { return preview_->positionBeats(); }
    std::uint64_t previewSteals() const noexcept { return preview_->stolenVoices(); }
    PreviewIssue previewIssue() const noexcept { return preview_->issue(); }
    bool audition();
    void stopAudition() noexcept { preview_->stop(); }
    void setRhythmStrength(float value) { quantizeStrength_->setValueNotifyingHost(std::clamp(value, 0.f, 1.f)); }
    std::shared_ptr<const ExportArtifact> midiArtifact() const;
    void setExportOptions(bool type0,bool tempo,bool meter,bool key);
    MidiExportProfile exportOptions() const noexcept { std::lock_guard lock(applicationMutex_); return exportProfile_; }
    void retryExport();
    bool exportFailed() const noexcept { return exportWorker_.failed(); }
    SaveStatus saveStatus() const noexcept { return exportWorker_.saveStatus(); }
    bool saveMidi(std::shared_ptr<const ExportArtifact> artifact,juce::File destination) {
        std::lock_guard lock(applicationMutex_);
        if (!artifact || artifact->revision != desired_.revision || artifact->profileRevision != profileRevision_) return false;
        return exportWorker_.save(std::move(artifact),std::move(destination));
    }
private:
    void cancelPendingAnalysis(bool force);
    void processLiveMidi(const float*, int, bool, int inputChannel, juce::MidiBuffer&);
    LiveMidiEngine live_;
    juce::AudioParameterBool* liveEnabled_{};
    // Each buffer is owned by exactly one queue or the callback. Replenish
    // host-swapped storage on the control service, never on the audio thread.
    std::array<juce::MidiBuffer,64> midiBuffers_;
    SpscQueue<int,65> midiReady_, midiReturned_;
    bool midiPanic_{};
    int emittedPitch_{-1};
    std::optional<std::int64_t> liveHostSample_;
    std::optional<double> liveHostPpq_, liveHostBpm_;
    std::optional<bool> liveHostPlaying_;
    int livePreviousFrames_{};
    double liveRate_{};
    // Serializes all application-side command producers, including UI endpoints.
    // The audio callback never acquires this or any other mutex.
    mutable std::recursive_mutex applicationMutex_;
    CaptureController capture_;
    AnalysisWorker worker_; // Destroyed/joined before capture_ storage.
    CompositionWorker compositionWorker_;
    ExportWorker exportWorker_;
    MidiExportProfile exportProfile_;
    std::uint64_t profileRevision_{1};
    std::unique_ptr<PreviewEngine> preview_;
    mutable std::mutex resultMutex_;
    std::shared_ptr<const AnalysisResult> acceptedAnalysis_, pendingAcceptance_;
    std::uint64_t analysisRevision_{}, observedRevision_{}, analyzedTake_{}, acceptanceEpoch_{};
    Session desired_;
    SessionHistory history_;
    std::shared_ptr<const PreparedComposition> composition_;
    std::optional<Session> pendingRestore_;
    std::uint64_t compositionRevision_{1}, resetEpoch_{};
    std::uint64_t resetToken_{}, queuedTake_{};
    bool resetRequested_{};
    bool pendingMusical_{};
    std::optional<Session> gestureBaseline_;
    std::atomic<bool> audioAvailable_{}, stateRejected_{}, previewDirty_{};
    std::atomic<bool> compositionPending_{}, captureFinalizing_{}, applicationFailed_{};
    std::atomic<bool> recordRequested_{};
    std::atomic<double> hostPreviewBpm_{};
    // One coherent UI-only word; never publish separately read BPM/meter fields.
    std::atomic<std::uint64_t> hostTimingDisplay_{};
    juce::AudioParameterBool* monitorEnabled_{};
    juce::AudioParameterFloat* monitorGainDb_{};
    juce::AudioParameterFloat* previewGainDb_{};
    juce::AudioParameterFloat* quantizeStrength_{};
    std::atomic<int> inputChannel_{};
    double monitorGain_{}, smoothing_{1};
    std::atomic<std::uint64_t> nextTakeId_{1}, callbackEpoch_{};
    std::atomic<bool> callbacksSuspended_{};
    std::mutex watchdogMutex_;
    std::condition_variable watchdogWake_;
    std::jthread watchdog_;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginProcessor)
};
}
