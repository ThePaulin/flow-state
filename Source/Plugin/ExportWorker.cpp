#include "ExportWorker.h"
#include "ExportCache.h"
#include <cerrno>
#include <limits>
#if JUCE_WINDOWS
// Keep SDK min/max macros from expanding standard-library numeric limits.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <process.h>
#else
#include <unistd.h>
#include <signal.h>
#endif
namespace voice_midi {
namespace {
int processId() {
#if JUCE_WINDOWS
    return _getpid();
#else
    return static_cast<int>(getpid());
#endif
}
bool processMayBeAlive(int pid) {
#if JUCE_WINDOWS
    auto handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,static_cast<DWORD>(pid));
    if (handle == nullptr) return GetLastError() != ERROR_INVALID_PARAMETER;
    DWORD code{}; const bool alive = !GetExitCodeProcess(handle,&code) || code == STILL_ACTIVE; CloseHandle(handle); return alive;
#else
    if (kill(pid,0) == 0) return true;
    return errno != ESRCH;
#endif
}
}
void export_cache::cleanStale(const juce::File& root,juce::Time now,bool (*processMayBeAlive)(int)) {
    const auto cutoff = now - juce::RelativeTime::days(7);
    int directories = 0;
    for (const auto& entry : juce::RangedDirectoryIterator(root,false,"instance-*",juce::File::findDirectories)) {
        if (++directories > 128) break; // Bound maintenance work at each launch.
        const auto directory = entry.getFile();
        if (directory.isSymbolicLink() || directory.getLastModificationTime() >= cutoff) continue;
        const auto marker = directory.getChildFile("owner.txt");
        if (marker.isSymbolicLink() || marker.getSize() > 128) continue;
        const auto text = marker.loadFileAsString();
        // JUCE's default text writer used CRLF in existing cache markers on all
        // platforms. Accept those markers as well as the explicit LF format.
        if (!text.startsWith("VoiceMidiExportCacheV1\n") && !text.startsWith("VoiceMidiExportCacheV1\r\n")) continue;
        const auto pid64 = text.fromFirstOccurrenceOf("\n",false,false).trim().getLargeIntValue();
        if (pid64 <= 1 || pid64 > std::numeric_limits<int>::max() || processMayBeAlive(static_cast<int>(pid64))) continue;
        int files = 0;
        for (const auto& child : juce::RangedDirectoryIterator(directory,false,"Voice-to-MIDI-r*-p*-g*.mid",juce::File::findFiles)) {
            if (++files > 128) break;
            const auto file = child.getFile();
            if (!file.isSymbolicLink() && file.getLastModificationTime() < cutoff) file.deleteFile();
        }
        bool onlyMarker = true;
        for (const auto& child : juce::RangedDirectoryIterator(directory,false))
            if (child.getFile() != marker) { onlyMarker = false; break; }
        if (onlyMarker) { marker.deleteFile(); directory.deleteFile(); }
    }
}
namespace {
bool validFile(const juce::File& file) {
    if (file.getSize() <= 0 || file.getSize() > static_cast<juce::int64>(maxStateBytes)) return false;
    juce::FileInputStream input(file);
    juce::MidiFile parsed;
    return input.openedOk() && parsed.readFrom(input) && parsed.getTimeFormat() == midiPpq;
}
}
ExportWorker::ExportWorker()
    : directory_(juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("flowstate-voice-midi").getChildFile("instance-"+juce::Uuid{}.toString())),
      thread_([this](std::stop_token stop) { run(stop); }) {}
ExportWorker::~ExportWorker() { thread_.request_stop(); wake_.notify_all(); if (thread_.joinable()) thread_.join(); }
void ExportWorker::request(std::shared_ptr<const PreparedComposition> composition,MidiExportProfile profile,std::uint64_t profileRevision) {
    std::lock_guard lock(mutex_); pending_ = Job{std::move(composition),profile,profileRevision,++generation_}; failed_.store(false); wake_.notify_one();
}
void ExportWorker::cancel() { std::lock_guard lock(mutex_); ++generation_; pending_.reset(); latest_.reset(); }
std::shared_ptr<const ExportArtifact> ExportWorker::latest() const { std::lock_guard lock(mutex_); return latest_; }
bool ExportWorker::save(std::shared_ptr<const ExportArtifact> artifact,juce::File destination) {
    if (!artifact) return false;
    std::lock_guard lock(mutex_); if (saves_.size() >= 8) return false;
    saves_.push_back({std::move(artifact),std::move(destination)}); saveStatus_.store(SaveStatus::Writing); wake_.notify_one(); return true;
}
std::shared_ptr<ExportArtifact> ExportWorker::write(const Job& job) {
    if (!job.composition || !job.composition->session.raw) return {};
    const auto midi = makeMidiFile(job.composition->rendered.clip,job.profile);
    if (!midi.valid) return {};
    static std::once_flag cleanOnce;
    std::call_once(cleanOnce,[&] { export_cache::cleanStale(directory_.getParentDirectory(),juce::Time::getCurrentTime(),processMayBeAlive); });
    if (directory_.createDirectory().failed()) return {};
    if (!directory_.getChildFile("owner.txt").replaceWithText("VoiceMidiExportCacheV1\n"+juce::String(processId()),false,false,"\n")) return {};
    auto artifact = std::make_shared<ExportArtifact>();
    artifact->revision = job.composition->session.revision; artifact->profileRevision = job.profileRevision; artifact->bytes = midi.bytes.size(); artifact->repairs = midi.repairs;
    artifact->file = directory_.getChildFile("Voice-to-MIDI-r"+juce::String(artifact->revision)+"-p"+juce::String(artifact->profileRevision)+"-g"+juce::String(job.generation)+".mid");
    juce::TemporaryFile temporary(artifact->file);
    {
        auto output = temporary.getFile().createOutputStream();
        if (!output || !output->write(midi.bytes.data(),midi.bytes.size())) return {};
        output->flush(); if (output->getStatus().failed()) return {};
    }
    if (!validFile(temporary.getFile()) || !temporary.overwriteTargetFileWithTemporary()) return {};
    return artifact;
}
void ExportWorker::run(std::stop_token stop) {
    for (;;) {
        std::optional<Job> job; std::optional<SaveJob> save;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock,[&] { return stop.stop_requested() || pending_.has_value() || !saves_.empty(); });
            if (stop.stop_requested()) return;
            if (!saves_.empty()) { save = std::move(saves_.front()); saves_.pop_front(); }
            else { job = std::move(pending_); pending_.reset(); }
        }
        if (save) {
            bool success = false;
            try {
                juce::TemporaryFile temporary(save->destination);
                success = save->artifact->file.copyFileTo(temporary.getFile()) && validFile(temporary.getFile()) && temporary.overwriteTargetFileWithTemporary();
            } catch (...) {}
            saveStatus_.store(success ? SaveStatus::Saved : SaveStatus::Failed);
        } else {
            std::shared_ptr<ExportArtifact> artifact;
            try { artifact = write(*job); } catch (...) {}
            std::lock_guard lock(mutex_);
            if (job->generation == generation_ && !stop.stop_requested()) {
                failed_.store(!artifact); if (artifact) latest_ = std::move(artifact);
            }
        }
    }
}
}
