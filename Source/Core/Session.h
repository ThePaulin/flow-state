#pragma once
#include "Clip.h"
#include "Capture/CaptureController.h"
#include "Theory/Scale.h"
#include <array>
#include <memory>
#include <optional>
#include <span>
namespace voice_midi {
enum class Grid { Quarter, Eighth, Sixteenth, ThirtySecond, EighthTriplet, SixteenthTriplet };
enum class CreativeMode { Melody, Third, Sixth, Triad };
enum class ExportSelection { All, Melody, Generated };
enum class NoteView { Source, Processed, Overlay };
struct MusicalSettings {
    std::optional<Key> key;
    bool scaleFit{};
    Grid grid{Grid::Sixteenth};
    double strength{.5};
    bool quantizeEnd{};
    double playbackRate{1};
    CreativeMode creative{CreativeMode::Melody};
    bool descending{}, drop2{};
    int inversion{}, registerLow{36}, registerHigh{96};
    std::array<bool, 4> muted{}, solo{};
    ExportSelection exportSelection{ExportSelection::All};
};
struct EditableNote { Note note; std::uint64_t sourceId{}; bool keepPitch{}; };
struct ViewSettings {
    NoteView mode{NoteView::Overlay};
    std::uint64_t selectedId{}; // Primary note for the numeric inspector.
    double zoom{1};
    int lowPitch{36}, highPitch{96};
    std::vector<std::uint64_t> selectedIds; // Sorted source-edit IDs, bounded by maxSourceNotes.
    std::span<const std::uint64_t> selection() const noexcept {
        // Empty storage with a primary is the legacy/single-note spelling.
        if (selectedIds.empty() && selectedId != 0) return {&selectedId,1};
        return selectedIds;
    }
};
struct Session {
    // All shared ownership and reclamation stays outside the audio callback.
    std::shared_ptr<const Clip> raw;
    std::vector<EditableNote> edits;
    MusicalSettings music;
    CaptureConfig capture;
    ViewSettings view;
    double previewDb{-12}, monitorDb{-6};
    bool monitorEnabled{}, loop{};
    std::uint64_t revision{1};
};
double gridBeats(Grid) noexcept;
bool validSettings(const MusicalSettings&) noexcept;
bool validateSession(const Session&);
Session sessionFromClip(Clip);
enum class Repair { Boundary, CollisionDropped, OverlapTrimmed, ChromaticOmitted, RegisterOmitted };
struct RenderWarning { std::uint64_t sourceId{}; Repair reason{}; };
struct RenderResult { Clip clip; std::vector<RenderWarning> warnings; bool valid{}; };
RenderResult render(const Session&);
struct KeyCandidate { Key key; double score{}; };
struct KeySuggestions { std::array<KeyCandidate, 3> candidates{}; double gap{}; bool insufficient{true}, ambiguous{true}; };
KeySuggestions suggestKeys(const Clip&);
// Group commands are atomic: reject the entire change when any selected note
// would leave the source clip/MIDI range. Callers commit one undo command.
bool moveNotes(Session&, std::span<const std::uint64_t>, double displayedBeatDelta, int semitoneDelta);
bool resizeNotes(Session&, std::span<const std::uint64_t>, double displayedEndDelta);
bool deleteNotes(Session&, std::span<const std::uint64_t>);
bool moveNote(Session&, std::uint64_t, double displayedBeatDelta, int semitoneDelta);
bool resizeNote(Session&, std::uint64_t, double displayedEndDelta);
bool splitNote(Session&, std::uint64_t, double displayedBeat);
bool splitSourceNote(Session&, std::uint64_t, QuarterNotes);
enum class VelocityMode { Measured, Fixed100, Normalize };
bool setVelocityMode(Session&, VelocityMode);
bool deleteNote(Session&, std::uint64_t);
class SessionHistory {
public:
    void commit(const Session& previous);
    bool undo(Session&);
    bool redo(Session&);
    void clear() { undo_.clear(); redo_.clear(); }
    bool canUndo() const noexcept { return !undo_.empty(); }
    bool canRedo() const noexcept { return !redo_.empty(); }
private:
    static constexpr std::size_t chunkSize = 64;
    using EditChunk = std::vector<EditableNote>;
    struct Entry {
        Session metadata; // Edit storage is held by immutable shared chunks.
        std::vector<std::shared_ptr<const EditChunk>> edits;
        std::shared_ptr<const std::vector<std::uint64_t>> selectedIds;
    };
    static Entry snapshot(const Session&, const Entry* previous);
    static Session restore(const Entry&);
    static bool transfer(std::vector<Entry>& from,std::vector<Entry>& to,Session&);
    std::vector<Entry> undo_, redo_;
};
}
