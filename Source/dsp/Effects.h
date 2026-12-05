#pragma once
// ELV8 - effects. FILTER, WASH and PITCH were the old track motion (kept for the tests); MasterFx is the FX row,
// eight effects on everything ELV8 plays. Each passes the sound through untouched when its knob is at rest.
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

// ============================================================================ FX ROW
/** The eight FX knobs, 0..1 each. CUTOFF rests at 1 (open), the rest at 0. */
struct FxSettings
{
    float cutoff = 1.0f, reso = 0.0f, chorus = 0.0f, flanger = 0.0f, delay = 0.0f, reverb = 0.0f, wobble = 0.0f, vibrato = 0.0f;
    int wobbleRate = 2;   // the LFO RATE: 1/4, 1/8, 1/16, 1/32
};

/** CUTOFF, RESONANCE, CHORUS, FLANGER, DELAY, REVERB, WOBBLE and VIBRATO on ELV8's whole output.
    Every knob at rest returns the sound exactly as it came in; DELAY and REVERB ring out when you turn them down. */
struct MasterFx
{
    double sr = 44100.0;
    enum { kCut, kRes, kCho, kFla, kDly, kVrb, kWob, kVib, kNum };
    std::array<Smoother, kNum> sm;
    Svf cutSvf, wobSvf;
    int coeffCount = 0;
    DelayLine vibLine, choLine, flaLine, dlyLine;
    OnePoleLP dlyTone;
    OnePoleHP dlyHp;
    juce::Reverb verb;
    double vibPh = 0.0, choPh = 0.0, flaPh = 0.0;
    float flaFb[2] {}, dlyEnergy = 0.0f, verbEnergy = 0.0f;

    void prepare (double rate)
    {
        sr = rate;
        for (auto& s : sm) s.prepare (sr, 25.0f);
        vibLine.prepare ((int) (rate * 0.02));
        choLine.prepare ((int) (rate * 0.04));
        flaLine.prepare ((int) (rate * 0.012));
        dlyLine.prepare ((int) (rate * 2.6));
        dlyTone.setCutoff (rate, 5500.0);
        dlyHp.setCutoff (rate, 180.0);
        juce::Reverb::Parameters rp;
        rp.roomSize = 0.86f; rp.damping = 0.35f; rp.wetLevel = 0.33f; rp.dryLevel = 0.0f; rp.width = 1.0f; rp.freezeMode = 0.0f;
        verb.setParameters (rp);
        verb.setSampleRate (rate);
        reset();
    }
    void reset()
    {
        const FxSettings rest;
        const float v[kNum] = { rest.cutoff, rest.reso, rest.chorus, rest.flanger, rest.delay, rest.reverb, rest.wobble, rest.vibrato };
        for (int i = 0; i < kNum; ++i) sm[(size_t) i].reset (v[i]);
        cutSvf.reset(); wobSvf.reset(); coeffCount = 0;
        vibLine.reset(); choLine.reset(); flaLine.reset(); dlyLine.reset(); dlyTone.reset(); dlyHp.reset(); verb.reset();
        vibPh = choPh = flaPh = 0.0; flaFb[0] = flaFb[1] = 0.0f; dlyEnergy = verbEnergy = 0.0f;
    }
    void setTargets (const FxSettings& f, bool snap)
    {
        const float v[kNum] = { f.cutoff, f.reso, f.chorus, f.flanger, f.delay, f.reverb, f.wobble, f.vibrato };
        for (int i = 0; i < kNum; ++i) { if (snap) sm[(size_t) i].reset (clamp01 (v[i])); else sm[(size_t) i].setTarget (clamp01 (v[i])); }
    }
    /** True when every knob is at rest and nothing is still ringing, so the whole row can be skipped. */
    bool idle() const noexcept
    {
        return sm[kCut].value >= 1.0f && sm[kCut].target >= 1.0f && sm[kRes].value <= 0.0f && sm[kRes].target <= 0.0f
            && sm[kCho].value <= 0.0f && sm[kCho].target <= 0.0f && sm[kFla].value <= 0.0f && sm[kFla].target <= 0.0f
            && sm[kDly].value <= 0.0f && sm[kDly].target <= 0.0f && sm[kVrb].value <= 0.0f && sm[kVrb].target <= 0.0f
            && sm[kWob].value <= 0.0f && sm[kWob].target <= 0.0f && sm[kVib].value <= 0.0f && sm[kVib].target <= 0.0f
            && dlyEnergy < 1.0e-9f && verbEnergy < 1.0e-9f;
    }
    /** The cutoff in Hz for the CUTOFF knob: 20 kHz fully open down to 60 Hz. */
    static float cutoffHz (float c) noexcept { return 60.0f * std::pow (20000.0f / 60.0f, c); }

    /** One sample. ppq: song position in quarter notes (for WOBBLE). spq: samples per quarter note (for DELAY). */
    inline void process (float& l, float& r, double ppq, double spq, int wobbleRate) noexcept
    {
        float v[kNum];
        for (int i = 0; i < kNum; ++i) v[i] = sm[(size_t) i].next();

        // ---- VIBRATO: a pitch wobble from a moving delay, up to about half a semitone at 5.5 Hz
        if (v[kVib] > 0.0f)
        {
            vibLine.write (l, r); vibLine.advance();
            vibPh = wrap01 (vibPh + 5.5 / sr);
            const float centre = (float) (sr * 0.006), depth = (float) (sr * 0.0016) * v[kVib];
            const float d = centre + depth * std::sin (kTwoPi * (float) vibPh);
            const float w = std::min (1.0f, v[kVib] * 20.0f);
            l += w * (vibLine.read (0, d) - l);
            r += w * (vibLine.read (1, d) - r);
        }
        else { vibLine.write (l, r); vibLine.advance(); }

        // ---- filters: CUTOFF + RESONANCE, and WOBBLE (a tempo-synced low-pass that opens and shuts)
        const bool cutOn = v[kCut] < 1.0f || v[kRes] > 0.0f;
        const bool wobOn = v[kWob] > 0.0f;
        if ((coeffCount++ & 15) == 0)
        {
            if (cutOn) cutSvf.set (sr, cutoffHz (v[kCut]), 0.707 * std::pow (10.0, 1.15 * v[kRes]));
            if (wobOn)
            {
                const double ph = wrap01 (ppq / lfoQuarters (wobbleRate));
                const float lfo = 0.5f - 0.5f * std::cos (kTwoPi * (float) ph);
                const float low = 20000.0f * std::pow (110.0f / 20000.0f, v[kWob]);
                wobSvf.set (sr, low * std::pow (20000.0f / low, lfo * lfo), 0.9 + 3.2 * v[kWob]);
            }
        }
        if (cutOn)
        {
            const float wet = std::min (1.0f, (1.0f - v[kCut]) * 40.0f + v[kRes] * 40.0f);
            const float comp = 1.0f / (1.0f + 1.6f * v[kRes]);   // RESONANCE peaks, not volume jumps
            const float fl = comp * cutSvf.process (l, 0).lp, fr = comp * cutSvf.process (r, 1).lp;
            l += wet * (fl - l); r += wet * (fr - r);
        }
        if (wobOn)
        {
            const float wet = std::min (1.0f, v[kWob] * 20.0f);
            const float comp = 1.0f / (1.0f + 0.5f * v[kWob]);
            const float fl = comp * wobSvf.process (l, 0).lp, fr = comp * wobSvf.process (r, 1).lp;
            l += wet * (fl - l); r += wet * (fr - r);
        }

        // ---- CHORUS: two voices 12-25 ms back, swaying slowly, one per side
        choLine.write (l, r); choLine.advance();
        if (v[kCho] > 0.0f)
        {
            choPh = wrap01 (choPh + 0.7 / sr);
            const float base = (float) (sr * 0.018), sway = (float) (sr * 0.006);
            const float dl = base + sway * std::sin (kTwoPi * (float) choPh);
            const float dr = base + sway * std::sin (kTwoPi * (float) (choPh + 0.33));
            const float a = 0.55f * v[kCho];
            const float cl = choLine.read (0, dl), cr = choLine.read (1, dr);
            l = l * (1.0f - 0.3f * v[kCho]) + a * cr;
            r = r * (1.0f - 0.3f * v[kCho]) + a * cl;
        }

        // ---- FLANGER: a short sweeping delay with feedback, the jet sound
        if (v[kFla] > 0.0f)
        {
            flaPh = wrap01 (flaPh + 0.22 / sr);
            const float sweep = 0.5f - 0.5f * std::cos (kTwoPi * (float) flaPh);
            const float d = (float) (sr * (0.0008 + 0.0055 * sweep));
            const float fb = 0.72f * v[kFla];
            flaLine.write (l + fb * flaFb[0], r + fb * flaFb[1]); flaLine.advance();
            flaFb[0] = flaLine.read (0, d); flaFb[1] = flaLine.read (1, d * 1.07f);
            const float a = 0.6f * v[kFla];
            l = l * (1.0f - 0.25f * v[kFla]) + a * flaFb[0];
            r = r * (1.0f - 0.25f * v[kFla]) + a * flaFb[1];
        }
        else { flaLine.write (l, r); flaLine.advance(); flaFb[0] = flaFb[1] = 0.0f; }

        // ---- DELAY: dotted-eighth ping-pong echoes in time with the song, rings out when you turn it down
        if (v[kDly] > 0.0f || dlyEnergy > 1.0e-9f)
        {
            const float d = (float) std::min (spq * 0.75, sr * 2.5);
            const float el = dlyLine.read (0, d), er = dlyLine.read (1, d);
            const float fb = 0.32f + 0.28f * v[kDly];
            const float send = v[kDly];
            const float inL = dlyHp.process (dlyTone.process (send * 0.5f * (l + r) + fb * er, 0), 0);
            const float inR = dlyHp.process (dlyTone.process (fb * el, 1), 1);
            dlyLine.write (inL, inR); dlyLine.advance();
            l += 0.7f * el; r += 0.7f * er;
            dlyEnergy = 0.9995f * dlyEnergy + 0.0005f * (el * el + er * er) + (v[kDly] > 0.0f ? 1.0e-6f : 0.0f);
        }

        // ---- REVERB: a big room, rings out when you turn it down
        if (v[kVrb] > 0.0f || verbEnergy > 1.0e-9f)
        {
            float wl = l * v[kVrb], wr = r * v[kVrb];
            verb.processStereo (&wl, &wr, 1);
            l += 1.5f * wl; r += 1.5f * wr;
            verbEnergy = 0.9995f * verbEnergy + 0.0005f * (wl * wl + wr * wr) + (v[kVrb] > 0.0f ? 1.0e-6f : 0.0f);
        }

        // ---- a soft safety above full scale, so stacking every knob can't blow up your speakers
        l = safety (l); r = safety (r);
    }
    static float safety (float x) noexcept
    {
        const float a = std::abs (x);
        return a <= 0.9f ? x : std::copysign (0.9f + 0.6f * std::tanh ((a - 0.9f) / 0.6f), x);
    }
};
} // namespace elv8
