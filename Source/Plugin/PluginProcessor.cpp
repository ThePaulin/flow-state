#include "PluginProcessor.h"
#include "../UI/PluginEditor.h"
#include <cmath>
#include <limits>

namespace voice_midi {
namespace {
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
constexpr std::uint64_t hostPlayingBit = 1ULL << 48, hostSyncBit = 1ULL << 49;
std::uint64_t displayWord(const TransportSnapshot& host) noexcept {
    std::uint64_t word{};
    // Millibpm is display precision only. Capture retains the original double.
    // Bound before conversion, including malformed/nonfinite host input.
    if (host.bpm && std::isfinite(*host.bpm) && *host.bpm >= .001 && *host.bpm <= 10000)
        word = static_cast<std::uint64_t>(std::llround(*host.bpm * 1000));
    if (host.meter && host.meter->numerator > 0 && host.meter->numerator <= 255
        && host.meter->denominator > 0 && host.meter->denominator <= 255) {
        word |= static_cast<std::uint64_t>(host.meter->numerator) << 32;
        word |= static_cast<std::uint64_t>(host.meter->denominator) << 40;
    }
    if (host.playing.value_or(false)) word |= hostPlayingBit;
    if (host.canSync()) word |= hostSyncBit;
    return word;
}
}
HostTimingDisplay PluginProcessor::hostTimingDisplay() const noexcept {
    const auto word = hostTimingDisplay_.load(std::memory_order_relaxed);
    HostTimingDisplay result;
    if (const auto bpm = word & 0xffffffffULL; bpm != 0) result.bpm = static_cast<double>(bpm) / 1000;
    if (const auto numerator = (word >> 32) & 255; numerator != 0)
        result.meter = Meter{static_cast<int>(numerator),static_cast<int>((word >> 40) & 255)};
    result.playing = (word & hostPlayingBit) != 0; result.canSync = (word & hostSyncBit) != 0;
    return result;
}
PluginProcessor::PluginProcessor()
    : AudioProcessor(BusesProperties().withInput("Voice input", juce::AudioChannelSet::stereo(), true)
                                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    preview_ = std::make_unique<PreviewEngine>();
    for (int i = 0; i < 64; ++i) { midiBuffers_[static_cast<std::size_t>(i)].ensureSize(2048); midiReady_.push(i); }
    addParameter(monitorEnabled_ = new juce::AudioParameterBool({"monitorEnabled", 1}, "Monitor", false));
    addParameter(monitorGainDb_ = new juce::AudioParameterFloat({"monitorGainDb", 1}, "Monitor gain", -60.0f, 0.0f, -6.0f));
    addParameter(previewGainDb_ = new juce::AudioParameterFloat({"previewGainDb", 1}, "Preview gain", -60.0f, 0.0f, -12.0f));
    addParameter(quantizeStrength_ = new juce::AudioParameterFloat({"quantizeStrength", 1}, "Rhythm strength", 0.0f, 1.0f, .5f));
    addParameter(liveEnabled_ = new juce::AudioParameterBool({"liveMidiEnabled", 1}, "Live MIDI", false));
    auto initial = std::make_shared<PreparedComposition>();
    initial->session = desired_; initial->rendered = render(desired_); initial->state = encodeSession(desired_); composition_ = std::move(initial);
    watchdog_ = std::jthread([this](std::stop_token stop) {
        auto lastChange = std::chrono::steady_clock::now();
        auto epoch = callbackEpoch_.load();
        while (!stop.stop_requested()) {
            try { updateApplication(); } catch (...) { applicationFailed_.store(true); }
            std::unique_lock lock(watchdogMutex_);
            watchdogWake_.wait_for(lock, std::chrono::milliseconds(33));
            lock.unlock();
            if (stop.stop_requested()) break;
            const auto current = callbackEpoch_.load();
            const auto now = std::chrono::steady_clock::now();
            if (current != epoch) { epoch = current; lastChange = now; callbacksSuspended_.store(false); }
            else if (now - lastChange > std::chrono::milliseconds(500)) {
                callbacksSuspended_.store(true);
                preview_->stop(); live_.requestReset();
                const auto state = capture_.status().state;
                if (state == CaptureState::Recording || state == CaptureState::Armed)
                    capture_.stop(CaptureIssue::CallbacksSuspended);
            }
        }
    });
}
PluginProcessor::~PluginProcessor() {
    watchdog_.request_stop(); watchdogWake_.notify_all();
    if (watchdog_.joinable()) watchdog_.join();
    worker_.cancel(); compositionWorker_.cancel(); exportWorker_.cancel(); preview_->stop();
}
std::shared_ptr<const AnalysisResult> PluginProcessor::analysisResult() const {
    std::lock_guard lock(resultMutex_); return acceptedAnalysis_;
}
bool PluginProcessor::armCapture(CaptureConfig config) {
    std::lock_guard lock(applicationMutex_);
    if (!readyForCapture()) return false;
    const auto id = nextTakeId_.fetch_add(1);
    if (!capture_.arm(config,id)) return false;
    queuedTake_ = id; recordRequested_.store(true);
    changeSession([&](Session& s) { s.capture = config; return true; },false,false);
    return true;
}
bool PluginProcessor::readyForCapture() const {
    std::lock_guard lock(applicationMutex_);
    { std::lock_guard resultLock(resultMutex_); if (pendingRestore_) return false; }
    const auto status = capture_.status();
    return !recordRequested_.load() && !resetRequested_ && !worker_.busy() && !pendingAcceptance_
        && (status.state == CaptureState::Idle || status.state == CaptureState::Ready
            || (status.state == CaptureState::Error && status.issue == CaptureIssue::UnsupportedTiming));
}
void PluginProcessor::analyzePending() {
    std::lock_guard lock(applicationMutex_);
    if (worker_.busy() || pendingAcceptance_) return;
    auto take = capture_.readPending();
    if (!take) return;
    analyzedTake_ = take.metadata().takeId;
    worker_.request(std::move(take), ++analysisRevision_);
}
void PluginProcessor::discardPending() {
    std::lock_guard lock(applicationMutex_);
    if (worker_.busy() || pendingAcceptance_) return;
    auto take = capture_.readPending();
    if (!take) return;
    const int slot = take.slot(); const auto id = take.metadata().takeId;
    analyzedTake_ = id; take.reset(); capture_.discard(slot, id);
}
void PluginProcessor::cancelAnalysis() {
    std::lock_guard lock(applicationMutex_);
    cancelPendingAnalysis(false);
}
void PluginProcessor::cancelPendingAnalysis(bool force) {
    worker_.cancel(); observedRevision_ = analysisRevision_;
    if (compositionPending_.load()) {
        compositionWorker_.cancel(); desired_ = composition()->session;
        pendingMusical_ = false; compositionPending_.store(false);
    } else if (!force && captureFinalizing_.load()) return; // Already committed.
    pendingAcceptance_.reset(); captureFinalizing_.store(false);
}
void PluginProcessor::reanalyze() {
    std::lock_guard lock(applicationMutex_);
    if (worker_.busy() || pendingAcceptance_ || !audioAvailable_.load()) return;
    auto take = capture_.readRetained();
    if (take) worker_.request(std::move(take), ++analysisRevision_);
}
void PluginProcessor::updateApplication() {
    std::lock_guard applicationLock(applicationMutex_);
    for (int n = 0, slot = 0; n < 64 && midiReturned_.pop(slot); ++n) {
        auto& buffer = midiBuffers_[static_cast<std::size_t>(slot)];
        buffer.clear(); buffer.ensureSize(2048); midiReady_.push(slot);
    }
    std::optional<Session> restore;
    { std::lock_guard lock(resultMutex_); restore = std::move(pendingRestore_); pendingRestore_.reset(); }
    if (restore) {
        setLiveMidi(false);
        cancelPendingAnalysis(true); compositionWorker_.cancel(); preview_->stop(); history_.clear(); gestureBaseline_.reset();
        { std::lock_guard resultLock(resultMutex_); acceptedAnalysis_.reset(); }
        resetRequested_ = true; ++resetToken_; resetEpoch_ = callbackEpoch_.load() - 1; audioAvailable_.store(false);
        if (restore->raw) nextTakeId_.store(std::max(nextTakeId_.load(), restore->raw->takeId + 1));
        changeSession([&](Session& s) { s = std::move(*restore); return true; }, false);
    }
    if (resetRequested_) {
        if (capture_.resetAcknowledged() == resetToken_) resetRequested_ = false;
        else if (resetEpoch_ != callbackEpoch_.load()) {
            if (capture_.reset(resetToken_)) resetEpoch_ = callbackEpoch_.load();
        }
    }
    if (recordRequested_.load() && capture_.armAcknowledged() == queuedTake_) recordRequested_.store(false);
    if (auto result = compositionWorker_.latest(); result && result->session.revision == desired_.revision) {
        bool changed = false;
        {
            std::lock_guard lock(resultMutex_);
            if (result->session.revision != composition_->session.revision) {
                composition_ = std::move(result); changed = true;
                if (compositionPending_.exchange(false)) {
                    acceptedAnalysis_ = pendingAcceptance_;
                    history_.clear(); gestureBaseline_.reset();
                    audioAvailable_.store(true); captureFinalizing_.store(true);
                    acceptanceEpoch_ = callbackEpoch_.load()-1;
                }
                if (pendingMusical_) previewDirty_.store(true);
                pendingMusical_ = false;
            }
        }
        if (changed) { retryExport(); updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true)); }
    }
    if (compositionWorker_.failed() && compositionPending_.load()) {
        cancelPendingAnalysis(false); applicationFailed_.store(true);
    }
    const double strength = quantizeStrength_->get();
    if (std::abs(strength - desired_.music.strength) > 1e-6 || monitorEnabled_->get() != desired_.monitorEnabled
        || std::abs(monitorGainDb_->get() - desired_.monitorDb) > 1e-5 || std::abs(previewGainDb_->get() - desired_.previewDb) > 1e-5) {
        changeSession([&](Session& s) {
            s.music.strength = strength; s.monitorEnabled = monitorEnabled_->get(); s.monitorDb = monitorGainDb_->get(); s.previewDb = previewGainDb_->get(); return true;
        }, false, std::abs(strength - desired_.music.strength) > 1e-6);
    }
    if (previewDirty_.load()) {
        auto current = composition();
        if (current->session.raw) {
            const double hostBpm = hostPreviewBpm_.load();
            const Tempo tempo{hostBpm > 0 ? hostBpm : current->session.capture.tempo.bpm};
            if (preview_->publish(current->rendered.clip, tempo, current->session.loop, hostBpm > 0)) previewDirty_.store(false);
        } else previewDirty_.store(false);
    }
    if (!resetRequested_ && !worker_.busy() && !pendingAcceptance_) {
        auto take = capture_.readPending();
        const bool automatic = take && take.metadata().interruption == CaptureIssue::None && take.metadata().takeId != analyzedTake_;
        take.reset();
        if (automatic) analyzePending();
    }
    if (auto result = worker_.latest(); result && result->revision > observedRevision_) {
        observedRevision_ = result->revision;
        if (result->error == AnalysisError::None) {
            pendingAcceptance_ = std::move(result);
            compositionPending_.store(true);
            auto next = sessionFromClip(pendingAcceptance_->clip);
            next.music = desired_.music; next.capture = desired_.capture; next.loop = desired_.loop;
            next.view.mode = desired_.view.mode; next.view.zoom = desired_.view.zoom;
            next.previewDb = desired_.previewDb; next.monitorDb = desired_.monitorDb; next.monitorEnabled = desired_.monitorEnabled;
            if (!changeSession([&](Session& s) { s = std::move(next); return true; },false)) {
                cancelPendingAnalysis(false); applicationFailed_.store(true);
            }
        }
    }
    if (!pendingAcceptance_ || compositionPending_.load()) return;
    auto retained = capture_.readRetained();
    if (retained && retained.metadata().takeId == pendingAcceptance_->takeId) {
        pendingAcceptance_.reset(); captureFinalizing_.store(false);
        return;
    }
    retained.reset();
    const auto epoch = callbackEpoch_.load();
    if (epoch == acceptanceEpoch_) return;
    auto pending = capture_.readPending();
    if (pending && pending.metadata().takeId == pendingAcceptance_->takeId) {
        const int slot = pending.slot(); const auto id = pending.metadata().takeId; pending.reset();
        if (capture_.accept(slot, id)) acceptanceEpoch_ = epoch;
    }
}
std::shared_ptr<const PreparedComposition> PluginProcessor::composition() const { std::lock_guard lock(resultMutex_); return composition_; }
bool PluginProcessor::changeSession(const std::function<bool(Session&)>& change, bool undoable, bool musical) {
    std::lock_guard lock(applicationMutex_);
    try {
        if (compositionPending_.load() && undoable) return false;
        auto next = desired_;
        if (!change(next) || !validateSession(next) || compositionRevision_ >= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()/4-2)) return false;
        next.revision = ++compositionRevision_;
        auto intended = next; // Prepare all allocating copies before changing desired state.
        if (undoable && !gestureBaseline_) history_.commit(desired_);
        compositionWorker_.request(std::move(next));
        desired_ = std::move(intended);
        setInputChannel(desired_.capture.inputChannel);
        monitorEnabled_->setValueNotifyingHost(desired_.monitorEnabled ? 1.f : 0.f);
        monitorGainDb_->setValueNotifyingHost(monitorGainDb_->convertTo0to1(static_cast<float>(desired_.monitorDb)));
        previewGainDb_->setValueNotifyingHost(previewGainDb_->convertTo0to1(static_cast<float>(desired_.previewDb)));
        quantizeStrength_->setValueNotifyingHost(static_cast<float>(desired_.music.strength));
        pendingMusical_ = pendingMusical_ || musical;
        if (musical) preview_->stop();
        applicationFailed_.store(false); return true;
    } catch (...) { applicationFailed_.store(true); return false; }
}

bool PluginProcessor::undo() {
    std::lock_guard lock(applicationMutex_);
    if (analyzing()) return false;
    auto next = desired_; if (!history_.undo(next)) return false;
    return changeSession([&](Session& s) { s = std::move(next); return true; }, false);
}
bool PluginProcessor::redo() {
    std::lock_guard lock(applicationMutex_);
    if (analyzing()) return false;
    auto next = desired_; if (!history_.redo(next)) return false;
    return changeSession([&](Session& s) { s = std::move(next); return true; }, false);
}
void PluginProcessor::resetSession() {
    setLiveMidi(false);
    std::lock_guard lock(applicationMutex_);
    cancelPendingAnalysis(true); compositionWorker_.cancel(); preview_->stop(); history_.clear(); gestureBaseline_.reset();
    audioAvailable_.store(false); resetRequested_ = true; ++resetToken_; resetEpoch_ = callbackEpoch_.load() - 1;
    exportWorker_.cancel();
    { std::lock_guard resultLock(resultMutex_); acceptedAnalysis_.reset(); }
    changeSession([](Session& s) { s = Session{}; return true; }, false);
}
bool PluginProcessor::audition() {
    std::lock_guard lock(applicationMutex_);
    const auto current = composition();
    if (!current->session.raw || current->rendered.clip.notes.empty() || current->session.revision != desired_.revision) return false;
    if (!previewDirty_.load() && preview_->preparedRevision() == current->session.revision) { preview_->start(); return true; }
    const double hostBpm = hostPreviewBpm_.load();
    if (!preview_->publish(current->rendered.clip, Tempo{hostBpm > 0 ? hostBpm : current->session.capture.tempo.bpm}, current->session.loop, hostBpm > 0)) return false;
    previewDirty_.store(false); preview_->start(); return true;
}
std::shared_ptr<const ExportArtifact> PluginProcessor::midiArtifact() const {
    std::lock_guard lock(applicationMutex_);
    auto artifact = exportWorker_.latest();
    return artifact && artifact->revision == desired_.revision && artifact->profileRevision == profileRevision_ ? artifact : nullptr;
}
void PluginProcessor::setExportOptions(bool type0,bool tempo,bool meter,bool key) {
    std::lock_guard lock(applicationMutex_);
    exportProfile_.type0 = type0; exportProfile_.includeTempo = tempo; exportProfile_.includeMeter = meter; exportProfile_.includeKey = key;
    ++profileRevision_; retryExport();
}
void PluginProcessor::retryExport() {
    std::lock_guard lock(applicationMutex_);
    auto current = composition();
    if (!current->session.raw) { exportWorker_.cancel(); return; }
    auto profile = exportProfile_; profile.meter = current->session.raw->meter; profile.key = current->session.music.key; profile.selection = current->session.music.exportSelection;
    exportWorker_.request(std::move(current),profile,profileRevision_);
}
void PluginProcessor::prepareToPlay(double rate, int) {
    hostTimingDisplay_.store(0, std::memory_order_relaxed); hostPreviewBpm_.store(0, std::memory_order_relaxed);
    live_.prepare(rate); liveRate_ = rate;
    liveHostSample_.reset(); liveHostPpq_.reset(); liveHostBpm_.reset(); liveHostPlaying_.reset(); livePreviousFrames_ = 0;
    capture_.prepare({rate});
    preview_->prepare({rate}); previewDirty_.store(true);
    monitorGain_ = 0;
    // 10 ms one-pole gain smoothing, independent of callback size.
    smoothing_ = std::isfinite(rate) && rate > 0 ? 1.0 - std::exp(-1.0 / (0.010 * rate)) : 1;
}
void PluginProcessor::releaseResources() {
    live_.release();
    capture_.release(); monitorGain_ = 0; preview_->stop();
    hostTimingDisplay_.store(0, std::memory_order_relaxed); hostPreviewBpm_.store(0, std::memory_order_relaxed);
}
bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    if (layouts.inputBuses.size() != 1 || layouts.outputBuses.size() != 1) return false;
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    // A host may keep a microphone input mono while negotiating stereo effect
    // output. Capture still reads only the real input channels; monitor/preview
    // already render the selected mono voice to each output.
    return (in == juce::AudioChannelSet::mono()
            && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()))
        || (in == juce::AudioChannelSet::stereo() && out == juce::AudioChannelSet::stereo());
}
void PluginProcessor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) {
    if (audio.getNumSamples() > 0) callbackEpoch_.fetch_add(1, std::memory_order_relaxed);
    juce::ScopedNoDenormals noDenormals;
    TransportSnapshot host;
    if (auto* playhead = getPlayHead()) {
        if (const auto position = playhead->getPosition()) {
            if (const auto value = position->getTimeInSamples()) host.samplePosition = *value;
            if (const auto value = position->getPpqPosition()) host.ppq = *value;
            if (const auto value = position->getBpm()) host.bpm = *value;
            if (const auto value = position->getTimeSignature()) host.meter = Meter{value->numerator, value->denominator};
            if (const auto value = position->getPpqPositionOfLastBarStart()) host.lastBarPpq = *value;
            host.playing = position->getIsPlaying();
        }
    }
    if (audio.getNumSamples() > 0) {
        bool discontinuity = liveHostPlaying_ && host.playing != liveHostPlaying_;
        if (host.playing.value_or(false)) {
            if (host.samplePosition && liveHostSample_)
                discontinuity |= std::abs((static_cast<double>(*host.samplePosition) - static_cast<double>(*liveHostSample_) - livePreviousFrames_)) > 2;
            if (host.ppq && liveHostPpq_ && liveHostBpm_ && liveRate_ > 0)
                discontinuity |= std::abs(*host.ppq - *liveHostPpq_ - livePreviousFrames_ / liveRate_ * *liveHostBpm_ / 60) > .001;
        }
        if (discontinuity) live_.requestReset();
        liveHostSample_ = host.samplePosition; liveHostPpq_ = host.ppq; liveHostBpm_ = host.bpm;
        liveHostPlaying_ = host.playing; livePreviousFrames_ = audio.getNumSamples();
    }
    const int channels = std::min(getTotalNumInputChannels(), audio.getNumChannels());
    hostPreviewBpm_.store(host.canSync() ? *host.bpm : 0, std::memory_order_relaxed);
    hostTimingDisplay_.store(displayWord(host), std::memory_order_relaxed);
    const auto* left = channels > 0 ? audio.getReadPointer(0) : nullptr;
    const auto* right = channels > 1 ? audio.getReadPointer(1) : nullptr;
    capture_.process(left, right, channels, audio.getNumSamples(), host);
    const int selected = inputChannel_.load(std::memory_order_relaxed);
    const auto* input = selected == 1 ? right : left;
    processLiveMidi(input, audio.getNumSamples(), liveEnabled_->get(), selected, midi);
    const float monitorDb = monitorGainDb_->get();
    const double target = monitorEnabled_->get() && std::isfinite(monitorDb) ? 0.5 * std::pow(10.0, std::clamp(monitorDb,-60.f,0.f) / 20.0) : 0;
    // Capture reads input before output is overwritten. Selected input is duplicated
    // with 6 dB headroom. No storage, messages, locks or ownership changes here.
    for (int frame = 0; frame < audio.getNumSamples(); ++frame) {
        monitorGain_ += smoothing_ * (target - monitorGain_);
        if (std::abs(monitorGain_) < 1e-12) monitorGain_ = 0;
        const float sample = input && std::isfinite(input[frame]) ? input[frame] : 0;
        const auto output = std::clamp(static_cast<float>(sample * monitorGain_),-1.f,1.f);
        for (int channel = 0; channel < audio.getNumChannels(); ++channel) audio.setSample(channel, frame, output);
    }
    preview_->process(audio.getNumChannels() > 0 ? audio.getWritePointer(0) : nullptr,
        audio.getNumChannels() > 1 ? audio.getWritePointer(1) : nullptr, audio.getNumSamples(), host, previewGainDb_->get());
}
void PluginProcessor::processLiveMidi(const float* input, int frames, bool enabled, int inputChannel, juce::MidiBuffer& midi) {
    midi.clear();
    std::array<LiveMidiEvent,128> events{};
    const auto count = live_.process(input, frames, enabled, inputChannel, events);
    if (frames <= 0 || (count == 0 && !midiPanic_)) return;
    int slot = 0;
    if (!midiReady_.pop(slot)) { midiPanic_ = true; live_.requestReset(); return; }
    auto& buffer = midiBuffers_[static_cast<std::size_t>(slot)];
    buffer.clear(); // Capacity >=2048, <=128 three-byte events (1152 bytes).
    if (midiPanic_) {
        if (emittedPitch_ >= 0) buffer.addEvent(juce::MidiMessage::noteOff(1, emittedPitch_), 0);
        emittedPitch_ = -1; midiPanic_ = false; live_.requestReset();
    } else {
        for (std::size_t i = 0; i < count; ++i) {
            const auto& event = events[i];
            buffer.addEvent(event.on ? juce::MidiMessage::noteOn(1, event.pitch, static_cast<juce::uint8>(event.velocity))
                                    : juce::MidiMessage::noteOff(1, event.pitch), event.offset);
            emittedPitch_ = event.on ? event.pitch : -1;
        }
    }
    midi.swapWith(buffer); // Retire host storage to the service for resizing.
    midiReturned_.push(slot);
}
void PluginProcessor::processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) {
    hostTimingDisplay_.store(0, std::memory_order_relaxed); hostPreviewBpm_.store(0, std::memory_order_relaxed);
    // Bypass is an interruption, never an alternate capture mode.
    capture_.stop();
    capture_.process(nullptr, nullptr, 0, 0, {});
    live_.requestReset(); processLiveMidi(nullptr, audio.getNumSamples(), false, inputChannel_.load(std::memory_order_relaxed), midi);
    monitorGain_ = 0; audio.clear();
    preview_->stop(); preview_->process(nullptr, nullptr, 0, {}, previewGainDb_->get());
}
juce::AudioProcessorEditor* PluginProcessor::createEditor() { return new PluginEditor(*this); }
void PluginProcessor::getStateInformation(juce::MemoryBlock& destination) {
    const auto snapshot = composition(); destination.replaceAll(snapshot->state.data(), snapshot->state.size());
}
void PluginProcessor::setStateInformation(const void* data, int size) {
    if (data == nullptr || size <= 0 || static_cast<std::size_t>(size) > maxStateBytes) { stateRejected_.store(true); return; }
    auto decoded = decodeSession({static_cast<const std::byte*>(data), static_cast<std::size_t>(size)});
    if (!decoded) { stateRejected_.store(true); return; }
    std::lock_guard lock(resultMutex_); pendingRestore_ = std::move(decoded); stateRejected_.store(false);
}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new voice_midi::PluginProcessor(); }
