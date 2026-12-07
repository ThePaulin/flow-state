#include "Plugin/PluginProcessor.h"
#include "Plugin/ExportCache.h"
#include "../Unit/AllocationProbe.h"
#include "TestPlayHead.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace {
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
void checkExportCache() {
    struct Fixture {
        juce::File root = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("voice-midi-cache-test-"+juce::Uuid{}.toString());
        Fixture() { check(root.createDirectory().wasOk(),"isolated export cache fixture"); }
        ~Fixture() { root.deleteRecursively(); }
    } fixture;
    const auto now = juce::Time::getCurrentTime(), old = now-juce::RelativeTime::days(8);
    const auto setModified = [](const juce::File& file,juce::Time time) {
        // JUCE's Windows timestamp setter opens files without the directory
        // backup-semantics flag. Use the standard filesystem boundary for both.
        std::error_code error;
        const auto offset = std::chrono::milliseconds{time.toMilliseconds()-juce::Time::getCurrentTime().toMilliseconds()};
        const auto utf8 = file.getFullPathName().toStdString();
        const std::filesystem::path nativePath{std::u8string(utf8.begin(),utf8.end())};
        std::filesystem::last_write_time(nativePath,
            std::filesystem::file_time_type::clock::now()+offset,error);
        return !error;
    };
    const auto make = [&](const juce::File& root,const juce::String& name,const juce::String& marker,bool aged = true) {
        const auto directory = root.getChildFile("instance-"+name);
        check(directory.createDirectory().wasOk(),"cache fixture directory");
        const auto bytes = marker.toRawUTF8();
        check(directory.getChildFile("owner.txt").replaceWithData(bytes,marker.getNumBytesAsUTF8()),"cache fixture marker bytes");
        const auto midi = directory.getChildFile("Voice-to-MIDI-r1-p1-g1.mid");
        check(midi.replaceWithText("synthetic test file"),"cache fixture owned file");
        check(setModified(midi,aged ? old : now),"cache fixture file age");
        check(setModified(directory,aged ? old : now),"cache fixture directory age");
        return directory;
    };
    const auto lf = make(fixture.root,"lf","VoiceMidiExportCacheV1\n42");
    const auto crlf = make(fixture.root,"crlf","VoiceMidiExportCacheV1\r\n42");
    const auto active = make(fixture.root,"active","VoiceMidiExportCacheV1\n123");
    const auto recent = make(fixture.root,"recent","VoiceMidiExportCacheV1\n42",false);
    const auto freshFile = make(fixture.root,"fresh-file","VoiceMidiExportCacheV1\n42");
    check(setModified(freshFile.getChildFile("Voice-to-MIDI-r1-p1-g1.mid"),now)
        && setModified(freshFile,old),"fresh file in old cache directory");
    const auto unowned = make(fixture.root,"unowned","another tool\n42");
    const auto unknown = make(fixture.root,"unknown","VoiceMidiExportCacheV1\n42");
    check(unknown.getChildFile("keep.txt").replaceWithText("unrelated"),"unrelated fixture file");
    check(setModified(unknown,old),"unknown-file directory age");
    const auto live = +[](int pid) { return pid == 123; };
    voice_midi::export_cache::cleanStale(fixture.root,now,live);
    check(!lf.exists(),"stale LF owner cache removed");
    check(!crlf.exists(),"stale legacy CRLF owner cache removed");
    check(active.getChildFile("Voice-to-MIDI-r1-p1-g1.mid").existsAsFile(),"active owner's cache preserved");
    check(recent.getChildFile("Voice-to-MIDI-r1-p1-g1.mid").existsAsFile(),"recent drag file preserved");
    check(freshFile.getChildFile("Voice-to-MIDI-r1-p1-g1.mid").existsAsFile(),"fresh MIDI in old directory preserved");
    check(unowned.getChildFile("Voice-to-MIDI-r1-p1-g1.mid").existsAsFile(),"unowned cache preserved");
    check(unknown.getChildFile("keep.txt").loadFileAsString() == "unrelated" && unknown.getChildFile("owner.txt").existsAsFile(),"unknown file and its directory preserved");

    const auto directories = fixture.root.getChildFile("directory-bound");
    for (int i = 0; i < 130; ++i) make(directories,juce::String(i),"VoiceMidiExportCacheV1\n42");
    voice_midi::export_cache::cleanStale(directories,now,live);
    check(directories.getNumberOfChildFiles(juce::File::findDirectories) == 2,"at most 128 cache directories cleaned per pass");
    const auto fileRoot = fixture.root.getChildFile("file-bound");
    const auto many = make(fileRoot,"many","VoiceMidiExportCacheV1\n42");
    for (int i = 2; i <= 130; ++i) {
        const auto file = many.getChildFile("Voice-to-MIDI-r"+juce::String(i)+"-p1-g1.mid");
        check(file.replaceWithText("synthetic") && setModified(file,old),"bounded-file fixture");
    }
    check(setModified(many,old),"bounded-file directory age");
    voice_midi::export_cache::cleanStale(fileRoot,now,live);
    check(many.getNumberOfChildFiles(juce::File::findFiles,"Voice-to-MIDI-r*-p*-g*.mid") == 2,"at most 128 stale MIDI files cleaned per directory");
}
void process(voice_midi::PluginProcessor& processor, juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi, bool bypass = false) {
    std::size_t alloc{}, free{};
    {
        allocation_probe::Guard guard;
        if (bypass) processor.processBlockBypassed(audio, midi); else processor.processBlock(audio, midi);
        alloc = allocation_probe::allocations; free = allocation_probe::deallocations;
    }
    check(alloc == 0 && free == 0, "processor callback allocated/freed heap memory");
}
juce::AudioProcessor::BusesLayout layout(int inputs, int outputs) {
    juce::AudioProcessor::BusesLayout result;
    result.inputBuses.add(juce::AudioChannelSet::canonicalChannelSet(inputs));
    result.outputBuses.add(juce::AudioChannelSet::canonicalChannelSet(outputs));
    return result;
}
void checkLiveMidi() {
    voice_midi::PluginProcessor processor;
    check(processor.producesMidi() && !processor.acceptsMidi(), "audio effect advertises MIDI output");
    processor.prepareToPlay(48000, 480);
    processor.setLiveMidi(true);
    juce::AudioBuffer<float> audio(2,480); juce::MidiBuffer midi;
    int active = -1, on = 0, off = 0;
    std::int64_t sample = 0;
    TestPlayHead playhead; playhead.set(120,4,4); processor.setPlayHead(&playhead);
    auto next = std::chrono::steady_clock::now();
    const auto run = [&](int blocks, bool silence = false, bool bypass = false) {
        for (int block = 0; block < blocks; ++block) {
            for (int i = 0; i < 480; ++i) {
                audio.setSample(0,i,silence ? 0.f : static_cast<float>(.25 * std::sin(2 * 3.141592653589793 * 220 * static_cast<double>(sample+i)/48000)));
                audio.setSample(1,i,0.f);
            }
            playhead.position->setTimeInSamples(sample);
            playhead.position->setPpqPosition(static_cast<double>(sample) / 24000);
            process(processor,audio,midi,bypass);
            check(audio.getMagnitude(0,480) < 1e-12f, "live MIDI works with monitor off");
            for (const auto metadata : midi) {
                const auto message = metadata.getMessage();
                check(metadata.samplePosition >= 0 && metadata.samplePosition < 480 && message.getChannel() == 1,"bounded live MIDI offset/channel");
                if (message.isNoteOn()) { check(active == -1 && message.getNoteNumber() == 57,"synthetic live note-on"); active = 57; ++on; }
                if (message.isNoteOff()) { check(active == message.getNoteNumber(),"no duplicate or orphan live note-off"); active = -1; ++off; }
            }
            sample += 480; next += std::chrono::milliseconds(10); std::this_thread::sleep_until(next);
        }
    };
    run(40); check(active == 57 && on == 1,"worker produces held note without editor");
    processor.setLiveMidi(false); run(1); check(active == -1 && off == 1,"disable closes active host note");
    processor.setLiveMidi(true); run(35); check(active == 57,"reenable ignores stale generations");
    run(25,true); check(active == -1,"silence closes host note");
    run(35); check(active == 57,"new phrase streams after silence");
    run(1,false,true); check(active == -1,"bypass sends host note-off");
    run(35); check(active == 57,"resume from bypass");
    sample += 48000; run(1); check(active == -1,"host seek releases active note");
    run(35); check(active == 57,"live mode resumes after host seek");
    processor.setInputChannel(1); run(1); check(active == -1,"input switch releases host note");
    processor.setInputChannel(0); run(35); check(active == 57,"selected input resumes live stream");
    juce::AudioBuffer<float> empty(2,0); process(processor,empty,midi);
    check(midi.isEmpty(),"zero block defers MIDI safely");
    processor.releaseResources(); processor.prepareToPlay(48000,480); run(1); check(active == -1,"device preparation releases previous host note");
    run(35); check(active == 57,"device restart resumes live stream");
    juce::AudioBuffer<float> flood(2,48000); flood.clear();
    playhead.position->setTimeInSamples(sample);
    playhead.position->setPpqPosition(static_cast<double>(sample) / 24000);
    process(processor,flood,midi);
    check(processor.liveMidiOverloaded(),"oversized callback reports bounded live backpressure");
    check(midi.getNumEvents() == 1 && (*midi.begin()).getMessage().isNoteOff()
        && (*midi.begin()).getMessage().getNoteNumber() == active,"overflow releases the actual host note");
    active = -1; sample += 48000;
    processor.setLiveMidi(false); run(1); processor.setLiveMidi(true); run(40);
    check(active == 57,"stream recovers after overload without stale notes");
    juce::MemoryBlock saved; processor.getStateInformation(saved);
    processor.setStateInformation(saved.getData(),static_cast<int>(saved.getSize())); processor.updateApplication();
    run(1); check(!processor.liveMidiEnabled() && active == -1,"state restore disables and silences live mode");
    processor.setLiveMidi(true); run(35); check(active == 57,"manual live activation after restore");
    processor.resetSession(); run(1); check(!processor.liveMidiEnabled() && active == -1,"reset disables and silences live mode");
    processor.setPlayHead(nullptr);
    processor.releaseResources();
}
void checkHostInputCapture() {
    for (auto [inputs, outputs] : {std::pair{1, 1}, {1, 2}, {2, 2}}) {
        for (double rate : {44100., 48000., 88200., 96000.}) {
            // Also try unavailable R on a mono bus. The output-only channel
            // must never be mistaken for a second host input.
            for (int selected : {0, 1}) {
                voice_midi::PluginProcessor processor;
                check(processor.setBusesLayout(layout(inputs, outputs)), "apply host capture layout");
                processor.prepareToPlay(rate, 512);
                voice_midi::CaptureConfig config; config.inputChannel = selected;
                check(processor.armCapture(config), "arm routed host input with monitor off");
                juce::MidiBuffer midi;
                std::vector<float> expected;
                for (int frames : {1, 127, 0, 32, 511}) {
                    juce::AudioBuffer<float> audio(outputs, frames);
                    for (int frame = 0; frame < frames; ++frame) {
                        const auto left = .2f + .0001f * static_cast<float>((expected.size() + static_cast<std::size_t>(frame)) % 31);
                        audio.setSample(0, frame, left);
                        if (outputs == 2) audio.setSample(1, frame, inputs == 2 ? -2 * left : .9f);
                    }
                    for (int frame = 0; frame < frames; ++frame)
                        expected.push_back(selected == 0 ? audio.getSample(0, frame)
                            : inputs == 2 ? audio.getSample(1, frame) : 0.f);
                    process(processor, audio, midi);
                    check(audio.getMagnitude(0, frames) == 0.f, "capture leaves monitor-off output silent");
                    if (frames > 0 && selected < inputs)
                        check(processor.capture().status().peak > .19f, "selected host input reaches meter");
                }
                processor.capture().stop();
                juce::AudioBuffer<float> empty(outputs, 0); process(processor, empty, midi);
                auto take = processor.capture().readPending();
                if (selected < inputs) {
                    check(take && take.metadata().frames.value == static_cast<std::int64_t>(expected.size())
                        && take.metadata().interruption == voice_midi::CaptureIssue::Stopped,
                        "routed host input produces an exact partial take");
                    check(std::equal(take.audio().begin(), take.audio().end(), expected.begin(), expected.end()),
                        "capture preserves selected input before output is overwritten");
                } else {
                    check(!take && processor.capture().status().issue == voice_midi::CaptureIssue::NoInput
                        && processor.capture().status().capturedFrames == 0,
                        "mono output-only channel is never captured as R input");
                }
                take.reset(); processor.releaseResources();
            }
        }
    }
}
}
int main() {
    try {
        checkExportCache();
        checkLiveMidi();
        voice_midi::PluginProcessor processor;
        check(processor.isBusesLayoutSupported(layout(1, 1)), "mono negotiation");
        check(processor.isBusesLayoutSupported(layout(2, 2)), "stereo negotiation");
        check(processor.isBusesLayoutSupported(layout(1, 2)), "mono input with stereo output negotiation");
        checkHostInputCapture();
        for (auto pair : {std::pair{2, 1}, {0, 2}, {2, 0}, {6, 6}})
            check(!processor.isBusesLayoutSupported(layout(pair.first, pair.second)), "unsupported layout rejected");
        auto extra = layout(2, 2); extra.inputBuses.add(juce::AudioChannelSet::mono());
        check(!processor.isBusesLayoutSupported(extra), "sidechain rejected");
        for (int channels : {1, 2}) {
            check(processor.setBusesLayout(layout(channels, channels)), "apply layout");
            for (double rate : {44100.0, 48000.0, 88200.0, 96000.0}) {
                processor.prepareToPlay(rate, 512);
                for (int frames : {0, 1, 32, 64, 127, 128, 256, 512, 1024}) {
                    juce::AudioBuffer<float> buffer(channels, frames);
                    juce::MidiBuffer midi;
                    for (int channel = 0; channel < channels; ++channel)
                        for (int frame = 0; frame < frames; ++frame) buffer.setSample(channel, frame, 0.75f);
                    midi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 0);
                    process(processor, buffer, midi);
                    check(midi.isEmpty(), "no accidental MIDI output");
                    for (int channel = 0; channel < channels; ++channel)
                        for (int frame = 0; frame < frames; ++frame) {
                            check(std::fpclassify(buffer.getSample(channel, frame)) == FP_ZERO, "monitor-off silence");
                            buffer.setSample(channel, frame, 0.5f);
                        }
                    process(processor, buffer, midi, true);
                    for (int channel = 0; channel < channels; ++channel)
                        for (int frame = 0; frame < frames; ++frame)
                            check(std::fpclassify(buffer.getSample(channel, frame)) == FP_ZERO, "bypass callback retains monitor-off contract");
                }
                processor.releaseResources();
            }
        }
        processor.setBusesLayout(layout(2, 2)); processor.prepareToPlay(48000, 128);
        juce::AudioBuffer<float> audio(2, 128); juce::MidiBuffer midi;
        {
            TestPlayHead playhead; processor.setPlayHead(&playhead);
            playhead.set(137.251,3,4); process(processor,audio,midi);
            auto display = processor.hostTimingDisplay();
            check(display.bpm && std::abs(*display.bpm-137.251) < 1e-9 && display.meter
                && display.meter->numerator == 3 && display.meter->denominator == 4 && display.canSync,"actual host display timing");
            playhead.set(137.251,3,4,false); process(processor,audio,midi);
            display = processor.hostTimingDisplay();
            check(display.bpm && display.meter && !display.playing && !display.canSync,"stopped host retains display without sync claim");
            playhead.set(300,7,8); process(processor,audio,midi);
            display = processor.hostTimingDisplay();
            check(display.bpm == 300 && display.meter && display.meter->numerator == 7 && !display.canSync,"unsupported host timing remains identifiable");
            playhead.position->setBpm(std::numeric_limits<double>::quiet_NaN());
            playhead.position->setTimeSignature(juce::AudioPlayHead::TimeSignature{-1,0}); process(processor,audio,midi);
            display = processor.hostTimingDisplay(); check(!display.bpm && !display.meter && !display.canSync,"invalid host fields rejected");
            playhead.set(137.251,3,4); playhead.position->setPpqPosition(juce::nullopt); process(processor,audio,midi);
            display = processor.hostTimingDisplay(); check(display.bpm && display.meter && !display.canSync,"missing host position does not claim sync");
            // UI readers must never observe a BPM from one callback and a meter
            // from the next. Only the writer touches the fake playhead.
            std::atomic<bool> stop{}, torn{};
            std::jthread reader([&] {
                while (!stop.load()) {
                    const auto value = processor.hostTimingDisplay();
                    if (value.bpm && value.meter && !((std::abs(*value.bpm-137.251) < 1e-9 && value.meter->numerator == 3)
                        || (std::abs(*value.bpm-92.125) < 1e-9 && value.meter->numerator == 4))) torn.store(true);
                }
            });
            for (int i = 0; i < 2000; ++i) {
                playhead.set(i % 2 == 0 ? 137.251 : 92.125,i % 2 == 0 ? 3 : 4,4); process(processor,audio,midi);
            }
            stop.store(true); reader.join(); check(!torn.load(),"host display publication is coherent under concurrent polling");
            process(processor,audio,midi,true); check(!processor.hostTimingDisplay().bpm,"bypass clears stale display");
            playhead.position = juce::nullopt; process(processor,audio,midi);
            check(!processor.hostTimingDisplay().bpm && !processor.hostTimingDisplay().meter,"absent position clears stale display");
            processor.setPlayHead(nullptr);
        }
        processor.setInputChannel(1);
        voice_midi::CaptureConfig config; config.inputChannel = 1;
        check(processor.armCapture(config), "arm without editor");
        for (int i = 0; i < 128; ++i) { audio.setSample(0, i, .1f); audio.setSample(1, i, .6f); }
        process(processor, audio, midi);
        check(std::abs(processor.capture().status().peak - .6f) < 1e-7f && std::fpclassify(audio.getMagnitude(0, 128)) == FP_ZERO, "meter and capture independent of monitor-off");
        std::this_thread::sleep_for(std::chrono::milliseconds(650));
        process(processor, audio, midi);
        auto take = processor.capture().readPending();
        check(take && take.metadata().frames.value == 128 && std::abs(take.audio()[0] - .6f) < 1e-7f
            && take.metadata().interruption == voice_midi::CaptureIssue::CallbacksSuspended, "suspended callbacks stop partial on resume without editor");
        const int slot = take.slot(); const auto id = take.metadata().takeId; take.reset();
        processor.capture().accept(slot, id); process(processor, audio, midi);
        processor.setMonitor(true);
        for (int block = 0; block < 50; ++block) {
            for (int i = 0; i < 128; ++i) { audio.setSample(0, i, .1f); audio.setSample(1, i, .6f); }
            process(processor, audio, midi);
        }
        check(std::abs(audio.getSample(0, 127) - .6f * .5f * std::pow(10.0f, -6.0f / 20)) < 1e-5f
            && std::abs(audio.getSample(0, 127) - audio.getSample(1, 127)) < 1e-7f, "selected-input smoothed monitor and headroom");
        processor.setMonitor(false);
        process(processor, audio, midi, true);
        check(std::fpclassify(audio.getMagnitude(0, 128)) == FP_ZERO, "bypass immediately silences monitor");
        processor.releaseResources();
        // Complete a synthetic take and let processor-owned work finish with no
        // editor. A subsequent silent take must not replace the accepted notes.
        processor.prepareToPlay(48000, 128); processor.setInputChannel(0);
        config = {}; config.bars = 1; config.tempo = {240};
        const auto feedTake = [&](bool voiced) {
            check(processor.armCapture(config), "arm synthetic transcription");
            std::int64_t sample = 0;
            do {
                for (int i = 0; i < 128; ++i)
                    for (int channel = 0; channel < 2; ++channel)
                        audio.setSample(channel, i, voiced ? static_cast<float>(.3 * std::sin(2 * 3.141592653589793 * 440 * static_cast<double>(sample + i) / 48000)) : 0);
                process(processor, audio, midi); sample += 128;
            } while (processor.capture().status().state != voice_midi::CaptureState::Pending && sample < 49000);
            check(sample < 49000, "bounded synthetic take");
            processor.updateApplication();
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (std::chrono::steady_clock::now() < deadline) {
                audio.clear(); process(processor, audio, midi); processor.updateApplication();
                if (!processor.analyzing() && (processor.analysisError() != voice_midi::AnalysisError::None
                    || processor.capture().status().state == voice_midi::CaptureState::Ready)) break;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        };
        feedTake(true);
        auto notes = processor.analysisResult();
        check(notes && notes->notes.size() == 1 && notes->notes[0].pitch == 69, "editor-independent capture to raw notes");
        const auto goodTake = notes->takeId;
        feedTake(false);
        check(processor.analysisError() == voice_midi::AnalysisError::NoReliableNotes
            && processor.analysisResult()->takeId == goodTake, "no reliable notes preserves last accepted composition");
        processor.discardPending(); process(processor, audio, midi);
        check(processor.capture().readRetained().metadata().takeId == goodTake, "failed replacement preserves original audio");
        processor.releaseResources();
        const auto pump = [](voice_midi::PluginProcessor& target, const auto& done) {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            while (!done() && std::chrono::steady_clock::now() < deadline) { target.updateApplication(); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
            check(done(), "composition worker completion deadline");
        };
        pump(processor,[&] { return processor.composition()->session.raw && processor.composition()->session.raw->takeId == goodTake; });
        check(processor.changeSession([](voice_midi::Session& s) {
            s.music.key = voice_midi::Key{0,voice_midi::ScaleMode::Major}; s.music.scaleFit = true;
            s.edits[0].note.pitch = 70; s.edits[0].note.velocity = 85; return true;
        }), "request reversible scale/edit change");
        pump(processor,[&] { return processor.composition()->session.edits[0].note.pitch == 70; });
        check(processor.composition()->rendered.clip.notes[0].pitch == 69
            && processor.composition()->session.raw->notes[0].pitch == 69, "raw source preserved while processed pitch fitted");
        check(processor.undo(), "undo source and music change");
        pump(processor,[&] { return !processor.composition()->session.music.key; });
        check(processor.redo(), "redo source and music change");
        pump(processor,[&] { return processor.composition()->session.music.key.has_value(); });
        // Prebuilt, bounded state remains consistent without an editor.
        processor.setStateInformation(nullptr, -1);
        const char bad[] = "not a session";
        processor.setStateInformation(bad, sizeof(bad));
        juce::MemoryBlock state(100);
        processor.getStateInformation(state);
        check(!state.isEmpty() && processor.stateRejected(), "invalid state rejected while a saved composition remains available");
        const auto decoded = voice_midi::decodeSession({static_cast<const std::byte*>(state.getData()),state.getSize()});
        check(decoded && decoded->raw && decoded->edits[0].note.pitch == 70 && decoded->music.scaleFit, "host save contains coherent raw/edit/settings snapshot");
        voice_midi::PluginProcessor restored; restored.prepareToPlay(48000,128);
        restored.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
        pump(restored,[&] { return restored.composition()->session.raw != nullptr; });
        check(!restored.audioAvailable() && !restored.capture().readRetained(), "recall restores notes without hidden voice audio");
        audio.clear(); process(restored,audio,midi); restored.updateApplication();
        check(restored.audition(), "audition restored notes");
        audio.clear(); process(restored,audio,midi);
        check(audio.getMagnitude(0,128) > 0,"restored notes audible without source audio");
        restored.stopAudition(); audio.clear(); process(restored,audio,midi);
        check(std::fpclassify(audio.getMagnitude(0,128)) == FP_ZERO,"preview stop leaves no stuck voice");
        restored.setStateInformation(bad,sizeof(bad)); restored.updateApplication();
        check(restored.composition()->session.edits[0].note.pitch == 70,"malformed restore preserves composition");
        pump(restored,[&] { return restored.midiArtifact() != nullptr; });
        auto artifact = restored.midiArtifact();
        check(artifact && artifact->file.existsAsFile(),"completed current-revision MIDI file published");
        check(artifact->file.getParentDirectory().getChildFile("owner.txt").loadFileAsString().startsWith("VoiceMidiExportCacheV1\n"),"new export owner marker uses explicit LF bytes");
        restored.setExportOptions(true,false,true,true);
        check(!restored.midiArtifact(),"old export profile cannot be dragged");
        pump(restored,[&] { return restored.midiArtifact() != nullptr; }); artifact = restored.midiArtifact();
        const auto destination = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("voice-midi-save-test-"+juce::Uuid{}.toString()+".mid");
        check(restored.saveMidi(artifact,destination),"queue MIDI Save");
        pump(restored,[&] { return restored.saveStatus() != voice_midi::SaveStatus::Writing; });
        check(restored.saveStatus() == voice_midi::SaveStatus::Saved,"MIDI Save succeeded");
        juce::MemoryBlock savedBytes, preparedBytes; destination.loadFileAsData(savedBytes); artifact->file.loadFileAsData(preparedBytes);
        check(savedBytes == preparedBytes,"Save uses exactly the prepared drag revision");
        juce::MidiFile parsed; juce::FileInputStream input(destination);
        check(parsed.readFrom(input) && parsed.getTimeFormat() == 960 && parsed.getNumTracks() == 1,"JUCE independently parses Type 0 export");
        check(std::abs(parsed.getLastTimestamp()-3840) < .1,"MIDI EOT preserves full captured quarter-note interval");
        const auto missing = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("voice-midi-missing-"+juce::Uuid{}.toString()).getChildFile("test.mid");
        check(restored.saveMidi(artifact,missing),"queue failing Save");
        pump(restored,[&] { return restored.saveStatus() != voice_midi::SaveStatus::Writing; });
        check(restored.saveStatus() == voice_midi::SaveStatus::Failed && destination.existsAsFile()
            && restored.composition()->session.edits[0].note.pitch == 70,"file failure preserves composition and previous user save");
        destination.deleteFile();
        pump(processor,[&] { return processor.midiArtifact() != nullptr; });
        auto otherArtifact = processor.midiArtifact();
        check(otherArtifact->file.getParentDirectory() != artifact->file.getParentDirectory(),"instances use isolated export directories");
        juce::File lazyFile;
        {
            voice_midi::ExportWorker exporting;
            exporting.request(restored.composition(),{},1);
            const auto deadline = std::chrono::steady_clock::now()+std::chrono::seconds(3);
            while (!exporting.latest() && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            auto lazy = exporting.latest(); check(static_cast<bool>(lazy),"lazy-read artifact prepared");
            lazy->retained.store(true); lazyFile = lazy->file;
        }
        check(lazyFile.existsAsFile(),"drag-retained artifact survives instance/worker destruction"); lazyFile.deleteFile();
        // Exercise queued Record/restore ordering with the real processor-owned
        // control service. No UI or explicit updateApplication drives publication.
        const auto waitService = [](const auto& done) {
            const auto deadline = std::chrono::steady_clock::now()+std::chrono::seconds(3);
            while (!done() && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(std::chrono::milliseconds(2));
            check(done(),"editor-independent control service deadline");
        };
        for (int cycle = 0; cycle < 8; ++cycle) {
            voice_midi::PluginProcessor cycling; cycling.prepareToPlay(48000,128);
            check(cycling.armCapture(config),"queue Record before host restore");
            check(!cycling.armCapture(config),"duplicate Record rejected before callback acknowledgement");
            cycling.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
            waitService([&] { return cycling.composition()->session.raw != nullptr; });
            for (int block = 0; block < 12; ++block) { audio.clear(); process(cycling,audio,midi); std::this_thread::sleep_for(std::chrono::milliseconds(3)); }
            waitService([&] { return cycling.readyForCapture(); });
            check(cycling.capture().status().state == voice_midi::CaptureState::Idle && !cycling.capture().readPending()
                && !cycling.audioAvailable(),"restore barrier cancels queued take before it can replace recalled notes");
            check(cycling.composition()->session.edits[0].note.pitch == 70,"restore survives queued capture cancellation");
            check(cycling.armCapture(config),"rearm after restore barrier");
            cycling.capture().stop(); audio.clear(); process(cycling,audio,midi);
            waitService([&] { return cycling.readyForCapture(); });
            check(cycling.capture().status().capturedFrames == 0,"Stop queued before first callback captures no fabricated audio");
            // Race host state readers/writers against coalesced application jobs.
            std::atomic<bool> failed{};
            std::jthread saves([&] {
                for (int save = 0; save < 30; ++save) {
                    juce::MemoryBlock snapshot; cycling.getStateInformation(snapshot);
                    if (!voice_midi::decodeSession({static_cast<const std::byte*>(snapshot.getData()),snapshot.getSize()})) failed.store(true);
                }
            });
            for (int change = 0; change < 12; ++change) cycling.changeSession([&](voice_midi::Session& s) { s.music.strength = static_cast<double>(change)/12; return true; });
            cycling.setStateInformation(state.getData(),static_cast<int>(state.getSize())); cycling.cancelAnalysis();
            saves.join(); check(!failed.load(),"concurrent host saves always return a coherent validated snapshot");
            cycling.releaseResources(); // Destruction joins pending control/render/export work.
        }
        check(!processor.acceptsMidi() && processor.producesMidi() && !processor.isMidiEffect(), "audio effect classification");
        std::cout << "Processor layouts, irregular blocks, monitor-off silence and lifecycle passed\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
