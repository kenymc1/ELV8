#pragma once
// ELV8 - every parameter, its range, default and the plain-language tooltip shown when you hover it.
// One table drives the plugin, the screen, presets, snapshots and RANDOMISE.
// ELV8 is an instrument: it plays its own risers, sweeps, impacts and drum roll from your keys.
// The first eight parameters are the FX row, so they land on the knobs of any MIDI keyboard
// that maps a plugin's first eight parameters (an S49 MK3 in Ableton Live, for one).
#include <array>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>

namespace elv8
{
constexpr int kNumLayers = 3;       // riser and sweep layers
constexpr int kNumRiserSounds = 24;
constexpr int kNumSweepSounds = 18;
constexpr int kNumControllerParams = 8;   // the FX row

inline const std::vector<std::string>& riserNames()
{
    static const std::vector<std::string> t { "Noise Sweep", "Synth Saw", "Tonal Swell", "Rev Cymbal", "Snare Roll", "Sub Rise",
                                              "Pitch Rise", "Choir Air", "Endless Rise", "Hat Roll", "Kick Roll", "Siren",
                                              "Supersaw", "Vinyl Hiss", "Glitch Rise", "Wind",
                                              // 0.4
                                              "Reese Rise", "Wobble Rise", "Arp Rise", "Stab Roll", "Vowel Rise", "Tape Spin-Up",
                                              "Crush Rise", "String Swell" };
    return t;
}
inline const std::vector<std::string>& sweepNames()
{
    static const std::vector<std::string> t { "Airy Whoosh", "White Noise", "Filtered Noise", "Downlifter", "Reverse Whoosh", "Wind Gust",
                                              "Pink Sweep", "Tape Hiss", "Sub Drop", "Laser Down", "Phaser Wash", "Static",
                                              // 0.4
                                              "Tape Stop", "Jet Flyby", "Filter Fall", "Space Pass", "Echo Fall", "Rumble Down" };
    return t;
}
/** Choice lists with "Off" first, then the sounds. */
inline std::vector<std::string> withOff (const std::vector<std::string>& v) { std::vector<std::string> r { "Off" }; r.insert (r.end(), v.begin(), v.end()); return r; }

inline const char* riserType (int i)  { static const char* k[] = { "riser1_type", "riser2_type", "riser3_type" }; return k[i]; }
inline const char* riserLevel (int i) { static const char* k[] = { "riser1_level", "riser2_level", "riser3_level" }; return k[i]; }
inline const char* riserStart (int i) { static const char* k[] = { "riser1_start", "riser2_start", "riser3_start" }; return k[i]; }   // 0.1 only: read from old sessions
inline const char* riserIn (int i)    { static const char* k[] = { "riser1_in", "riser2_in", "riser3_in" }; return k[i]; }
inline const char* riserOut (int i)   { static const char* k[] = { "riser1_out", "riser2_out", "riser3_out" }; return k[i]; }
inline const char* sweepType (int i)  { static const char* k[] = { "sweep1_type", "sweep2_type", "sweep3_type" }; return k[i]; }
inline const char* sweepLevel (int i) { static const char* k[] = { "sweep1_level", "sweep2_level", "sweep3_level" }; return k[i]; }
inline const char* sweepStart (int i) { static const char* k[] = { "sweep1_start", "sweep2_start", "sweep3_start" }; return k[i]; }   // 0.1 only
inline const char* sweepIn (int i)    { static const char* k[] = { "sweep1_in", "sweep2_in", "sweep3_in" }; return k[i]; }
inline const char* sweepOut (int i)   { static const char* k[] = { "sweep1_out", "sweep2_out", "sweep3_out" }; return k[i]; }
inline const char* sweepDrop (int i)  { static const char* k[] = { "sweep1_drop", "sweep2_drop", "sweep3_drop" }; return k[i]; }

/** The eight bars in the event window, in the order they're drawn: 3 risers, 3 sweeps, the kick and the snare.
    Each has an IN and an OUT, in % of the build. */
constexpr int kNumElements = 8;
inline std::string elementIn (int e)  { return e < 3 ? riserIn (e) : e < 6 ? sweepIn (e - 3) : (e == 6 ? "kick_in" : "snare_in"); }
inline std::string elementOut (int e) { return e < 3 ? riserOut (e) : e < 6 ? sweepOut (e - 3) : (e == 6 ? "kick_out" : "snare_out"); }
/** Song keys for the risers: index 0 is FREE (each riser at its own pitch), then C to B. */
inline const std::vector<std::string>& keyNames()
{
    static const std::vector<std::string> t { "Free", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return t;
}

/** Build lengths in bars. */
inline int lengthBars (int i) { static const int b[] = { 1, 2, 4, 8, 16 }; return b[std::clamp (i, 0, 4)]; }
/** Where a layer starts, as a fraction of the build. Sweeps also have DROP (index 4): they play just after the drop. */
inline float startFraction (int i) { static const float f[] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }; return f[std::clamp (i, 0, 4)]; }
/** LFO rates in quarter notes per cycle. */
inline double lfoQuarters (int i) { static const double q[] = { 1.0, 0.5, 0.25, 0.125 }; return q[std::clamp (i, 0, 3)]; }
/** Drum roll speeds: hits per quarter note at the start and by the drop. */
inline double rollFrom (int i) { static const double r[] = { 1.0, 1.0, 2.0, 0.5 }; return r[std::clamp (i, 0, 3)]; }
inline double rollTo (int i)   { static const double r[] = { 4.0, 8.0, 8.0, 4.0 }; return r[std::clamp (i, 0, 3)]; }
/** MANUAL drum roll: each drum's lane is split into kNumRollBlocks blocks, each with its own rate.
    Block 1 starts at the drum's IN; blocks 2-4 start where you drag them, in % of the build. */
constexpr int kNumRollBlocks = 4;
inline const std::vector<std::string>& manualRateNames()
{
    static const std::vector<std::string> t { "1/4", "1/8", "1/16", "1/32" };
    return t;
}
/** Hits per quarter note for a MANUAL block's rate. */
inline double manualRateHits (int i) { static const double r[] = { 1.0, 2.0, 4.0, 8.0 }; return r[std::clamp (i, 0, 3)]; }
/** A drum's MANUAL block rate (block 0-3) and where block 1-3 starts. drum 0 kick, 1 snare. */
inline std::string rollBlockRate (int drum, int block) { return std::string (drum == 0 ? "kick" : "snare") + "_rate" + std::to_string (block + 1); }
inline std::string rollBlockAt (int drum, int block)   { return std::string (drum == 0 ? "kick" : "snare") + "_at" + std::to_string (block + 1); }
/** Which block plays at x (0..1 of the build): the last one that has started. at[0] is ignored (block 1 is always on). */
inline int manualBlockAt (const float* at, float x) noexcept
{
    int b = 0;
    for (int i = 1; i < kNumRollBlocks; ++i) if (x + 1.0e-6f >= at[i]) b = i;
    return b;
}

/** Tail after the drop, in bars. */
inline double tailBars (int i) { static const double b[] = { 0.0, 0.25, 0.5, 1.0, 2.0 }; return b[std::clamp (i, 0, 4)]; }

struct ParamDef
{
    enum Kind { Float, Bool, Choice, Int };
    std::string id, name;
    Kind kind = Float;
    float min = 0, max = 1, def = 0, centre = 0;   // centre != 0 gives a skewed knob
    std::string unit;
    std::vector<std::string> choices;
    std::string tip;
    int version = 1;     // the version a parameter arrived in (2 = ELV8 0.2, 3 = ELV8 0.3, 5 = ELV8 0.5), so hosts keep automation in order
};

inline const std::vector<ParamDef>& paramDefs()
{
    static const std::vector<ParamDef> defs = []
    {
        using P = ParamDef;
        std::vector<P> d;
        auto F = [&] (std::string id, std::string name, float mn, float mx, float df, std::string unit, std::string tip, float centre = 0)
        { P p; p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = df; p.unit = unit; p.tip = tip; p.centre = centre; d.push_back (p); };
        auto B = [&] (std::string id, std::string name, bool df, std::string tip)
        { P p; p.id = id; p.name = name; p.kind = P::Bool; p.max = 1; p.def = df ? 1.0f : 0.0f; p.tip = tip; d.push_back (p); };
        auto C = [&] (std::string id, std::string name, std::vector<std::string> ch, int df, std::string tip)
        { P p; p.id = id; p.name = name; p.kind = P::Choice; p.max = (float) ch.size() - 1; p.def = (float) df; p.choices = ch; p.tip = tip; d.push_back (p); };
        auto I = [&] (std::string id, std::string name, int mn, int mx, int df, std::string tip)
        { P p; p.id = id; p.name = name; p.kind = P::Int; p.min = (float) mn; p.max = (float) mx; p.def = (float) df; p.tip = tip; d.push_back (p); };

        // ---- the CONTROLLER bank: the FX row, these eight come first, in this order
        F ("fx_cutoff", "Cutoff", 0, 100, 100, "%", "CUTOFF: a low-pass filter on everything ELV8 plays. Turn it down to muffle the build, open it up to let it in.");
        F ("fx_reso", "Resonance", 0, 100, 0, "%", "RESONANCE: makes the CUTOFF ring and whistle.");
        F ("fx_chorus", "Chorus", 0, 100, 0, "%", "CHORUS: thickens and widens the build.");
        F ("fx_flanger", "Flanger", 0, 100, 0, "%", "FLANGER: the jet-plane swoosh.");
        F ("fx_delay", "Delay", 0, 100, 0, "%", "DELAY: tempo-synced echoes (1/8 dotted).");
        F ("fx_reverb", "Reverb", 0, 100, 0, "%", "REVERB: puts the build in a big room.");
        F ("fx_wobble", "Wobble", 0, 100, 0, "%", "WOBBLE: a tempo-synced filter wobble, dubstep style. Its speed follows the LFO RATE.");
        F ("fx_vibrato", "Vibrato", 0, 100, 0, "%", "VIBRATO: a pitch wobble on everything ELV8 plays.");

        // ---- levels (the old controller bank)
        C ("length", "Length", { "1 Bar", "2 Bars", "4 Bars", "8 Bars", "16 Bars" }, 2,
           "LENGTH: how many bars the build takes before it lands on the drop.");
        F ("riser_level", "Riser", 0, 100, 70, "%", "RISER: how loud the risers are.");
        F ("sweep_level", "Sweep", 0, 100, 60, "%", "SWEEP: how loud the sweeps are.");
        F ("impact_level", "Impact Level", 0, 100, 80, "%", "IMPACT LEVEL: how loud the hit on the drop is.");
        F ("kick_level", "Kick Level", 0, 100, 75, "%", "KICK LVL: how loud the kick roll is.");
        F ("snare_level", "Snare Level", 0, 100, 70, "%", "SNARE LVL: how loud the snare roll is.");
        F ("lfo_depth", "LFO", 0, 100, 0, "%", "LFO: how hard the tempo-synced wobble moves the sweeps.");
        F ("mix", "Level", 0, 100, 100, "%", "LEVEL: how loud ELV8 plays, everything together.");

        // ---- build
        B ("go", "Go", false,
           "GO: starts a build in the current key, like playing a key. It lands on the drop after LENGTH bars. Fire it again to stop it.");
        C ("mode", "Mode", { "Build", "Fall" }, 0,
           "MODE: BUILD rises into the drop. FALL is a build in reverse: the impact hits first, then everything falls away, for coming out of a drop.");
        B ("loop", "Loop", false, "LOOP: starts the next build the moment one lands, over and over.");
        C ("curve", "Curve", { "Linear", "Exp", "S-Curve" }, 1,
           "CURVE: how the build rises. LINEAR climbs evenly, EXP holds back and rushes at the end, S-CURVE eases in and out.");

        // ---- your keys: every key plays a build in its own key
        B ("on_bar", "On Bar", true, "ON BAR: the build waits for the next bar line. Off: it starts the moment you fire it.");

        // ---- risers
        {
            const int defType[] = { 1, 2, 0 };
            const float defLevel[] = { 80, 55, 60 };
            for (int i = 0; i < kNumLayers; ++i)
            {
                const auto n = std::to_string (i + 1);
                C (riserType (i), "Riser " + n, withOff (riserNames()), defType[i], "RISER " + n + ": the sound on this layer. Up to 3 layers play at once.");
                F (riserLevel (i), "Riser " + n + " Level", 0, 100, defLevel[i], "%", "LVL: how loud this riser layer is.");
            }
        }
        // ---- sweeps
        {
            const int defType[] = { 1, 4, 0 };
            const float defLevel[] = { 70, 55, 60 };
            for (int i = 0; i < kNumLayers; ++i)
            {
                const auto n = std::to_string (i + 1);
                C (sweepType (i), "Sweep " + n, withOff (sweepNames()), defType[i], "SWEEP " + n + ": the whoosh on this layer. Up to 3 layers play at once.");
                F (sweepLevel (i), "Sweep " + n + " Level", 0, 100, defLevel[i], "%", "LVL: how loud this sweep layer is.");
            }
        }
        C ("impact", "Impact", { "None", "Sub Boom", "Crash", "Glitch", "Big Hit" }, 1,
           "IMPACT: the hit that lands on the drop.");
        C ("tail", "Tail", { "Off", "1/4", "1/2", "1 Bar", "2 Bars" }, 2,
           "TAIL: how long the risers ring on after the drop before they fade.");

        // ---- drum roll: a kick and a snare that speed up into the drop and cut dead on it
        {
            const std::vector<std::string> rates { "1/4 to 1/16", "1/4 to 1/32", "1/8 to 1/32", "1/2 to 1/16" };
            B ("kick_on", "Kick On", false, "KICK: a kick roll that speeds up through the build and stops dead on the drop.");
            C ("kick_sound", "Kick Sound", { "Punch", "Deep", "Hard", "Thump", "Sample" }, 0,
               "KICK SOUND: PUNCH is tight, DEEP is long and low, HARD is driven, THUMP is soft and round. SAMPLE plays the kick you loaded.");
            F ("kick_tone", "Kick Tone", 0, 100, 50, "%", "KICK TONE: more click and drive to the right.");
            C ("kick_rate", "Kick Rate", rates, 0, "KICK RATE: how fast the kick starts and how fast it gets by the drop.");
            B ("snare_on", "Snare On", false, "SNARE: a snare roll that speeds up through the build and stops dead on the drop.");
            C ("snare_sound", "Snare Sound", { "Crack", "Clap", "Tight", "Noise", "Sample" }, 0,
               "SNARE SOUND: CRACK is the classic, CLAP is a stacked clap, TIGHT is short and bright, NOISE is a wash of white noise. SAMPLE plays the snare you loaded.");
            F ("snare_tone", "Snare Tone", 0, 100, 50, "%", "SNARE TONE: darker to the left, brighter to the right.");
            C ("snare_rate", "Snare Rate", rates, 1, "SNARE RATE: how fast the snare starts and how fast it gets by the drop.");
            C ("roll_curve", "Roll Curve", { "Steps", "Smooth" }, 0, "ROLL: STEPS doubles the speed in time with your track. SMOOTH speeds up in one long rush.");
            F ("roll_pitch", "Roll Pitch (old)", 0, 12, 0, "st", "ROLL PITCH: replaced in ELV8 0.5 by PITCH UP on the kick and the snare. Kept so older sets open as they were.");
            F ("roll_filter", "Roll Filter", 0, 100, 40, "%", "ROLL FILTER: starts the drums dark and opens them up into the drop. 0 keeps them bright all the way.");
        }

        // ---- LFO
        C ("lfo_rate", "LFO Rate", { "1/4", "1/8", "1/16", "1/32" }, 2, "RATE: how fast the wobble moves, locked to your tempo.");
        C ("lfo_shape", "LFO Shape", { "Sine", "Square", "Saw" }, 0, "SHAPE: SINE glides, SQUARE chops, SAW ramps.");
        B ("lfo_grows", "LFO Grows", true, "GROWS: the wobble gets deeper as the build rises. Off: it stays at DEPTH the whole way.");

        // ---- master
        F ("out_gain", "Output", -24, 24, 0, "dB", "OUTPUT: level coming out of ELV8.");

        // ---- added in 0.2: where each bar starts and ends, on/off for the risers and sweeps, and the risers' key
        const size_t first2 = d.size();
        {
            const float riserIns[] = { 0, 25, 50 };
            for (int i = 0; i < kNumLayers; ++i)
            {
                const auto n = std::to_string (i + 1);
                F (riserIn (i), "Riser " + n + " In", 0, 100, riserIns[i], "%", "IN: where riser " + n + " comes in, in % of the build. Drag the start of its bar in the event window.");
                F (riserOut (i), "Riser " + n + " Out", 0, 100, 100, "%", "OUT: where riser " + n + " ends. 100% rises all the way to the drop. Drag the end of its bar.");
            }
            for (int i = 0; i < kNumLayers; ++i)
            {
                const auto n = std::to_string (i + 1);
                F (sweepIn (i), "Sweep " + n + " In", 0, 100, 0, "%", "IN: where sweep " + n + " comes in, in % of the build. Drag the start of its bar in the event window.");
                F (sweepOut (i), "Sweep " + n + " Out", 0, 100, 100, "%", "OUT: where sweep " + n + " ends. 100% runs to the drop. Drag the end of its bar.");
                B (sweepDrop (i), "Sweep " + n + " After Drop", i == 1,
                   "AFTER DROP: sweep " + n + " plays just after the drop, falling away. Drag its bar past the drop line to switch it on.");
            }
            F ("kick_in", "Kick In", 0, 100, 0, "%", "KICK IN: where the kick roll comes in. Drag the start of its bar in the event window.");
            F ("kick_out", "Kick Out", 0, 100, 100, "%", "KICK OUT: where the kick roll stops. 100% runs right up to the drop.");
            F ("snare_in", "Snare In", 0, 100, 25, "%", "SNARE IN: where the snare roll comes in. Drag the start of its bar in the event window.");
            F ("snare_out", "Snare Out", 0, 100, 100, "%", "SNARE OUT: where the snare roll stops. 100% runs right up to the drop.");
        }
        B ("risers_on", "Risers On", true, "RISERS ON: switches all the risers on or off. Your layers stay set up for when you switch them back on.");
        B ("sweeps_on", "Sweeps On", true, "SWEEPS ON: switches all the sweeps on or off. The impact on the drop still plays.");
        C ("riser_key", "Riser Key", keyNames(), 0,
           "KEY: the key your builds are in. Playing a key sets it (play E for a build in E). The tonal risers start on it and rise in whole octaves, so they land in key too. FREE: each riser at its own pitch.");
        for (size_t k = first2; k < d.size(); ++k) d[k].version = 2;

        // ---- added in 0.3: the MANUAL drum roll, where you set each rate yourself on the timeline
        const size_t first3 = d.size();
        C ("roll_mode", "Roll Mode", { "Auto", "Manual" }, 0,
           "SPEED: AUTO speeds the roll up on its own, set by RATE. MANUAL lets you set each rate yourself: the KICK and SNARE bars in the "
           "event window split into blocks of 1/4, 1/8, 1/16 and 1/32. Click a block to change its rate, drag the line between two blocks to set where the next rate starts.");
        {
            const float defAt[] = { 0.0f, 50.0f, 75.0f, 87.5f };
            for (int k = 0; k < 2; ++k)
            {
                const std::string drum = k == 0 ? "Kick" : "Snare", up = k == 0 ? "KICK" : "SNARE";
                for (int b = 0; b < kNumRollBlocks; ++b)
                {
                    const auto n = std::to_string (b + 1);
                    C (rollBlockRate (k, b), drum + " Block " + n + " Rate", manualRateNames(), b,
                       up + " BLOCK " + n + ": the rate this block of the MANUAL roll plays at. Click the block in the event window to change it.");
                    if (b > 0)
                        F (rollBlockAt (k, b), drum + " Block " + n + " Start", 0, 100, defAt[b], "%",
                           up + " BLOCK " + n + " START: where in the build this block's rate takes over. Drag the line before it in the event window.");
                }
            }
        }
        for (size_t k = first3; k < d.size(); ++k) d[k].version = 3;

        // ---- added in 0.5: the kick and the snare climb in pitch with the risers, each on its own
        const size_t first5 = d.size();
        B ("kick_pitch_on", "Kick Pitch Up", false,
           "PITCH UP: the kick climbs in pitch with the risers, on the build's CURVE, and peaks on the drop. Set how far with UP TO.");
        I ("kick_pitch", "Kick Pitch Semitones", 0, 12, 5, "UP TO: how far the kick climbs by the drop, up to an octave (+12 semitones).");
        B ("snare_pitch_on", "Snare Pitch Up", false,
           "PITCH UP: the snare climbs in pitch with the risers, on the build's CURVE, and peaks on the drop. Set how far with UP TO.");
        I ("snare_pitch", "Snare Pitch Semitones", 0, 12, 12, "UP TO: how far the snare climbs by the drop, up to an octave (+12 semitones).");
        C ("pitch_steps", "Pitch Steps", { "Free", "In Tune" }, 1,
           "PITCH STEPS: IN TUNE moves the drums up in whole semitones, so every hit sits on a note. FREE glides up smoothly.");
        for (size_t k = first5; k < d.size(); ++k) d[k].version = 5;

        return d;
    }();
    return defs;
}

inline const ParamDef* findDef (const std::string& id)
{
    for (auto& p : paramDefs()) if (p.id == id) return &p;
    return nullptr;
}

/** Turns ELV8 0.1's START choices into 0.2's IN and OUT, and 0.4's ROLL PITCH into 0.5's PITCH UP, for old sessions, presets and snapshots.
    get(id, out) returns false when the id isn't there; set(id, value) writes the new value.
    0.1's FALL played a layer that started at 1/4 from the start of the fall to 3/4 of the way, so that's kept. */
template <typename Get, typename Set>
inline void translateLegacyStarts (Get&& get, Set&& set)
{
    float mode = 0.0f;
    const bool fall = get ("mode", mode) && mode > 0.5f;
    auto convert = [&] (const std::string& startId, const std::string& inId, const std::string& outId, const std::string& dropId)
    {
        float s = 0.0f, dummy = 0.0f;
        if (! get (startId, s) || get (inId, dummy)) return;   // nothing to translate, or already new
        const int si = std::clamp ((int) std::lround (s), 0, 4);
        if (! dropId.empty()) set (dropId, si == 4 ? 1.0f : 0.0f);
        const float f = si >= 4 ? 0.0f : startFraction (si);
        set (inId, fall ? 0.0f : f * 100.0f);
        set (outId, fall ? (1.0f - f) * 100.0f : 100.0f);
    };
    for (int i = 0; i < kNumLayers; ++i)
    {
        convert (riserStart (i), riserIn (i), riserOut (i), {});
        convert (sweepStart (i), sweepIn (i), sweepOut (i), sweepDrop (i));
    }
    convert ("kick_start", "kick_in", "kick_out", {});
    convert ("snare_start", "snare_in", "snare_out", {});

    // 0.4's one ROLL PITCH knob becomes 0.5's PITCH UP on both drums, at the same amount and gliding as before
    float rollPitch = 0.0f, dummy = 0.0f;
    if (get ("roll_pitch", rollPitch) && rollPitch > 0.001f && ! get ("kick_pitch_on", dummy))
    {
        set ("kick_pitch_on", 1.0f);  set ("kick_pitch", std::round (rollPitch));
        set ("snare_pitch_on", 1.0f); set ("snare_pitch", std::round (rollPitch));
        set ("pitch_steps", 0.0f);
    }
}

/** The parts RANDOMISE can change, each of which you can lock. */
constexpr int kNumLockGroups = 6;
inline const char* lockName (int g) { static const char* k[] = { "build", "risers", "sweeps", "impacts", "lfo", "drums" }; return k[g]; }
inline const std::vector<std::string>& lockGroupParams (int g)
{
    static const std::vector<std::string> v[kNumLockGroups] = {
        { "length", "curve" },
        { "riser_level", "riser1_type", "riser1_level", "riser1_in", "riser1_out", "riser2_type", "riser2_level", "riser2_in", "riser2_out",
          "riser3_type", "riser3_level", "riser3_in", "riser3_out" },
        { "sweep_level", "sweep1_type", "sweep1_level", "sweep1_in", "sweep1_out", "sweep1_drop", "sweep2_type", "sweep2_level",
          "sweep2_in", "sweep2_out", "sweep2_drop", "sweep3_type", "sweep3_level", "sweep3_in", "sweep3_out", "sweep3_drop",
          "lfo_depth", "lfo_rate", "lfo_shape", "lfo_grows" },   // the LFO lives in the SWEEPS panel and shares its lock
        { "impact", "tail", "impact_level" },
        {},   // the LFO's own lock, from 0.3 (it now goes with SWEEPS)
        { "kick_on", "kick_sound", "kick_level", "kick_tone", "kick_in", "kick_out", "kick_rate", "snare_on", "snare_sound", "snare_level",
          "snare_tone", "snare_in", "snare_out", "snare_rate", "roll_curve", "roll_filter", "roll_mode",
          "kick_pitch_on", "kick_pitch", "snare_pitch_on", "snare_pitch", "pitch_steps",
          "kick_rate1", "kick_rate2", "kick_rate3", "kick_rate4", "kick_at2", "kick_at3", "kick_at4",
          "snare_rate1", "snare_rate2", "snare_rate3", "snare_rate4", "snare_at2", "snare_at3", "snare_at4" },
    };
    return v[std::clamp (g, 0, kNumLockGroups - 1)];
}
} // namespace elv8
