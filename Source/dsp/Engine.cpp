#include "Engine.h"

namespace elv8
{
void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    filter.prepare (sr); wash.prepare (sr); pitch.prepare (sr); fx.prepare (sr);
    for (int k = 0; k < kNumLayers; ++k)
    {
        risers[(size_t) k].prepare (sr, 0x1000u + 77u * (uint32_t) k);
        sweeps[(size_t) k].prepare (sr, 0x5000u + 99u * (uint32_t) k);
    }
    impact.prepare (sr);
    drums[0].prepare (sr, 11u); drums[1].prepare (sr, 23u);
    for (auto& g : drumGain) g.prepare (sr, 3.0f);
    scEnv.setTimes (0.5f, 60.0f, sr);
    motionSm.prepare (sr, 12.0f);
    for (auto* s : { &mixSm, &inSm, &outSm, &riserSm, &sweepSm }) s->prepare (sr, 20.0f);
    reset();
}

void Engine::reset()
{
    filter.reset(); wash.reset(); pitch.reset(); fx.reset(); impact.reset(); scEnv.reset();
    for (auto& v : risers) v.reset();
    for (auto& v : sweeps) v.reset();
    for (auto& d : drums) d.reset();
    for (auto& g : drumGain) g.reset (0.0f);
    drumLp.reset(); drumCounter = 0;
    motionSm.reset (0.0f);
    firstBlock = true;
    state = Build::idle; lastGo = false; lastSynced = false; tailStartPpq = -1.0e9;
    internalPpq = 0.0; quietQ = 1.0e9; scAbove = false; frozenX = 0.0f;
}

void Engine::press (const EngineParams& p, double ppq, double barQ)
{
    ++fireCount;
    // a press during a build stops it, so GO works as a start / stop button
    if (state == Build::armed || state == Build::building) { state = Build::idle; return; }
    if (p.onBar)
    {
        // drawn on the bar line, automation reaches us a block or so late: still start from that bar
        const double bar = std::floor ((ppq + 1.0e-6) / barQ) * barQ;
        armPpq = ppq - bar < kLateStartQ ? bar : bar + barQ;
    }
    else armPpq = ppq;
    state = Build::armed;
    runMode = p.mode;
    armedAtPpq = armPpq;
}

void Engine::land (const EngineParams& p, double ppq)
{
    impact.trigger (p.impact);
    tailStartPpq = ppq;
    ++dropCount;
}

void Engine::process (juce::AudioBuffer<float>& buffer, const juce::AudioBuffer<float>* sidechain,
                      const EngineParams& p, const Transport& t, const Triggers& triggers)
{
    const int n = buffer.getNumSamples();
    const int numCh = std::min (2, buffer.getNumChannels());
    if (numCh == 0 || n == 0) return;
    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
    const float* scL = nullptr; const float* scR = nullptr;
    if (sidechain != nullptr && sidechain->getNumChannels() > 0 && sidechain->getNumSamples() >= n)
    {
        scL = sidechain->getReadPointer (0);
        scR = sidechain->getNumChannels() > 1 ? sidechain->getReadPointer (1) : scL;
    }

    // ---- tempo and song position
    const double tempo = std::clamp (t.bpm > 1.0 ? t.bpm : 120.0, 30.0, 300.0);
    const double spq = sr * 60.0 / tempo;
    const double qPerSample = 1.0 / spq;
    const double barQ = std::max (0.5, t.numerator * 4.0 / std::max (1, t.denominator));
    const bool synced = t.hasHost && t.playing;
    const double ppq0 = synced ? t.ppq : internalPpq;
    // the song jumped (a loop, a locate, play from somewhere else): any build in progress no longer fits
    const bool jumped = synced != lastSynced || std::abs (ppq0 - internalPpq) > 0.25;
    lastSynced = synced;
    internalPpq = ppq0 + n * qPerSample;
    bpm = (float) tempo; sigNum = t.numerator; sigDen = t.denominator; hostSync = synced; songPpq = ppq0;

    // ---- block settings
    if (firstBlock)
    {
        inSm.reset (dbToGain (p.inGainDb)); outSm.reset (dbToGain (p.outGainDb)); mixSm.reset (p.mix);
        riserSm.reset (p.risersOn ? p.riserLevel * 0.9f : 0.0f); sweepSm.reset (p.sweepsOn ? p.sweepLevel * 0.8f : 0.0f);
    }
    const bool wasFirst = firstBlock;
    firstBlock = false;
    inSm.setTarget (dbToGain (p.inGainDb));
    outSm.setTarget (dbToGain (p.outGainDb));
    mixSm.setTarget (p.mix);
    riserSm.setTarget (p.risersOn ? p.riserLevel * 0.9f : 0.0f);
    sweepSm.setTarget (p.sweepsOn ? p.sweepLevel * 0.8f : 0.0f);
    filter.setType (p.filterType);
    wash.setType (p.washType);
    {
        FxSettings f;
        f.cutoff = p.fxCutoff; f.reso = p.fxReso; f.chorus = p.fxChorus; f.flanger = p.fxFlanger;
        f.delay = p.fxDelay; f.reverb = p.fxReverb; f.wobble = p.fxWobble; f.vibrato = p.fxVibrato;
        fx.setTargets (f, wasFirst);
    }
    const bool fxIdle = fx.idle();

    const double buildQ = lengthBars (p.lengthIndex) * barQ;
    const double tailQ = tailBars (p.tail) * barQ;
    if (jumped && (state == Build::armed || state == Build::building)) state = Build::idle;

    // GO is a trigger, so it works the same tapped live or drawn in automation: switching it on fires,
    // switching it off does nothing, so an automation pulse of any length fires exactly once.
    const bool goEdge = p.go && ! lastGo;
    lastGo = p.go;

    std::array<int, Triggers::kMax> keys {};
    int numKeys = 0;
    if (p.trigger == 1)
    {
        numKeys = triggers.count;
        for (int k = 0; k < numKeys; ++k) keys[(size_t) k] = triggers.offsets[(size_t) k];
        std::sort (keys.begin(), keys.begin() + numKeys);
    }
    int nextKey = 0;
    const float scThresh = p.scThreshDb;

    float inPk[2] {}, outPk[2] {};
    float actR[kNumLayers] {}, actS[kNumLayers] {};
    float scPk = 0.0f;
    float x = 0.0f, mNow = 0.0f, lfoShown = 0.0f;
    int fw = fifoWrite.load (std::memory_order_relaxed);

    for (int i = 0; i < n; ++i)
    {
        const double ppq = ppq0 + i * qPerSample;

        // ---- what fires GO
        if (i == 0 && goEdge) press (p, ppq, barQ);
        while (nextKey < numKeys && keys[(size_t) nextKey] <= i) { press (p, ppq, barQ); ++nextKey; }
        if (scL != nullptr)
        {
            const float e = scEnv.process (std::max (std::abs (scL[i]), std::abs (scR[i])));
            scPk = std::max (scPk, e);
            const float db = gainToDb (e);
            if (! scAbove && db > scThresh)
            {
                scAbove = true;
                if (p.trigger == 2 && quietQ >= barQ && (state == Build::idle || state == Build::tail)) press (p, ppq, barQ);
            }
            else if (scAbove && db < scThresh - 6.0f) scAbove = false;
            quietQ = scAbove ? 0.0 : quietQ + qPerSample;
        }

        // ---- build clock, per sample so the drop lands on the bar
        if (state == Build::armed && ppq >= armPpq)
        {
            state = Build::building;
            startPpq = armPpq;
            startedAtPpq = startPpq;
            if (runMode == 1) { impact.trigger (p.impact); ++dropCount; tailStartPpq = -1.0e9; }
        }
        x = 0.0f;
        if (state == Build::building)
        {
            double prog = (ppq - startPpq) / buildQ;
            if (prog >= 1.0)
            {
                if (runMode == 0) land (p, ppq);
                if (p.loop)
                {
                    startPpq += buildQ * std::floor (prog);
                    prog = (ppq - startPpq) / buildQ;
                    if (runMode == 1) impact.trigger (p.impact), ++dropCount;
                }
                else
                {
                    state = runMode == 0 ? Build::tail : Build::idle;
                    prog = 1.0;
                }
            }
            x = (float) std::clamp (prog, 0.0, 1.0);
        }
        const double sinceDrop = ppq - tailStartPpq;
        if (state == Build::tail && sinceDrop > std::max (tailQ, barQ)) state = Build::idle;
        const bool running = state == Build::building;
        const bool fall = runMode == 1;
        const float c = running ? buildCurve (p.curve, x) : 0.0f;

        motionSm.setTarget (running ? (fall ? 1.0f - c : c) : 0.0f);
        const float m = motionSm.next();
        mNow = m;

        // ---- the LFO: only moves while a build runs
        float lfo = 0.0f, depth = 0.0f;
        if (m > 0.0f && p.lfoDepth > 0.0f)
        {
            depth = p.lfoDepth * (p.lfoGrows ? m : std::min (1.0f, m * 20.0f));
            lfo = lfoShape (p.lfoShape, ppq / lfoQuarters (p.lfoRate));
        }
        lfoShown = lfo * depth;

        // ---- input
        const float gIn = inSm.next();
        float l = L[i] * gIn;
        float r = R != nullptr ? R[i] * gIn : l;
        inPk[0] = std::max (inPk[0], std::abs (l)); inPk[1] = std::max (inPk[1], std::abs (r));
        const float dryL = l, dryR = r;

        // ---- track motion: each one leaves the sound alone at 0
        if (p.filter > 0.0f && m > 0.0f) filter.process (l, r, clamp01 (p.filter * m * (1.0f + 0.35f * depth * lfo)));
        pitch.process (l, r, p.pitchSt * m);
        wash.process (l, r, p.wash * m, p.tails ? 1.0f : std::min (1.0f, m * 8.0f));

        // ---- how far through its own bar an element is, and how much of it to play: 1 inside the bar,
        // fading to 0 over the last 1/16 note when the bar ends before the drop
        auto span = [&] (float in, float out, float& u, float& endGain)
        {
            const float a1 = std::max (in + 0.005f, out);
            if (! running || x < in || x >= a1) return false;
            u = (x - in) / (a1 - in);
            endGain = a1 >= 0.999f ? 1.0f : (float) std::clamp ((double) (a1 - x) * buildQ / kEndFadeQ, 0.0, 1.0);
            return true;
        };

        // ---- risers
        Clock clk; clk.spq = spq;
        float rl = 0.0f, rr = 0.0f;
        bool anySound = false;
        const bool risersAudible = p.risersOn || riserSm.value > 0.0f;
        for (int k = 0; k < kNumLayers && risersAudible; ++k)
        {
            const int type = p.riserType[(size_t) k];
            if (type <= 0) continue;
            const float in = p.riserIn[(size_t) k], out = p.riserOut[(size_t) k];
            float rp = 0.0f, amp = 0.0f, u = 0.0f, eg = 1.0f;
            if (span (in, out, u, eg))
            {
                // each riser rises over its own bar: from where it comes in to where it ends
                rp = fall ? 1.0f - buildCurve (p.curve, u) : buildCurve (p.curve, u);
                amp = (fall ? std::min (1.0f, u * 50.0f) : 1.0f) * eg;
                clk.beat = ppq - (startPpq + in * buildQ);
            }
            else if (! running && ! fall && out >= 0.999f && tailQ > 0.0 && sinceDrop >= 0.0 && sinceDrop < tailQ)
            {
                rp = 1.0f; amp = 1.0f - (float) (sinceDrop / tailQ);
                clk.beat = sinceDrop + (1.0 - in) * buildQ;
            }
            if (amp <= 0.0f) continue;
            float a = 0.0f, b = 0.0f;
            risers[(size_t) k].riser (type - 1, rp, amp * p.riserLvl[(size_t) k], clk, a, b, p.riserKey);
            rl += a; rr += b; anySound = true;
            actR[k] = std::max (actR[k], std::max (std::abs (a), std::abs (b)));
        }

        // ---- sweeps
        float sl = 0.0f, sr2 = 0.0f;
        const float lfoGain = 1.0f - 0.45f * depth * (1.0f - lfo);
        const float freqMul = depth > 0.0f ? std::pow (2.0f, 1.2f * depth * lfo) : 1.0f;
        const bool sweepsAudible = p.sweepsOn || sweepSm.value > 0.0f;
        for (int k = 0; k < kNumLayers && sweepsAudible; ++k)
        {
            const int type = p.sweepType[(size_t) k];
            if (type <= 0) continue;
            const float in = p.sweepIn[(size_t) k], out = p.sweepOut[(size_t) k];
            float u = 0.0f, env = 0.0f, eg = 1.0f;
            bool falling = false;
            if (fall)
            {
                if (span (in, out, u, eg))
                {
                    env = (1.0f - u) * (1.0f - u) * std::min (1.0f, u * 50.0f) * eg;
                    falling = true;
                }
            }
            else if (p.sweepDrop[(size_t) k])
            {
                if (sinceDrop >= 0.0 && sinceDrop < barQ)
                {
                    u = (float) (sinceDrop / barQ);
                    env = (1.0f - u) * (1.0f - u);
                    falling = true;
                }
            }
            else
            {
                if (span (in, out, u, eg)) env = std::pow (u, 1.2f) * eg;
                else if (! running && out >= 0.999f && tailQ > 0.0 && sinceDrop >= 0.0 && sinceDrop < tailQ) { u = 1.0f; env = 1.0f - (float) (sinceDrop / tailQ); }
            }
            if (env <= 0.0f) continue;
            float a = 0.0f, b = 0.0f;
            sweeps[(size_t) k].sweep (type - 1, u, falling, env * lfoGain * p.sweepLvl[(size_t) k], freqMul, a, b);
            sl += a; sr2 += b; anySound = true;
            actS[k] = std::max (actS[k], std::max (std::abs (a), std::abs (b)));
        }
        // ---- the drum roll: speeds up through the build and stops dead on the drop
        float dl = 0.0f, dr = 0.0f;
        bool anyDrum = false;
        for (int k = 0; k < 2; ++k)
        {
            const auto& d = k == 0 ? p.kick : p.snare;
            float u = 0.0f, eg = 1.0f, pitchSt = 0.0f;
            double beat = 0.0;
            bool active = false;
            const bool manual = p.rollMode == 1;
            double manualRate = 0.0;
            if (d.on && span (d.in, d.out, u, eg))
            {
                // PITCH UP climbs on the build's CURVE like the risers, peaking on the drop (a fall starts high and drops)
                if (d.pitchOn && d.pitchSt > 0.0f)
                {
                    const float cu = buildCurve (p.curve, u);
                    pitchSt = d.pitchSt * (fall ? 1.0f - cu : cu);
                    if (p.pitchInTune) pitchSt = std::floor (pitchSt + 0.5f);
                }
                if (fall) u = 1.0f - u;      // a fall's roll slows down as it goes
                // AUTO counts from where the drum comes in; MANUAL from the build's first bar, so its blocks sit on the song's grid
                beat = manual ? ppq - startPpq : ppq - (startPpq + d.in * buildQ);
                if (manual) manualRate = d.manualRate (x);
                active = true;
            }
            auto& g = drumGain[(size_t) k];
            g.setTarget (active ? 1.0f : 0.0f);
            const float gain = g.next();
            if (gain <= 0.0f) { drums[(size_t) k].stop(); continue; }
            float a = 0.0f, b = 0.0f;
            const int before = drums[(size_t) k].hits;
            drums[(size_t) k].process (k == 0, d.sound, d.tone, beat, u, d.rate, p.rollCurve == 1, pitchSt, active, clk, a, b,
                                       samples[(size_t) k], manual && active ? manualRate : 0.0);
            if (drums[(size_t) k].hits != before)
            {
                ++(k == 0 ? kickHits : snareHits);
                (k == 0 ? kickPitchNow : snarePitchNow).store (pitchSt);
            }
            dl += gain * d.level * a; dr += gain * d.level * b;
            anyDrum = true;
        }
        if (anyDrum)
        {
            if (p.rollFilter > 0.0f)
            {
                if ((drumCounter++ & 31) == 0)
                    drumLp.set (sr, 20000.0 * std::pow (300.0 / 20000.0, (double) (p.rollFilter * (1.0f - (fall ? 1.0f - c : c)))), 0.8);
                dl = drumLp.process (dl, 0).lp; dr = drumLp.process (dr, 1).lp;
            }
            l += 0.9f * dl; r += 0.9f * dr;
        }

        const float gR = riserSm.next(), gS = sweepSm.next();
        if (anySound)
        {
            l += gR * rl + gS * sl;
            r += gR * rr + gS * sr2;
        }
        impact.process (l, r, p.impactLevel * 0.9f);

        // ---- master: LEVEL, then the FX row, then OUTPUT
        const float mx = mixSm.next();
        const float gOut = outSm.next();
        l = dryL + mx * (l - dryL);
        r = dryR + mx * (r - dryR);
        if (! fxIdle) fx.process (l, r, ppq, spq, p.lfoRate);
        l *= gOut;
        r *= gOut;
        if (! std::isfinite (l)) l = 0.0f;
        if (! std::isfinite (r)) r = 0.0f;
        outPk[0] = std::max (outPk[0], std::abs (l)); outPk[1] = std::max (outPk[1], std::abs (r));
        L[i] = l;
        if (R != nullptr) R[i] = r;
        fifo[fw] = 0.5f * (l + r);
        fw = (fw + 1) & (fifoSize - 1);
    }
    fifoWrite.store (fw, std::memory_order_release);

    for (int c = 0; c < 2; ++c) { inPeak[c] = inPk[c]; outPeak[c] = R != nullptr ? outPk[c] : outPk[0]; }
    for (int k = 0; k < kNumLayers; ++k) { riserActivity[k] = actR[k]; sweepActivity[k] = actS[k]; }
    sidechainDb = scL != nullptr ? gainToDb (scPk) : -100.0f;
    buildState = (int) state;
    buildProgress = state == Build::building ? x : state == Build::tail ? 1.0f : 0.0f;
    motion = mNow;
    lfoNow = lfoShown;
}
} // namespace elv8
