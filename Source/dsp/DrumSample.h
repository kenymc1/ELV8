#pragma once
// ELV8 - a kick or snare you loaded yourself. The audio lives here, at the file's own sample rate;
// the drum roll plays it back at the host's rate. Saved inside your set, so it opens with it.
#include <juce_audio_basics/juce_audio_basics.h>

namespace elv8
{
struct DrumSample final : juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<DrumSample>;
    static constexpr double kMaxSeconds = 4.0;   // drum hits: anything longer is trimmed with a short fade

    juce::AudioBuffer<float> audio;   // one or two channels
    double rate = 44100.0;
    juce::String name, path;

    int length() const noexcept { return audio.getNumSamples(); }

    /** Linear-interpolated read at a fractional position. Silence past the end. */
    inline void read (double pos, float& l, float& r) const noexcept
    {
        const int n = audio.getNumSamples();
        const int i = (int) pos;
        if (i < 0 || i >= n) { l = r = 0.0f; return; }
        const float f = (float) (pos - (double) i);
        const int j = std::min (i + 1, n - 1);
        const float* a = audio.getReadPointer (0);
        l = a[i] + f * (a[j] - a[i]);
        if (audio.getNumChannels() > 1)
        {
            const float* b = audio.getReadPointer (1);
            r = b[i] + f * (b[j] - b[i]);
        }
        else r = l;
    }
};
} // namespace elv8
