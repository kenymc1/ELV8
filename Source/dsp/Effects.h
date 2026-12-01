#pragma once
// ELV8 - what the build does to your track: FILTER, WASH and PITCH. Each takes a depth d (0..1, or semitones
// for PITCH) every sample and passes the sound through untouched when d is exactly 0.
#include <juce_audio_basics/juce_audio_basics.h>
#include "Common.h"
#include "EngineParams.h"

namespace elv8
{
// ============================================================================ FILTER
struct FilterFx
{
    double sr = 44100.0;
    Svf svf;
    int type = 0;
    float reso = 0.35f, drive = 0.15f;
    float lastD = -1.0f;
    void prepare (double rate) { sr = rate; reset(); }
    void reset() { svf.reset(); lastD = -1.0f; }
    void setType (int t) { if (t != type) { type = t; lastD = -1.0f; } }
    static float cutoff (int type, float d) noexcept
    {
        switch (type)
        {
            case 0:  return 20.0f * std::pow (400.0f, d);                  // high-pass climbs 20 Hz -> 8 kHz
            case 1:  return 20000.0f * std::pow (150.0f / 20000.0f, d);    // low-pass falls 20 kHz -> 150 Hz
            default: return 200.0f * std::pow (40.0f, d);                  // band-pass climbs 200 Hz -> 8 kHz
        }
    }
    inline void process (float& l, float& r, float d) noexcept
    {
        if (d <= 0.0f) return;
        if (std::abs (d - lastD) > 1.0e-5f)
        {
            lastD = d;
            const float q = 0.707f * std::pow (10.0f, reso * std::min (1.0f, 2.0f * d));
            svf.set (sr, cutoff (type, d), q);
        }
        const float blend = std::min (1.0f, 10.0f * d);
        const float dr = drive * d;
        float* io[2] = { &l, &r };
        for (int c = 0; c < 2; ++c)
        {
            const float x = *io[c];
            const float xin = (1.0f - dr) * x + dr * std::tanh (2.5f * x) * 0.62f;
            const auto o = svf.process (xin, c);
            const float wet = type == 0 ? o.hp : type == 1 ? o.lp : svf.k * o.bp;
            *io[c] = x + blend * (wet - x);
        }
    }
};

// ============================================================================ WASH
struct WashFx
{
    double sr = 44100.0;
    juce::Reverb verb;
    OnePoleHP preHp;
    OnePoleLP postLp;
    DelayLine pre;
    float preDelay = 0.0f;
    int type = -1;
    float tailEnergy = 0.0f;   // so an idle wash costs nothing once it has died away
    void prepare (double rate)
    {
        sr = rate;
        juce::Reverb::Parameters rp;   // dry level 0 before the sample rate, so no dry signal ever leaks out of the reverb
        rp.dryLevel = 0.0f; rp.wetLevel = 0.33f;
        verb.setParameters (rp);
        verb.setSampleRate (rate);
        pre.prepare ((int) (rate * 0.12));
        postLp.setCutoff (rate, 9000.0);
        type = -1;
        reset();
    }
    void reset() { verb.reset(); preHp.reset(); postLp.reset(); pre.reset(); tailEnergy = 0.0f; }
    void setType (int t)
    {
        if (t == type) return;
        type = t;
        juce::Reverb::Parameters rp;
        float room = 0.5f, damp = 0.4f, hp = 150.0f;
        switch (type)
        {
            case 0:  room = 0.55f; damp = 0.55f; hp = 180.0f; preDelay = 0.004f; break;   // Room
            case 1:  room = 0.85f; damp = 0.40f; hp = 140.0f; preDelay = 0.022f; break;   // Hall
            case 2:  room = 0.80f; damp = 0.15f; hp = 300.0f; preDelay = 0.0f;   break;   // Plate
            default: room = 0.97f; damp = 0.30f; hp = 220.0f; preDelay = 0.060f; break;   // Cloud
        }
        rp.roomSize = room; rp.damping = damp; rp.wetLevel = 0.33f; rp.dryLevel = 0.0f; rp.width = 1.0f; rp.freezeMode = 0.0f;
        verb.setParameters (rp);
        preHp.setCutoff (sr, hp);
    }
    /** d: how much of the track goes into the wash. live: 1 lets the tail ring, 0 cuts it. */
    inline void process (float& l, float& r, float d, float live) noexcept
    {
        if (d <= 0.0f && tailEnergy < 1.0e-9f) return;
        float sl = preHp.process (l * d, 0), sr2 = preHp.process (r * d, 1);
        if (preDelay > 0.0f)
        {
            const float dly = preDelay * (float) sr;
            const float pl = pre.read (0, dly), pr = pre.read (1, dly);
            pre.write (sl, sr2); pre.advance();
            sl = pl; sr2 = pr;
        }
        verb.processStereo (&sl, &sr2, 1);
        const float ol = postLp.process (sl, 0), orr = postLp.process (sr2, 1);
        tailEnergy = 0.9995f * tailEnergy + 0.0005f * (ol * ol + orr * orr) + (d > 0.0f ? 1.0e-6f : 0.0f);
        l += live * 1.6f * ol;
        r += live * 1.6f * orr;
    }
};

// ============================================================================ PITCH
/** Two crossfaded reading heads on a short delay: the classic tape-style pitch shifter.
    At 0 semitones it returns the dry sound exactly. */
struct PitchFx
{
    double sr = 44100.0;
    DelayLine line;
    double phase = 0.0;
    float window = 2048.0f;
    float lastSt = 0.0f;
    void prepare (double rate)
    {
        sr = rate;
        window = (float) (rate * 0.045);
        line.prepare ((int) window + 8);
        reset();
    }
    void reset() { line.reset(); phase = 0.0; lastSt = 0.0f; }
    inline void process (float& l, float& r, float st) noexcept
    {
        line.write (l, r);
        line.advance();
        if (st <= 0.0f) { phase = 0.0; return; }
        const double ratio = std::pow (2.0, st / 12.0);
        phase += (1.0 - ratio) / window;
        phase -= std::floor (phase);
        const double ph2 = phase + 0.5 - std::floor (phase + 0.5);
        const float d1 = 1.0f + (float) phase * window, d2 = 1.0f + (float) ph2 * window;
        const float g1 = 0.5f - 0.5f * std::cos (kTwoPi * (float) phase), g2 = 1.0f - g1;
        const float wl = g1 * line.read (0, d1) + g2 * line.read (0, d2);
        const float wr = g1 * line.read (1, d1) + g2 * line.read (1, d2);
        const float w = std::min (1.0f, st * 2.0f);   // fades in over the first half semitone
        l += w * (wl - l);
        r += w * (wr - r);
    }
};
} // namespace elv8
