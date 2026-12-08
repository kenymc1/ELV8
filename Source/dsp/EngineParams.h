#pragma once
// ELV8 - every setting the engine needs for one block, in plain values (read from the parameters once per block).
#include <array>
#include <cmath>
#include "../ParamDefs.h"

namespace elv8
{
struct EngineParams
{
    int lengthIndex = 2;          // 1, 2, 4, 8, 16 bars
    float riserLevel = 0.7f, sweepLevel = 0.6f;   // 0..1
    float filter = 0.6f, wash = 0.3f;             // 0..1
    float pitchSt = 0.0f;         // 0..12
    float lfoDepth = 0.0f;        // 0..1
    float mix = 1.0f;             // 0..1

    bool go = false;
    int mode = 0;                 // 0 BUILD, 1 FALL
    bool loop = false;
    int curve = 1;                // linear, exp, s-curve

    int trigger = 0;              // GO button, MIDI note, sidechain
    float scThreshDb = -18.0f;
    bool onBar = true;

    std::array<int, kNumLayers> riserType { 1, 2, 0 };     // 0 = off, else sound index + 1
    std::array<float, kNumLayers> riserLvl { 0.8f, 0.55f, 0.6f };
    std::array<float, kNumLayers> riserIn { 0.0f, 0.25f, 0.5f }, riserOut { 1.0f, 1.0f, 1.0f };   // 0..1 of the build
    std::array<int, kNumLayers> sweepType { 1, 4, 0 };
    std::array<float, kNumLayers> sweepLvl { 0.7f, 0.55f, 0.6f };
    std::array<float, kNumLayers> sweepIn { 0.0f, 0.0f, 0.0f }, sweepOut { 1.0f, 1.0f, 1.0f };
    std::array<bool, kNumLayers> sweepDrop { false, true, false };   // plays just after the drop instead
    int impact = 1;               // none, sub boom, crash, glitch, big hit
    float impactLevel = 0.8f;
    int tail = 2;

    struct Drum
    {
        bool on = false; int sound = 0; float level = 0.75f, tone = 0.5f; float in = 0.0f, out = 1.0f; int rate = 0;
        bool pitchOn = false; float pitchSt = 0.0f;   // PITCH UP: climbs this many semitones by the drop, on the build's CURVE
        // MANUAL roll: each block's rate (0 1/4 .. 3 1/32) and where it starts, 0..1 of the build (block[0] start is unused)
        std::array<int, kNumRollBlocks> blockRate { 0, 1, 2, 3 };
        std::array<float, kNumRollBlocks> blockAt { 0.0f, 0.5f, 0.75f, 0.875f };
        /** Hits per quarter note at x (0..1 of the build) in MANUAL. */
        double manualRate (float x) const noexcept { return manualRateHits (blockRate[(size_t) manualBlockAt (blockAt.data(), x)]); }
    };
    Drum kick, snare { false, 0, 0.7f, 0.5f, 0.25f, 1.0f, 1 };
    bool risersOn = true, sweepsOn = true;
    int riserKey = -1;            // -1 free, else 0 C .. 11 B
    int rollCurve = 0;
    int rollMode = 0;             // 0 AUTO (RATE speeds it up), 1 MANUAL (the blocks on the timeline)
    float rollFilter = 0.4f;
    bool pitchInTune = true;      // PITCH STEPS: whole semitones (IN TUNE) or a smooth glide (FREE)

    int filterType = 0, washType = 1;
    bool tails = true;
    int lfoRate = 2, lfoShape = 0;
    bool lfoGrows = true;

    float inGainDb = 0.0f, outGainDb = 0.0f;

    // the FX row, 0..1 each (CUTOFF rests at 1, open)
    float fxCutoff = 1.0f, fxReso = 0.0f, fxChorus = 0.0f, fxFlanger = 0.0f, fxDelay = 0.0f, fxReverb = 0.0f, fxWobble = 0.0f, fxVibrato = 0.0f;
};

/** Where the host's song is, for one block. */
struct Transport
{
    bool hasHost = false;         // a host gave us a playhead with a position
    bool playing = false;
    double bpm = 120.0;
    double ppq = 0.0;             // quarter notes since the song start, at the block's first sample
    int numerator = 4, denominator = 4;
};

/** Trigger events for one block, at sample offsets: GO from a key or pad. */
struct Triggers
{
    static constexpr int kMax = 16;
    int count = 0;
    std::array<int, kMax> offsets {};
    void add (int offset) noexcept { if (count < kMax) offsets[(size_t) count++] = offset; }
};

/** Curve shapes, shared with the screen so the drawing matches the sound. */
inline float buildCurve (int curve, float x) noexcept
{
    x = std::clamp (x, 0.0f, 1.0f);
    switch (curve)
    {
        case 0:  return x;
        case 1:  return std::pow (x, 2.2f);
        default: return x * x * (3.0f - 2.0f * x);
    }
}

/** The LFO's shape at phase 0..1, from -1 to 1. */
inline float lfoShape (int shape, double phase) noexcept
{
    phase -= std::floor (phase);
    switch (shape)
    {
        case 0:  return (float) std::sin (6.283185307179586 * phase);
        case 1:  return phase < 0.5 ? 1.0f : -1.0f;
        default: return (float) (2.0 * phase - 1.0);
    }
}
} // namespace elv8
