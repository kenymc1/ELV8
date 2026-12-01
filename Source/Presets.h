#pragma once
// ELV8 - factory presets. Each lists only what differs from the defaults.
// Presets never touch GO, TRIGGER, GO KEY, THRESH, ON BAR, INPUT or OUTPUT: those belong to your session.
#include "ParamDefs.h"

namespace elv8
{
struct FactoryPreset
{
    const char* name;
    const char* category;   // EDM, HOUSE, TRAP, CINEMATIC or FALLS
    const char* tag;        // short line next to the name
    std::vector<std::pair<std::string, float>> values;
};

/** Riser numbers (0 = off): 1 Noise Sweep, 2 Synth Saw, 3 Tonal Swell, 4 Rev Cymbal, 5 Snare Roll, 6 Sub Rise, 7 Pitch Rise,
    8 Choir Air, 9 Endless Rise, 10 Hat Roll, 11 Kick Roll, 12 Siren, 13 Supersaw, 14 Vinyl Hiss, 15 Glitch Rise, 16 Wind.
    Sweep numbers (0 = off): 1 Airy Whoosh, 2 White Noise, 3 Filtered Noise, 4 Downlifter, 5 Reverse Whoosh, 6 Wind Gust,
    7 Pink Sweep, 8 Tape Hiss, 9 Sub Drop, 10 Laser Down, 11 Phaser Wash, 12 Static. Sweep start 4 = DROP. */
inline const std::vector<FactoryPreset>& factoryPresets()
{
    using V = std::vector<std::pair<std::string, float>>;
    // three riser layers and three sweep layers: { type, level, start } each
    auto layers = [] (std::array<float, 9> r, std::array<float, 9> s)
    {
        V v;
        for (int i = 0; i < kNumLayers; ++i)
        {
            v.push_back ({ riserType (i), r[(size_t) i * 3] }); v.push_back ({ riserLevel (i), r[(size_t) i * 3 + 1] }); v.push_back ({ riserStart (i), r[(size_t) i * 3 + 2] });
            v.push_back ({ sweepType (i), s[(size_t) i * 3] }); v.push_back ({ sweepLevel (i), s[(size_t) i * 3 + 1] }); v.push_back ({ sweepStart (i), s[(size_t) i * 3 + 2] });
        }
        return v;
    };
    auto make = [layers] (const char* n, const char* c, const char* t, std::array<float, 9> r, std::array<float, 9> s, V rest)
    {
        auto v = layers (r, s);
        v.insert (v.end(), rest.begin(), rest.end());
        return FactoryPreset { n, c, t, v };
    };

    static const std::vector<FactoryPreset> list = [&]
    {
        std::vector<FactoryPreset> v;
        v.push_back ({ "Init", "EDM", "PLAIN BUILD", {} });

        // ---------------------------------------------------------------- EDM
        v.push_back (make ("Main Stage", "EDM", "KICK + SNARE ROLL",
            { 13, 80, 0,   1, 60, 0,   9, 55, 2 }, { 2, 60, 0,   4, 60, 4,   0, 60, 0 },
            { { "impact", 4 }, { "kick_on", 1 }, { "kick_start", 0 }, { "kick_rate", 0 }, { "snare_on", 1 }, { "snare_start", 1 },
              { "snare_rate", 1 }, { "roll_pitch", 5 }, { "filter", 70 }, { "pitch", 2 }, { "wash", 35 } }));
        v.push_back (make ("Snare Climb", "EDM", "CLASSIC 1/4 TO 1/16",
            { 2, 75, 0,   1, 55, 1,   0, 60, 0 }, { 1, 60, 0,   4, 55, 4,   0, 60, 0 },
            { { "impact", 4 }, { "snare_on", 1 }, { "snare_start", 0 }, { "snare_rate", 0 }, { "roll_pitch", 4 }, { "roll_filter", 50 } }));
        v.push_back (make ("Festival Lift", "EDM", "8 BARS, SNARE TO 1/32",
            { 2, 80, 0,   7, 60, 1,   13, 55, 2 }, { 2, 55, 0,   5, 50, 2,   4, 60, 4 },
            { { "length", 3 }, { "impact", 4 }, { "snare_on", 1 }, { "snare_start", 0 }, { "snare_rate", 1 }, { "roll_pitch", 7 },
              { "roll_filter", 60 }, { "kick_on", 1 }, { "kick_start", 2 }, { "kick_rate", 0 }, { "pitch", 3 }, { "filter", 75 } }));
        v.push_back (make ("Big Room Roll", "EDM", "HARD KICK INTO THE DROP",
            { 9, 70, 0,   1, 60, 0,   0, 60, 0 }, { 1, 60, 0,   9, 60, 4,   0, 60, 0 },
            { { "impact", 1 }, { "kick_on", 1 }, { "kick_sound", 2 }, { "kick_rate", 1 }, { "kick_start", 0 }, { "kick_level", 80 },
              { "snare_on", 1 }, { "snare_sound", 1 }, { "snare_start", 2 }, { "snare_rate", 2 }, { "filter", 65 } }));
        v.push_back (make ("Progressive Climb", "EDM", "8 BARS, SLOW S-CURVE",
            { 3, 70, 0,   8, 55, 1,   0, 60, 0 }, { 7, 55, 0,   0, 60, 0,   0, 60, 0 },
            { { "length", 3 }, { "curve", 2 }, { "impact", 2 }, { "lfo_depth", 30 }, { "lfo_rate", 1 }, { "filter", 50 }, { "wash", 40 } }));

        // ---------------------------------------------------------------- HOUSE
        v.push_back (make ("Club Riser", "HOUSE", "2 BARS, TIGHT",
            { 4, 75, 0,   10, 60, 2,   0, 60, 0 }, { 1, 55, 0,   0, 60, 0,   0, 60, 0 },
            { { "length", 1 }, { "impact", 2 }, { "filter", 50 }, { "wash", 20 } }));
        v.push_back (make ("Clap Build", "HOUSE", "CLAP ROLL, SMOOTH RUSH",
            { 1, 70, 0,   0, 60, 0,   0, 60, 0 }, { 3, 55, 0,   0, 60, 0,   0, 60, 0 },
            { { "impact", 2 }, { "snare_on", 1 }, { "snare_sound", 1 }, { "snare_rate", 0 }, { "snare_start", 0 }, { "roll_curve", 1 },
              { "filter", 55 } }));
        v.push_back (make ("Deep Lift", "HOUSE", "LOW-PASS OPENS UP",
            { 6, 70, 0,   3, 55, 1,   0, 60, 0 }, { 3, 55, 0,   0, 60, 0,   0, 60, 0 },
            { { "filter_type", 1 }, { "filter", 80 }, { "wash", 25 }, { "impact", 1 } }));
        v.push_back (make ("Disco Filter", "HOUSE", "PHASER WASH WOBBLE",
            { 14, 55, 0,   1, 55, 1,   0, 60, 0 }, { 11, 65, 0,   0, 60, 0,   0, 60, 0 },
            { { "impact", 2 }, { "lfo_depth", 40 }, { "lfo_rate", 2 }, { "filter", 55 } }));

        // ---------------------------------------------------------------- TRAP
        v.push_back (make ("Trap Snare Rush", "TRAP", "1/8 TO 1/32 SNARES",
            { 12, 60, 0,   6, 60, 1,   0, 60, 0 }, { 9, 65, 4,   0, 60, 0,   0, 60, 0 },
            { { "length", 1 }, { "impact", 1 }, { "snare_on", 1 }, { "snare_sound", 2 }, { "snare_rate", 2 }, { "snare_start", 0 },
              { "roll_pitch", 12 }, { "kick_on", 1 }, { "kick_sound", 1 }, { "kick_start", 2 }, { "kick_rate", 3 }, { "filter", 40 } }));
        v.push_back (make ("808 Lift", "TRAP", "DEEP KICK ROLL",
            { 6, 70, 0,   0, 60, 0,   0, 60, 0 }, { 9, 65, 4,   0, 60, 0,   0, 60, 0 },
            { { "impact", 1 }, { "kick_on", 1 }, { "kick_sound", 1 }, { "kick_rate", 0 }, { "kick_start", 1 }, { "pitch", 3 }, { "filter", 45 } }));
        v.push_back (make ("Hat Stutter", "TRAP", "GLITCH + HATS",
            { 10, 70, 0,   15, 60, 1,   0, 60, 0 }, { 12, 45, 0,   0, 60, 0,   0, 60, 0 },
            { { "length", 1 }, { "impact", 3 }, { "lfo_depth", 50 }, { "lfo_rate", 3 }, { "lfo_shape", 1 } }));

        // ---------------------------------------------------------------- CINEMATIC
        v.push_back (make ("Trailer Rise", "CINEMATIC", "8 BARS, HUGE",
            { 3, 70, 0,   8, 60, 1,   9, 55, 2 }, { 6, 55, 0,   0, 60, 0,   0, 60, 0 },
            { { "length", 3 }, { "wash", 60 }, { "wash_type", 3 }, { "impact", 4 }, { "tail", 4 }, { "filter", 40 } }));
        v.push_back (make ("Storm Front", "CINEMATIC", "WIND + THUNDER",
            { 16, 70, 0,   1, 55, 1,   0, 60, 0 }, { 6, 60, 0,   12, 45, 2,   0, 60, 0 },
            { { "impact", 1 }, { "wash", 50 } }));
        v.push_back (make ("Tension Pull", "CINEMATIC", "SIREN + THUMP",
            { 12, 60, 0,   7, 60, 1,   0, 60, 0 }, { 1, 50, 0,   0, 60, 0,   0, 60, 0 },
            { { "pitch", 7 }, { "curve", 1 }, { "impact", 4 }, { "kick_on", 1 }, { "kick_sound", 3 }, { "kick_rate", 3 }, { "kick_start", 2 } }));

        // ---------------------------------------------------------------- FALLS
        v.push_back (make ("Drop Out", "FALLS", "2 BARS OUT OF THE DROP",
            { 1, 60, 0,   0, 60, 0,   0, 60, 0 }, { 4, 65, 0,   9, 60, 0,   0, 60, 0 },
            { { "mode", 1 }, { "length", 1 }, { "impact", 1 }, { "filter", 60 } }));
        v.push_back (make ("Slow Fade", "FALLS", "4 BARS DOWN, DARK",
            { 0, 60, 0,   0, 60, 0,   0, 60, 0 }, { 10, 60, 0,   7, 50, 0,   0, 60, 0 },
            { { "mode", 1 }, { "wash", 60 }, { "filter_type", 1 }, { "filter", 70 }, { "impact", 2 } }));
        v.push_back (make ("Roll Down", "FALLS", "DRUMS SLOW DOWN",
            { 1, 55, 0,   0, 60, 0,   0, 60, 0 }, { 4, 60, 0,   0, 60, 0,   0, 60, 0 },
            { { "mode", 1 }, { "length", 1 }, { "impact", 4 }, { "kick_on", 1 }, { "snare_on", 1 }, { "snare_start", 0 } }));
        return v;
    }();
    return list;
}
} // namespace elv8
