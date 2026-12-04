#include "Plugin/PluginProcessor.h"
#include "../Tests/Unit/AllocationProbe.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <time.h>
#if defined(__APPLE__)
#include <mach/mach.h>
#include <sys/resource.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif
using namespace voice_midi;
namespace {
using Clock = std::chrono::steady_clock;
void require(bool value,const char* message) { if (!value) throw std::runtime_error(message); }
double seconds(Clock::time_point begin) { return std::chrono::duration<double>(Clock::now()-begin).count(); }
std::uint64_t memoryBytes() {
#if defined(__APPLE__)
    task_vm_info_data_t info{}; mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(),TASK_VM_INFO,reinterpret_cast<task_info_t>(&info),&count) == KERN_SUCCESS) return info.phys_footprint;
    rusage usage{}; getrusage(RUSAGE_SELF,&usage); return static_cast<std::uint64_t>(usage.ru_maxrss);
#elif defined(_WIN32)
    PROCESS_MEMORY_COUNTERS_EX info{};
    if (GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&info),sizeof(info))) return info.PeakWorkingSetSize;
    return 0;
#else
    rusage usage{}; getrusage(RUSAGE_SELF,&usage); return static_cast<std::uint64_t>(usage.ru_maxrss)*1024;
#endif
}
std::uint64_t cpuNs() {
#if defined(CLOCK_THREAD_CPUTIME_ID)
    timespec time{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID,&time) == 0) return static_cast<std::uint64_t>(time.tv_sec)*1000000000ULL+static_cast<std::uint64_t>(time.tv_nsec);
#endif
    return 0;
}
double quantile(std::vector<double> values,double fraction) {
    require(!values.empty(),"empty measurement set"); std::sort(values.begin(),values.end());
    if (fraction == .5 && values.size()%2 == 0) return (values[values.size()/2-1]+values[values.size()/2])/2;
    return values[std::min(values.size()-1,static_cast<std::size_t>(std::ceil(fraction*static_cast<double>(values.size())))-1)];
}
std::vector<float> phrase(double rate) {
    std::vector<float> audio(static_cast<std::size_t>(rate*8));
    for (std::size_t i = 0; i < audio.size(); ++i) {
        const double time = static_cast<double>(i)/rate; const int note = static_cast<int>(time);
        if (note < 1 || note > 6 || time-note > .7) continue;
        const double phase = 2*std::numbers::pi*220*std::pow(2.,(note-1)/12.)*time;
        audio[i] = static_cast<float>(.3*std::sin(phase)+.1*std::sin(2*phase));
    }
    return audio;
}
void analysisBenchmark() {
    auto audio = phrase(48000);
    CaptureMetadata metadata; metadata.takeId = 1; metadata.rate = {48000}; metadata.frames = {static_cast<std::int64_t>(audio.size())};
    require(analyze(audio,metadata,1).error == AnalysisError::None,"analysis warm-up");
    std::vector<double> durations;
    std::size_t matched = 0,predicted = 0;
    for (int run = 0; run < 20; ++run) {
        const auto start = Clock::now(); const auto result = analyze(audio,metadata,1); durations.push_back(seconds(start));
        require(result.error == AnalysisError::None,"analysis run failed");
        predicted += result.notes.size();
        for (int note = 0; note < 6; ++note)
            for (const auto& n : result.notes) if (n.pitch == 57+note && std::abs(n.start.value-(note+1)) <= .05) { ++matched; break; }
    }
    std::vector<float> longest(96*96000);
    for (std::size_t i = 0; i < longest.size(); ++i) longest[i] = static_cast<float>(.3*std::sin(2*std::numbers::pi*220*static_cast<double>(i)/96000));
    metadata.rate = {96000}; metadata.frames = {static_cast<std::int64_t>(longest.size())}; metadata.config.bars = 16; metadata.config.tempo = {40};
    std::atomic<float> progress{}; std::stop_source cancellation; AnalysisResult cancelled;
    std::thread job([&] { cancelled = analyze(longest,metadata,2,{},cancellation.get_token(),&progress); });
    const auto deadline = Clock::now()+std::chrono::seconds(20);
    while (progress.load() < .02f && Clock::now() < deadline) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    const float cancelledAt = progress.load(); const auto start = Clock::now(); cancellation.request_stop(); job.join(); const double latency = seconds(start);
    const double precision = static_cast<double>(matched)/static_cast<double>(std::max<std::size_t>(1,predicted));
    const double recall = static_cast<double>(matched)/120;
    const double f1 = precision+recall > 0 ? 2*precision*recall/(precision+recall) : 0;
    std::cout << "{\"mode\":\"analysis\",\"runs\":20,\"median_seconds\":" << quantile(durations,.5) << ",\"p95_seconds\":" << quantile(durations,.95)
        << ",\"synthetic_note_precision\":" << precision << ",\"synthetic_note_recall\":" << recall << ",\"synthetic_note_f1\":" << f1
        << ",\"cancel_progress\":" << cancelledAt << ",\"cancel_seconds\":" << latency << ",\"cancelled\":" << (cancelled.error == AnalysisError::Cancelled ? "true" : "false") << "}\n";
    require(cancelled.error == AnalysisError::Cancelled && cancelledAt >= .02f,"cancellation exercised during pitch analysis");
}
Session previewSeed(bool maximumEdits = false) {
    Clip raw{1,1,{120},{16},{{1,{0},{16},60,100,0,1}}};
    auto state = sessionFromClip(std::move(raw)); state.loop = true; state.music.strength = 0; state.music.key = Key{0,ScaleMode::Major}; state.music.creative = CreativeMode::Triad;
    if (maximumEdits) {
        state.edits.clear();
        for (std::size_t i = 0; i < maxSourceNotes; ++i) {
            const double start = static_cast<double>(i)*16/maxSourceNotes;
            state.edits.push_back({{static_cast<std::uint64_t>(i+1),{start},{start+16./maxSourceNotes},60,100,0,1},1,false});
        }
    }
    return state;
}
void fill(juce::AudioBuffer<float>& audio,double rate,std::int64_t frame) {
    for (int i = 0; i < audio.getNumSamples(); ++i) {
        const auto sample = static_cast<float>(.3*std::sin(2*std::numbers::pi*220*static_cast<double>(frame+i)/rate));
        audio.setSample(0,i,sample); audio.setSample(1,i,sample);
    }
}
void callbackBenchmark(double duration,int instances) {
    require(duration >= 1 && duration <= 3600 && instances >= 1 && instances <= 8,"benchmark arguments");
    constexpr double rate = 48000; constexpr int frames = 128;
    std::vector<std::unique_ptr<PluginProcessor>> processors;
    const auto bytes = encodeSession(previewSeed());
    for (int i = 0; i < instances; ++i) {
        auto processor = std::make_unique<PluginProcessor>(); processor->prepareToPlay(rate,frames);
        processor->setStateInformation(bytes.data(),static_cast<int>(bytes.size())); processors.push_back(std::move(processor));
    }
    std::jthread controls([&](std::stop_token stop) {
        int tick = 0;
        while (!stop.stop_requested()) {
            for (auto& processor : processors) {
                if (tick%30 == 0 && processor->composition()->session.raw)
                    processor->changeSession([&](Session& s) { s.music.strength = (tick/30)%2 == 0 ? .25 : .75; return true; });
                if (tick%300 == 0) processor->armCapture({});
                if (!processor->previewPlaying()) processor->audition();
            }
            ++tick; std::this_thread::sleep_for(std::chrono::milliseconds(33));
        }
    });
    juce::AudioBuffer<float> audio(2,frames); juce::MidiBuffer midi;
    const auto expected = static_cast<std::size_t>(std::ceil(duration*rate/frames))*static_cast<std::size_t>(instances);
    std::vector<double> wall, cpu; wall.reserve(expected+16); cpu.reserve(expected+16);
    std::uint64_t allocations = 0,frees = 0,peak = memoryBytes();
    const bool cpuAvailable = cpuNs() != 0;
    const auto begin = Clock::now(); auto next = begin; std::int64_t sample = 0;
    while (seconds(begin) < duration) {
        for (auto& processor : processors) {
            fill(audio,rate,sample);
            const auto start = Clock::now(); const auto cpuStart = cpuNs();
            { allocation_probe::Guard probe; processor->processBlock(audio,midi); allocations += allocation_probe::allocations; frees += allocation_probe::deallocations; }
            const auto cpuEnd = cpuNs(); wall.push_back(seconds(start));
            if (cpuAvailable) cpu.push_back(static_cast<double>(cpuEnd-cpuStart)/1e9);
        }
        if (sample%(frames*128) == 0) peak = std::max(peak,memoryBytes());
        sample += frames;
        next += std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(frames/rate));
        std::this_thread::sleep_until(next);
    }
    controls.request_stop(); controls.join();
    std::size_t captures = 0;
    for (auto& processor : processors) { if (auto take = processor->capture().readRetained(); take && take.metadata().takeId > 1) ++captures; processor->releaseResources(); }
    std::cout << "{\"mode\":\"callback\",\"instances\":" << instances << ",\"sample_rate\":48000,\"block_frames\":128,\"elapsed_seconds\":" << seconds(begin)
        << ",\"callbacks\":" << wall.size() << ",\"allocations\":" << allocations << ",\"deallocations\":" << frees
        << ",\"wall_p50_seconds\":" << quantile(wall,.5) << ",\"wall_p999_seconds\":" << quantile(wall,.999)
        << ",\"cpu_timer_available\":" << (cpuAvailable ? "true" : "false") << ",\"cpu_p999_seconds\":" << (cpuAvailable ? quantile(cpu,.999) : 0)
        << ",\"deadline_seconds\":" << frames/rate << ",\"peak_process_bytes\":" << peak << ",\"instances_with_completed_capture\":" << captures << "}\n";
    require(allocations == 0 && frees == 0,"callback new/delete observed");
}
void memoryBenchmark() {
    constexpr double rate = 96000; constexpr int frames = 128;
    PluginProcessor processor; processor.prepareToPlay(rate,frames);
    auto seed = previewSeed(true); seed.view.selectedId = seed.edits.front().note.id;
    for (const auto& edit : seed.edits) seed.view.selectedIds.push_back(edit.note.id);
    std::sort(seed.view.selectedIds.begin(),seed.view.selectedIds.end());
    const auto bytes = encodeSession(seed);
    processor.setStateInformation(bytes.data(),static_cast<int>(bytes.size()));
    juce::AudioBuffer<float> audio(2,frames); juce::MidiBuffer midi;
    const auto readyDeadline = Clock::now()+std::chrono::seconds(5);
    while ((!processor.composition()->session.raw || !processor.readyForCapture()) && Clock::now() < readyDeadline) { audio.clear(); processor.processBlock(audio,midi); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    require(processor.composition()->session.edits.size() == maxSourceNotes && processor.composition()->session.view.selection().size() == maxSourceNotes,"maximum edited source and selection fixture loaded");
    for (int i = 0; i < 64; ++i) require(processor.changeSession([i](Session& s) { s.edits[0].note.velocity = 40+i; return true; }),"maximum undo history");
    CaptureConfig config; config.bars = 16; config.tempo = {40};
    require(processor.armCapture(config),"arm maximum-length take");
    std::uint64_t peak = memoryBytes(); std::int64_t sample = 0;
    while (processor.capture().status().state != CaptureState::Pending && sample <= 9216000) {
        fill(audio,rate,sample); processor.processBlock(audio,midi); sample += frames;
        if (sample%(frames*1024) == 0) peak = std::max(peak,memoryBytes());
    }
    require(processor.capture().status().capturedFrames == 9216000,"maximum take exact 96 seconds");
    const auto deadline = Clock::now()+std::chrono::seconds(40);
    while ((!processor.audioAvailable() || processor.analyzing() || processor.finalizingCapture()) && Clock::now() < deadline) {
        audio.clear(); processor.processBlock(audio,midi); peak = std::max(peak,memoryBytes()); std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    peak = std::max(peak,memoryBytes());
    require(processor.audioAvailable() && processor.analysisResult() && processor.analysisResult()->takeId > 1,"maximum take analysis completed");
    std::cout << "{\"mode\":\"memory\",\"sample_rate\":96000,\"capture_frames\":9216000,\"prior_edit_notes\":4096,\"prior_selected_notes\":4096,\"prior_undo_commands\":64,\"peak_process_bytes\":" << peak
        << ",\"peak_mib\":" << static_cast<double>(peak)/(1024*1024) << ",\"within_192_mib\":" << (peak <= 192ULL*1024*1024 ? "true" : "false") << "}\n";
    processor.releaseResources();
}
}
int main(int argc,char** argv) {
    try {
        const std::string mode = argc > 1 ? argv[1] : "--analysis";
        if (mode == "--analysis") analysisBenchmark();
        else if (mode == "--callbacks") callbackBenchmark(argc > 2 ? std::stod(argv[2]) : 600,argc > 3 ? std::stoi(argv[3]) : 1);
        else if (mode == "--memory") memoryBenchmark();
        else throw std::runtime_error("Usage: VoiceMidiBenchmark --analysis | --callbacks seconds instances | --memory");
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
