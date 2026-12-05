#pragma once
// ELV8 - the built-in sounds: 24 risers, 18 sweeps and the impacts on the drop. All made from oscillators,
// noise and filters as they play, so nothing is loaded from disk.
#include "Common.h"
#include "DrumSample.h"
#include "../ParamDefs.h"

namespace elv8
{
/** Six square waves at awkward ratios: the metallic body of a cymbal. */
struct Metal
{
    std::array<BlepSquare, 6> osc;
    inline float next (double base, double sr) noexcept
    {
        static const double r[] = { 1.0, 1.4836, 1.8048, 2.5516, 2.6355, 3.9003 };
        float s = 0.0f;
        for (size_t i = 0; i < osc.size(); ++i) s += osc[i].next (base * r[i], sr);
        return s * (1.0f / 6.0f);
    }
    void reset() { for (auto& o : osc) o.phase = 0.0; }
};

/** baseHz moved to the nearest note of the song's key (0 C .. 11 B), so a tonal riser starts in key. key < 0 leaves it alone. */
inline double keyedHz (double baseHz, int key) noexcept
{
    if (key < 0) return baseHz;
    const double midi = 69.0 + 12.0 * std::log2 (baseHz / 440.0);
    double d = std::fmod ((double) key - midi, 12.0);
    d -= 12.0 * std::floor ((d + 6.0) / 12.0);          // the nearest one, up to 6 semitones either way
    return baseHz * std::pow (2.0, d / 12.0);
}
/** In a key, a riser climbs whole octaves so it lands on the key's note too. */
inline double keyedOctaves (double octaves, int key) noexcept { return key < 0 ? octaves : std::max (1.0, std::round (octaves)); }

/** Tempo for rolls and steps: quarter notes since the layer came in, and samples per quarter note. */
struct Clock
{
    double beat = 0.0;
    double spq = 22050.0;
};

/** First-order allpass for the phaser. */
struct Allpass1
{
    float a = 0.0f, z[2] {};
    void set (double sr, double hz) noexcept { const double t = std::tan (3.14159265358979323846 * std::clamp (hz, 20.0, sr * 0.45) / sr); a = (float) ((t - 1.0) / (t + 1.0)); }
    inline float process (float x, int c) noexcept { const float y = a * x + z[c]; z[c] = x - a * y; return y; }
    void reset() noexcept { z[0] = z[1] = 0.0f; }
};

/** Everything one layer needs to play any sound. One per layer, so layers never share state. */
struct Voice
{
    double sr = 44100.0;
    FastRandom rnd, rnd2;
    Svf f1, f2, f3;
    OnePoleLP lp1;
    OnePoleHP hp1;
    std::array<BlepSaw, 7> saws;
    BlepSquare sq;
    Metal metal;
    std::array<Allpass1, 4> ap;
    std::array<double, 8> ph {};
    float walk = 0.0f, walkTarget = 0.0f, pink[2] {};
    long long lastHit = -1;
    double hitT = 1.0e9, kickPh = 0.0;
    float stepHz = 220.0f;
    int counter = 0;
    int lastSound = -1;
    DelayLine comb;          // Jet Flyby
    int holdCount = 0;       // Crush Rise: samples left on the held value

    void prepare (double rate, uint32_t seed)
    {
        sr = rate;
        comb.prepare ((int) (rate * 0.02));
        rnd.state = 0x12345678u ^ seed; rnd2.state = 0x9e3779b9u ^ (seed * 2654435761u);
        reset();
    }
    void reset()
    {
        f1.reset(); f2.reset(); f3.reset(); lp1.reset(); hp1.reset(); metal.reset();
        for (auto& a : ap) a.reset();
        for (size_t i = 0; i < saws.size(); ++i) saws[i].phase = (double) i * 0.137;
        sq.phase = 0.0;
        ph.fill (0.0);
        walk = walkTarget = 0.0f; pink[0] = pink[1] = 0.0f;
        lastHit = -1; hitT = 1.0e9; kickPh = 0.0; counter = 0; lastSound = -1;
        comb.reset(); holdCount = 0;
    }
    /** True on the samples where filters should be re-tuned (every 32 samples, and when the sound changes). */
    inline bool tick (int sound) noexcept
    {
        if (sound != lastSound) { lastSound = sound; counter = 0; f1.reset(); f2.reset(); f3.reset(); lastHit = -1; hitT = 1.0e9; }
        return (counter++ & 31) == 0;
    }
    inline float sine (int i, double hz) noexcept
    {
        ph[(size_t) i] += hz / sr;
        ph[(size_t) i] -= std::floor (ph[(size_t) i]);
        return std::sin (kTwoPi * (float) ph[(size_t) i]);
    }
    /** Rolls: how many hits per quarter note at build position p (speeds up toward the drop). */
    static double rollRate (float p, double base) noexcept { return base * (p < 0.4f ? 1.0 : p < 0.7f ? 2.0 : p < 0.9f ? 4.0 : 8.0); }
    /** Seconds since the latest hit of a roll; restarts on every new hit. */
    inline double rollTime (const Clock& c, double rate) noexcept
    {
        const double pos = c.beat * rate;
        const long long hit = (long long) std::floor (pos);
        if (hit != lastHit) { lastHit = hit; hitT = (pos - (double) hit) * c.spq / rate / sr; kickPh = 0.0; }
        else hitT += 1.0 / sr;
        return hitT;
    }

    // ======================================================================== risers
    /** One riser sample. p: how far the build is (0..1). key: the song's key (0 C .. 11 B), or -1 for each sound's own pitch.
        Adds to l and r. */
    void riser (int sound, float p, float amp, const Clock& c, float& l, float& r, int key = -1) noexcept
    {
        const bool up = tick (sound);
        p = clamp01 (p);
        float ol = 0.0f, orr = 0.0f;
        switch (sound)
        {
            case 0:   // Noise Sweep: band-passed noise climbing
            {
                if (up) f1.set (sr, 250.0 * std::pow (48.0, (double) p), 1.6);
                const float a = std::pow (p, 1.2f) * 0.9f * f1.k;
                ol = a * f1.process (rnd.nextBipolar(), 0).bp;
                orr = a * f1.process (rnd2.nextBipolar(), 1).bp;
                break;
            }
            case 1:   // Synth Saw: three detuned saws climbing three octaves
            {
                const double f = keyedHz (110.0, key) * std::pow (2.0, keyedOctaves (3.3, key) * p);
                if (up) f1.set (sr, std::min (18000.0, f * 6.0), 0.9);
                const double det = 1.0 + 0.007 * (0.5 + p);
                const float s0 = saws[0].next (f / det, sr), s1 = saws[1].next (f, sr), s2 = saws[2].next (f * det, sr);
                const float a = std::pow (p, 1.5f) * 0.42f;
                ol = a * f1.process (s0 + 0.6f * s1, 0).lp;
                orr = a * f1.process (s2 + 0.6f * s1, 1).lp;
                break;
            }
            case 2:   // Tonal Swell: a soft chord swelling up an octave
            {
                const double f = keyedHz (220.0, key) * std::pow (2.0, (double) p);
                const float s = sine (0, f) + 0.5f * sine (1, f * 2.0) + 0.35f * sine (2, f * 1.5) + 0.2f * sine (3, f * 3.0);
                const float s2 = sine (4, f * 1.003) + 0.5f * sine (5, f * 2.004);
                const float a = std::pow (p, 1.5f) * 0.22f;
                ol = a * s; orr = a * (0.6f * s + 0.6f * s2);
                break;
            }
            case 3:   // Rev Cymbal: a cymbal played backwards, sucking up into the drop
            {
                if (up) hp1.setCutoff (sr, 5000.0);
                const float a = (std::exp (5.0f * p) - 1.0f) / (std::exp (5.0f) - 1.0f) * 0.9f;
                const float m = metal.next (480.0, sr);
                ol = a * hp1.process (0.6f * rnd.nextBipolar() + 0.5f * m, 0);
                orr = a * hp1.process (0.6f * rnd2.nextBipolar() + 0.5f * m, 1);
                break;
            }
            case 4:   // Snare Roll: 8ths, then 16ths, 32nds and 64ths
            {
                const double t = rollTime (c, rollRate (p, 2.0));
                if (up) f1.set (sr, 1500.0 + 1500.0 * p, 0.8);
                const float env = std::exp (-(float) t / 0.045f);
                const float tone = std::sin (kTwoPi * 190.0f * (float) t) * std::exp (-(float) t / 0.02f);
                const float a = (0.25f + 0.75f * std::pow (p, 0.8f)) * 0.55f * env;
                ol = a * (f1.process (rnd.nextBipolar(), 0).bp * 1.6f + 0.5f * tone);
                orr = a * (f1.process (rnd2.nextBipolar(), 1).bp * 1.6f + 0.5f * tone);
                break;
            }
            case 5:   // Sub Rise: a deep sine climbing out of the floor
            {
                const float s = std::tanh (1.3f * sine (0, keyedHz (35.0, key) * std::pow (2.0, keyedOctaves (1.6, key) * p)));
                ol = orr = s * p * 0.5f;
                break;
            }
            case 6:   // Pitch Rise: one bright voice sliding up with a little vibrato
            {
                const double f = keyedHz (220.0, key) * std::pow (2.0, keyedOctaves (2.5, key) * p) * (1.0 + 0.006 * std::sin (kTwoPi * (float) ph[7]));
                ph[7] += 5.5 / sr; ph[7] -= std::floor (ph[7]);
                if (up) f1.set (sr, std::min (16000.0, f * 5.0), 1.0);
                const float s = saws[0].next (f, sr);
                const float a = std::pow (p, 1.3f) * 0.32f;
                ol = a * f1.process (s, 0).lp; orr = a * f1.process (s, 1).lp;
                break;
            }
            case 7:   // Choir Air: a breathy "aah" that opens up
            {
                const double f = keyedHz (110.0, key) * std::pow (2.0, (double) p);
                const double shift = std::pow (2.0, 0.5 * p);
                if (up) { f1.set (sr, 700.0 * shift, 5.0); f2.set (sr, 1150.0 * shift, 6.0); f3.set (sr, 2600.0 * shift, 7.0); }
                const float src0 = saws[0].next (f, sr) + 0.35f * rnd.nextBipolar();
                const float src1 = saws[1].next (f * 1.004, sr) + 0.35f * rnd2.nextBipolar();
                const float a = std::pow (p, 1.4f) * 0.3f;
                ol = a * (f1.process (src0, 0).bp + 0.7f * f2.process (src0, 0).bp + 0.3f * f3.process (src0, 0).bp);
                orr = a * (f1.process (src1, 1).bp + 0.7f * f2.process (src1, 1).bp + 0.3f * f3.process (src1, 1).bp);
                break;
            }
            case 8:   // Endless Rise: octaves that keep climbing and never top out
            {
                const float pos = p * 3.0f;
                float s = 0.0f;
                for (int k = 0; k < 6; ++k)
                {
                    float oct = std::fmod ((float) k + pos, 6.0f);
                    const float w = 0.5f - 0.5f * std::cos (kTwoPi * oct / 6.0f);
                    s += w * sine (k, keyedHz (40.0, key) * std::pow (2.0, (double) oct));
                }
                ol = orr = s * (0.2f + 0.8f * std::sqrt (p)) * 0.16f;
                break;
            }
            case 9:   // Hat Roll: hats speeding up
            {
                const double t = rollTime (c, rollRate (p, 4.0));
                if (up) hp1.setCutoff (sr, 7000.0);
                const float env = std::exp (-(float) t / 0.02f);
                const float a = (0.3f + 0.7f * p) * 0.6f * env;
                ol = a * hp1.process (rnd.nextBipolar(), 0); orr = a * hp1.process (rnd2.nextBipolar(), 1);
                break;
            }
            case 10:  // Kick Roll: kicks doubling up into the drop
            {
                const double t = rollTime (c, rollRate (p, 1.0));
                const double f = 50.0 + 120.0 * std::exp (-t / 0.03);
                kickPh += f / sr; kickPh -= std::floor (kickPh);
                const float body = std::sin (kTwoPi * (float) kickPh) * std::exp (-(float) t / 0.12f);
                ol = orr = std::tanh (1.5f * body) * (0.35f + 0.65f * std::pow (p, 0.7f)) * 0.6f;
                break;
            }
            case 11:  // Siren: a wailing tone, faster and higher as it rises
            {
                ph[7] += (2.0 + 10.0 * p) / sr; ph[7] -= std::floor (ph[7]);
                const double f = keyedHz (400.0, key) * std::pow (2.0, (double) p) * (1.0 + 0.15 * std::sin (kTwoPi * (float) ph[7]));
                const float s = sine (0, f);
                ol = orr = s * p * 0.32f;
                break;
            }
            case 12:  // Supersaw: seven saws, wider and brighter as it climbs
            {
                const double f = keyedHz (110.0, key) * std::pow (2.0, 2.0 * p);
                const double spread = 0.01 + 0.02 * p;
                if (up) f1.set (sr, std::min (18000.0, f * (1.0 + 12.0 * p)), 0.8);
                float sl = 0.0f, sr2 = 0.0f;
                for (int k = 0; k < 7; ++k)
                {
                    const float s = saws[(size_t) k].next (f * (1.0 + spread * (k - 3) / 3.0), sr);
                    if (k % 2 == 0) sl += s; else sr2 += s;
                    if (k == 3) { sl += s * 0.5f; sr2 += s * 0.5f; }
                }
                const float a = std::pow (p, 1.5f) * 0.12f;
                ol = a * f1.process (sl, 0).lp; orr = a * f1.process (sr2, 1).lp;
                break;
            }
            case 13:  // Vinyl Hiss: dusty noise and crackle
            {
                if (up) lp1.setCutoff (sr, 3000.0 + 5000.0 * p);
                float cl = 0.0f;
                if (std::abs (rnd2.nextBipolar()) < 0.0004f * (1.0f + 4.0f * p)) cl = rnd.nextBipolar() * 2.5f;
                const float a = p * 0.35f;
                ol = a * (lp1.process (rnd.nextBipolar(), 0) * 0.8f + cl);
                orr = a * (lp1.process (rnd2.nextBipolar(), 1) * 0.8f + cl * 0.8f);
                break;
            }
            case 14:  // Glitch Rise: random notes stepping faster and higher
            {
                const double rate = rollRate (p, 4.0);
                const double pos = c.beat * rate;
                const long long step = (long long) std::floor (pos);
                if (step != lastHit)
                {
                    lastHit = step;
                    if (key < 0)
                    {
                        const float semi = std::floor ((rnd.nextBipolar() * 0.5f + 0.5f) * 13.0f) + 24.0f * p;
                        stepHz = 220.0f * std::pow (2.0f, semi / 12.0f);
                    }
                    else
                    {
                        // in a key: the key's note, its fifth and their octaves, stepping up an octave at a time
                        static const float notes[] = { 0.0f, 7.0f, 12.0f, 19.0f, 24.0f };
                        const int pickN = std::min (4, (int) ((rnd.nextBipolar() * 0.5f + 0.5f) * 5.0f));
                        const float semi = notes[pickN] + 12.0f * std::floor (2.0f * p);
                        stepHz = (float) keyedHz (220.0, key) * std::pow (2.0f, semi / 12.0f);
                    }
                }
                const bool gate = pos - (double) step < 0.7;
                const float s = sq.next (stepHz, sr) * (gate ? 1.0f : 0.0f);
                if (up) f1.set (sr, 6000.0, 0.7);
                const float a = p * 0.28f;
                ol = orr = a * f1.process (s, 0).lp;
                break;
            }
            case 16:  // Reese Rise: two detuned saws growling and phasing, climbing two octaves
            {
                const double f = keyedHz (55.0, key) * std::pow (2.0, keyedOctaves (2.0, key) * p);
                if (up) f1.set (sr, std::min (14000.0, f * (3.0 + 10.0 * p)), 1.1);
                const double det = 1.0 + 0.010 + 0.006 * p;
                const float s0 = saws[0].next (f, sr), s1 = saws[1].next (f * det, sr), s2 = saws[2].next (f / det, sr);
                const float a = std::pow (p, 1.3f) * 0.4f;
                ol = a * std::tanh (1.8f * f1.process (s0 + 0.8f * s1, 0).lp);
                orr = a * std::tanh (1.8f * f1.process (s0 + 0.8f * s2, 1).lp);
                break;
            }
            case 17:  // Wobble Rise: a bass wobble that speeds up into the drop
            {
                const double f = keyedHz (55.0, key) * std::pow (2.0, keyedOctaves (1.0, key) * p);
                const double rate = rollRate (p, 1.0);
                const double wph = c.beat * rate - std::floor (c.beat * rate);
                const float lfo = 0.5f - 0.5f * std::cos (kTwoPi * (float) wph);
                if (up) f1.set (sr, 120.0 * std::pow (2.0, 5.5 * lfo * (0.6 + 0.4 * p)), 4.0);
                const float src = saws[0].next (f, sr) + 0.7f * sq.next (f * 0.5, sr) + 0.5f * saws[1].next (f * 1.006, sr);
                const float a = (0.25f + 0.75f * std::pow (p, 1.2f)) * 0.42f;
                const float o = std::tanh (1.6f * f1.process (src, 0).lp);
                ol = orr = a * o;
                break;
            }
            case 18:  // Arp Rise: a plucky arpeggio climbing faster and higher
            {
                const double rate = rollRate (p, 2.0);
                const double t = rollTime (c, rate);
                if (t < 1.5 / sr)  // a new step: rollTime has just moved lastHit on
                {
                    static const float notes[] = { 0.0f, 7.0f, 12.0f, 19.0f };
                    const float semi = notes[(size_t) (std::max (0LL, lastHit) % 4)] + 12.0f * std::floor (2.0f * std::min (p, 0.99f));
                    stepHz = (float) keyedHz (220.0, key) * std::pow (2.0f, semi / 12.0f);
                }
                const float env = std::exp (-(float) t / (0.09f - 0.05f * p));
                if (up) f1.set (sr, std::min (15000.0, (double) stepHz * (2.0 + 10.0 * env)), 1.4);
                const float src = saws[0].next (stepHz, sr) + 0.5f * saws[1].next (stepHz * 1.004, sr);
                const float a = (0.3f + 0.7f * p) * 0.4f * env;
                ol = a * f1.process (src, 0).lp; orr = a * f1.process (src, 1).lp;
                break;
            }
            case 19:  // Stab Roll: chord stabs that speed up like a snare roll
            {
                const double t = rollTime (c, rollRate (p, 1.0));
                const double f = keyedHz (220.0, key) * std::pow (2.0, (double) std::floor (2.0f * std::min (p, 0.99f)) * 0.5);
                const float env = std::exp (-(float) t / 0.07f);
                if (up) f1.set (sr, std::min (16000.0, f * (3.0 + 9.0 * p)), 1.0);
                const float chord = saws[0].next (f, sr) + 0.8f * saws[1].next (f * 1.4983, sr) + 0.7f * saws[2].next (f * 2.0, sr)
                                  + 0.5f * saws[3].next (f * 1.003, sr);
                const float a = (0.3f + 0.7f * std::pow (p, 0.8f)) * 0.3f * env;
                ol = a * f1.process (chord, 0).lp; orr = a * f1.process (chord, 1).lp;
                break;
            }
            case 20:  // Vowel Rise: a synth that "talks" from ooh to aah, climbing an octave
            {
                const double f = keyedHz (110.0, key) * std::pow (2.0, (double) p);
                if (up)
                {
                    const double q = (double) p;
                    f1.set (sr, 300.0 + 430.0 * q, 8.0); f2.set (sr, 870.0 + 220.0 * q, 9.0); f3.set (sr, 2240.0 + 200.0 * q, 10.0);
                }
                const float src0 = saws[0].next (f, sr), src1 = saws[1].next (f * 1.005, sr);
                const float a = std::pow (p, 1.2f) * 0.3f;
                ol = a * (f1.process (src0, 0).bp + 0.6f * f2.process (src0, 0).bp + 0.25f * f3.process (src0, 0).bp);
                orr = a * (f1.process (src1, 1).bp + 0.6f * f2.process (src1, 1).bp + 0.25f * f3.process (src1, 1).bp);
                break;
            }
            case 21:  // Tape Spin-Up: a tape motor getting up to speed
            {
                const double speed = 0.04 + 0.96 * (double) (p * p);
                ph[7] += 0.9 / sr; ph[7] -= std::floor (ph[7]);
                const double wow = 1.0 + 0.02 * (1.0 - speed) * std::sin (kTwoPi * (float) ph[7]);
                const double f = 220.0 * speed * wow;
                if (up) { f1.set (sr, std::max (80.0, std::min (12000.0, f * 5.0)), 0.8); lp1.setCutoff (sr, 1500.0 + 8000.0 * speed); }
                const float tone = saws[0].next (f, sr) + 0.6f * saws[1].next (f * 1.5, sr) + 0.4f * saws[2].next (f * 0.5, sr);
                const float a = (0.2f + 0.8f * p) * 0.35f;
                ol = a * (f1.process (tone, 0).lp + 0.25f * lp1.process (rnd.nextBipolar(), 0));
                orr = a * (f1.process (tone, 1).lp + 0.25f * lp1.process (rnd2.nextBipolar(), 1));
                break;
            }
            case 22:  // Crush Rise: crushed, lo-fi noise and saw that open up clean
            {
                const double f = keyedHz (110.0, key) * std::pow (2.0, (double) p);
                const float src0 = 0.6f * rnd.nextBipolar() + 0.5f * saws[0].next (f, sr);
                const float src1 = 0.6f * rnd2.nextBipolar() + 0.5f * saws[1].next (f * 1.005, sr);
                const int hold = std::max (1, (int) std::lround (sr / (1200.0 * std::pow (30.0, (double) p))));
                if (--holdCount <= 0)
                {
                    holdCount = hold;
                    const float steps = std::pow (2.0f, 2.0f + 10.0f * p);
                    pink[0] = std::round (src0 * steps) / steps;
                    pink[1] = std::round (src1 * steps) / steps;
                }
                if (up) f1.set (sr, 1200.0 * std::pow (2.0, 4.0 * p), 0.8);
                const float a = std::pow (p, 1.1f) * 0.35f;
                ol = a * f1.process (pink[0], 0).lp; orr = a * f1.process (pink[1], 1).lp;
                break;
            }
            case 23:  // String Swell: an orchestral string crescendo
            {
                const double f = keyedHz (220.0, key);
                ph[7] += 5.0 / sr; ph[7] -= std::floor (ph[7]);
                const double vib = 1.0 + 0.004 * (0.3 + 0.7 * p) * std::sin (kTwoPi * (float) ph[7]);
                if (up) f1.set (sr, 700.0 * std::pow (2.0, 3.8 * p), 0.7);
                float sl = 0.0f, sr2 = 0.0f;
                static const double ratio[] = { 1.0, 1.0, 1.4983, 2.0, 2.0, 0.5, 1.4983 };
                static const double detune[] = { -0.004, 0.003, 0.002, -0.003, 0.004, 0.0, -0.002 };
                for (int k = 0; k < 7; ++k)
                {
                    const float s = saws[(size_t) k].next (f * ratio[k] * (1.0 + detune[k]) * vib, sr);
                    if (k % 2 == 0) sl += s; else sr2 += s;
                }
                const float a = std::pow (p, 2.0f) * 0.16f;
                ol = a * f1.process (sl, 0).lp; orr = a * f1.process (sr2, 1).lp;
                break;
            }
            default:  // Wind: howling air that rises in pitch
            {
                if ((counter & 1023) == 1) walkTarget = rnd2.nextBipolar();
                walk += 0.0005f * (walkTarget - walk);
                if (up) f1.set (sr, 400.0 * std::pow (2.0, 3.0 * p) * (1.0 + 0.3 * walk), 3.0);
                const float a = (0.2f + 0.8f * p) * 0.8f * f1.k;
                ol = a * f1.process (rnd.nextBipolar(), 0).bp;
                orr = a * f1.process (rnd2.nextBipolar(), 1).bp;
                break;
            }
        }
        l += amp * ol; r += amp * orr;
    }

    // ======================================================================== sweeps
    /** One sweep sample. u: how far through its own span (0..1). falling: after the drop or in FALL mode,
        when rising sounds turn around and fall. freqMul: the LFO's wobble on the sweep's filter. */
    void sweep (int sound, float u, bool falling, float amp, float freqMul, float& l, float& r) noexcept
    {
        const bool up = tick (sound);
        u = clamp01 (u);
        const float x = falling ? 1.0f - u : u;   // rising sounds follow x
        const double fm = (double) freqMul;
        float ol = 0.0f, orr = 0.0f;
        switch (sound)
        {
            case 0:   // Airy Whoosh
            {
                if (up) f1.set (sr, 500.0 * std::pow (2.0, 4.0 * x) * fm, 0.9);
                const float a = 0.8f * f1.k;
                ol = a * f1.process (rnd.nextBipolar(), 0).bp; orr = a * f1.process (rnd2.nextBipolar(), 1).bp;
                break;
            }
            case 1:   // White Noise, thinning upward
            {
                if (up) f1.set (sr, 200.0 * std::pow (2.0, 5.0 * x) * fm, 0.8);
                ol = 0.4f * f1.process (rnd.nextBipolar(), 0).hp; orr = 0.4f * f1.process (rnd2.nextBipolar(), 1).hp;
                break;
            }
            case 2:   // Filtered Noise, opening up
            {
                if (up) f1.set (sr, 200.0 * std::pow (2.0, 6.3 * x) * fm, 1.5);
                ol = 0.5f * f1.process (rnd.nextBipolar(), 0).lp; orr = 0.5f * f1.process (rnd2.nextBipolar(), 1).lp;
                break;
            }
            case 3:   // Downlifter: two saws falling
            {
                const double f = 880.0 * std::pow (2.0, -3.3 * u);
                if (up) f1.set (sr, std::min (18000.0, f * 6.0 * fm), 0.9);
                const float s0 = saws[0].next (f * 0.995, sr), s1 = saws[1].next (f * 1.005, sr);
                ol = 0.35f * f1.process (s0, 0).lp; orr = 0.35f * f1.process (s1, 1).lp;
                break;
            }
            case 4:   // Reverse Whoosh: sucks in hard at the end
            {
                if (up) f1.set (sr, 300.0 * std::pow (2.0, 5.0 * x) * fm, 0.9);
                const float a = 0.25f + 0.75f * (std::exp (4.0f * x) - 1.0f) / (std::exp (4.0f) - 1.0f);
                ol = 0.7f * a * f1.process (rnd.nextBipolar(), 0).lp; orr = 0.7f * a * f1.process (rnd2.nextBipolar(), 1).lp;
                break;
            }
            case 5:   // Wind Gust
            {
                if ((counter & 511) == 1) walkTarget = rnd2.nextBipolar();
                walk += 0.001f * (walkTarget - walk);
                if (up) f1.set (sr, 300.0 * std::pow (2.0, 3.0 * x) * (1.0 + 0.4 * walk) * fm, 4.0);
                const float a = (0.6f + 0.4f * walk) * 2.0f * f1.k;
                ol = a * f1.process (rnd.nextBipolar(), 0).bp; orr = a * f1.process (rnd2.nextBipolar(), 1).bp;
                break;
            }
            case 6:   // Pink Sweep
            {
                if (up) f1.set (sr, 200.0 * std::pow (2.0, 5.5 * x) * fm, 2.0);
                for (int ch = 0; ch < 2; ++ch) pink[ch] = 0.97f * pink[ch] + 0.25f * (ch == 0 ? rnd : rnd2).nextBipolar();
                ol = 2.0f * f1.k * f1.process (pink[0], 0).bp; orr = 2.0f * f1.k * f1.process (pink[1], 1).bp;
                break;
            }
            case 7:   // Tape Hiss
            {
                if (up) { hp1.setCutoff (sr, 3000.0); lp1.setCutoff (sr, std::min (18000.0, (6000.0 + 8000.0 * x) * fm)); }
                ph[0] += 0.7 / sr; ph[0] -= std::floor (ph[0]);
                const float wow = 0.7f + 0.3f * std::sin (kTwoPi * (float) ph[0]);
                ol = 0.8f * wow * lp1.process (hp1.process (rnd.nextBipolar(), 0), 0);
                orr = 0.8f * wow * lp1.process (hp1.process (rnd2.nextBipolar(), 1), 1);
                break;
            }
            case 8:   // Sub Drop: a deep sine falling to the floor
            {
                const float s = std::tanh (1.4f * sine (0, 30.0 * std::pow (2.0, 2.0 * (1.0 - u))));
                ol = orr = 0.6f * s;
                break;
            }
            case 9:   // Laser Down: a zap falling fast
            {
                const double f = 2000.0 * std::pow (2.0, -5.0 * u);
                if (up) f1.set (sr, std::min (16000.0, 6000.0 * fm), 0.7);
                const float s = sq.next (f, sr);
                ol = orr = 0.3f * f1.process (s, 0).lp;
                break;
            }
            case 10:  // Phaser Wash: noise through moving notches
            {
                if (up) for (size_t k = 0; k < ap.size(); ++k) ap[k].set (sr, 200.0 * std::pow (2.0, 5.0 * x) * fm * (1.0 + 0.6 * (double) k));
                const float n[2] = { rnd.nextBipolar(), rnd2.nextBipolar() };
                float o[2];
                for (int ch = 0; ch < 2; ++ch)
                {
                    float y = n[ch];
                    for (auto& a : ap) y = a.process (y, ch);
                    o[ch] = 0.3f * (n[ch] + y);
                }
                ol = o[0]; orr = o[1];
                break;
            }
            case 12:  // Tape Stop: everything slows to a halt
            {
                const double speed = (1.0 - (double) u) * (1.0 - (double) u);
                const double f = 220.0 * std::max (0.01, speed);
                if (up) f1.set (sr, std::max (60.0, std::min (12000.0, f * 6.0 * fm)), 0.8);
                const float tone = saws[0].next (f, sr) + 0.6f * saws[1].next (f * 1.5, sr) + 0.5f * saws[2].next (f * 0.5, sr);
                const float a = 0.35f * std::min (1.0f, (1.0f - u) * 6.0f);
                ol = a * f1.process (tone, 0).lp; orr = a * f1.process (tone, 1).lp;
                break;
            }
            case 13:  // Jet Flyby: a flanged jet passing overhead
            {
                const float pass = std::sin (kPi * u);
                const float d = (float) (sr * (0.0006 + 0.009 * (0.5 + 0.5 * std::cos (kPi * u))));
                const float n0 = rnd.nextBipolar(), n1 = rnd2.nextBipolar();
                const float c0 = comb.read (0, d), c1 = comb.read (1, d * 1.03f);
                comb.write (n0 + 0.82f * c0, n1 + 0.82f * c1); comb.advance();
                if (up) lp1.setCutoff (sr, std::min (18000.0, (2500.0 + 9000.0 * pass) * fm));
                const float a = 0.30f * (0.15f + 0.85f * pass * pass);
                ol = a * lp1.process (n0 + c0, 0); orr = a * lp1.process (n1 + c1, 1);
                break;
            }
            case 14:  // Filter Fall: a bright sound closing down to dark
            {
                if (up) f1.set (sr, std::max (80.0, 16000.0 * std::pow (2.0, -7.0 * (double) u) * fm), 2.2);
                const float src0 = 0.5f * (saws[0].next (110.0, sr) + saws[1].next (110.7, sr)) + 0.4f * rnd.nextBipolar();
                const float src1 = 0.5f * (saws[2].next (109.4, sr) + saws[3].next (165.2, sr)) + 0.4f * rnd2.nextBipolar();
                ol = 0.32f * f1.process (src0, 0).lp; orr = 0.32f * f1.process (src1, 1).lp;
                break;
            }
            case 15:  // Space Pass: a sci-fi ship sweeping across from left to right
            {
                const double f = 520.0 * std::pow (2.0, 0.6 * (0.5 - (double) u)) * fm;   // doppler: higher coming, lower going
                ph[7] += 7.0 / sr; ph[7] -= std::floor (ph[7]);
                const float hum = sine (0, f * (1.0 + 0.01 * std::sin (kTwoPi * (float) ph[7]))) + 0.4f * sine (1, f * 2.01) + 0.25f * sq.next (f * 0.5, sr);
                if (up) f1.set (sr, 900.0 * fm, 1.5);
                const float air = f1.process (rnd.nextBipolar(), 0).bp * f1.k;
                const float pass = std::sin (kPi * u);
                const float s = (0.5f * hum + 0.4f * air) * (0.1f + 0.9f * pass) * 1.1f;
                const float pan = u;
                ol = s * std::cos (0.5f * kPi * pan); orr = s * std::sin (0.5f * kPi * pan);
                break;
            }
            case 16:  // Echo Fall: a whoosh that falls away in tempo echoes
            {
                const float pos = u * 8.0f;
                const int k = std::min (7, (int) pos);
                const float t = pos - (float) k;
                const float burst = std::exp (-t * 5.0f) * std::pow (0.72f, (float) k);
                if (up) f1.set (sr, 6000.0 * std::pow (2.0, -0.5 * k) * fm, 1.2);
                const float a = 7.0f * burst * f1.k;
                const bool left = (k % 2) == 0;
                const float n = f1.process (rnd.nextBipolar(), 0).bp;
                ol = a * n * (left ? 1.0f : 0.45f); orr = a * n * (left ? 0.45f : 1.0f);
                break;
            }
            case 17:  // Rumble Down: a low rumble that sinks under the drop
            {
                if (up) { f1.set (sr, std::max (40.0, 260.0 * std::pow (2.0, -2.2 * (double) u) * fm), 1.4); }
                const float sub = std::tanh (1.5f * sine (0, 70.0 * std::pow (2.0, -1.2 * (double) u)));
                const float rum0 = f1.process (rnd.nextBipolar(), 0).lp, rum1 = f1.process (rnd2.nextBipolar(), 1).lp;
                const float a = 0.6f * std::min (1.0f, (1.0f - u) * 4.0f + 0.2f);
                ol = a * (0.55f * sub + 1.6f * rum0); orr = a * (0.55f * sub + 1.6f * rum1);
                break;
            }
            default:  // Static: crackly bursts
            {
                if ((counter & 255) == 1) walkTarget = rnd2.nextBipolar() > -0.2f ? 1.0f : 0.0f;
                if (up) f1.set (sr, 2000.0 * fm, 1.2);
                const float a = walkTarget * 1.6f * f1.k;
                ol = a * f1.process (rnd.nextBipolar() * std::abs (rnd.nextBipolar()), 0).bp;
                orr = a * f1.process (rnd2.nextBipolar() * std::abs (rnd2.nextBipolar()), 1).bp;
                break;
            }
        }
        l += amp * ol; r += amp * orr;
    }
};

/** One drum of the roll (the kick or the snare): hits that speed up through the build. */
struct DrumVoice
{
    double sr = 44100.0;
    FastRandom rnd, rnd2;
    Svf f1;
    OnePoleLP lp;
    bool started = false;
    double nextBeat = 0.0, lastBeat = -1.0, t = 1.0e9, ph = 0.0;
    float decayScale = 1.0f, vel = 1.0f, pitchMul = 1.0f, bright = 1.0f;
    int hits = 0;
    // your own sample: where the hit playing now is, and the one before it fading out so a fast roll never clicks
    static constexpr double kChokeSeconds = 0.004;
    double spos = -1.0, fpos = -1.0;
    float fvel = 0.0f, fadeLeft = 0.0f, fadeLen = 1.0f;
    OnePoleLP sampleLp;

    void prepare (double rate, uint32_t seed)
    {
        sr = rate; rnd.state = 0x7f4a7c15u ^ seed; rnd2.state = 0x94d049bbu ^ seed;
        fadeLen = (float) std::max (1.0, kChokeSeconds * sr);
        reset();
    }
    void reset() { f1.reset(); lp.reset(); sampleLp.reset(); started = false; lastBeat = -1.0; t = 1.0e9; ph = 0.0; spos = fpos = -1.0; fadeLeft = 0.0f; }
    void stop() { started = false; lastBeat = -1.0; }

    /** How many hits per quarter note at u (0..1 through the roll). STEPS doubles in time with the track. */
    static double rateAt (int rateIndex, bool smooth, float u) noexcept
    {
        const double r0 = rollFrom (rateIndex), r1 = rollTo (rateIndex);
        if (smooth) return r0 * std::pow (r1 / r0, (double) clamp01 (u));
        const int doublings = (int) std::lround (std::log2 (r1 / r0));
        const int step = std::min (doublings, (int) std::floor (clamp01 (u) * (float) (doublings + 1)));
        return r0 * std::pow (2.0, (double) step);
    }

    /** beat: quarter notes since this drum came in. u: 0..1 through its roll (sets speed and level).
        allowHits false lets the last hit ring out without new ones. sound 4 plays smp, your own sample
        (the first built-in sound if none is loaded). */
    /** manualRate > 0 is the MANUAL roll: that many hits per quarter note, on the song's grid (beat then counts
        from the start of the build), so every hit lands on a 1/4, 1/8, 1/16 or 1/32 line whatever the rate before it. */
    void process (bool kick, int sound, float tone, double beat, float u, int rateIndex, bool smooth, float pitchSt,
                  bool allowHits, const Clock& c, float& l, float& r, const DrumSample* smp = nullptr, double manualRate = 0.0) noexcept
    {
        const bool useSample = sound >= 4 && smp != nullptr && smp->length() > 0;
        if (sound >= 4 && ! useSample) sound = 0;
        if (beat < lastBeat - 1.0e-9) started = false;   // a LOOP started the roll again
        lastBeat = beat;
        if (allowHits)
        {
            bool hit = false;
            if (manualRate > 0.0)
            {
                // a hit on every grid line of the current rate, but only right as the line goes by: a rate that
                // takes over between two lines waits for its next one instead of hitting off the grid
                if (! started) { started = true; nextBeat = -1.0e9; }
                const double g = std::floor (beat * manualRate + 1.0e-7) / manualRate;
                const double oneSample = c.spq > 0.0 ? 1.5 / c.spq : 1.0e-3;
                if (g > nextBeat + 1.0e-7 && beat - g <= oneSample) { hit = true; nextBeat = g; }   // nextBeat holds the last hit here
            }
            else
            {
                if (! started) { started = true; nextBeat = 0.0; }
                hit = beat + 1.0e-9 >= nextBeat;
            }
            if (hit)
            {
                const double rate = manualRate > 0.0 ? manualRate : rateAt (rateIndex, smooth, u);
                t = 0.0; ph = 0.0; ++hits;
                if (useSample)
                {
                    if (spos >= 0.0) { fpos = spos; fvel = vel; fadeLeft = fadeLen; }   // choke the last hit quickly
                    spos = 0.0;
                    // TONE on a sample: darker to the left, more bite to the right, untouched in the middle
                    sampleLp.setCutoff (sr, tone < 0.5f ? 20000.0 * std::pow (300.0 / 20000.0, (double) (0.5f - tone) * 2.0) : 20000.0);
                }
                vel = 0.35f + 0.65f * std::pow (clamp01 (u), 0.8f);
                const double interval = c.spq / rate / sr;
                decayScale = (float) std::clamp (interval / 0.3, 0.2, 1.0);
                pitchMul = std::pow (2.0f, pitchSt / 12.0f);
                bright = std::pow (2.0f, 2.0f * (tone - 0.5f));
                if (! kick)
                {
                    switch (sound)
                    {
                        case 0:  f1.set (sr, 2000.0 * bright * pitchMul, 0.9); break;
                        case 1:  f1.set (sr, 1200.0 * bright * pitchMul, 1.5); break;
                        case 2:  f1.set (sr, 3000.0 * bright * pitchMul, 0.7); break;
                        default: lp.setCutoff (sr, std::min (18000.0, 8000.0 * bright)); break;
                    }
                }
                if (manualRate <= 0.0)
                    nextBeat = smooth ? nextBeat + 1.0 / rate : (std::floor (beat * rate + 1.0e-6) + 1.0) / rate;
            }
        }
        if (useSample) { playSample (*smp, tone, l, r); return; }
        if (t > 2.0) return;
        const float tt = (float) t;
        const float ds = decayScale;
        float ol = 0.0f, orr = 0.0f;
        if (kick)
        {
            double f; float env, drive = 1.0f + 2.0f * tone, extra = 0.0f;
            switch (sound)
            {
                case 0:  f = 55.0 + 150.0 * std::exp (-t / 0.02);  env = std::exp (-tt / (0.25f * ds)); break;            // Punch
                case 1:  f = 45.0 + 90.0 * std::exp (-t / 0.04);   env = std::exp (-tt / (0.45f * ds)); break;            // Deep
                case 2:  f = 60.0 + 200.0 * std::exp (-t / 0.012); env = std::exp (-tt / (0.18f * ds)); drive = 2.5f + 4.0f * tone; break;   // Hard
                default: f = 50.0 + 60.0 * std::exp (-t / 0.03);   env = std::exp (-tt / (0.12f * ds));                   // Thump
                         extra = 0.3f * lp.process (rnd.nextBipolar(), 0) * std::exp (-tt / 0.02f); break;
            }
            ph += f * pitchMul / sr;
            ph -= std::floor (ph);
            const float click = tone * rnd.nextBipolar() * std::exp (-tt / 0.003f) * 0.4f;
            const float body = std::sin (kTwoPi * (float) ph) * env + click + extra;
            ol = orr = std::tanh (drive * body) / std::tanh (drive) * 0.85f;
        }
        else
        {
            const float nl = rnd.nextBipolar(), nr = rnd2.nextBipolar();
            switch (sound)
            {
                case 0:   // Crack
                {
                    const float body = 0.6f * std::sin (kTwoPi * 185.0f * pitchMul * tt) * std::exp (-tt / 0.03f);
                    const float env = std::exp (-tt / (0.12f * ds));
                    ol = body + 1.4f * env * f1.process (nl, 0).bp;
                    orr = body + 1.4f * env * f1.process (nr, 1).bp;
                    break;
                }
                case 1:   // Clap: three quick slaps, then the tail
                {
                    const float env = tt < 0.03f ? std::exp (-std::fmod (tt, 0.01f) / 0.003f) : std::exp (-(tt - 0.03f) / (0.1f * ds));
                    ol = 2.2f * env * f1.process (nl, 0).bp;
                    orr = 2.2f * env * f1.process (nr, 1).bp;
                    break;
                }
                case 2:   // Tight
                {
                    const float body = 0.5f * std::sin (kTwoPi * 240.0f * pitchMul * tt) * std::exp (-tt / 0.015f);
                    const float env = std::exp (-tt / (0.05f * ds));
                    ol = body + 0.9f * env * f1.process (nl, 0).hp;
                    orr = body + 0.9f * env * f1.process (nr, 1).hp;
                    break;
                }
                default:  // Noise
                {
                    const float env = std::exp (-tt / (0.2f * ds));
                    ol = 0.6f * env * lp.process (nl, 0);
                    orr = 0.6f * env * lp.process (nr, 1);
                    break;
                }
            }
        }
        l += vel * ol; r += vel * orr;
        t += 1.0 / sr;
    }

    void playSample (const DrumSample& smp, float tone, float& l, float& r) noexcept
    {
        if (spos < 0.0 && fpos < 0.0) return;
        const double step = smp.rate / sr * (double) pitchMul;
        float ol = 0.0f, orr = 0.0f;
        if (spos >= 0.0)
        {
            smp.read (spos, ol, orr);
            ol *= vel; orr *= vel;
            spos += step;
            if (spos >= (double) smp.length()) spos = -1.0;
        }
        if (fpos >= 0.0 && fadeLeft > 0.0f)
        {
            float a = 0.0f, b = 0.0f;
            smp.read (fpos, a, b);
            const float g = fvel * fadeLeft / fadeLen;
            ol += g * a; orr += g * b;
            fpos += step;
            fadeLeft -= 1.0f;
            if (fadeLeft <= 0.0f || fpos >= (double) smp.length()) fpos = -1.0;
        }
        if (tone < 0.499f) { ol = sampleLp.process (ol, 0); orr = sampleLp.process (orr, 1); }
        else if (tone > 0.501f)
        {
            const float drive = 1.0f + 12.0f * (tone - 0.5f);
            const float norm = 1.0f / std::tanh (drive);
            ol = std::tanh (drive * ol) * norm; orr = std::tanh (drive * orr) * norm;
        }
        l += ol; r += orr;
        t += 1.0 / sr;
    }
};

/** The hit on the drop (or at the start of a FALL). */
struct Impact
{
    double sr = 44100.0;
    FastRandom rnd, rnd2;
    Metal metal;
    OnePoleHP hp;
    OnePoleLP lp;
    BlepSquare sq;
    bool active = false;
    int type = 1;
    double t = 0.0, phase = 0.0;
    float glitchHz = 440.0f;
    int glitchStep = -1;

    void prepare (double rate) { sr = rate; hp.setCutoff (rate, 3500.0); lp.setCutoff (rate, 5000.0); reset(); }
    void reset() { active = false; hp.reset(); lp.reset(); metal.reset(); rnd.state = 0x2468ace1u; rnd2.state = 0x13579bdfu; }
    void trigger (int impactType)
    {
        if (impactType <= 0) return;
        active = true; type = impactType; t = 0.0; phase = 0.0; glitchStep = -1;
    }
    inline void process (float& l, float& r, float level) noexcept
    {
        if (! active) return;
        const float tt = (float) t;
        float hl = 0.0f, hr = 0.0f;
        switch (type)
        {
            case 1:   // Sub Boom
            {
                const double f = 40.0 + 80.0 * std::exp (-tt / 0.06);
                phase += f / sr;
                const float body = std::sin (kTwoPi * (float) wrap01 (phase)) * std::exp (-tt / 0.9f);
                const float click = tt < 0.004f ? rnd.nextBipolar() * (1.0f - tt / 0.004f) * 0.5f : 0.0f;
                hl = hr = std::tanh (1.6f * (body + click)) * 0.9f;
                if (tt > 3.0f) active = false;
                break;
            }
            case 2:   // Crash
            {
                const float m = metal.next (480.0, sr);
                const float env = std::exp (-tt / 0.9f) * (1.0f - std::exp (-tt / 0.002f));
                hl = env * hp.process (0.7f * rnd.nextBipolar() + 0.6f * m, 0);
                hr = env * hp.process (0.7f * rnd2.nextBipolar() + 0.6f * m, 1);
                if (tt > 5.0f) active = false;
                break;
            }
            case 3:   // Glitch: a burst of stuttered zaps
            {
                const int step = (int) (tt / 0.035f);
                if (step != glitchStep) { glitchStep = step; glitchHz = 150.0f * std::pow (2.0f, 4.0f * (0.5f + 0.5f * rnd.nextBipolar())); }
                const float inStep = tt - (float) step * 0.035f;
                const float gate = inStep < 0.024f ? 1.0f : 0.0f;
                const float env = std::exp (-tt / 0.35f) * gate;
                const float s = 0.6f * sq.next (glitchHz, sr) + 0.4f * lp.process (rnd.nextBipolar(), 0);
                hl = hr = env * s;
                if (tt > 1.2f) active = false;
                break;
            }
            default:  // Big Hit
            {
                const double f = 55.0 + 60.0 * std::exp (-tt / 0.03);
                phase += f / sr;
                const float body = std::sin (kTwoPi * (float) wrap01 (phase)) * std::exp (-tt / 0.25f);
                const float nl = lp.process (rnd.nextBipolar(), 0), nr = lp.process (rnd2.nextBipolar(), 1);
                const float env = std::exp (-tt / 0.12f) + 0.25f * std::exp (-tt / 0.6f);
                hl = std::tanh (1.4f * (0.8f * body + 0.9f * env * nl));
                hr = std::tanh (1.4f * (0.8f * body + 0.9f * env * nr));
                if (tt > 2.5f) active = false;
                break;
            }
        }
        l += level * hl; r += level * hr;
        t += 1.0 / sr;
    }
};
} // namespace elv8
