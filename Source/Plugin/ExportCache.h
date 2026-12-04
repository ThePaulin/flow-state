#pragma once
#include <juce_core/juce_core.h>

namespace voice_midi::export_cache {
// Worker-only maintenance. Inject root, clock and process liveness so ownership,
// retention and bounded cleanup can be tested without touching the real cache.
void cleanStale(const juce::File& root, juce::Time now, bool (*processMayBeAlive)(int));
}
