#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace voice_midi {
// The wrapper must deliver input even with plugin Monitor Off. Device selection
// and permission handling remain in JUCE; the plugin never opens its own device.
class StandaloneApp final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return JucePlugin_Name; }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void anotherInstanceStarted(const juce::String&) override {}
    void initialise(const juce::String& commandLine) override {
        auto holder = std::make_unique<juce::StandalonePluginHolder>(nullptr, false);
        holder->getMuteInputValue().setValue(false);
        // Explicit local state loading supports repeatable synthetic UI checks
        // without recording a microphone or embedding demo notes in normal use.
        const auto args = juce::StringArray::fromTokens(commandLine,true);
        for (int i = 0; i+1 < args.size(); ++i) if (args[i] == "--state") {
            const juce::File file(args[i+1].unquoted());
            juce::MemoryBlock bytes;
            if (file.getSize() > 0 && file.getSize() <= 8*1024*1024 && file.loadFileAsData(bytes))
                holder->processor->setStateInformation(bytes.getData(),static_cast<int>(bytes.getSize()));
        }
        window_ = std::make_unique<juce::StandaloneFilterWindow>(getApplicationName(), juce::Colour{0xff24282d}, std::move(holder));
        window_->setVisible(true);
    }
    void shutdown() override { window_.reset(); }
    void systemRequestedQuit() override { quit(); }
private:
    std::unique_ptr<juce::StandaloneFilterWindow> window_;
};
}
START_JUCE_APPLICATION(voice_midi::StandaloneApp)
