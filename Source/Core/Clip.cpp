#include "Clip.h"
#include "MusicalTime.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace voice_midi {
ClipValidation validate(const Clip& clip, ClipKind kind) {
    const auto validId = [](std::uint64_t id) {
        return id > 0 && id <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    };
    if (!validId(clip.takeId) || !validId(clip.revision)) return {ClipError::InvalidIdentity, 0};
    const bool source = kind == ClipKind::SourceMelody;
    if (kind != ClipKind::SourceMelody && kind != ClipKind::Rendered) return {ClipError::InvalidNote, 0};
    const double maxSeconds = source ? 96.0 : maxClipSeconds;
    if (!isSupported(clip.tempo) || !isSupported(clip.meter) || !std::isfinite(clip.length.value) || clip.length.value <= 0.0
        || clip.length.value > maxSeconds * clip.tempo.bpm / 60.0) return {ClipError::InvalidLength, 0};
    if (clip.notes.size() > (source ? maxSourceNotes : maxRenderedNotes)) return {ClipError::CapacityExceeded, 0};
    std::vector<std::uint64_t> ids;
    ids.reserve(clip.notes.size());
    for (std::size_t i = 0; i < clip.notes.size(); ++i) {
        const auto& n = clip.notes[i];
        if (!validId(n.id) || !std::isfinite(n.start.value) || !std::isfinite(n.end.value)
            || n.start.value < 0.0 || n.end.value <= n.start.value || n.end.value > clip.length.value
            || n.pitch < 0 || n.pitch > 127 || n.velocity < 1 || n.velocity > 127
            || n.voice < 0 || n.voice > 3 || (source && n.voice != 0)
            || !std::isfinite(n.confidence) || n.confidence < 0.0 || n.confidence > 1.0)
            return {ClipError::InvalidNote, i};
        if (i > 0 && n.start.value < clip.notes[i - 1].start.value) return {ClipError::Unordered, i};
        if (source && i > 0 && n.start.value < clip.notes[i - 1].end.value) return {ClipError::SourceOverlap, i};
        ids.push_back(n.id);
    }
    std::sort(ids.begin(), ids.end());
    if (std::adjacent_find(ids.begin(), ids.end()) != ids.end()) return {ClipError::DuplicateId, 0};
    return {};
}
}
