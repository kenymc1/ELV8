#pragma once
// ELV8 - the whole sound engine: risers, sweeps, the impact and the drum roll -> the FX row -> output.
// A build clock locked to your song runs it all, so the drop lands on the bar.
#include <atomic>
#include <juce_audio_basics/juce_audio_basics.h>
#include "Effects.h"
#include "Sounds.h"

namespace elv8
{
class Engine
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();
    /** sidechain may be null. triggers: key or pad presses that fire GO in this block. */
    void process (juce::AudioBuffer<float>& buffer, const juce::AudioBuffer<float>* sidechain,
                  const EngineParams& p, const Transport& t, const Triggers& triggers);

    enum class Build { idle = 0, armed, building, tail };

    // ---- read by the screen (written once per block)
    std::atomic<float> inPeak[2] {}, outPeak[2] {};
    std::atomic<float> buildProgress { 0.0f };          // 0..1 through the build
    std::atomic<float> motion { 0.0f };                 // how hard the track motion works right now
    std::atomic<float> lfoNow { 0.0f };                 // the LFO right now, -1..1, times its depth
    std::atomic<int> buildState { 0 };
    std::atomic<int> dropCount { 0 };                   // goes up on every drop (and at the start of every FALL)
    std::atomic<int> fireCount { 0 };                   // goes up every time something fires GO
    std::atomic<float> riserActivity[kNumLayers] {}, sweepActivity[kNumLayers] {};
    std::atomic<int> kickHits { 0 }, snareHits { 0 };     // go up on every drum hit, for the screen
    std::atomic<float> kickPitchNow { 0.0f }, snarePitchNow { 0.0f };   // the PITCH UP, in semitones, of the latest kick and snare hit
    std::atomic<float> sidechainDb { -100.0f };
    std::atomic<float> bpm { 120.0f };
    std::atomic<int> sigNum { 4 }, sigDen { 4 };
    std::atomic<bool> hostSync { false };
    std::atomic<double> songPpq { 0.0 }, armedAtPpq { 0.0 }, startedAtPpq { 0.0 };

    static constexpr int fifoSize = 4096;
    float fifo[fifoSize] {};
    std::atomic<int> fifoWrite { 0 };

    double getSampleRate() const { return sr; }

    /** Your own kick and snare for this block (either may be null). The caller keeps them alive until the block ends. */
    void setSamples (const DrumSample* kick, const DrumSample* snare) noexcept { samples[0] = kick; samples[1] = snare; }

    /** A bar that ends before the drop fades out over this many quarter notes, so it never clicks off. */
    static constexpr double kEndFadeQ = 0.25;

    /** For the tests: the song position of the latest drop. */
    double lastDropPpq() const { return tailStartPpq; }

private:
    void press (const EngineParams& p, double ppq, double barQ);
    void land (const EngineParams& p, double ppq);

    double sr = 44100.0;
    FilterFx filter;
    WashFx wash;
    PitchFx pitch;
    MasterFx fx;
    std::array<Voice, kNumLayers> risers, sweeps;
    Impact impact;
    std::array<DrumVoice, 2> drums;   // kick, snare
    std::array<const DrumSample*, 2> samples { nullptr, nullptr };
    std::array<Smoother, 2> drumGain;
    Svf drumLp;
    int drumCounter = 0;
    EnvFollower scEnv;
    Smoother motionSm, mixSm, inSm, outSm, riserSm, sweepSm;

    double internalPpq = 0.0;
    bool firstBlock = true;

    // build clock
    Build state = Build::idle;
    bool lastGo = false, lastSynced = false;
    static constexpr double kLateStartQ = 0.25;   // GO up to a 1/16 note after the bar line still starts on that bar
    double armPpq = 0.0, startPpq = 0.0, tailStartPpq = -1.0e9;
    int runMode = 0;                              // the mode the running build started in
    float frozenX = 0.0f;

    // sidechain: the first hit after a bar of quiet fires GO
    double quietQ = 1.0e9;
    bool scAbove = false;
};
} // namespace elv8
