#include "Plugin/PluginProcessor.h"
#include "UI/PluginEditor.h"
#include "NativeEditorVisibility.h"
#include "../Tests/Unit/AllocationProbe.h"
#include "../Tests/Integration/TestPlayHead.h"
#include <chrono>
#include <iostream>
#include <numbers>
#include <stdexcept>
#if JUCE_MAC
#include <mach/mach.h>
#endif

// Explicit native-session measurement tool. No audio device, microphone, private
// recordings or product runtime dependency. Message loop stays on the main thread.
namespace {
using namespace voice_midi;
using Clock = std::chrono::steady_clock;
void require(bool value,const char* text) { if (!value) throw std::runtime_error(text); }
std::uint64_t footprint() {
#if JUCE_MAC
    task_vm_info_data_t info{}; mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    require(task_info(mach_task_self(),TASK_VM_INFO,reinterpret_cast<task_info_t>(&info),&count) == KERN_SUCCESS,"physical footprint unavailable");
    require(count >= TASK_VM_INFO_REV3_COUNT,"kernel footprint peak unavailable");
    return std::max(info.phys_footprint,static_cast<std::uint64_t>(std::max<std::int64_t>(0,info.ledger_phys_footprint_peak)));
#else
    throw std::runtime_error("This measurement tool currently implements macOS physical footprint only");
#endif
}
std::uint64_t cpuNs() {
#if defined(CLOCK_THREAD_CPUTIME_ID)
    timespec t{}; require(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t) == 0,"thread CPU timer unavailable");
    return static_cast<std::uint64_t>(t.tv_sec)*1000000000ULL+static_cast<std::uint64_t>(t.tv_nsec);
#else
    throw std::runtime_error("thread CPU timer unavailable");
#endif
}
double quantile(std::vector<double>& values,double fraction) {
    require(!values.empty(),"empty timing samples"); std::sort(values.begin(),values.end());
    return values[std::min(values.size()-1,static_cast<std::size_t>(std::ceil(fraction*static_cast<double>(values.size())))-1)];
}
Session seed(bool maximum) {
    auto s = sessionFromClip({1,1,{120},{16},{{1,{0},{16},60,100,0,1}}});
    s.loop = true; s.music.strength = 0; s.music.key = Key{0,ScaleMode::Major}; s.music.creative = CreativeMode::Triad;
    if (maximum) {
        s.edits.clear();
        for (std::size_t i = 0; i < maxSourceNotes; ++i) {
            const auto start = static_cast<double>(i)*16/maxSourceNotes;
            const auto id = static_cast<std::uint64_t>(i+1);
            s.edits.push_back({{id,{start},{start+16./maxSourceNotes},60,100,0,1},1,false}); s.view.selectedIds.push_back(id);
        }
        s.view.selectedId = 1;
    }
    return s;
}
class BenchmarkWindow final : public juce::DocumentWindow {
public:
    BenchmarkWindow() : DocumentWindow("VoiceMidi foreground benchmark",juce::Colours::black,0) { setUsingNativeTitleBar(true); }
    void closeButtonPressed() override {}
};
class EditorBenchmark final : public juce::JUCEApplication,private juce::Timer {
public:
    const juce::String getApplicationName() override { return "VoiceMidi Editor Benchmark"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    void initialise(const juce::String& arguments) override {
        try {
            baselineBytes_ = footprint();
            auto args = juce::StringArray::fromTokens(arguments,true);
            require(args.size() >= 1 && (args[0] == "--callbacks" || args[0] == "--memory"),"Usage: VoiceMidiEditorBenchmark --callbacks [seconds] [--foreground] | --memory [--foreground]");
            memory_ = args[0] == "--memory";
            foregroundRequired_ = args.contains("--foreground");
            duration_ = args.size() > 1 && !args[1].startsWith("--") ? args[1].getDoubleValue() : 600;
            require(duration_ >= 1 && duration_ <= 3600,"duration must be 1..3600 seconds");
            processor_ = std::make_unique<PluginProcessor>(); processor_->prepareToPlay(memory_ ? 96000 : 48000,128);
            processor_->setPlayHead(&playhead_);
            const auto bytes = encodeSession(seed(memory_)); processor_->setStateInformation(bytes.data(),static_cast<int>(bytes.size()));
            editor_ = std::make_unique<PluginEditor>(*processor_);
            if (foregroundRequired_) {
                window_ = std::make_unique<BenchmarkWindow>(); window_->setContentNonOwned(editor_.get(),false);
                window_->centreWithSize(1000,680); window_->setVisible(true);
            } else { editor_->addToDesktop(0); editor_->centreWithSize(1000,680); editor_->setVisible(true); }
            preparedBytes_ = footprint();
            peak_.store(footprint()); deadline_ = Clock::now()+std::chrono::seconds(foregroundRequired_ ? 180 : 15);
            // Initial worker drains state-reset acknowledgement before measurement.
            worker_ = std::jthread([this](std::stop_token stop) {
                try { run(stop); } catch (const std::exception& e) { error_ = e.what(); }
                done_.store(true,std::memory_order_release);
            });
            startTimerHz(30);
        } catch (const std::exception& e) { finish(e.what()); }
    }
    void shutdown() override {
        stopTimer(); worker_.request_stop(); if (worker_.joinable()) worker_.join();
        window_.reset(); editor_.reset(); if (processor_) { processor_->setPlayHead(nullptr); processor_->releaseResources(); } processor_.reset();
    }
private:
    void sampleMemory() {
        const auto value = footprint(); auto old = peak_.load();
        while (old < value && !peak_.compare_exchange_weak(old,value)) {}
    }
    void finish(const char* error) { std::cerr << error << '\n'; setApplicationReturnValue(1); stopTimer(); quit(); }
    void timerCallback() override {
        try {
            ++uiTicks_; sampleMemory();
            if (foregroundRequired_) {
                const bool visible = nativeEditorForegroundVisible(*editor_);
                if (!ready_.load()) {
                    if (Clock::now() >= deadline_) {
                        juce::String detail; nativeEditorForegroundVisible(*editor_,&detail);
                        throw std::runtime_error("foreground startup unavailable: "+detail.toStdString());
                    }
                    if (!visible) { activateNativeEditor(*editor_); return; }
                } else {
                    ++foregroundSamples_;
                    if (!visible) {
                        juce::String detail; nativeEditorForegroundVisible(*editor_,&detail);
                        throw std::runtime_error("foreground lost after "+std::to_string(foregroundSamples_)+" samples: "+detail.toStdString()+"; run invalidated");
                    }
                }
            }
            if (const auto result = processor_->analysisResult(); result && result->takeId != observedTake_) {
                observedTake_ = result->takeId; ++completedCaptures_;
            }
            if (done_.load(std::memory_order_acquire)) {
                worker_.join(); if (!error_.empty()) { finish(error_.c_str()); return; }
                require(editor_->isShowing() && editor_->getPeer(),"native editor must remain visible");
                std::cout << "{\"mode\":\"editor_" << (memory_ ? "memory" : "callbacks") << "\",\"sample_rate\":" << (memory_ ? 96000 : 48000)
                    << ",\"block_frames\":128,\"editor_ui_ticks\":" << uiTicks_ << ",\"native_editor_visible\":true,\"audio_device_opened\":false,\"kernel_footprint_peak\":true,\"peak_process_bytes\":" << peak_.load()
                    << ",\"peak_mib\":" << static_cast<double>(peak_.load())/(1024*1024) << ",\"allocations\":" << allocations_ << ",\"deallocations\":" << frees_
                    << ",\"callbacks\":" << callbacks_ << ",\"elapsed_seconds\":" << elapsed_ << ",\"completed_captures\":" << completedCaptures_;
                std::cout << ",\"baseline_process_bytes\":" << baselineBytes_ << ",\"prepared_process_bytes\":" << preparedBytes_ << ",\"history_process_bytes\":" << historyBytes_;
                std::cout << ",\"foreground_required\":" << (foregroundRequired_ ? "true" : "false") << ",\"foreground_samples\":" << foregroundSamples_
                    << ",\"foreground_validated\":" << (foregroundRequired_ && foregroundSamples_ > 0 ? "true" : "false");
                if (memory_) std::cout << ",\"capture_frames\":9216000,\"prior_edit_notes\":4096,\"prior_selected_notes\":4096,\"prior_undo_commands\":64,\"within_192_mib\":" << (peak_.load() <= 192ULL*1024*1024 ? "true" : "false");
                else std::cout << ",\"settings_changes\":" << settingsChanges_ << ",\"capture_requests\":" << captureRequests_ << ",\"capture_arms_accepted\":" << captureArms_
                    << ",\"preview_observed\":" << (previewObserved_ ? "true" : "false") << ",\"preview_audio_nonzero\":" << (previewHeard_ ? "true" : "false")
                    << ",\"wall_p999_seconds\":" << quantile(wall_,.999) << ",\"cpu_p999_seconds\":" << quantile(cpu_,.999) << ",\"deadline_seconds\":" << 128./48000;
                std::cout << "}\n";
                require(allocations_ == 0 && frees_ == 0,"callback allocated or freed memory");
                require(completedCaptures_ > 0,"a capture must complete through analysis");
                if (memory_) require(peak_.load() <= 192ULL*1024*1024,"active-editor footprint exceeds target");
                else { require(settingsChanges_ > 0 && previewObserved_ && previewHeard_,"settings and preview PCM must be exercised"); require(quantile(cpu_,.999) < .25*128/48000,"callback CPU target exceeded"); }
                stopTimer(); quit(); return;
            }
            if (!ready_.load()) {
                require(Clock::now() < deadline_,"initial state publication timed out");
                if (!processor_->composition()->session.raw || !processor_->readyForCapture()) return;
                if (memory_) {
                    require(processor_->composition()->session.edits.size() == maxSourceNotes && processor_->composition()->session.view.selection().size() == maxSourceNotes,"maximum fixture not loaded");
                    for (int i = 0; i < 64; ++i) require(processor_->changeSession([i](Session& s) { s.edits[0].note.velocity = 40+i; return true; }),"undo history preparation");
                    historyBytes_ = footprint();
                    CaptureConfig config; config.bars = 16; config.tempo = {40}; require(processor_->armCapture(config),"maximum capture arm");
                }
                ready_.store(true); return;
            }
            if (!memory_) {
                if (uiTicks_%30 == 0) { if (processor_->changeSession([this](Session& s) { s.music.strength = (uiTicks_/30)%2 ? .25 : .75; return true; })) ++settingsChanges_; }
                if (uiTicks_%300 == 0 || !captureRequested_) {
                    ++captureRequests_; const bool accepted = processor_->armCapture({});
                    if (accepted) ++captureArms_; captureRequested_ = accepted || captureRequested_;
                }
                if (!processor_->previewPlaying()) processor_->audition();
                previewObserved_ = previewObserved_ || processor_->previewPlaying();
            }
        } catch (const std::exception& e) { finish(e.what()); }
    }
    void run(std::stop_token stop) {
        const double rate = memory_ ? 96000 : 48000;
        juce::AudioBuffer<float> audio(2,128); juce::MidiBuffer midi;
        std::int64_t sample{};
        const auto block = [&](bool measured) {
            for (int i = 0; i < 128; ++i) {
                const auto value = static_cast<float>(.3*std::sin(2*std::numbers::pi*220*static_cast<double>(sample+i)/rate));
                audio.setSample(0,i,value); audio.setSample(1,i,value);
            }
            playhead_.set(120,4,4); const double ppq = static_cast<double>(sample)*2/rate;
            playhead_.position->setPpqPosition(ppq); playhead_.position->setPpqPositionOfLastBarStart(std::floor(ppq/4)*4);
            const auto begin = Clock::now(); const auto startCpu = cpuNs();
            { allocation_probe::Guard guard; processor_->processBlock(audio,midi); if (measured) { allocations_ += allocation_probe::allocations; frees_ += allocation_probe::deallocations; } }
            const auto endCpu = cpuNs();
            if (!memory_ && audio.getMagnitude(0,128) > 1e-5f) previewHeard_ = true;
            if (measured) { ++callbacks_; if (!memory_) { wall_.push_back(std::chrono::duration<double>(Clock::now()-begin).count()); cpu_.push_back(static_cast<double>(endCpu-startCpu)/1e9); } }
            sample += 128;
        };
        while (!ready_.load() && !stop.stop_requested()) { block(false); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
        if (stop.stop_requested()) return;
        if (!memory_) { const auto capacity = static_cast<std::size_t>(duration_*rate/128)+100; wall_.reserve(capacity); cpu_.reserve(capacity); }
        const auto begin = Clock::now(); auto next = begin;
        do {
            if (stop.stop_requested()) return;
            block(true);
            if (callbacks_%128 == 0) sampleMemory();
            if (memory_) {
                if (processor_->audioAvailable() && !processor_->analyzing() && !processor_->finalizingCapture()) break;
                require(Clock::now()-begin < std::chrono::seconds(60),"maximum take analysis timeout");
                if (processor_->capture().status().capturedFrames >= 9216000) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            } else {
                next += std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(128/rate)); std::this_thread::sleep_until(next);
            }
        } while (memory_ || std::chrono::duration<double>(Clock::now()-begin).count() < duration_);
        elapsed_ = std::chrono::duration<double>(Clock::now()-begin).count(); sampleMemory();
        const auto result = processor_->analysisResult();
        require(result && result->takeId > 1,"capture analysis must complete");
        if (memory_) { const auto take = processor_->capture().readRetained(); require(take && take.metadata().frames.value == 9216000,"maximum take sample count"); }
    }
    std::unique_ptr<PluginProcessor> processor_; std::unique_ptr<BenchmarkWindow> window_; std::unique_ptr<PluginEditor> editor_; TestPlayHead playhead_;
    std::jthread worker_; std::atomic<bool> ready_{},done_{}; std::atomic<std::uint64_t> peak_{};
    std::string error_; Clock::time_point deadline_; bool memory_{},captureRequested_{},previewObserved_{},previewHeard_{},foregroundRequired_{};
    double duration_{600},elapsed_{}; std::uint64_t callbacks_{},allocations_{},frees_{},uiTicks_{},settingsChanges_{},completedCaptures_{};
    std::uint64_t baselineBytes_{},preparedBytes_{},historyBytes_{};
    std::uint64_t observedTake_{},captureRequests_{},captureArms_{};
    std::uint64_t foregroundSamples_{};
    std::vector<double> wall_,cpu_;
};
}
START_JUCE_APPLICATION(EditorBenchmark)
