#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <thread>
#include <utility>
#if JUCE_MAC
#include <AudioToolbox/AudioToolbox.h>
#include <dlfcn.h>
#endif
namespace {
using namespace juce;
void require(bool value,const char* text) { if (!value) throw std::runtime_error(text); }
#if JUCE_MAC
XmlElement* property(XmlElement* dict,const String& key) {
    if (dict) for (auto* child = dict->getFirstChildElement(); child; child = child->getNextElement())
        if (child->hasTagName("key") && child->getAllSubText() == key) return child->getNextElement();
    return nullptr;
}
OSType fourcc(const String& text) {
    require(text.length() == 4,"Invalid component code");
    OSType result = 0; for (int i = 0; i < 4; ++i) result = (result<<8)|static_cast<unsigned char>(text[i]); return result;
}
String registerLocalAU(const File& bundle) {
    const auto xml = XmlDocument::parse(bundle.getChildFile("Contents/Info.plist"));
    auto* root = xml ? xml->getChildByName("dict") : nullptr;
    auto* components = property(root,"AudioComponents"); auto* component = components ? components->getChildByName("dict") : nullptr;
    const auto value = [&](const String& key) { const auto* field = property(component,key); require(field != nullptr,"Missing AU metadata"); return field->getAllSubText(); };
    const auto* executable = property(root,"CFBundleExecutable"); require(executable != nullptr,"Missing AU executable");
    const auto binary = bundle.getChildFile("Contents/MacOS").getChildFile(executable->getAllSubText());
    // AudioComponentRegister keeps the factory for this process lifetime. Keep
    // its native module loaded until process exit; no global AU install occurs.
    auto* module = dlopen(binary.getFullPathName().toRawUTF8(),RTLD_NOW|RTLD_LOCAL);
    require(module != nullptr,"Cannot load local AU module");
    auto factory = reinterpret_cast<AudioComponentFactoryFunction>(dlsym(module,value("factoryFunction").toRawUTF8()));
    require(factory != nullptr,"AU factory missing");
    AudioComponentDescription description{fourcc(value("type")),fourcc(value("subtype")),fourcc(value("manufacturer")),0,0};
    const auto name = value("name");
    auto cfName = CFStringCreateWithCString(nullptr,name.toRawUTF8(),kCFStringEncodingUTF8);
    const auto registered = AudioComponentRegister(&description,cfName,static_cast<UInt32>(value("version").getIntValue()),factory);
    CFRelease(cfName); require(registered != nullptr,"Cannot register process-local AU");
    return "AudioUnit:Effects/"+value("type")+","+value("subtype")+","+value("manufacturer");
}
#endif
class SyntheticPlayhead final : public AudioPlayHead {
public:
    PositionInfo current;
    Optional<PositionInfo> getPosition() const override { return available ? Optional<PositionInfo>{current} : nullopt; }
    bool available{true}; // Audio-pump-owned callback-local fields.
};
class ProbePanel final : public Component, private Timer {
public:
    ProbePanel(AudioPluginInstance& instance,std::atomic<bool>& playing,std::atomic<bool>& seek,std::atomic<double>& bpm,
               std::atomic<int>& meter,std::atomic<bool>& timing,std::atomic<float>& peak,
               std::function<void()> save,std::function<void()> reload)
        : instance_(instance),playing_(playing),peak_(peak) {
        for (auto* component : std::array<Component*,9>{&hint_,&pause_,&seek_,&tempo_,&meter_,&timing_,&editorToggle_,&save_,&reload_}) addAndMakeVisible(component);
        pause_.onClick = [&playing] { playing.store(!playing.load()); };
        seek_.onClick = [&seek] { seek.store(true); };
        tempo_.onClick = [&bpm] { bpm.store(bpm.load() < 110 ? 120 : 100); };
        meter_.onClick = [&meter] { meter.store(meter.load() == 4 ? 3 : 4); };
        timing_.onClick = [&timing] { timing.store(!timing.load()); };
        editorToggle_.onClick = [this] { if (editor_) editor_.reset(); else openEditor(); resized(); };
        save_.onClick = std::move(save); reload_.onClick = std::move(reload);
        openEditor(); setSize(1000,744); startTimerHz(10);
    }
    ~ProbePanel() override { stopTimer(); editor_.reset(); }
    void resized() override {
        auto area = getLocalBounds().reduced(4); hint_.setBounds(area.removeFromTop(24)); auto buttons = area.removeFromTop(32);
        for (auto* button : {&pause_,&seek_,&tempo_,&meter_,&timing_,&editorToggle_,&save_,&reload_}) button->setBounds(buttons.removeFromLeft(buttons.getWidth()/(8-buttonIndex_++)).reduced(2));
        buttonIndex_ = 0;
        if (editor_) editor_->setBounds(area);
    }
private:
    void openEditor() { editor_.reset(instance_.createEditorAndMakeActive()); if (editor_) addAndMakeVisible(*editor_); }
    void timerCallback() override {
        const float peak = peak_.load();
        hint_.setText("Development host: synthetic 220 Hz input, no audio device | "+String(playing_.load() ? "playing" : "stopped")+" | output "+String(peak > 0 ? 20*std::log10(peak) : -100,1)+" dBFS",dontSendNotification);
        editorToggle_.setButtonText(editor_ ? "Hide editor" : "Reopen editor");
    }
    AudioPluginInstance& instance_;
    std::atomic<bool>& playing_; std::atomic<float>& peak_;
    Label hint_;
    TextButton pause_{"Play / pause"},seek_{"Seek start"},tempo_{"120 / 100 BPM"},meter_{"4/4 / 3/4"},timing_{"Timing on/off"},editorToggle_{"Hide editor"},save_{"Save snapshot"},reload_{"Reload snapshot"};
    int buttonIndex_{};
    std::unique_ptr<AudioProcessorEditor> editor_;
};
class ProbeWindow final : public DocumentWindow {
public:
    explicit ProbeWindow(Component* content) : DocumentWindow("VoiceMidi wrapper probe",Colour{0xff24282d},allButtons) {
        setUsingNativeTitleBar(true); setContentOwned(content,true); setResizable(true,false); centreWithSize(getWidth(),getHeight()); setVisible(true);
    }
    void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
};
class HostApplication final : public JUCEApplication {
public:
    const String getApplicationName() override { return "VoiceMidi Host Probe"; }
    const String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void anotherInstanceStarted(const String&) override {}
    void initialise(const String& commandLine) override {
        try {
            auto args = StringArray::fromTokens(commandLine,true); args.removeEmptyStrings();
            require(!args.isEmpty(),"Usage: HostProbe plugin.vst3|plugin.component [--headless] [--save-state path]");
            const File plugin(args[0].unquoted()); String identifier = plugin.getFullPathName();
            formats_.addFormat(std::make_unique<VST3PluginFormat>());
#if JUCE_MAC
            formats_.addFormat(std::make_unique<AudioUnitPluginFormat>());
            if (plugin.hasFileExtension("component")) identifier = registerLocalAU(plugin);
#endif
            OwnedArray<PluginDescription> descriptions;
            for (auto* format : formats_.getFormats()) format->findAllTypesForFile(descriptions,identifier);
            require(!descriptions.isEmpty(),"No plugin types found for the supplied artifact");
            String error; instance_ = formats_.createPluginInstance(*descriptions[0],48000,128,error);
            if (!instance_) throw std::runtime_error(error.toStdString());
            format_ = descriptions[0]->pluginFormatName; instance_->setPlayHead(&playhead_);
            for (int i = 1; i+1 < args.size(); ++i) if (args[i] == "--save-state") output_ = File(args[i+1].unquoted());
            if (args.contains("--headless")) { headless(); quit(); return; }
            instance_->setRateAndBufferSizeDetails(48000,128); instance_->prepareToPlay(48000,128);
            window_ = std::make_unique<ProbeWindow>(new ProbePanel(*instance_,playing_,seek_,bpm_,meter_,timing_,peak_,[this] { save(); },[this] { reload(); }));
            startPump();
        } catch (const std::exception& error) { std::cerr << error.what() << '\n'; setApplicationReturnValue(1); quit(); }
    }
    void shutdown() override {
        window_.reset(); stopPump();
        if (instance_) { instance_->releaseResources(); instance_->setPlayHead(nullptr); instance_.reset(); }
    }
    void systemRequestedQuit() override { quit(); }
private:
    void position(double rate,std::int64_t frame) {
        playhead_.available = timing_.load();
        auto& p = playhead_.current; const double bpm = bpm_.load(); const int meter = meter_.load();
        const double beat = static_cast<double>(frame)/rate*bpm/60;
        p.setBpm(bpm); p.setTimeSignature(AudioPlayHead::TimeSignature{meter,4}); p.setTimeInSamples(frame); p.setTimeInSeconds(static_cast<double>(frame)/rate);
        p.setPpqPosition(beat); p.setPpqPositionOfLastBarStart(std::floor(beat/meter)*meter); p.setIsPlaying(playing_.load());
    }
    void process(juce::AudioBuffer<float>& buffer,MidiBuffer& midi,double rate,std::int64_t frame) {
        position(rate,frame);
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel) for (int i = 0; i < buffer.getNumSamples(); ++i)
            buffer.setSample(channel,i,static_cast<float>(.3*std::sin(2*std::numbers::pi*220*static_cast<double>(audioFrame_+i)/rate)));
        instance_->processBlock(buffer,midi); audioFrame_ += buffer.getNumSamples();
        float peak = 0;
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel) for (int i = 0; i < buffer.getNumSamples(); ++i) {
            require(std::isfinite(buffer.getSample(channel,i)),"Wrapper produced non-finite output"); peak = std::max(peak,std::abs(buffer.getSample(channel,i)));
        }
        peak_.store(peak);
    }
    void headless() {
        int tested = 0;
        auto* monitor = [&]() -> AudioProcessorParameter* {
            for (auto* parameter : instance_->getParameters())
                if (parameter->getName(128) == "Monitor") return parameter;
            return nullptr;
        }();
        require(monitor != nullptr,"Monitor parameter missing");
        for (auto [inputs, outputs] : {std::pair{1,1}, {1,2}, {2,2}}) for (double rate : {44100.,48000.,88200.,96000.}) {
            auto layout = instance_->getBusesLayout();
            require(layout.inputBuses.size() == 1 && layout.outputBuses.size() == 1,"Unexpected bus count");
            layout.inputBuses.set(0,AudioChannelSet::canonicalChannelSet(inputs)); layout.outputBuses.set(0,AudioChannelSet::canonicalChannelSet(outputs));
            require(instance_->setBusesLayout(layout),"Wrapper bus layout rejected");
            instance_->setRateAndBufferSizeDetails(rate,1024); instance_->prepareToPlay(rate,1024);
            for (int frames : {0,1,32,127,128,512,1024}) {
                juce::AudioBuffer<float> buffer(outputs,frames); MidiBuffer midi; process(buffer,midi,rate,0); ++tested;
                if (peak_.load() >= 1e-12f) std::cerr << "Unexpected output: inputs=" << inputs << " outputs=" << outputs << " rate=" << rate << " frames=" << frames << " peak=" << peak_.load() << '\n';
                require(peak_.load() < 1e-12f,"Monitor Off did not silence wrapper output");
            }
            // Silence alone cannot prove a wrapper delivered its input. Enable
            // monitoring and verify the synthetic voice reaches every output.
            monitor->setValueNotifyingHost(1.f);
            juce::AudioBuffer<float> buffer(outputs,512); MidiBuffer midi;
            for (int block = 0; block < 20; ++block) process(buffer,midi,rate,block*512);
            require(peak_.load() > .01f,"Wrapper did not deliver host input to monitoring");
            if (outputs == 2) for (int frame = 0; frame < buffer.getNumSamples(); ++frame)
                require(std::abs(buffer.getSample(0,frame)-buffer.getSample(1,frame)) < 1e-7f,"Selected input did not reach both outputs");
            monitor->setValueNotifyingHost(0.f);
            instance_->releaseResources();
        }
        // Exercise generated events through the actual wrapper, without relying
        // on processor casts or an editor. This proves event-bus delivery only.
        auto* live = [&]() -> AudioProcessorParameter* {
            for (auto* parameter : instance_->getParameters()) if (parameter->getName(128) == "Live MIDI") return parameter;
            return nullptr;
        }();
        require(live != nullptr && instance_->producesMidi(),"Wrapper MIDI output missing");
        instance_->setRateAndBufferSizeDetails(48000,480); instance_->prepareToPlay(48000,480);
        live->setValueNotifyingHost(1.f);
        int noteOns = 0, noteOffs = 0; bool active = false;
        auto next = std::chrono::steady_clock::now();
        juce::AudioBuffer<float> liveAudio(2,480); MidiBuffer liveMidi;
        for (int block = 0; block < 60; ++block) {
            if (block == 50) live->setValueNotifyingHost(0.f);
            process(liveAudio,liveMidi,48000,block*480);
            for (const auto metadata : liveMidi) {
                const auto message = metadata.getMessage();
                require(metadata.samplePosition >= 0 && metadata.samplePosition < 480,"Invalid wrapper MIDI offset");
                if (message.isNoteOn()) { require(!active && message.getNoteNumber() == 57,"Unexpected wrapper live note"); active = true; ++noteOns; }
                if (message.isNoteOff()) { require(active && message.getNoteNumber() == 57,"Orphan wrapper note-off"); active = false; ++noteOffs; }
            }
            next += std::chrono::milliseconds(10); std::this_thread::sleep_until(next);
        }
        require(noteOns == 1 && noteOffs == 1 && !active,"Wrapper did not deliver live MIDI on/off");
        instance_->releaseResources();
        instance_->getStateInformation(snapshot_); require(snapshot_.getSize() > 0 && snapshot_.getSize() < 16*1024*1024,"Invalid wrapper state size");
        instance_->setStateInformation(snapshot_.getData(),static_cast<int>(snapshot_.getSize()));
        MemoryBlock recalled; instance_->getStateInformation(recalled); require(recalled.getSize() > 0,"Wrapper state recall failed");
        std::cout << "{\"format\":\"" << format_ << "\",\"callback_cases\":" << tested << ",\"layout_cases\":12,\"monitor_off_silence\":true,\"host_input_monitoring\":true,\"live_midi_on_off\":true,\"state_bytes\":" << snapshot_.getSize() << "}\n";
    }
    void startPump() {
        pump_ = std::jthread([this](std::stop_token stop) {
            try {
                juce::AudioBuffer<float> buffer(2,128); MidiBuffer midi; auto next = std::chrono::steady_clock::now();
                while (!stop.stop_requested()) {
                    if (seek_.exchange(false)) hostFrame_ = 0;
                    process(buffer,midi,48000,hostFrame_); if (playing_.load()) hostFrame_ += 128;
                    next += std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(128./48000)); std::this_thread::sleep_until(next);
                }
            } catch (const std::exception& error) { std::cerr << error.what() << '\n'; }
        });
    }
    void stopPump() { pump_.request_stop(); if (pump_.joinable()) pump_.join(); }
    void save() {
        stopPump(); instance_->getStateInformation(snapshot_);
        if (output_ != File{} && !output_.replaceWithData(snapshot_.getData(),snapshot_.getSize())) std::cerr << "Cannot save wrapper snapshot\n";
        std::cout << "Saved wrapper snapshot: " << snapshot_.getSize() << " bytes\n"; startPump();
    }
    void reload() { if (snapshot_.getSize() == 0) return; stopPump(); instance_->setStateInformation(snapshot_.getData(),static_cast<int>(snapshot_.getSize())); startPump(); }
    AudioPluginFormatManager formats_;
    std::unique_ptr<AudioPluginInstance> instance_;
    SyntheticPlayhead playhead_;
    std::unique_ptr<ProbeWindow> window_;
    std::jthread pump_;
    std::atomic<bool> playing_{true},seek_{},timing_{true};
    std::atomic<double> bpm_{120}; std::atomic<int> meter_{4}; std::atomic<float> peak_{};
    std::int64_t hostFrame_{},audioFrame_{};
    String format_; File output_; MemoryBlock snapshot_;
};
}
START_JUCE_APPLICATION(HostApplication)
