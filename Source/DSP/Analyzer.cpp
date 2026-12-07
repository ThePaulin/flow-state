#include "Analyzer.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <numeric>
namespace voice_midi {
namespace {
constexpr int filterRadius = 64, filterTaps = filterRadius * 2 + 1, filterPhases = 1024;
double median(std::vector<double>& values) {
    if (values.empty()) return 0;
    const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
    std::nth_element(values.begin(), middle, values.end()); return *middle;
}
double midi(double hz) { return 69 + 12 * std::log2(hz / 440); }
}
PitchFrame detectPitchWindow(std::span<const float, analysisWindow> audio, PitchScratch& scratch, double minHz, double maxHz) {
    PitchFrame result;
    if (!std::isfinite(minHz) || !std::isfinite(maxHz) || minHz < 65 || maxHz > 1200 || minHz >= maxHz) return result;
    double power = 0;
    for (int j = 0; j < analysisWindow; ++j) {
        const double sample = std::isfinite(audio[static_cast<std::size_t>(j)]) ? audio[static_cast<std::size_t>(j)] : 0;
        scratch.frame[static_cast<std::size_t>(j)] = sample; power += sample * sample;
    }
    result.rms = std::sqrt(power / analysisWindow);
    if (result.rms < 1e-5) return result;
    const int minLag = static_cast<int>(std::floor(analysisRate / maxHz));
    const int maxLag = static_cast<int>(std::ceil(analysisRate / minHz));
    // Fixed comparison length makes every lag use the same amount of evidence.
    const int comparison = analysisWindow - maxLag - 1;
    scratch.cmnd[0] = 1;
    double running = 0;
    for (int lag = 1; lag <= maxLag + 1; ++lag) {
        double difference = 0;
        for (int j = 0; j < comparison; ++j) {
            const double delta = scratch.frame[static_cast<std::size_t>(j)] - scratch.frame[static_cast<std::size_t>(j + lag)];
            difference += delta * delta;
        }
        running += difference;
        scratch.cmnd[static_cast<std::size_t>(lag)] = running > 1e-20 ? difference * lag / running : 1;
    }
    int candidate = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag) {
        if (scratch.cmnd[static_cast<std::size_t>(lag)] < scratch.cmnd[static_cast<std::size_t>(candidate)]) candidate = lag;
        if (scratch.cmnd[static_cast<std::size_t>(lag)] < .15
            && scratch.cmnd[static_cast<std::size_t>(lag)] <= scratch.cmnd[static_cast<std::size_t>(lag + 1)]) { candidate = lag; break; }
    }
    const double before = scratch.cmnd[static_cast<std::size_t>(candidate - 1)];
    const double at = scratch.cmnd[static_cast<std::size_t>(candidate)];
    const double after = scratch.cmnd[static_cast<std::size_t>(candidate + 1)];
    const double denominator = before - 2 * at + after;
    double lag = candidate;
    if (std::abs(denominator) > 1e-12) lag += std::clamp(.5 * (before - after) / denominator, -.5, .5);
    const double hz = analysisRate / lag;
    result.periodicity = std::clamp(1 - at, 0.0, 1.0);
    // Half-percent endpoint tolerance covers interpolation error at range limits.
    if (std::isfinite(hz) && hz >= minHz * .995 && hz <= maxHz * 1.005) {
        result.frequency = hz; result.midiPitch = midi(hz);
    }
    return result;
}
namespace {
PitchFrame detect(const std::vector<float>& audio, int center, double minHz, double maxHz, PitchScratch& scratch) {
    std::array<float, analysisWindow> window{};
    for (int j = 0; j < analysisWindow; ++j) {
        const int index = center + j - analysisWindow / 2;
        if (index >= 0 && static_cast<std::size_t>(index) < audio.size()) window[static_cast<std::size_t>(j)] = audio[static_cast<std::size_t>(index)];
    }
    auto result = detectPitchWindow(window, scratch, minHz, maxHz);
    result.time = {center / analysisRate};
    result.padded = center < analysisWindow / 2 || center + analysisWindow / 2 > static_cast<int>(audio.size());
    return result;
}
}
std::vector<float> prepareAudio(std::span<const float> source, SampleRate rate, std::stop_token stop) {
    if (!isSupported(rate) || source.empty() || source.size() > static_cast<std::size_t>(rate.value * 120)) return {};
    double dc = 0;
    for (std::size_t i = 0; i < source.size(); ++i) {
        if ((i % 4096) == 0 && stop.stop_requested()) return {};
        dc += std::isfinite(source[i]) ? source[i] : 0;
    }
    dc /= static_cast<double>(source.size());
    // Project-owned 129-tap Blackman-windowed sinc, 1024 fractional phases.
    // Cutoff is 90% of analysis Nyquist. Centered, noncausal worker filtering
    // compensates its 64-source-sample linear phase delay by construction.
    const double cutoff = .45 * analysisRate / rate.value;
    std::vector<std::array<float, filterTaps>> kernels(filterPhases);
    for (int phase = 0; phase < filterPhases; ++phase) {
        if (stop.stop_requested()) return {};
        const double fraction = static_cast<double>(phase) / filterPhases;
        double sum = 0;
        for (int tap = 0; tap < filterTaps; ++tap) {
            const double x = tap - filterRadius - fraction;
            const double window = .42 + .5 * std::cos(std::numbers::pi * x / (filterRadius + 1))
                + .08 * std::cos(2 * std::numbers::pi * x / (filterRadius + 1));
            const double value = (std::abs(x) < 1e-12 ? 2 * cutoff : std::sin(2 * std::numbers::pi * cutoff * x) / (std::numbers::pi * x)) * window;
            kernels[static_cast<std::size_t>(phase)][static_cast<std::size_t>(tap)] = static_cast<float>(value); sum += value;
        }
        for (auto& coefficient : kernels[static_cast<std::size_t>(phase)]) coefficient = static_cast<float>(coefficient / sum);
    }
    const auto count = static_cast<std::size_t>(std::ceil(static_cast<double>(source.size()) * analysisRate / rate.value));
    std::vector<float> output(count);
    for (std::size_t i = 0; i < count; ++i) {
        if (i % 256 == 0 && stop.stop_requested()) return {};
        const double position = static_cast<double>(i) * rate.value / analysisRate;
        const auto center = static_cast<std::int64_t>(std::floor(position));
        const auto phase = static_cast<std::size_t>((position - static_cast<double>(center)) * filterPhases);
        double value = 0;
        for (int tap = 0; tap < filterTaps; ++tap) {
            const auto index = center + tap - filterRadius;
            if (index >= 0 && static_cast<std::size_t>(index) < source.size()) {
                const float sample = source[static_cast<std::size_t>(index)];
                value += ((std::isfinite(sample) ? sample : 0) - dc) * kernels[phase][static_cast<std::size_t>(tap)];
            }
        }
        output[i] = static_cast<float>(value);
    }
    return output;
}
AnalysisResult analyze(std::span<const float> source, const CaptureMetadata& metadata, std::uint64_t revision,
                       AnalyzerSettings settings, std::stop_token stop, std::atomic<float>* progress) {
    AnalysisResult result;
    result.takeId = metadata.takeId; result.revision = revision;
    if (progress) progress->store(0);
    if (source.size() != static_cast<std::size_t>(metadata.frames.value) || metadata.takeId == 0 || revision == 0
        || !isSupported(metadata.rate) || !isSupported(metadata.config.tempo) || source.empty()
        || !std::isfinite(settings.minHz) || !std::isfinite(settings.maxHz)
        || settings.minHz < 65 || settings.maxHz > 1200 || settings.minHz >= settings.maxHz) {
        result.error = AnalysisError::InvalidInput; return result;
    }
    const auto cancelled = [&] { if (!stop.stop_requested()) return false; result.error = AnalysisError::Cancelled; return true; };
    if (cancelled()) return result;
    auto audio = prepareAudio(source, metadata.rate, stop);
    if (cancelled()) return result;
    if (audio.empty()) { result.error = AnalysisError::InvalidInput; return result; }
    PitchScratch scratch;
    const auto frameCount = (audio.size() + analysisHop - 1) / analysisHop;
    result.frames.reserve(frameCount);
    for (std::size_t i = 0; i < frameCount; ++i) {
        if (cancelled()) return result;
        result.frames.push_back(detect(audio, static_cast<int>(i * analysisHop), settings.minHz, settings.maxHz, scratch));
        if (progress && i % 8 == 0) progress->store(static_cast<float>(i) / static_cast<float>(frameCount));
    }
    // Noise floor is used only when the recording provides a distinct quiet
    // region (>=12 dB contrast); a held tone must not become its own noise floor.
    std::vector<double> levels; levels.reserve(frameCount);
    for (const auto& f : result.frames) levels.push_back(20 * std::log10(std::max(f.rms, 1e-12)));
    std::sort(levels.begin(), levels.end());
    const double floorDb = levels[levels.size() / 10], highDb = levels[levels.size() * 3 / 4];
    const double gateDb = highDb - floorDb > 12 ? std::max(-60.0, floorDb + 10) : -60.0;
    const double gate = std::pow(10.0, gateDb / 20), exitGate = gate * std::pow(10.0, -3.0 / 20);
    int entry = 0, release = 0; bool voiced = false;
    for (std::size_t i = 0; i < frameCount; ++i) {
        auto& f = result.frames[i];
        const bool good = f.frequency > 0 && f.periodicity >= (voiced ? .65 : .80) && f.rms >= (voiced ? exitGate : gate);
        if (good) {
            release = 0;
            if (!voiced && ++entry >= 3) {
                voiced = true;
                for (std::size_t j = i - 2; j < i; ++j) result.frames[j].voiced = true;
            }
            f.voiced = voiced;
        } else {
            entry = 0;
            if (voiced && ++release >= 4) {
                voiced = false;
                for (std::size_t j = i - 3; j < i; ++j) result.frames[j].voiced = false;
            }
            f.voiced = voiced && f.frequency > 0 && f.rms >= exitGate;
        }
    }
    // Bridge at most 30 ms of detector dropout only with agreeing pitches and
    // sustained energy. A real dip/reattack remains a boundary.
    for (std::size_t i = 1; i + 1 < frameCount;) {
        if (result.frames[i].voiced || !result.frames[i - 1].voiced) { ++i; continue; }
        std::size_t end = i;
        while (end < frameCount && !result.frames[end].voiced) ++end;
        if (end < frameCount && end - i <= 3
            && std::abs(result.frames[i - 1].midiPitch - result.frames[end].midiPitch) < .5) {
            const double minimum = std::max(exitGate, .3 * std::min(result.frames[i - 1].rms, result.frames[end].rms));
            bool supported = true;
            for (std::size_t j = i; j < end; ++j) supported = supported && result.frames[j].rms >= minimum;
            if (supported) for (std::size_t j = i; j < end; ++j) {
                result.frames[j].voiced = true;
                result.frames[j].midiPitch = result.frames[i - 1].midiPitch;
            }
        }
        i = end + 1;
    }
    // Five-frame median within voiced runs, never across rests.
    std::vector<double> smoothed(frameCount);
    for (std::size_t i = 0; i < frameCount; ++i) {
        if (!result.frames[i].voiced) continue;
        std::vector<double> pitches;
        const auto begin = i > 2 ? i - 2 : 0;
        for (std::size_t j = i; j > begin && result.frames[j - 1].voiced; --j) pitches.push_back(result.frames[j - 1].midiPitch);
        pitches.push_back(result.frames[i].midiPitch);
        for (std::size_t j = i + 1; j <= i + 2 && j < frameCount && result.frames[j].voiced; ++j) pitches.push_back(result.frames[j].midiPitch);
        smoothed[i] = median(pitches);
    }
    // 5 ms RMS bins refine edges and identify envelope dip/recovery reattacks.
    constexpr std::size_t envelopeHop = 110;
    std::vector<double> envelope((audio.size() + envelopeHop - 1) / envelopeHop);
    for (std::size_t i = 0; i < envelope.size(); ++i) {
        double sum = 0; const auto end = std::min(audio.size(), (i + 1) * envelopeHop);
        for (std::size_t j = i * envelopeHop; j < end; ++j) sum += static_cast<double>(audio[j]) * audio[j];
        envelope[i] = std::sqrt(sum / static_cast<double>(end - i * envelopeHop));
    }
    std::vector<bool> reattack(frameCount);
    for (std::size_t i = 8; i + 8 < envelope.size(); ++i) {
        double before = 0;
        for (std::size_t j = i - 8; j < i; ++j) before = std::max(before, envelope[j]);
        if (before < gate || envelope[i] >= before * .2) continue;
        std::size_t recovery = i + 1;
        while (recovery < i + 8 && envelope[recovery] < before * .5) ++recovery;
        if (recovery >= i + 8) continue;
        const auto frame = (recovery * envelopeHop + analysisHop - 1) / analysisHop;
        if (frame < frameCount) reattack[frame] = true;
        i = recovery;
    }
    const auto append = [&](std::size_t first, std::size_t last) {
        if (last <= first) return;
        std::vector<double> pitches, scores, powers;
        std::size_t voicedFrames = 0;
        for (std::size_t i = first; i < last; ++i) if (result.frames[i].voiced) {
            pitches.push_back(smoothed[i]); scores.push_back(result.frames[i].periodicity); powers.push_back(result.frames[i].rms); ++voicedFrames;
        }
        if (pitches.empty()) return;
        const double representative = median(pitches), periodicity = median(scores), rms = median(powers);
        const double edgeGate = std::max(gate, rms * .10);
        const auto approximateStart = static_cast<std::int64_t>(first * analysisHop);
        const auto approximateEnd = static_cast<std::int64_t>(last * analysisHop);
        auto startBin = static_cast<std::size_t>(std::max<std::int64_t>(0, approximateStart - analysisWindow / 2)) / envelopeHop;
        const auto searchEnd = std::min(envelope.size(), static_cast<std::size_t>(approximateEnd + analysisWindow / 2) / envelopeHop + 1);
        while (startBin < searchEnd && envelope[startBin] < edgeGate) ++startBin;
        auto endBin = searchEnd;
        while (endBin > startBin && envelope[endBin - 1] < edgeGate) --endBin;
        double start = static_cast<double>(startBin * envelopeHop) / analysisRate;
        double end = std::min(static_cast<double>(endBin * envelopeHop) / analysisRate, static_cast<double>(source.size()) / metadata.rate.value);
        // Pitch-change segments meet at supporting-frame time; energy refinement
        // must not extend one continuous pitched segment into the following one.
        if (first > 0 && result.frames[first - 1].voiced) start = std::max(start, result.frames[first].time.value);
        if (last < frameCount && result.frames[last].voiced) end = std::min(end, result.frames[last].time.value);
        if (!result.notes.empty()) start = std::max(start, result.notes.back().end.value);
        const bool partial = metadata.interruption != CaptureIssue::None;
        if (end <= start || (end - start < .060 && !partial)) return;
        const int pitch = static_cast<int>(std::floor(representative + .5));
        if (pitch < 0 || pitch > 127) return;
        const double db = 20 * std::log10(std::max(rms, 1e-12));
        const int velocity = std::clamp(static_cast<int>(std::lround(40 + (db + 48) * 70 / 36)), 1, 127);
        const auto id = static_cast<std::uint64_t>(result.notes.size() + 1);
        result.notes.push_back({id, {static_cast<std::int64_t>(std::floor(start * metadata.rate.value + .5))},
            {std::min(metadata.frames.value, static_cast<std::int64_t>(std::floor(end * metadata.rate.value + .5)))},
            {start}, {end}, representative, periodicity, static_cast<double>(voicedFrames) / static_cast<double>(last - first), rms,
            pitch, velocity, periodicity < .90, metadata.clippedSamples > 0, partial});
    };
    std::size_t first = frameCount, changeAt = 0, changeCount = 0;
    int centerPitch = 0;
    for (std::size_t i = 0; i <= frameCount; ++i) {
        if (cancelled()) return result;
        if (i == frameCount || !result.frames[i].voiced) {
            if (first < frameCount) append(first, i);
            first = frameCount; changeCount = 0; continue;
        }
        if (first == frameCount) { first = i; centerPitch = static_cast<int>(std::floor(smoothed[i] + .5)); continue; }
        if (reattack[i] && static_cast<double>((i - first)*analysisHop)/analysisRate >= .060
            && std::abs(smoothed[i] - centerPitch) < .70) {
            append(first, i); first = i; changeCount = 0;
        }
        // A >=0.70 semitone displacement must persist for four hops (~40 ms).
        if (std::abs(smoothed[i] - centerPitch) >= .70) {
            if (changeCount++ == 0) changeAt = i;
            if (changeCount >= 4) { append(first, changeAt); first = changeAt; centerPitch = static_cast<int>(std::floor(smoothed[i] + .5)); changeCount = 0; }
        } else changeCount = 0;
        if (result.notes.size() >= maxSourceNotes) { result.error = AnalysisError::CapacityExceeded; return result; }
    }
    result.clip = {metadata.takeId, revision, metadata.config.tempo, *Timebase::create(metadata.rate, metadata.config.tempo)->toBeats(metadata.frames), {}};
    result.clip.meter = metadata.config.meter;
    result.clip.notes.reserve(result.notes.size());
    for (const auto& note : result.notes) {
        const double beatsPerSecond = metadata.config.tempo.bpm / 60;
        result.clip.notes.push_back({note.id, {note.start.value * beatsPerSecond}, {note.end.value * beatsPerSecond}, note.pitch, note.velocity, 0, note.periodicity * note.voicedCoverage});
    }
    if (result.notes.size() > maxSourceNotes) result.error = AnalysisError::CapacityExceeded;
    else if (!validate(result.clip, ClipKind::SourceMelody)) result.error = AnalysisError::InvalidInput;
    else if (result.notes.empty()) result.error = AnalysisError::NoReliableNotes;
    if (cancelled()) return result;
    if (progress) progress->store(1);
    return result;
}
}
