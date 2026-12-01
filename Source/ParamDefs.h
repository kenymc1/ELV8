#pragma once
// ELV8 - every parameter, its range, default and the plain-language tooltip shown when you hover it.
// One table drives the plugin, the screen, presets, snapshots and RANDOMISE.
// The first eight parameters are the CONTROLLER bank, so they land on the knobs of any MIDI keyboard
// that maps a plugin's first eight parameters (an S49 MK3 in Ableton Live, for one).
#include <array>
#include <string>
#include <vector>
#include <algorithm>

namespace elv8
{
constexpr int kNumLayers = 3;       // riser and sweep layers
constexpr int kNumRiserSounds = 16;
constexpr int kNumSweepSounds = 12;
constexpr int kNumControllerParams = 8;

inline const std::vector<std::string>& riserNames()
{
    static const std::vector<std::string> t { "Noise Sweep", "Synth Saw", "Tonal Swell", "Rev Cymbal", "Snare Roll", "Sub Rise",
                                              "Pitch Rise", "Choir Air", "Endless Rise", "Hat Roll", "Kick Roll", "Siren",
                                              "Supersaw", "Vinyl Hiss", "Glitch Rise", "Wind" };
    return t;
}
inline const std::vector<std::string>& sweepNames()
{
    static const std::vector<std::string> t { "Airy Whoosh", "White Noise", "Filtered Noise", "Downlifter", "Reverse Whoosh", "Wind Gust",
                                              "Pink Sweep", "Tape Hiss", "Sub Drop", "Laser Down", "Phaser Wash", "Static" };
    return t;
}
/** Choice lists with "Off" first, then the sounds. */
inline std::vector<std::string> withOff (const std::vector<std::string>& v) { std::vector<std::string> r { "Off" }; r.insert (r.end(), v.begin(), v.end()); return r; }

inline const char* riserType (int i)  { static const char* k[] = { "riser1_type", "riser2_type", "riser3_type" }; return k[i]; }
inline const char* riserLevel (int i) { static const char* k[] = { "riser1_level", "riser2_level", "riser3_level" }; return k[i]; }
inline const char* riserStart (int i) { static const char* k[] = { "riser1_start", "riser2_start", "riser3_start" }; return k[i]; }
inline const char* sweepType (int i)  { static const char* k[] = { "sweep1_type", "sweep2_type", "sweep3_type" }; return k[i]; }
inline const char* sweepLevel (int i) { static const char* k[] = { "sweep1_level", "sweep2_level", "sweep3_level" }; return k[i]; }
inline const char* sweepStart (int i) { static const char* k[] = { "sweep1_start", "sweep2_start", "sweep3_start" }; return k[i]; }

/** Build lengths in bars. */
inline int lengthBars (int i) { static const int b[] = { 1, 2, 4, 8, 16 }; return b[std::clamp (i, 0, 4)]; }
/** Where a layer starts, as a fraction of the build. Sweeps also have DROP (index 4): they play just after the drop. */
inline float startFraction (int i) { static const float f[] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }; return f[std::clamp (i, 0, 4)]; }
/** LFO rates in quarter notes per cycle. */
inline double lfoQuarters (int i) { static const double q[] = { 1.0, 0.5, 0.25, 0.125 }; return q[std::clamp (i, 0, 3)]; }
/** Drum roll speeds: hits per quarter note at the start and by the drop. */
inline double rollFrom (int i) { static const double r[] = { 1.0, 1.0, 2.0, 0.5 }; return r[std::clamp (i, 0, 3)]; }
inline double rollTo (int i)   { static const double r[] = { 4.0, 8.0, 8.0, 4.0 }; return r[std::clamp (i, 0, 3)]; }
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

        // ---- the CONTROLLER bank: these eight come first, in this order
        C ("length", "Length", { "1 Bar", "2 Bars", "4 Bars", "8 Bars", "16 Bars" }, 2,
           "LENGTH: how many bars the build takes before it lands on the drop.");
        F ("riser_level", "Riser", 0, 100, 70, "%", "RISER: how loud the risers are.");
        F ("sweep_level", "Sweep", 0, 100, 60, "%", "SWEEP: how loud the sweeps are.");
        F ("filter", "Filter", 0, 100, 60, "%", "FILTER: how far the build filters your track by the drop. 0 leaves it alone.");
        F ("wash", "Wash", 0, 100, 30, "%", "WASH: how much reverb the build pours over your track by the drop.");
        F ("pitch", "Pitch", 0, 12, 0, "st", "PITCH: how far your track rises in pitch by the drop. 0 leaves it alone.");
        F ("lfo_depth", "LFO", 0, 100, 0, "%", "LFO: how hard the tempo-synced wobble moves the sweeps and the filter.");
        F ("mix", "Mix", 0, 100, 100, "%", "MIX: everything ELV8 adds against your dry track.");

        // ---- build
        B ("go", "Go", false,
           "GO: starts a build. It lands on the drop after LENGTH bars. Press again to stop it. You can draw it in your DAW's automation too.");
        C ("mode", "Mode", { "Build", "Fall" }, 0,
           "MODE: BUILD rises into the drop. FALL is a build in reverse: the impact hits first, then everything falls away, for coming out of a drop.");
        B ("loop", "Loop", false, "LOOP: starts the next build the moment one lands, over and over.");
        C ("curve", "Curve", { "Linear", "Exp", "S-Curve" }, 1,
           "CURVE: how the build rises. LINEAR climbs evenly, EXP holds back and rushes at the end, S-CURVE eases in and out.");

        // ---- trigger
        C ("trigger", "Trigger", { "GO Button", "MIDI Note", "Sidechain" }, 0,
           "TRIGGER: what starts a build. GO BUTTON: the button or automation. MIDI NOTE: also a key or pad. SIDECHAIN: also the first hit on the sidechain after a bar of quiet.");
        I ("trig_note", "GO Key", 0, 127, 36, "GO KEY: the key or pad that fires GO in MIDI NOTE mode. Click to pick, or press LEARN and play it.");
        F ("sc_thresh", "Threshold", -48, 0, -18, "dB", "THRESH: how loud a sidechain hit must be to fire the build.");
        B ("on_bar", "On Bar", true, "ON BAR: the build waits for the next bar line. Off: it starts the moment you fire it.");

        // ---- risers
        {
            const int defType[] = { 1, 2, 0 };
            const float defLevel[] = { 80, 55, 60 };
            const int defStart[] = { 0, 1, 2 };
            for (int i = 0; i < kNumLayers; ++i)
            {
                const auto n = std::to_string (i + 1);
                C (riserType (i), "Riser " + n, withOff (riserNames()), defType[i], "RISER " + n + ": the sound on this layer. Up to 3 layers play at once.");
                F (riserLevel (i), "Riser " + n + " Level", 0, 100, defLevel[i], "%", "LVL: how loud this riser layer is.");
                C (riserStart (i), "Riser " + n + " Start", { "Start", "1/4", "1/2", "3/4" }, defStart[i],
                   "START: where in the build this riser comes in. Later layers make the build thicker near the drop.");
            }
        }
        // ---- sweeps
        {
            const int defType[] = { 1, 4, 0 };
            const float defLevel[] = { 70, 55, 60 };
            const int defStart[] = { 0, 4, 0 };
            for (int i = 0; i < kNumLayers; ++i)
            {
                const auto n = std::to_string (i + 1);
                C (sweepType (i), "Sweep " + n, withOff (sweepNames()), defType[i], "SWEEP " + n + ": the whoosh on this layer. Up to 3 layers play at once.");
                F (sweepLevel (i), "Sweep " + n + " Level", 0, 100, defLevel[i], "%", "LVL: how loud this sweep layer is.");
                C (sweepStart (i), "Sweep " + n + " Start", { "Start", "1/4", "1/2", "3/4", "Drop" }, defStart[i],
                   "START: where in the build this sweep comes in. DROP plays it just after the drop, falling away.");
            }
        }
        C ("impact", "Impact", { "None", "Sub Boom", "Crash", "Glitch", "Big Hit" }, 1,
           "IMPACT: the hit that lands on the drop.");
        F ("impact_level", "Impact Level", 0, 100, 80, "%", "IMPACT LEVEL: how loud the hit on the drop is.");
        C ("tail", "Tail", { "Off", "1/4", "1/2", "1 Bar", "2 Bars" }, 2,
           "TAIL: how long the risers ring on after the drop before they fade.");

        // ---- drum roll: a kick and a snare that speed up into the drop and cut dead on it
        {
            const std::vector<std::string> rates { "1/4 to 1/16", "1/4 to 1/32", "1/8 to 1/32", "1/2 to 1/16" };
            B ("kick_on", "Kick On", false, "KICK: a kick roll that speeds up through the build and stops dead on the drop.");
            C ("kick_sound", "Kick Sound", { "Punch", "Deep", "Hard", "Thump" }, 0, "KICK SOUND: PUNCH is tight, DEEP is long and low, HARD is driven, THUMP is soft and round.");
            F ("kick_level", "Kick Level", 0, 100, 75, "%", "KICK LVL: how loud the kick roll is.");
            F ("kick_tone", "Kick Tone", 0, 100, 50, "%", "KICK TONE: more click and drive to the right.");
            C ("kick_start", "Kick Start", { "Start", "1/4", "1/2", "3/4" }, 0, "KICK START: where in the build the kick roll comes in.");
            C ("kick_rate", "Kick Rate", rates, 0, "KICK RATE: how fast the kick starts and how fast it gets by the drop.");
            B ("snare_on", "Snare On", false, "SNARE: a snare roll that speeds up through the build and stops dead on the drop.");
            C ("snare_sound", "Snare Sound", { "Crack", "Clap", "Tight", "Noise" }, 0, "SNARE SOUND: CRACK is the classic, CLAP is a stacked clap, TIGHT is short and bright, NOISE is a wash of white noise.");
            F ("snare_level", "Snare Level", 0, 100, 70, "%", "SNARE LVL: how loud the snare roll is.");
            F ("snare_tone", "Snare Tone", 0, 100, 50, "%", "SNARE TONE: darker to the left, brighter to the right.");
            C ("snare_start", "Snare Start", { "Start", "1/4", "1/2", "3/4" }, 1, "SNARE START: where in the build the snare roll comes in.");
            C ("snare_rate", "Snare Rate", rates, 1, "SNARE RATE: how fast the snare starts and how fast it gets by the drop.");
            C ("roll_curve", "Roll Curve", { "Steps", "Smooth" }, 0, "ROLL: STEPS doubles the speed in time with your track. SMOOTH speeds up in one long rush.");
            F ("roll_pitch", "Roll Pitch", 0, 12, 0, "st", "ROLL PITCH: how far the kick and snare rise in pitch by the drop.");
            F ("roll_filter", "Roll Filter", 0, 100, 40, "%", "ROLL FILTER: starts the drums dark and opens them up into the drop. 0 keeps them bright all the way.");
        }

        // ---- track motion
        C ("filter_type", "Filter Type", { "High-Pass", "Low-Pass", "Band-Pass" }, 0,
           "FILTER TYPE: HIGH-PASS thins your track out, LOW-PASS darkens it, BAND-PASS squeezes it to a telephone.");
        C ("wash_type", "Wash Type", { "Room", "Hall", "Plate", "Cloud" }, 1, "WASH TYPE: the space the wash puts your track in.");
        B ("tails", "Tails", true, "TAILS: the wash rings on after the drop. Off: it cuts dead on the drop.");

        // ---- LFO
        C ("lfo_rate", "LFO Rate", { "1/4", "1/8", "1/16", "1/32" }, 2, "RATE: how fast the wobble moves, locked to your tempo.");
        C ("lfo_shape", "LFO Shape", { "Sine", "Square", "Saw" }, 0, "SHAPE: SINE glides, SQUARE chops, SAW ramps.");
        B ("lfo_grows", "LFO Grows", true, "GROWS: the wobble gets deeper as the build rises. Off: it stays at DEPTH the whole way.");

        // ---- master
        F ("in_gain", "Input", -24, 24, 0, "dB", "INPUT: level going into ELV8.");
        F ("out_gain", "Output", -24, 24, 0, "dB", "OUTPUT: level coming out of ELV8.");
        return d;
    }();
    return defs;
}

inline const ParamDef* findDef (const std::string& id)
{
    for (auto& p : paramDefs()) if (p.id == id) return &p;
    return nullptr;
}

/** The parts RANDOMISE can change, each of which you can lock. */
constexpr int kNumLockGroups = 6;
inline const char* lockName (int g) { static const char* k[] = { "build", "risers", "sweeps", "motion", "lfo", "drums" }; return k[g]; }
inline const std::vector<std::string>& lockGroupParams (int g)
{
    static const std::vector<std::string> v[kNumLockGroups] = {
        { "length", "curve" },
        { "riser_level", "riser1_type", "riser1_level", "riser1_start", "riser2_type", "riser2_level", "riser2_start",
          "riser3_type", "riser3_level", "riser3_start" },
        { "sweep_level", "sweep1_type", "sweep1_level", "sweep1_start", "sweep2_type", "sweep2_level", "sweep2_start",
          "sweep3_type", "sweep3_level", "sweep3_start", "impact", "tail" },
        { "filter", "wash", "pitch", "filter_type", "wash_type" },
        { "lfo_depth", "lfo_rate", "lfo_shape", "lfo_grows" },
        { "kick_on", "kick_sound", "kick_level", "kick_tone", "kick_start", "kick_rate", "snare_on", "snare_sound", "snare_level",
          "snare_tone", "snare_start", "snare_rate", "roll_curve", "roll_pitch", "roll_filter" },
    };
    return v[std::clamp (g, 0, kNumLockGroups - 1)];
}
} // namespace elv8
