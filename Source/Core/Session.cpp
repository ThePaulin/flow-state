#include "Session.h"
#include "Theory/Voicing.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <set>
namespace voice_midi {
namespace {
bool idValid(std::uint64_t id) { return id > 0 && id <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max() / 4 - 1); }
void order(std::vector<EditableNote>& notes) {
    std::sort(notes.begin(), notes.end(), [](const auto& a, const auto& b) { return a.note.start.value != b.note.start.value ? a.note.start.value < b.note.start.value : a.note.id < b.note.id; });
}
auto findNote(Session& s, std::uint64_t id) { return std::find_if(s.edits.begin(), s.edits.end(), [id](const auto& n) { return n.note.id == id; }); }
int fit(int pitch, const Scale& scale) {
    for (int d = 0; d <= 127; ++d) {
        if (scale.containsMidiPitch(pitch - d)) return pitch - d;
        if (scale.containsMidiPitch(pitch + d)) return pitch + d;
    }
    return pitch;
}
}
double gridBeats(Grid grid) noexcept {
    switch (grid) {
        case Grid::Quarter: return 1;
        case Grid::Eighth: return .5;
        case Grid::Sixteenth: return .25;
        case Grid::ThirtySecond: return .125;
        case Grid::EighthTriplet: return 1.0 / 3;
        case Grid::SixteenthTriplet: return 1.0 / 6;
    }
    return 0;
}
bool validSettings(const MusicalSettings& m) noexcept {
    return (!m.key || Scale::create(m.key->tonic, m.key->mode).has_value()) && (!m.scaleFit || m.key.has_value())
        && gridBeats(m.grid) > 0 && std::isfinite(m.strength) && m.strength >= 0 && m.strength <= 1
        && (m.playbackRate == .5 || m.playbackRate == 1 || m.playbackRate == 2)
        && (m.creative == CreativeMode::Melody || m.creative == CreativeMode::Third || m.creative == CreativeMode::Sixth || m.creative == CreativeMode::Triad)
        && (m.creative == CreativeMode::Melody || m.key.has_value())
        && m.inversion >= 0 && m.inversion <= 2 && m.registerLow >= 0 && m.registerHigh <= 127 && m.registerLow <= m.registerHigh
        && (m.exportSelection == ExportSelection::All || m.exportSelection == ExportSelection::Melody || m.exportSelection == ExportSelection::Generated);
}
bool validateSession(const Session& s) {
    if (!idValid(s.revision) || !validSettings(s.music) || !isSupported(s.capture.tempo) || !captureLength(s.capture.bars, s.capture.meter)
        || s.capture.inputChannel < 0 || s.capture.inputChannel > 1 || !std::isfinite(s.previewDb) || s.previewDb < -60 || s.previewDb > 0
        || !std::isfinite(s.monitorDb) || s.monitorDb < -60 || s.monitorDb > 0 || !std::isfinite(s.view.zoom) || s.view.zoom < 1 || s.view.zoom > 8
        || s.view.lowPitch < 0 || s.view.highPitch > 127 || s.view.lowPitch >= s.view.highPitch
        || (s.view.mode != NoteView::Source && s.view.mode != NoteView::Processed && s.view.mode != NoteView::Overlay)
        || s.edits.size() > maxSourceNotes) return false;
    if (!s.raw) return s.edits.empty() && s.view.selectedId == 0 && s.view.selectedIds.empty();
    if (!validate(*s.raw, ClipKind::SourceMelody) || !idValid(s.raw->takeId)
        || s.raw->length.value > captureLength(16,s.raw->meter)->value) return false;
    std::set<std::uint64_t> rawIds, editIds;
    for (const auto& n : s.raw->notes) { if (!idValid(n.id)) return false; rawIds.insert(n.id); }
    Clip edited = *s.raw; edited.notes.clear();
    for (const auto& e : s.edits) {
        if (!idValid(e.note.id) || e.note.voice != 0 || !editIds.insert(e.note.id).second || (e.sourceId != 0 && !rawIds.contains(e.sourceId))) return false;
        edited.notes.push_back(e.note);
    }
    const auto selection = s.view.selection();
    if (selection.size() > maxSourceNotes || !std::is_sorted(selection.begin(),selection.end())
        || std::adjacent_find(selection.begin(),selection.end()) != selection.end()) return false;
    for (auto id : selection) if (!editIds.contains(id)) return false;
    if (!selection.empty() && !std::binary_search(selection.begin(),selection.end(),s.view.selectedId)) return false;
    return validate(edited, ClipKind::Rendered) && (s.view.selectedId == 0 || editIds.contains(s.view.selectedId));
}
Session sessionFromClip(Clip clip) {
    Session s; s.capture.tempo = clip.tempo; s.capture.meter = clip.meter; s.raw = std::make_shared<const Clip>(std::move(clip));
    for (const auto& n : s.raw->notes) s.edits.push_back({n, n.id, false});
    if (!s.edits.empty()) {
        int low = 127, high = 0;
        for (const auto& e : s.edits) { low = std::min(low,e.note.pitch); high = std::max(high,e.note.pitch); }
        s.view.lowPitch = std::max(0,low-6); s.view.highPitch = std::min(127,high+6);
    }
    return s;
}
RenderResult render(const Session& s) {
    RenderResult r;
    if (!validateSession(s)) return r;
    if (!s.raw) { r.valid = true; return r; }
    r.clip = {s.raw->takeId, s.revision, s.raw->tempo, {s.raw->length.value / s.music.playbackRate}, {}};
    r.clip.meter = s.raw->meter;
    const auto scale = s.music.key ? Scale::create(s.music.key->tonic, s.music.key->mode) : std::nullopt;
    const double step = gridBeats(s.music.grid);
    const auto quantize = [&](double t) { return t + s.music.strength * (step * std::floor(t / step + .5) - t); };
    std::vector<Note> melody; melody.reserve(s.edits.size());
    for (const auto& edit : s.edits) {
        auto n = edit.note; n.id = edit.note.id * 4;
        if (s.music.scaleFit && !edit.keepPitch) n.pitch = fit(n.pitch, *scale);
        const double duration = n.end.value - n.start.value;
        const double start = quantize(n.start.value);
        const double end = s.music.quantizeEnd ? quantize(n.end.value) : start + duration;
        n.start.value = std::clamp(start, 0.0, s.raw->length.value);
        n.end.value = std::clamp(end, n.start.value, s.raw->length.value);
        if (n.end.value <= n.start.value) { r.warnings.push_back({edit.note.id, Repair::Boundary}); continue; }
        if (n.end.value - n.start.value < 1.0 / 960) n.end.value = std::min(s.raw->length.value, n.start.value + 1.0 / 960);
        if (n.start.value != start || n.end.value != end) r.warnings.push_back({edit.note.id, Repair::Boundary});
        melody.push_back(n);
    }
    std::sort(melody.begin(), melody.end(), [](const auto& a, const auto& b) {
        if (a.start.value != b.start.value) return a.start.value < b.start.value;
        if (a.confidence != b.confidence) return a.confidence > b.confidence;
        return a.id < b.id;
    });
    std::vector<Note> repaired; repaired.reserve(melody.size());
    for (auto n : melody) {
        if (!repaired.empty() && std::abs(n.start.value - repaired.back().start.value) < 1e-12) { r.warnings.push_back({n.id / 4, Repair::CollisionDropped}); continue; }
        if (!repaired.empty() && repaired.back().end.value > n.start.value) {
            repaired.back().end.value = n.start.value; r.warnings.push_back({repaired.back().id / 4, Repair::OverlapTrimmed});
        }
        repaired.push_back(n);
    }
    std::set<std::uint64_t> locked;
    for (const auto& e : s.edits) if (e.keepPitch) locked.insert(e.note.id);
    for (auto n : repaired) {
        n.start.value /= s.music.playbackRate; n.end.value /= s.music.playbackRate;
        if (s.music.creative == CreativeMode::Melody) { r.clip.notes.push_back(n); continue; }
        if (!scale->containsMidiPitch(n.pitch) || locked.contains(n.id/4)) {
            r.clip.notes.push_back(n); r.warnings.push_back({n.id/4,Repair::ChromaticOmitted}); continue;
        }
        const int generatedVelocity = std::clamp(static_cast<int>(std::lround(.8*n.velocity)),1,127);
        if (s.music.creative == CreativeMode::Triad) {
            const auto chord = diatonicTriad(n.pitch,*s.music.key,s.music.inversion,s.music.drop2,s.music.registerLow,s.music.registerHigh);
            if (!chord) { r.clip.notes.push_back(n); r.warnings.push_back({n.id/4,Repair::RegisterOmitted}); continue; }
            for (int role = 0; role < 3; ++role) { auto voice = n; voice.id += static_cast<unsigned>(role); voice.voice = role; voice.pitch = (*chord)[static_cast<std::size_t>(role)]; if (role > 0) voice.velocity = generatedVelocity; r.clip.notes.push_back(voice); }
        } else {
            r.clip.notes.push_back(n);
            const int steps = (s.music.creative == CreativeMode::Third ? 2 : 5)*(s.music.descending ? -1 : 1);
            const auto pitch = diatonicHarmony(n.pitch,*s.music.key,steps,s.music.registerLow,s.music.registerHigh);
            if (!pitch) { r.warnings.push_back({n.id/4,Repair::RegisterOmitted}); continue; }
            ++n.id; n.voice = 1; n.pitch = *pitch; n.velocity = generatedVelocity; r.clip.notes.push_back(n);
        }
    }
    const bool anySolo = std::any_of(s.music.solo.begin(),s.music.solo.end(),[](bool solo) { return solo; });
    std::erase_if(r.clip.notes,[&](const auto& n) { return s.music.muted[static_cast<std::size_t>(n.voice)] || (anySolo && !s.music.solo[static_cast<std::size_t>(n.voice)]); });
    r.valid = static_cast<bool>(validate(r.clip, ClipKind::Rendered)); return r;
}
KeySuggestions suggestKeys(const Clip& raw) {
    KeySuggestions result;
    if (!validate(raw, ClipKind::SourceMelody)) return result;
    std::array<double, 12> histogram{}; std::size_t reliable = 0;
    for (const auto& n : raw.notes) if (n.confidence >= .65) {
        histogram[static_cast<std::size_t>(n.pitch % 12)] += (n.end.value - n.start.value) * n.confidence; ++reliable;
    }
    result.insufficient = reliable < 4 || std::count_if(histogram.begin(), histogram.end(), [](double x) { return x > 0; }) < 3;
    constexpr std::array<double, 12> major{6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88};
    constexpr std::array<double, 12> minor{6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17};
    const double mean = std::accumulate(histogram.begin(), histogram.end(), 0.0) / 12;
    std::array<KeyCandidate, 24> candidates{};
    for (int tonic = 0; tonic < 12; ++tonic) for (int mode = 0; mode < 2; ++mode) {
        const auto& profile = mode == 0 ? major : minor;
        const double profileMean = std::accumulate(profile.begin(), profile.end(), 0.0) / 12;
        double sum = 0, aa = 0, bb = 0;
        for (int pc = 0; pc < 12; ++pc) {
            const double a = histogram[static_cast<std::size_t>(pc)] - mean;
            const double b = profile[static_cast<std::size_t>((pc - tonic + 12) % 12)] - profileMean;
            sum += a * b; aa += a * a; bb += b * b;
        }
        candidates[static_cast<std::size_t>(tonic * 2 + mode)] = {{tonic, mode == 0 ? ScaleMode::Major : ScaleMode::NaturalMinor}, aa > 1e-20 && bb > 1e-20 ? sum / std::sqrt(aa * bb) : 0};
    }
    std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) { return a.score > b.score; });
    std::copy_n(candidates.begin(), 3, result.candidates.begin()); result.gap = candidates[0].score - candidates[1].score;
    result.ambiguous = result.insufficient || result.gap < .10; return result;
}
bool moveNotes(Session& s, std::span<const std::uint64_t> ids, double displayedDelta, int pitchDelta) {
    if (!s.raw || ids.empty() || ids.size() > maxSourceNotes || !std::isfinite(displayedDelta)
        || !validSettings(s.music) || pitchDelta < -127 || pitchDelta > 127) return false;
    const std::set<std::uint64_t> selected(ids.begin(),ids.end());
    if (selected.size() != ids.size()) return false;
    const double delta = displayedDelta*s.music.playbackRate;
    if (!std::isfinite(delta)) return false;
    std::size_t found = 0;
    for (const auto& edit : s.edits) if (selected.contains(edit.note.id)) {
        const auto& n = edit.note; ++found;
        if (n.start.value+delta < 0 || n.end.value+delta > s.raw->length.value || n.pitch+pitchDelta < 0 || n.pitch+pitchDelta > 127) return false;
    }
    if (found != selected.size()) return false;
    for (auto& edit : s.edits) if (selected.contains(edit.note.id)) {
        edit.note.start.value += delta; edit.note.end.value += delta; edit.note.pitch += pitchDelta;
    }
    order(s.edits); return true;
}
bool moveNote(Session& s, std::uint64_t id, double displayedDelta, int pitchDelta) { return moveNotes(s,{&id,1},displayedDelta,pitchDelta); }
bool resizeNotes(Session& s, std::span<const std::uint64_t> ids, double displayedDelta) {
    if (!s.raw || ids.empty() || ids.size() > maxSourceNotes || !std::isfinite(displayedDelta) || !validSettings(s.music)) return false;
    const std::set<std::uint64_t> selected(ids.begin(),ids.end());
    if (selected.size() != ids.size()) return false;
    const double delta = displayedDelta*s.music.playbackRate;
    if (!std::isfinite(delta)) return false;
    std::size_t found = 0;
    for (const auto& edit : s.edits) if (selected.contains(edit.note.id)) {
        ++found; const double end = edit.note.end.value+delta;
        if (end <= edit.note.start.value || end > s.raw->length.value) return false;
    }
    if (found != selected.size()) return false;
    for (auto& edit : s.edits) if (selected.contains(edit.note.id)) edit.note.end.value += delta;
    return true;
}
bool resizeNote(Session& s, std::uint64_t id, double displayedDelta) { return resizeNotes(s,{&id,1},displayedDelta); }
bool splitSourceNote(Session& s, std::uint64_t id, QuarterNotes beat) {
    if (!s.raw || s.edits.size() >= maxSourceNotes || !std::isfinite(beat.value)) return false;
    auto it = findNote(s, id); if (it == s.edits.end()) return false;
    const double sourceBeat = beat.value;
    if (sourceBeat <= it->note.start.value || sourceBeat >= it->note.end.value) return false;
    std::uint64_t newId = 1;
    for (const auto& e : s.edits) newId = std::max(newId, e.note.id + 1);
    for (const auto& n : s.raw->notes) newId = std::max(newId, n.id + 1);
    if (!idValid(newId)) return false;
    auto child = *it; child.note.id = newId; child.note.start.value = sourceBeat;
    it->note.end.value = sourceBeat; s.edits.push_back(child); order(s.edits); return true;
}
bool splitNote(Session& s, std::uint64_t id, double displayedBeat) {
    if (!s.raw || !validSettings(s.music) || !std::isfinite(displayedBeat)) return false;
    const auto it = findNote(s,id); if (it == s.edits.end()) return false;
    // Derive the displayed onset before voice filtering. A muted/soloed root is
    // still editable; splitting must not depend on an audible rendered voice.
    const double sourceStart = it->note.start.value;
    const double step = gridBeats(s.music.grid);
    const double quantized = sourceStart+s.music.strength*(step*std::floor(sourceStart/step+.5)-sourceStart);
    const double renderedStart = std::clamp(quantized,0.0,s.raw->length.value)/s.music.playbackRate;
    return splitSourceNote(s,id,{sourceStart+(displayedBeat-renderedStart)*s.music.playbackRate});
}
bool setVelocityMode(Session& s, VelocityMode mode) {
    if (!s.raw || (mode != VelocityMode::Measured && mode != VelocityMode::Fixed100 && mode != VelocityMode::Normalize)) return false;
    int low = 127, high = 1;
    std::map<std::uint64_t,int> measured;
    for (const auto& n : s.raw->notes) { low = std::min(low,n.velocity); high = std::max(high,n.velocity); measured.emplace(n.id,n.velocity); }
    for (auto& edit : s.edits) {
        if (mode == VelocityMode::Fixed100) { edit.note.velocity = 100; continue; }
        if (const auto raw = measured.find(edit.sourceId); raw != measured.end())
            edit.note.velocity = mode == VelocityMode::Measured ? raw->second : (high == low ? 100 : std::clamp(static_cast<int>(std::lround(40.+70.*(raw->second-low)/(high-low))),1,127));
    }
    return true;
}
bool deleteNote(Session& s, std::uint64_t id) {
    return deleteNotes(s,{&id,1});
}
bool deleteNotes(Session& s, std::span<const std::uint64_t> ids) {
    if (!s.raw || ids.empty() || ids.size() > maxSourceNotes) return false;
    const std::set<std::uint64_t> selected(ids.begin(),ids.end());
    if (selected.size() != ids.size()) return false;
    const auto found = std::count_if(s.edits.begin(),s.edits.end(),[&](const auto& e) { return selected.contains(e.note.id); });
    if (static_cast<std::size_t>(found) != selected.size()) return false;
    std::erase_if(s.edits,[&](const auto& e) { return selected.contains(e.note.id); });
    std::erase_if(s.view.selectedIds,[&](auto id) { return selected.contains(id); });
    if (selected.contains(s.view.selectedId)) s.view.selectedId = s.view.selectedIds.empty() ? 0 : s.view.selectedIds.front();
    return true;
}
void SessionHistory::commit(const Session& previous) {
    auto entry = snapshot(previous,undo_.empty() ? nullptr : &undo_.back());
    undo_.push_back(std::move(entry));
    if (undo_.size() > 64) undo_.erase(undo_.begin());
    redo_.clear();
}
SessionHistory::Entry SessionHistory::snapshot(const Session& s,const Entry* previous) {
    Entry result; result.metadata = s;
    std::vector<EditableNote>{}.swap(result.metadata.edits);
    if (previous && previous->selectedIds && *previous->selectedIds == s.view.selectedIds)
        result.selectedIds = previous->selectedIds;
    else result.selectedIds = std::make_shared<const std::vector<std::uint64_t>>(s.view.selectedIds);
    std::vector<std::uint64_t>{}.swap(result.metadata.view.selectedIds);
    const auto equal = [](const EditableNote& a,const EditableNote& b) {
        const auto& x = a.note; const auto& y = b.note;
        const auto bits = [](double value) { return std::bit_cast<std::uint64_t>(value); };
        return a.sourceId == b.sourceId && a.keepPitch == b.keepPitch && x.id == y.id
            && bits(x.start.value) == bits(y.start.value) && bits(x.end.value) == bits(y.end.value)
            && x.pitch == y.pitch && x.velocity == y.velocity && x.voice == y.voice && bits(x.confidence) == bits(y.confidence);
    };
    result.edits.reserve((s.edits.size()+chunkSize-1)/chunkSize);
    for (std::size_t offset = 0; offset < s.edits.size(); offset += chunkSize) {
        const auto begin = s.edits.begin()+static_cast<std::ptrdiff_t>(offset);
        const auto end = begin+static_cast<std::ptrdiff_t>(std::min(chunkSize,s.edits.size()-offset));
        const auto index = offset/chunkSize;
        if (previous && index < previous->edits.size()
            && std::equal(begin,end,previous->edits[index]->begin(),previous->edits[index]->end(),equal))
            result.edits.push_back(previous->edits[index]);
        else result.edits.push_back(std::make_shared<const EditChunk>(begin,end));
    }
    return result;
}
Session SessionHistory::restore(const Entry& entry) {
    Session result = entry.metadata;
    result.view.selectedIds = *entry.selectedIds;
    std::size_t size{}; for (const auto& chunk : entry.edits) size += chunk->size();
    result.edits.reserve(size);
    for (const auto& chunk : entry.edits) result.edits.insert(result.edits.end(),chunk->begin(),chunk->end());
    return result;
}
bool SessionHistory::transfer(std::vector<Entry>& from,std::vector<Entry>& to,Session& s) {
    if (from.empty()) return false;
    // Finish allocating both directions before mutating either history or state.
    auto restored = restore(from.back());
    auto current = snapshot(s,&from.back());
    to.push_back(std::move(current)); s = std::move(restored); from.pop_back();
    return true;
}
bool SessionHistory::undo(Session& s) { return transfer(undo_,redo_,s); }
bool SessionHistory::redo(Session& s) { return transfer(redo_,undo_,s); }
}
