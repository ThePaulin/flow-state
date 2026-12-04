#pragma once
#include "State/CompositionWorker.h"
#include "Midi/MidiExporter.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <deque>
namespace voice_midi {
struct ExportArtifact {
    juce::File file;
    std::uint64_t revision{}, profileRevision{};
    std::size_t bytes{}, repairs{};
    mutable std::atomic<bool> retained{};
    // References exist only on application/worker threads. Files exposed to a
    // native drag survive instance destruction for lazy host reads.
    ~ExportArtifact() { if (!retained.load()) file.deleteFile(); }
};
enum class SaveStatus { Idle, Writing, Saved, Failed };
class ExportWorker {
public:
    ExportWorker();
    ~ExportWorker();
    void request(std::shared_ptr<const PreparedComposition>,MidiExportProfile,std::uint64_t profileRevision);
    void cancel();
    std::shared_ptr<const ExportArtifact> latest() const;
    bool failed() const noexcept { return failed_.load(); }
    bool save(std::shared_ptr<const ExportArtifact>,juce::File);
    SaveStatus saveStatus() const noexcept { return saveStatus_.load(); }
private:
    struct Job { std::shared_ptr<const PreparedComposition> composition; MidiExportProfile profile; std::uint64_t profileRevision{}, generation{}; };
    struct SaveJob { std::shared_ptr<const ExportArtifact> artifact; juce::File destination; };
    void run(std::stop_token);
    std::shared_ptr<ExportArtifact> write(const Job&);
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::optional<Job> pending_;
    std::deque<SaveJob> saves_;
    std::uint64_t generation_{};
    std::shared_ptr<const ExportArtifact> latest_;
    juce::File directory_;
    std::atomic<bool> failed_{};
    std::atomic<SaveStatus> saveStatus_{SaveStatus::Idle};
    std::jthread thread_;
};
}
