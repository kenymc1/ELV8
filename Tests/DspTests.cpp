// ELV8 - sound engine tests. Run: ./Elv8DspTests  (exit code 0 = all passed)
#include "dsp/Engine.h"
#include <map>
#include <cstdio>
#include <random>

// the tests compare floats exactly on purpose: "untouched" means bit-exact
JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wfloat-equal")

using namespace elv8;

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++failures; std::printf ("  FAIL: " __VA_ARGS__); std::printf ("   [line %d]\n", __LINE__); } else { std::printf ("  ok: " __VA_ARGS__); std::printf ("\n"); } } while (0)

// ---- a synthetic loop: kick, snare, hats and a chord, 120 bpm
static juce::AudioBuffer<float> makeLoop (double sr, double seconds)
{
    const int n = (int) (sr * seconds);
    juce::AudioBuffer<float> b (2, n);
    b.clear();
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    const int beat = (int) (sr * 0.5);
    for (int start = 0; start < n; start += beat / 2)
    {
        const int step = start / (beat / 2);
        for (int i = 0; i < (int) (sr * 0.4) && start + i < n; ++i)
        {
            const float t = (float) i / (float) sr;
            float s = 0.0f;
            if (step % 4 == 0) s += 0.7f * std::sin (kTwoPi * 55.0f * (1.0f + 2.0f * std::exp (-t / 0.03f)) * t) * std::exp (-t / 0.18f);
            if (step % 4 == 2 && t < 0.2f) s += 0.4f * u (rng) * std::exp (-t / 0.06f);
            if (t < 0.04f) s += 0.12f * u (rng) * std::exp (-t / 0.01f);
            b.addSample (0, start + i, s); b.addSample (1, start + i, s * 0.95f);
        }
    }
    for (int i = 0; i < n; ++i)
    {
        const float t = (float) i / (float) sr;
        const float pad = 0.08f * (std::sin (kTwoPi * 220.0f * t) + std::sin (kTwoPi * 277.2f * t) + std::sin (kTwoPi * 329.6f * t));
        b.addSample (0, i, pad); b.addSample (1, i, pad);
    }
    return b;
}

struct Run
{
    double sr = 48000.0;
    int block = 512;
    Transport t;
    Run() { t.hasHost = true; t.playing = true; t.bpm = 120.0; t.ppq = 0.0; }
};

/** What a test may change before each block. */
struct BlockCtx
{
    EngineParams& p;
    Transport& t;
    Triggers& trig;
    const juce::AudioBuffer<float>*& sidechain;
    int pos, len;
};

/** Renders `in` through a fresh engine. onBlock may change the settings between blocks. */
template <typename F>
static juce::AudioBuffer<float> render (Engine& e, const juce::AudioBuffer<float>& in, EngineParams p, Run run, F&& onBlock)
{
    e.prepare (run.sr, run.block);
    juce::AudioBuffer<float> out (in);
    const double qps = run.t.bpm / 60.0 / run.sr;
    for (int pos = 0; pos < out.getNumSamples(); pos += run.block)
    {
        const int len = std::min (run.block, out.getNumSamples() - pos);
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), out.getNumChannels(), pos, len);
        Transport t = run.t;
        t.ppq = run.t.ppq + pos * qps;
        Triggers trig;
        const juce::AudioBuffer<float>* sc = nullptr;
        BlockCtx ctx { p, t, trig, sc, pos, len };
        onBlock (ctx);
        e.process (view, sc, p, t, trig);
    }
    return out;
}
static juce::AudioBuffer<float> render (Engine& e, const juce::AudioBuffer<float>& in, const EngineParams& p, Run run = {})
{
    return render (e, in, p, run, [] (BlockCtx&) {});
}

static float maxDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from = 0, int to = -1)
{
    if (to < 0) to = a.getNumSamples();
    float m = 0.0f;
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int i = from; i < to; ++i) m = std::max (m, std::abs (a.getSample (c, i) - b.getSample (c, i)));
    return m;
}
static bool allFinite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}
static float rms (const juce::AudioBuffer<float>& b, int from, int to)
{
    double s = 0.0; int n = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = from; i < to; ++i) { s += (double) b.getSample (c, i) * b.getSample (c, i); ++n; }
    return n > 0 ? (float) std::sqrt (s / n) : 0.0f;
}

/** Settings with every sound off, so only the build clock and the track motion are left. */
static EngineParams quiet()
{
    EngineParams p;
    p.riserType = { 0, 0, 0 }; p.sweepType = { 0, 0, 0 }; p.impact = 0;
    p.filter = 0.0f; p.wash = 0.0f; p.pitchSt = 0.0f; p.lfoDepth = 0.0f;
    return p;
}

/** Presses GO for the first `blocks` blocks from block `from`, then lets go. */
static auto goAt (int fromSample, int blockSize)
{
    return [fromSample, blockSize] (BlockCtx& c) { c.p.go = c.pos >= fromSample && c.pos < fromSample + blockSize * 2; };
}

int main()
{
    const double sr = 48000.0;
    const auto loop = makeLoop (sr, 14.0);   // 28 quarters at 120 bpm
    const double spq = sr * 0.5;             // samples per quarter

    std::printf ("Idle and pass-through\n");
    {
        Engine e;
        auto out = render (e, loop, EngineParams());
        CHECK (maxDiff (out, loop) == 0.0f, "with no build running, every sample comes out exactly as it went in");
        CHECK (e.dropCount.load() == 0, "nothing drops on its own");
    }
    {
        Engine e;
        auto p = quiet();
        auto out = render (e, loop, p, Run(), goAt (0, 512));
        CHECK (e.dropCount.load() == 1, "a build with every sound off still drops");
        CHECK (maxDiff (out, loop) == 0.0f, "with FILTER, WASH, PITCH and every sound at 0, a build leaves the track untouched");
    }
    {
        Engine e;
        EngineParams p; p.mix = 0.0f;
        auto out = render (e, loop, p, Run(), goAt (0, 512));
        CHECK (maxDiff (out, loop) == 0.0f, "MIX at 0 leaves the track untouched, even during a build");
    }

    std::printf ("Build clock\n");
    {
        Engine e;
        auto p = quiet();
        render (e, loop, p, Run(), goAt (0, 512));
        const double want = 16.0;   // 4 bars of 4/4
        CHECK (std::abs (e.lastDropPpq() - want) < 1.5 / spq, "GO on the bar lands the drop exactly 4 bars later (at %.5f quarters)", e.lastDropPpq());
    }
    {
        Engine e;
        auto p = quiet();
        const int late = (int) (0.1 * spq);   // GO a little after the bar line
        Run run; run.block = 64;
        render (e, loop, p, run, [late] (BlockCtx& c) { c.p.go = c.pos >= late && c.pos < late + 256; });
        CHECK (std::abs (e.lastDropPpq() - 16.0) < 1.5 / spq, "GO a moment after the bar still starts from that bar (drop at %.4f)", e.lastDropPpq());
    }
    {
        Engine e;
        auto p = quiet();
        const int at = (int) (1.0 * spq);
        Run run; run.block = 64;
        render (e, loop, p, run, [at] (BlockCtx& c) { c.p.go = c.pos >= at && c.pos < at + 256; });
        CHECK (std::abs (e.lastDropPpq() - 20.0) < 1.5 / spq, "GO on beat 2 waits for the next bar (drop at %.4f)", e.lastDropPpq());
    }
    {
        Engine e;
        auto p = quiet(); p.onBar = false;
        const int at = (int) (1.0 * spq);
        Run run; run.block = 64;
        render (e, loop, p, run, [at] (BlockCtx& c) { c.p.go = c.pos >= at && c.pos < at + 256; });
        CHECK (std::abs (e.lastDropPpq() - 17.0) < 70.0 / spq, "ON BAR off starts the build the moment you fire it (drop at %.4f)", e.lastDropPpq());
    }
    for (int bs : { 1, 7, 64, 333, 2048 })
    {
        Engine e;
        auto p = quiet();
        Run run; run.block = bs;
        render (e, loop, p, run, [bs] (BlockCtx& c) { c.p.go = c.pos < std::max (bs * 2, 256); });
        CHECK (e.dropCount.load() == 1 && std::abs (e.lastDropPpq() - 16.0) < 1.5 / spq, "block size %d: one drop, on the bar", bs);
    }
    {
        Engine e;
        auto p = quiet(); p.lengthIndex = 0;   // 1 bar
        render (e, loop, p, Run(), goAt (0, 512));
        CHECK (std::abs (e.lastDropPpq() - 4.0) < 1.5 / spq, "LENGTH 1 BAR drops after one bar");
    }
    {
        Engine e;
        auto p = quiet(); p.loop = true; p.lengthIndex = 0;
        render (e, loop, p, Run(), goAt (0, 512));
        CHECK (e.dropCount.load() == 6, "LOOP keeps building and dropping every bar (%d drops in 7 bars)", e.dropCount.load());
    }
    {
        Engine e;
        auto p = quiet();
        const int again = (int) (6.0 * spq);
        render (e, loop, p, Run(), [again] (BlockCtx& c) { c.p.go = c.pos < 1024 || (c.pos >= again && c.pos < again + 1024); });
        CHECK (e.dropCount.load() == 0, "pressing GO again during a build stops it");
    }
    {
        Engine e;
        auto p = quiet();
        const int jump = (int) (6.0 * spq);
        render (e, loop, p, Run(), [jump] (BlockCtx& c)
        {
            c.p.go = c.pos < 1024;
            if (c.pos >= jump) c.t.ppq += 32.0;   // the song jumps ahead
        });
        CHECK (e.dropCount.load() == 0, "a song jump cancels the build, so no drop lands in the wrong place");
    }
    {
        Engine e;
        auto p = quiet();
        Run run; run.t.hasHost = false; run.t.playing = false;
        render (e, loop, p, run, goAt (0, 512));
        CHECK (e.dropCount.load() == 1, "with no host clock (the standalone app) GO still builds and drops");
    }

    std::printf ("FX row\n");
    {
        juce::AudioBuffer<float> silence (2, (int) (sr * 9.0));
        silence.clear();
        auto build = [] { auto p = quiet(); p.riserType = { 2, 0, 0 }; p.riserLvl = { 1.0f, 0, 0 }; p.sweepType = { 1, 0, 0 }; p.sweepLvl = { 1.0f, 0, 0 }; return p; };
        Engine e0;
        const auto ref = render (e0, silence, build(), Run(), goAt (0, 512));
        struct Knob { const char* name; float EngineParams::* field; float value; };
        const Knob knobs[] = { { "CUTOFF", &EngineParams::fxCutoff, 0.35f }, { "RESONANCE", &EngineParams::fxReso, 0.7f },
                               { "CHORUS", &EngineParams::fxChorus, 0.7f }, { "FLANGER", &EngineParams::fxFlanger, 0.7f },
                               { "DELAY", &EngineParams::fxDelay, 0.7f }, { "REVERB", &EngineParams::fxReverb, 0.7f },
                               { "WOBBLE", &EngineParams::fxWobble, 0.7f }, { "VIBRATO", &EngineParams::fxVibrato, 0.7f } };
        for (const auto& k : knobs)
        {
            Engine e;
            auto p = build(); p.*(k.field) = k.value;
            const auto out = render (e, silence, p, Run(), goAt (0, 512));
            const float d = maxDiff (out, ref, (int) (sr * 2.0), (int) (sr * 8.0));
            const float pk = out.getMagnitude (0, out.getNumSamples());
            CHECK (allFinite (out) && d > 1.0e-3f && pk < 4.0f, "%s changes the sound and stays in range (difference %.3f, peak %.2f)", k.name, d, pk);
        }
        {
            // every knob turned up at once on silence: still silence, nothing blows up
            Engine e;
            auto p = quiet(); p.fxCutoff = 0.2f; p.fxReso = 1.0f; p.fxChorus = p.fxFlanger = p.fxDelay = p.fxReverb = p.fxWobble = p.fxVibrato = 1.0f;
            const auto out = render (e, silence, p);
            CHECK (allFinite (out) && out.getMagnitude (0, out.getNumSamples()) < 1.0e-6f, "all eight up on silence stays silent");
        }
        {
            // every knob up during a build: loud but finite
            Engine e;
            auto p = build(); p.fxCutoff = 0.5f; p.fxReso = 1.0f; p.fxChorus = p.fxFlanger = p.fxDelay = p.fxReverb = p.fxWobble = p.fxVibrato = 1.0f;
            const auto out = render (e, silence, p, Run(), goAt (0, 512));
            CHECK (allFinite (out) && out.getMagnitude (0, out.getNumSamples()) < 4.0f, "all eight up during a build stays in range (peak %.2f)", out.getMagnitude (0, out.getNumSamples()));
        }
        {
            // the CUTOFF knob turned down, then back to 100%: once it settles ELV8 sounds exactly as it does untouched
            Engine e;
            const auto out = render (e, silence, build(), Run(), [] (BlockCtx& c)
            {
                c.p.go = c.pos < 1024;
                c.p.fxCutoff = c.pos < 48000 ? 0.3f : 1.0f;
            });
            CHECK (maxDiff (out, ref, (int) (sr * 3.0), (int) (sr * 9.0)) == 0.0f, "back at rest, the FX row is fully out of the way (bit-exact)");
            CHECK (maxDiff (out, ref, 0, (int) (sr * 1.0)) > 1.0e-4f, "while it's turned down, CUTOFF is heard");
        }
        {
            // DELAY and REVERB ring out after their knobs go back to zero
            Engine e;
            const auto out = render (e, silence, build(), Run(), [] (BlockCtx& c)
            {
                c.p.go = c.pos < 1024;
                c.p.fxReverb = c.pos < (int) (48000 * 5.5) ? 0.8f : 0.0f;
            });
            const float tail = maxDiff (out, ref, (int) (sr * 5.6), (int) (sr * 6.5));
            CHECK (tail > 1.0e-3f, "REVERB rings out after it's turned down (%.4f)", tail);
        }
    }

    std::printf ("Triggers\n");
    {
        Engine e;
        auto p = quiet(); p.trigger = 1;
        render (e, loop, p, Run(), [] (BlockCtx& c) { if (c.pos == 0) c.trig.add (10); });
        CHECK (e.dropCount.load() == 1 && std::abs (e.lastDropPpq() - 16.0) < 1.5 / spq, "MIDI NOTE: a key fires the build");
    }
    {
        Engine e;
        auto p = quiet(); p.trigger = 0;
        render (e, loop, p, Run(), [] (BlockCtx& c) { if (c.pos == 0) c.trig.add (10); });
        CHECK (e.dropCount.load() == 0, "GO BUTTON: keys are ignored");
    }
    {
        // a kick on the sidechain from 1 second in, every beat
        juce::AudioBuffer<float> kick (2, loop.getNumSamples());
        kick.clear();
        for (int s = (int) sr; s < kick.getNumSamples(); s += (int) spq)
            for (int i = 0; i < 2000 && s + i < kick.getNumSamples(); ++i)
            {
                const float v = 0.8f * std::sin (kTwoPi * 60.0f * (float) i / (float) sr) * std::exp (-(float) i / 2000.0f);
                kick.setSample (0, s + i, v); kick.setSample (1, s + i, v);
            }
        for (int trig : { 2, 0 })
        {
            Engine e;
            auto p = quiet(); p.trigger = trig;
            juce::AudioBuffer<float> scView;
            render (e, loop, p, Run(), [&] (BlockCtx& c)
            {
                scView.setDataToReferTo (kick.getArrayOfWritePointers(), 2, c.pos, c.len);
                c.sidechain = &scView;
            });
            if (trig == 2)
                CHECK (e.dropCount.load() == 1 && std::abs (e.lastDropPpq() - 20.0) < 1.5 / spq,
                       "SIDECHAIN: the first kick fires one build on the next bar, and the kicks during it don't stop it (drop at %.3f)", e.lastDropPpq());
            else
                CHECK (e.dropCount.load() == 0, "GO BUTTON: the sidechain is ignored");
        }
    }

    std::printf ("Fall mode\n");
    {
        Engine e;
        auto p = quiet(); p.mode = 1; p.filter = 0.8f; p.impact = 1;
        float firstMotion = -1.0f, lastMotion = -1.0f;
        int firstDrops = -1;
        render (e, loop, p, Run(), [&] (BlockCtx& c)
        {
            c.p.go = c.pos < 1024;
            if (c.pos == 1024 * 4) { firstMotion = e.motion.load(); firstDrops = e.dropCount.load(); }
            if (c.pos == (int) (15.5 * spq) / 512 * 512) lastMotion = e.motion.load();
        });
        CHECK (firstDrops == 1, "FALL hits the impact at the start");
        CHECK (firstMotion > 0.9f, "FALL starts with the track fully moved (%.2f)", firstMotion);
        CHECK (lastMotion >= 0.0f && lastMotion < 0.1f, "and ends with it back to normal (%.3f)", lastMotion);
        CHECK (e.buildState.load() == 0, "then goes idle");
    }

    std::printf ("Sounds\n");
    {
        juce::AudioBuffer<float> silence (2, (int) (sr * 9.0));
        silence.clear();
        auto check = [&] (const char* what, int index, const std::function<void (EngineParams&)>& set)
        {
            Engine e;
            auto p = quiet();
            set (p);
            auto out = render (e, silence, p, Run(), goAt (0, 512));
            const float level = rms (out, (int) (sr * 4.0), (int) (sr * 8.0));
            CHECK (allFinite (out) && level > 1.0e-4f && out.getMagnitude (0, out.getNumSamples()) < 4.0f,
                   "%s %d plays and stays in range (rms %.4f, peak %.2f)", what, index, level, out.getMagnitude (0, out.getNumSamples()));
        };
        for (int s = 1; s <= kNumRiserSounds; ++s)
            check (riserNames()[(size_t) s - 1].c_str(), s, [s] (EngineParams& p) { p.riserType = { s, 0, 0 }; p.riserLvl = { 1.0f, 0, 0 }; });
        for (int s = 1; s <= kNumSweepSounds; ++s)
            check (sweepNames()[(size_t) s - 1].c_str(), s, [s] (EngineParams& p) { p.sweepType = { s, 0, 0 }; p.sweepLvl = { 1.0f, 0, 0 }; p.sweepDrop = { false, false, false }; });
        for (int s = 1; s <= 4; ++s)
        {
            Engine e;
            auto p = quiet(); p.impact = s; p.lengthIndex = 0;
            auto out = render (e, silence, p, Run(), goAt (0, 512));
            const float level = rms (out, (int) (sr * 2.0), (int) (sr * 2.5));
            CHECK (allFinite (out) && level > 1.0e-3f, "impact %d hits on the drop (rms %.4f)", s, level);
        }
        {
            Engine e;
            auto p = quiet(); p.sweepType = { 4, 0, 0 }; p.sweepDrop = { true, false, false }; p.sweepLvl = { 1.0f, 0, 0 }; p.lengthIndex = 0;
            auto out = render (e, silence, p, Run(), goAt (0, 512));
            CHECK (rms (out, 0, (int) (sr * 1.9)) == 0.0f && rms (out, (int) (sr * 2.05), (int) (sr * 3.5)) > 1.0e-3f,
                   "a sweep set to DROP stays quiet during the build and plays after the drop");
        }
        {
            Engine e;
            auto p = quiet(); p.riserType = { 1, 0, 0 }; p.riserIn = { 0.5f, 0, 0 }; p.riserLvl = { 1.0f, 0, 0 };
            auto out = render (e, silence, p, Run(), goAt (0, 512));
            CHECK (rms (out, 0, (int) (sr * 3.9)) == 0.0f && rms (out, (int) (sr * 5.0), (int) (sr * 7.9)) > 1.0e-3f,
                   "a riser set to start at 1/2 comes in half way through the build");
        }
    }

    std::printf ("Drum roll\n");
    {
        juce::AudioBuffer<float> silence (2, (int) (sr * 10.0));
        silence.clear();
        const int dropAt = (int) (sr * 8.0);   // 4 bars at 120 bpm
        for (int k = 0; k < 2; ++k)
            for (int s = 0; s < 4; ++s)
            {
                Engine e;
                auto p = quiet();
                auto& d = k == 0 ? p.kick : p.snare;
                d.on = true; d.sound = s; d.in = 0.0f; d.level = 1.0f;
                auto out = render (e, silence, p, Run(), goAt (0, 512));
                const float level = rms (out, (int) (sr * 1.0), (int) (sr * 7.9));
                CHECK (allFinite (out) && level > 1.0e-3f && out.getMagnitude (0, out.getNumSamples()) < 4.0f,
                       "%s sound %d plays and stays in range (rms %.4f)", k == 0 ? "kick" : "snare", s, level);
                CHECK (rms (out, dropAt + (int) (sr * 0.05), out.getNumSamples()) == 0.0f && rms (out, dropAt + (int) (sr * 0.005), dropAt + (int) (sr * 0.05)) < 0.05f * level,
                       "%s sound %d stops dead on the drop (%.5f just after, %.6f later)", k == 0 ? "kick" : "snare", s, rms (out, dropAt + (int) (sr * 0.005), dropAt + (int) (sr * 0.05)), rms (out, dropAt + (int) (sr * 0.05), out.getNumSamples()));
            }

        // hits speed up and land on the grid (STEPS)
        for (int rateIndex = 0; rateIndex < 4; ++rateIndex)
        {
            Engine e;
            auto p = quiet(); p.kick.on = true; p.kick.in = 0.0f; p.kick.rate = rateIndex; p.rollCurve = 0;
            Run run; run.block = 32;
            int firstHalf = 0, lastQuarter = 0, offGrid = 0, prev = 0;
            render (e, silence, p, run, [&] (BlockCtx& c)
            {
                goAt (0, 32) (c);
                const int h = e.kickHits.load();
                if (h != prev)
                {
                    const int pos = c.pos - 32;   // the hit fell in the block before
                    const int grid = (int) (spq / 8.0);
                    const int m = ((pos % grid) + grid) % grid;
                    if (m > 64 && m < grid - 64) ++offGrid;
                    if (pos < dropAt / 2) firstHalf += h - prev;
                    else if (pos >= dropAt * 3 / 4 && pos < dropAt) lastQuarter += h - prev;
                    prev = h;
                }
            });
            CHECK (lastQuarter > firstHalf / 2 * 1, "kick rate %d speeds up (first half %d hits, last quarter %d)", rateIndex, firstHalf, lastQuarter);
            CHECK (offGrid == 0, "kick rate %d hits land on the beat grid (%d off)", rateIndex, offGrid);
        }

        // SMOOTH still speeds up
        {
            Engine e;
            auto p = quiet(); p.snare.on = true; p.snare.in = 0.0f; p.snare.rate = 1; p.rollCurve = 1;
            int early = 0, late = 0, prev = 0;
            render (e, silence, p, Run(), [&] (BlockCtx& c)
            {
                goAt (0, 512) (c);
                const int h = e.snareHits.load();
                if (c.pos < (int) (sr * 2.0)) early += h - prev; else if (c.pos >= (int) (sr * 6.0) && c.pos < dropAt) late += h - prev;
                prev = h;
            });
            CHECK (late > early * 3, "SMOOTH snare roll speeds up (first 2 s %d hits, last 2 s %d)", early, late);
        }

        // start fraction: a snare at 1/2 waits for half the build
        {
            Engine e;
            auto p = quiet(); p.snare.on = true; p.snare.in = 0.5f;
            int beforeHalf = -1;
            auto out = render (e, silence, p, Run(), [&] (BlockCtx& c)
            {
                goAt (0, 512) (c);
                if (c.pos == (int) (sr * 3.9) / 512 * 512) beforeHalf = e.snareHits.load();
            });
            CHECK (beforeHalf == 0 && rms (out, 0, (int) (sr * 3.9)) == 0.0f && rms (out, (int) (sr * 4.1), (int) (sr * 7.9)) > 1.0e-3f,
                   "a snare set to start at 1/2 comes in half way through the build");
        }

        // FALL: the roll slows down and fades after the impact
        {
            Engine e;
            auto p = quiet(); p.mode = 1; p.kick.on = true; p.kick.in = 0.0f;
            auto out = render (e, silence, p, Run(), goAt (0, 512));
            CHECK (allFinite (out) && rms (out, 0, (int) (sr * 2.0)) > rms (out, (int) (sr * 6.0), (int) (sr * 7.9)),
                   "in FALL the roll starts busy and thins out");
        }

        // MANUAL: each block plays at its own rate, on the song's grid, from where its line sits
        {
            struct Region { double from, to; int hits = 0; };
            auto countHits = [&] (EngineParams p, int drum, std::vector<Region>& regions, int& offGrid, int& total)
            {
                Engine e;
                Run run; run.block = 32;
                int prev = 0;
                offGrid = 0; total = 0;
                render (e, silence, p, run, [&] (BlockCtx& c)
                {
                    goAt (0, 32) (c);
                    const int h = drum == 0 ? e.kickHits.load() : e.snareHits.load();
                    if (h != prev)
                    {
                        const int pos = c.pos - 32;   // the hit fell in the block before
                        const int grid = (int) (spq / 8.0);
                        const int m = ((pos % grid) + grid) % grid;
                        if (m > 64 && m < grid - 64) ++offGrid;
                        const double q = (double) pos / spq;
                        for (auto& r : regions) if (q >= r.from - 0.01 && q < r.to - 0.01) r.hits += h - prev;
                        total += h - prev;
                        prev = h;
                    }
                });
            };
            {
                auto p = quiet(); p.rollMode = 1; p.kick.on = true; p.kick.in = 0.0f;   // blocks 1/4, 1/8, 1/16, 1/32 from 0, 50, 75, 87.5%
                std::vector<Region> regions { { 0, 8 }, { 8, 12 }, { 12, 14 }, { 14, 16 }, { 16, 40 } };
                int off = 0, total = 0;
                countHits (p, 0, regions, off, total);
                CHECK (regions[0].hits == 8 && regions[1].hits == 8 && regions[2].hits == 8 && regions[3].hits == 16 && regions[4].hits == 0,
                       "MANUAL kick plays 1/4, 1/8, 1/16 then 1/32 exactly where its blocks sit (%d, %d, %d, %d hits, %d after the drop)",
                       regions[0].hits, regions[1].hits, regions[2].hits, regions[3].hits, regions[4].hits);
                CHECK (off == 0, "MANUAL kick hits all land on the grid (%d off)", off);
            }
            {
                // a rate that takes over between two grid lines waits for its next line, and nothing lands off the grid
                auto p = quiet(); p.rollMode = 1; p.kick.on = true; p.kick.in = 0.0f;
                p.kick.blockRate = { 0, 2, 2, 3 }; p.kick.blockAt = { 0.0f, 0.53f, 0.9f, 0.95f };   // 1/16 from beat 8.48
                std::vector<Region> regions { { 8.0, 8.5 }, { 8.5, 9.0 } };
                int off = 0, total = 0;
                countHits (p, 0, regions, off, total);
                CHECK (regions[0].hits == 1 && regions[1].hits == 2 && off == 0,
                       "MANUAL: a rate that takes over off the grid waits for its next 1/16 (%d hits in 8-8.5, %d in 8.5-9, %d off)",
                       regions[0].hits, regions[1].hits, off);
            }
            {
                // a snare that comes in later starts on the grid at its own block's rate, and its blocks don't move with IN
                auto p = quiet(); p.rollMode = 1; p.snare.on = true; p.snare.in = 0.25f;
                std::vector<Region> regions { { 0, 4 }, { 4, 8 }, { 8, 16 } };
                int off = 0, total = 0;
                countHits (p, 1, regions, off, total);
                CHECK (regions[0].hits == 0 && regions[1].hits == 4 && regions[2].hits == 32 && off == 0,
                       "MANUAL snare from 1/4 of the build: nothing before it, then its blocks (%d, %d, %d hits)", regions[0].hits, regions[1].hits, regions[2].hits);
            }
            {
                // the same blocks slow down again too: 1/32 then 1/4
                auto p = quiet(); p.rollMode = 1; p.kick.on = true; p.kick.in = 0.0f;
                p.kick.blockRate = { 3, 0, 0, 0 }; p.kick.blockAt = { 0.0f, 0.25f, 1.0f, 1.0f };
                std::vector<Region> regions { { 0, 4 }, { 4, 16 } };
                int off = 0, total = 0;
                countHits (p, 0, regions, off, total);
                CHECK (regions[0].hits == 32 && regions[1].hits == 12 && off == 0,
                       "MANUAL: a block can be slower than the one before it (%d then %d hits)", regions[0].hits, regions[1].hits);
            }
            {
                // AUTO ignores the blocks completely: same sound whatever they're set to
                auto a = quiet(); a.kick.on = true; a.snare.on = true; a.kick.in = 0.0f;
                auto b = a;
                b.kick.blockRate = { 3, 3, 0, 1 }; b.kick.blockAt = { 0.0f, 0.1f, 0.2f, 0.3f };
                b.snare.blockRate = { 2, 0, 3, 3 }; b.snare.blockAt = { 0.0f, 0.4f, 0.6f, 0.61f };
                Engine e1, e2;
                auto o1 = render (e1, silence, a, Run(), goAt (0, 512));
                auto o2 = render (e2, silence, b, Run(), goAt (0, 512));
                CHECK (maxDiff (o1, o2) == 0.0f && rms (o1, 0, dropAt) > 1.0e-3f, "AUTO plays exactly as before, whatever the MANUAL blocks are set to");
            }
            {
                // MANUAL with LOOP plays the same blocks again on the next build, and stays finite in a FALL
                auto p = quiet(); p.rollMode = 1; p.kick.on = true; p.kick.in = 0.0f; p.loop = true;
                std::vector<Region> regions { { 0, 16 }, { 16, 32 } };
                juce::AudioBuffer<float> longer (2, (int) (sr * 17.0)); longer.clear();
                Engine e; Run run; run.block = 32; int prev = 0;
                render (e, longer, p, run, [&] (BlockCtx& c)
                {
                    goAt (0, 32) (c);
                    const int h = e.kickHits.load();
                    const double q = (double) (c.pos - 32) / spq;
                    for (auto& r : regions) if (q >= r.from - 0.01 && q < r.to - 0.01) r.hits += h - prev;
                    prev = h;
                });
                CHECK (regions[0].hits == 40 && regions[1].hits == 40, "MANUAL with LOOP: every build plays the same roll (%d, %d hits)", regions[0].hits, regions[1].hits);
                auto f = quiet(); f.rollMode = 1; f.mode = 1; f.kick.on = true; f.snare.on = true;
                Engine e2;
                auto out = render (e2, silence, f, Run(), goAt (0, 512));
                CHECK (allFinite (out) && rms (out, 0, dropAt) > 1.0e-3f, "MANUAL in a FALL plays and stays finite");
            }
        }

        // drums mix under the track and stay finite at 44.1 and 96 kHz with everything on
        for (double rate : { 44100.0, 96000.0 })
        {
            Engine e;
            EngineParams p; p.kick.on = true; p.snare.on = true; p.rollFilter = 1.0f;
            p.kick.pitchOn = p.snare.pitchOn = true; p.kick.pitchSt = 5.0f; p.snare.pitchSt = 12.0f;
            Run run; run.sr = rate;
            auto in = makeLoop (rate, 10.0);
            auto out = render (e, in, p, run, goAt (0, 512));
            CHECK (allFinite (out) && e.dropCount.load() == 1 && e.kickHits.load() > 20 && e.snareHits.load() > 20,
                   "%.0f Hz: kick and snare roll with the whole build (%d / %d hits)", rate, e.kickHits.load(), e.snareHits.load());
        }
    }

    std::printf ("PITCH UP: the kick and snare climb with the risers\n");
    {
        juce::AudioBuffer<float> silence (2, (int) (sr * 10.0));
        silence.clear();   // 4 bars at 120 bpm: the drop at 8 s
        const int dropAt = (int) (sr * 8.0);
        // plays one drum and records the pitch of every hit
        auto climb = [&] (EngineParams p, int which, std::vector<float>& pitches)
        {
            Engine e;
            int prev = 0;
            auto out = render (e, silence, p, Run(), [&] (BlockCtx& c)
            {
                goAt (0, 512) (c);
                const int h = which == 0 ? e.kickHits.load() : e.snareHits.load();
                if (h != prev) pitches.push_back (which == 0 ? e.kickPitchNow.load() : e.snarePitchNow.load());
                prev = h;
            });
            return out;
        };
        auto base = quiet(); base.kick.on = true; base.kick.in = 0.0f; base.snare.on = true; base.snare.in = 0.0f;
        {
            // switched off, the amount does nothing: exactly as 0.4 played it
            auto a = base; auto b = base; b.kick.pitchSt = 12.0f; b.snare.pitchSt = 12.0f;
            auto c = base; c.kick.pitchOn = true; c.kick.pitchSt = 0.0f;
            Engine e1, e2, e3;
            auto o1 = render (e1, silence, a, Run(), goAt (0, 512));
            auto o2 = render (e2, silence, b, Run(), goAt (0, 512));
            auto o3 = render (e3, silence, c, Run(), goAt (0, 512));
            CHECK (maxDiff (o1, o2) == 0.0f && maxDiff (o1, o3) == 0.0f && rms (o1, 0, dropAt) > 1.0e-3f,
                   "PITCH UP off (or on at +0) plays exactly as before");
        }
        {
            auto p = base; p.kick.pitchOn = true; p.kick.pitchSt = 5.0f; p.pitchInTune = true; p.curve = 0;
            std::vector<float> k;
            auto out = climb (p, 0, k);
            bool up = true, whole = true;
            for (size_t i = 1; i < k.size(); ++i) up = up && k[i] >= k[i - 1];
            for (float v : k) whole = whole && v == std::floor (v);
            CHECK (k.size() > 20 && k.front() <= 0.5f && k.back() >= 4.0f && k.back() <= 5.0f && up,
                   "the kick climbs from its own pitch to +5 by the drop and never goes back down (%.1f to %.1f over %d hits)",
                   k.empty() ? 0.0f : k.front(), k.empty() ? 0.0f : k.back(), (int) k.size());
            CHECK (whole, "IN TUNE: every hit sits on a whole semitone");
            CHECK (allFinite (out) && rms (out, dropAt + (int) (sr * 0.05), out.getNumSamples()) == 0.0f, "it still stops dead on the drop");
            Engine e0;
            auto flat = render (e0, silence, base, Run(), goAt (0, 512));
            CHECK (maxDiff (out, flat, (int) (sr * 6.0), dropAt) > 0.05f, "it sounds different from a roll with no pitch");
        }
        {
            auto p = base; p.snare.pitchOn = true; p.snare.pitchSt = 12.0f; p.pitchInTune = false; p.curve = 0;
            std::vector<float> s1;
            climb (p, 1, s1);
            int between = 0;
            for (float v : s1) if (v != std::floor (v)) ++between;
            CHECK (between > 5 && ! s1.empty() && s1.back() > 11.0f, "FREE: the snare glides up between the notes, to +12 by the drop (%d hits between notes)", between);
        }
        {
            // it follows the build's CURVE: EXP holds back, then rushes up at the end
            auto lin = base; lin.kick.pitchOn = true; lin.kick.pitchSt = 12.0f; lin.pitchInTune = false; lin.curve = 0;
            auto ex = lin; ex.curve = 1;
            std::vector<float> a, b;
            climb (lin, 0, a); climb (ex, 0, b);
            const size_t mid = std::min (a.size(), b.size()) / 3;
            CHECK (mid > 2 && b[mid] < a[mid] - 1.0f && std::abs (b.back() - a.back()) < 1.0f,
                   "it follows the build's CURVE: EXP is lower part way in (%.1f vs %.1f) and peaks at the same place", mid > 2 ? b[mid] : 0.0f, mid > 2 ? a[mid] : 0.0f);
        }
        {
            // FALL: starts high and drops away
            auto p = base; p.mode = 1; p.kick.pitchOn = true; p.kick.pitchSt = 7.0f; p.pitchInTune = true;
            std::vector<float> k;
            auto out = climb (p, 0, k);
            bool down = true;
            for (size_t i = 1; i < k.size(); ++i) down = down && k[i] <= k[i - 1];
            CHECK (allFinite (out) && k.size() > 5 && k.front() >= 6.0f && k.back() <= 1.0f && down,
                   "FALL: the kick starts at +7 and drops back down (%.1f to %.1f)", k.empty() ? 0.0f : k.front(), k.empty() ? 0.0f : k.back());
        }
        {
            // a drum that comes in late climbs over its own bar, peaking on the drop
            auto p = base; p.snare.in = 0.5f; p.snare.pitchOn = true; p.snare.pitchSt = 12.0f; p.pitchInTune = true; p.curve = 0;
            std::vector<float> s1;
            climb (p, 1, s1);
            CHECK (! s1.empty() && s1.front() <= 1.0f && s1.back() >= 11.0f, "a snare that comes in halfway climbs over its own bar (%.0f to %.0f)",
                   s1.empty() ? 0.0f : s1.front(), s1.empty() ? 0.0f : s1.back());
        }
        {
            // your own samples climb too (the sample plays faster)
            DrumSample::Ptr smp (new DrumSample());
            smp->rate = 48000.0; smp->audio.setSize (1, 4800);
            for (int i = 0; i < 4800; ++i) smp->audio.setSample (0, i, 0.8f * std::sin (kTwoPi * 100.0f * (float) i / 48000.0f) * std::exp (-(float) i / 2000.0f));
            auto p = base; p.snare.on = false; p.kick.sound = 4; p.kick.pitchOn = true; p.kick.pitchSt = 12.0f;
            Engine e1, e2;
            e1.setSamples (smp.get(), nullptr); e2.setSamples (smp.get(), nullptr);
            auto q = p; q.kick.pitchOn = false;
            auto a = render (e1, silence, p, Run(), goAt (0, 512));
            auto b = render (e2, silence, q, Run(), goAt (0, 512));
            CHECK (allFinite (a) && maxDiff (a, b, (int) (sr * 6.0), dropAt) > 0.05f, "a loaded kick climbs in pitch too");
        }
    }

    std::printf ("Track motion\n");
    {
        Engine e;
        auto p = quiet(); p.filter = 1.0f; p.wash = 0.6f; p.pitchSt = 7.0f; p.lfoDepth = 0.8f;
        auto out = render (e, loop, p, Run(), goAt (0, 512));
        CHECK (allFinite (out), "FILTER, WASH, PITCH and the LFO all together stay finite");
        CHECK (maxDiff (out, loop, 0, (int) (spq * 0.25)) < 0.05f, "at the very start of the build the track is barely touched");
        CHECK (maxDiff (out, loop, (int) (spq * 10), (int) (spq * 15)) > 0.05f, "deep in the build the track is clearly moved");
    }
    {
        Engine e;
        auto p = quiet();
        juce::AudioBuffer<float> mono (1, loop.getNumSamples());
        mono.copyFrom (0, 0, loop, 0, 0, loop.getNumSamples());
        p.riserType = { 1, 2, 0 }; p.filter = 0.5f;
        auto out = render (e, mono, p, Run(), goAt (0, 512));
        CHECK (allFinite (out) && out.getNumChannels() == 1, "a mono track works");
    }
    {
        for (double rate : { 44100.0, 96000.0 })
        {
            Engine e;
            EngineParams p; p.filter = 0.7f; p.wash = 0.5f; p.pitchSt = 5.0f; p.lfoDepth = 0.5f;
            Run run; run.sr = rate;
            auto in = makeLoop (rate, 10.0);
            auto out = render (e, in, p, run, goAt (0, 512));
            CHECK (allFinite (out) && e.dropCount.load() == 1, "%.0f Hz: builds, drops and stays finite", rate);
        }
    }


    std::printf ("Bars you drag: where each element comes in and stops\n");
    {
        juce::AudioBuffer<float> silence (2, (int) (sr * 10.0));
        silence.clear();   // 4 bars at 120 bpm: the drop at 8 s
        {
            Engine e;
            auto p = quiet(); p.riserType = { 2, 0, 0 }; p.riserLvl = { 1.0f, 0, 0 }; p.riserIn = { 0.0f, 0, 0 }; p.riserOut = { 0.5f, 1, 1 };
            auto out = render (e, silence, p, Run(), goAt (0, 512));
            CHECK (rms (out, (int) (sr * 1.0), (int) (sr * 3.8)) > 1.0e-3f && rms (out, (int) (sr * 4.05), out.getNumSamples()) == 0.0f,
                   "a riser that ends at 1/2 plays the first half and is silent after it");
            const float justBefore = rms (out, (int) (sr * 3.9), (int) (sr * 3.95)), earlier = rms (out, (int) (sr * 3.6), (int) (sr * 3.7));
            CHECK (justBefore < earlier, "it fades out into its end instead of clicking off (%.4f, then %.4f)", earlier, justBefore);
        }
        {
            Engine e;
            auto p = quiet(); p.riserType = { 2, 0, 0 }; p.riserLvl = { 1.0f, 0, 0 }; p.riserIn = { 0.0f, 0, 0 }; p.riserOut = { 0.5f, 1, 1 };
            Engine e2;
            auto p2 = p; p2.riserOut = { 1.0f, 1, 1 };
            auto a = render (e, silence, p, Run(), goAt (0, 512));
            auto b = render (e2, silence, p2, Run(), goAt (0, 512));
            CHECK (rms (a, (int) (sr * 3.0), (int) (sr * 3.5)) > 1.5f * rms (b, (int) (sr * 3.0), (int) (sr * 3.5)),
                   "a shorter riser rises over its own bar: louder by its end than a full-length one at the same point");
        }
        {
            Engine e;
            auto p = quiet(); p.sweepType = { 1, 0, 0 }; p.sweepLvl = { 1.0f, 0, 0 }; p.sweepDrop = { false, false, false };
            p.sweepIn = { 0.25f, 0, 0 }; p.sweepOut = { 0.75f, 1, 1 };
            auto out = render (e, silence, p, Run(), goAt (0, 512));
            CHECK (rms (out, 0, (int) (sr * 1.95)) == 0.0f && rms (out, (int) (sr * 3.0), (int) (sr * 5.8)) > 1.0e-3f
                       && rms (out, (int) (sr * 6.05), out.getNumSamples()) == 0.0f,
                   "a sweep from 1/4 to 3/4 plays only there");
        }
        {
            Engine e;
            auto p = quiet(); p.kick.on = true; p.kick.level = 1.0f; p.kick.in = 0.25f; p.kick.out = 0.5f;
            auto out = render (e, silence, p, Run(), goAt (0, 512));
            CHECK (rms (out, 0, (int) (sr * 1.95)) == 0.0f && rms (out, (int) (sr * 2.1), (int) (sr * 3.9)) > 1.0e-3f
                       && rms (out, (int) (sr * 4.1), out.getNumSamples()) == 0.0f,
                   "a kick roll from 1/4 to 1/2 comes in on bar 2 and stops dead half way");
        }
        {
            // the roll speeds up over its own bar, so it reaches full speed by its end
            Engine e;
            auto p = quiet(); p.snare.on = true; p.snare.in = 0.0f; p.snare.out = 0.5f; p.snare.rate = 0; p.rollCurve = 0;
            int early = 0, late = 0, prev = 0;
            render (e, silence, p, Run(), [&] (BlockCtx& c)
            {
                goAt (0, 512) (c);
                const int h = e.snareHits.load();
                if (c.pos < (int) (sr * 1.0)) early += h - prev; else if (c.pos >= (int) (sr * 3.0) && c.pos < (int) (sr * 4.0)) late += h - prev;
                prev = h;
            });
            CHECK (late > early * 2, "a short snare roll still speeds up into its end (first second %d hits, last second %d)", early, late);
        }
    }

    std::printf ("Risers and sweeps on and off\n");
    {
        juce::AudioBuffer<float> silence (2, (int) (sr * 9.0));
        silence.clear();
        {
            Engine e;
            auto p = quiet(); p.riserType = { 1, 2, 3 }; p.risersOn = false;
            auto out = render (e, silence, p, Run(), goAt (0, 512));
            CHECK (rms (out, 0, out.getNumSamples()) == 0.0f, "RISERS off: no riser plays");
        }
        {
            Engine e;
            auto p = quiet(); p.sweepType = { 1, 2, 3 }; p.sweepDrop = { false, true, false }; p.sweepsOn = false;
            auto out = render (e, silence, p, Run(), goAt (0, 512));
            CHECK (rms (out, 0, out.getNumSamples()) == 0.0f, "SWEEPS off: no sweep plays, before or after the drop");
        }
        {
            Engine e;
            auto p = quiet(); p.riserType = { 1, 0, 0 }; p.sweepType = { 1, 0, 0 }; p.risersOn = false; p.impact = 2;
            auto out = render (e, silence, p, Run(), goAt (0, 512));
            CHECK (rms (out, (int) (sr * 4.0), (int) (sr * 7.9)) > 1.0e-3f && rms (out, (int) (sr * 8.0), (int) (sr * 8.5)) > 1.0e-3f,
                   "with only the risers off, the sweeps and the impact still play");
        }
        {
            // switching off mid-build fades out, without a click
            Engine e;
            auto p = quiet(); p.riserType = { 2, 0, 0 }; p.riserLvl = { 1.0f, 0, 0 };
            const int offAt = (int) (sr * 6.0) / 512 * 512;
            auto out = render (e, silence, p, Run(), [&] (BlockCtx& c) { goAt (0, 512) (c); c.p.risersOn = c.pos < offAt; });
            float jump = 0.0f;
            for (int i = offAt; i < offAt + 2048; ++i) jump = std::max (jump, std::abs (out.getSample (0, i) - out.getSample (0, i - 1)));
            float jumpBefore = 0.0f;
            for (int i = offAt - 2048; i < offAt; ++i) jumpBefore = std::max (jumpBefore, std::abs (out.getSample (0, i) - out.getSample (0, i - 1)));
            CHECK (rms (out, offAt + (int) (sr * 0.4), (int) (sr * 7.9)) == 0.0f && jump <= jumpBefore * 1.5f + 1.0e-4f,
                   "RISERS off in the middle of a build fades them out smoothly (jump %.4f, before %.4f, after %.6f)", jump, jumpBefore, rms (out, offAt + (int) (sr * 0.4), (int) (sr * 7.9)));
        }
    }

    std::printf ("Riser key\n");
    {
        CHECK (std::abs (keyedHz (110.0, 0) - 130.81) < 0.05, "a riser built on A2 in C starts on C3 (%.2f Hz)", keyedHz (110.0, 0));
        CHECK (std::abs (keyedHz (35.0, 0) - 32.70) < 0.05, "Sub Rise in C starts on C1 (%.2f Hz)", keyedHz (35.0, 0));
        CHECK (std::abs (keyedHz (220.0, 9) - 220.0) < 1.0e-6, "a riser already on A stays on A in A");
        CHECK (std::abs (keyedHz (400.0, 7) - 392.0) < 0.05, "Siren in G starts on G4 (%.2f Hz)", keyedHz (400.0, 7));
        CHECK (keyedHz (123.0, -1) == 123.0, "FREE leaves every riser at its own pitch");
        for (int key = 0; key < 12; ++key)
        {
            const double hz = keyedHz (110.0, key);
            const double midi = 69.0 + 12.0 * std::log2 (hz / 440.0);
            const int pc = ((int) std::lround (midi) % 12 + 12) % 12;
            if (std::abs (midi - std::round (midi)) > 1.0e-6 || pc != key) CHECK (false, "key %d lands on the wrong note", key);
        }
        CHECK (keyedOctaves (3.3, 0) == 3.0 && keyedOctaves (1.6, 4) == 2.0 && keyedOctaves (2.5, -1) == 2.5, "in a key the rise is whole octaves, so it ends in key too");

        // the real thing: Sub Rise's pitch, counted from its zero crossings
        auto pitchOf = [sr] (int key)
        {
            Voice v; v.prepare (sr, 3u);
            Clock c; c.spq = sr * 0.5;
            int ups = 0; float last = 0.0f;
            const int n = (int) (sr * 2.0);
            for (int i = 0; i < n; ++i)
            {
                float l = 0.0f, r = 0.0f;
                v.riser (5, 0.05f, 1.0f, c, l, r, key);
                if (i > 0 && last < 0.0f && l >= 0.0f) ++ups;
                last = l;
            }
            return (double) ups / 2.0;
        };
        const double inA = pitchOf (9), inF = pitchOf (5), free = pitchOf (-1);
        CHECK (std::abs (inA - 27.5 * std::pow (2.0, 0.1)) < 1.0, "Sub Rise in A starts on A0 (%.1f Hz)", inA);
        CHECK (std::abs (inF - 43.65 * std::pow (2.0, 0.1)) < 1.0, "Sub Rise in F starts on F1 (%.1f Hz)", inF);
        CHECK (std::abs (free - 35.0 * std::pow (2.0, 1.6 * 0.05)) < 1.0, "Sub Rise on FREE is as before (%.1f Hz)", free);

        juce::AudioBuffer<float> silence (2, (int) (sr * 9.0));
        silence.clear();
        for (int s = 1; s <= kNumRiserSounds; ++s)
        {
            Engine e;
            auto p = quiet(); p.riserType = { s, 0, 0 }; p.riserLvl = { 1.0f, 0, 0 }; p.riserKey = 3;
            auto out = render (e, silence, p, Run(), goAt (0, 512));
            const float level = rms (out, (int) (sr * 4.0), (int) (sr * 8.0));
            if (! (allFinite (out) && level > 1.0e-4f && out.getMagnitude (0, out.getNumSamples()) < 4.0f))
                CHECK (false, "%s in D# doesn't play cleanly", riserNames()[(size_t) s - 1].c_str());
        }
        CHECK (true, "all 16 risers play in a key and stay in range");
    }

    std::printf ("Your own kick and snare\n");
    {
        juce::AudioBuffer<float> silence (2, (int) (sr * 10.0));
        silence.clear();
        const int dropAt = (int) (sr * 8.0);
        // a "sample": a 44.1 kHz 80 Hz sine burst, to show it's played back at the host's rate
        DrumSample::Ptr kickSmp (new DrumSample());
        kickSmp->rate = 44100.0;
        kickSmp->audio.setSize (1, 8820);
        for (int i = 0; i < 8820; ++i) kickSmp->audio.setSample (0, i, 0.8f * std::sin (kTwoPi * 80.0f * (float) i / 44100.0f) * std::exp (-(float) i / 3000.0f));
        DrumSample::Ptr snareSmp (new DrumSample());
        snareSmp->rate = 48000.0;
        snareSmp->audio.setSize (2, 4800);
        for (int i = 0; i < 4800; ++i) { snareSmp->audio.setSample (0, i, 0.5f * std::sin ((float) i * 0.37f)); snareSmp->audio.setSample (1, i, 0.5f * std::sin ((float) i * 0.41f)); }

        auto renderDrum = [&] (int which, int sound, const DrumSample* smp, float tone = 0.5f)
        {
            Engine e;
            auto p = quiet();
            auto& d = which == 0 ? p.kick : p.snare;
            d.on = true; d.sound = sound; d.in = 0.0f; d.level = 1.0f; d.tone = tone;
            e.setSamples (which == 0 ? smp : nullptr, which == 1 ? smp : nullptr);
            return render (e, silence, p, Run(), goAt (0, 512));
        };
        const auto withKick = renderDrum (0, 4, kickSmp.get());
        const auto builtIn = renderDrum (0, 0, nullptr);
        CHECK (allFinite (withKick) && rms (withKick, (int) (sr * 0.5), dropAt) > 1.0e-3f && maxDiff (withKick, builtIn) > 0.05f,
               "a loaded kick plays in the roll instead of the built-in one");
        CHECK (rms (withKick, dropAt + (int) (sr * 0.05), withKick.getNumSamples()) == 0.0f, "your kick stops dead on the drop too");
        {
            // the first hit is the sample itself, resampled from 44.1 to 48 kHz: 80 Hz stays 80 Hz
            int ups = 0;
            const int hitEnd = (int) (sr * 0.1);
            for (int i = 1; i < hitEnd; ++i) if (withKick.getSample (0, i - 1) < 0.0f && withKick.getSample (0, i) >= 0.0f) ++ups;
            CHECK (std::abs (ups - 8) <= 1, "your kick plays at its own pitch at any sample rate (%d cycles in 0.1 s, 8 expected)", ups);
        }
        const auto withSnare = renderDrum (1, 4, snareSmp.get());
        CHECK (allFinite (withSnare) && rms (withSnare, (int) (sr * 2.5), dropAt) > 1.0e-3f && maxDiff (withSnare, renderDrum (1, 0, nullptr)) > 0.05f,
               "a loaded stereo snare plays in the roll");
        CHECK (maxDiff (renderDrum (0, 4, nullptr), builtIn) == 0.0f, "SAMPLE with nothing loaded plays the built-in PUNCH, so it's never silent");
        const auto dark = renderDrum (1, 4, snareSmp.get(), 0.0f), bright = renderDrum (1, 4, snareSmp.get(), 1.0f);
        CHECK (allFinite (dark) && allFinite (bright) && rms (dark, (int) (sr * 2.5), dropAt) < rms (withSnare, (int) (sr * 2.5), dropAt)
                   && bright.getMagnitude (0, bright.getNumSamples()) <= 1.25f,
               "TONE darkens your sample to the left and drives it to the right, without going over the top (dark %.4f, plain %.4f, bright peak %.3f)",
               rms (dark, (int) (sr * 2.5), dropAt), rms (withSnare, (int) (sr * 2.5), dropAt), bright.getMagnitude (0, bright.getNumSamples()));
        {
            // a 1/32 roll restarts the sample every hit: the change-over is a short fade, never a jump
            Engine e;
            auto p = quiet(); p.snare.on = true; p.snare.sound = 4; p.snare.in = 0.0f; p.snare.rate = 1; p.snare.level = 1.0f;
            DrumSample::Ptr dc (new DrumSample()); dc->rate = sr; dc->audio.setSize (1, 48000);
            for (int i = 0; i < 48000; ++i) dc->audio.setSample (0, i, 0.5f + 0.01f * std::sin ((float) i * 0.01f));
            for (int i = 0; i < 64; ++i) dc->audio.setSample (0, i, 0.5f * (float) i / 64.0f);   // its own short fade-in
            e.setSamples (nullptr, dc.get());
            p.rollFilter = 0.0f;
            auto out = render (e, silence, p, Run(), goAt (0, 512));
            float jump = 0.0f;
            for (int i = (int) (sr * 6.0); i < (int) (sr * 7.9); ++i) jump = std::max (jump, std::abs (out.getSample (0, i) - out.getSample (0, i - 1)));
            CHECK (jump < 0.15f, "fast rolls of your sample change over without clicks (largest step %.3f)", jump);
        }
    }

    std::printf ("Opening sessions and presets from ELV8 0.1\n");
    {
        auto run = [] (std::map<std::string, float> m)
        {
            translateLegacyStarts ([&m] (const std::string& id, float& out) { auto it = m.find (id); if (it == m.end()) return false; out = it->second; return true; },
                                   [&m] (const std::string& id, float v) { m[id] = v; });
            return m;
        };
        auto m = run ({ { "riser1_start", 2 }, { "sweep2_start", 4 }, { "sweep1_start", 1 }, { "kick_start", 3 }, { "snare_start", 0 } });
        CHECK (m["riser1_in"] == 50.0f && m["riser1_out"] == 100.0f, "a riser that started at 1/2 now comes in at 50%% and runs to the drop");
        CHECK (m["sweep2_drop"] == 1.0f && m["sweep1_drop"] == 0.0f && m["sweep1_in"] == 25.0f, "a DROP sweep plays after the drop, a 1/4 sweep comes in at 25%%");
        CHECK (m["kick_in"] == 75.0f && m["snare_in"] == 0.0f && m["kick_out"] == 100.0f, "the drum roll starts move over too");
        auto f = run ({ { "mode", 1 }, { "riser2_start", 1 } });
        CHECK (f["riser2_in"] == 0.0f && f["riser2_out"] == 75.0f, "a FALL sounds the same as it did: a 1/4 layer falls from the start to 3/4");
        auto keep = run ({ { "riser1_start", 2 }, { "riser1_in", 10 } });
        CHECK (keep["riser1_in"] == 10.0f, "a session that already has IN and OUT is left alone");
    }
    std::printf ("Opening sets and presets from ELV8 0.4: ROLL PITCH becomes PITCH UP\n");
    {
        auto run = [] (std::map<std::string, float> m)
        {
            translateLegacyStarts ([&m] (const std::string& id, float& out) { auto it = m.find (id); if (it == m.end()) return false; out = it->second; return true; },
                                   [&m] (const std::string& id, float v) { m[id] = v; });
            return m;
        };
        auto m = run ({ { "roll_pitch", 7 }, { "kick_in", 0 } });
        CHECK (m["kick_pitch_on"] == 1.0f && m["snare_pitch_on"] == 1.0f && m["kick_pitch"] == 7.0f && m["snare_pitch"] == 7.0f && m["pitch_steps"] == 0.0f,
               "ROLL PITCH 7 opens as PITCH UP +7 on both drums, gliding as before");
        auto none = run ({ { "roll_pitch", 0 }, { "kick_in", 0 } });
        CHECK (none.count ("kick_pitch_on") == 0 && none.count ("snare_pitch_on") == 0, "ROLL PITCH at 0 leaves PITCH UP off");
        auto newer = run ({ { "roll_pitch", 7 }, { "kick_pitch_on", 0 }, { "kick_pitch", 3 } });
        CHECK (newer["kick_pitch_on"] == 0.0f && newer["kick_pitch"] == 3.0f && newer.count ("snare_pitch_on") == 0, "a 0.5 set is left alone");
    }
    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
