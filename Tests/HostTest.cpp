// ELV8 - loads the built ELV8.vst3 the way a DAW does, plays it from keys and the GO button, and checks what it saves.
// Usage: Elv8HostTest /path/to/ELV8.vst3
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdio>
#include <random>
#include <functional>
#include "Presets.h"

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++failures; std::printf ("  FAIL: " __VA_ARGS__); std::printf ("\n"); } else { std::printf ("  ok: " __VA_ARGS__); std::printf ("\n"); } } while (0)

static constexpr float kPeakLimit = 3.0f;   // layered risers, drums and an impact can go past 0 dB; a build must never run away

static bool finite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}

struct WrappedState { std::unique_ptr<juce::XmlElement> host, plugin; juce::MemoryBlock trailer; };
static WrappedState unwrap (const juce::MemoryBlock& state)
{
    WrappedState w;
    w.host = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
    if (w.host == nullptr) return w;
    juce::MemoryBlock comp;
    if (auto* c = w.host->getChildByName ("IComponent"); c != nullptr && comp.fromBase64Encoding (c->getAllSubText()) && comp.getSize() > 8)
    {
        w.plugin = juce::AudioProcessor::getXmlFromBinary (comp.getData(), (int) comp.getSize());
        const auto len = (size_t) 8 + (size_t) juce::ByteOrder::littleEndianInt (static_cast<const char*> (comp.getData()) + 4);
        if (len < comp.getSize()) w.trailer.append (static_cast<const char*> (comp.getData()) + len, comp.getSize() - len);
    }
    return w;
}
static juce::MemoryBlock rewrap (WrappedState& w)
{
    juce::MemoryBlock comp;
    juce::AudioProcessor::copyXmlToBinary (*w.plugin, comp);
    comp.append (w.trailer.getData(), w.trailer.getSize());
    if (auto* c = w.host->getChildByName ("IComponent")) { c->deleteAllChildElements(); c->addTextElement (comp.toBase64Encoding()); }
    juce::MemoryBlock out;
    juce::AudioProcessor::copyXmlToBinary (*w.host, out);
    return out;
}

static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

/** A test track: a pulsing three-note chord. */
static void fillInput (juce::AudioBuffer<float>& b, int mainCh, double sr, long long start, bool on)
{
    b.clear();
    if (! on) return;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = (double) (start + i) / sr, tau = juce::MathConstants<double>::twoPi;
        const double env = 0.5 + 0.5 * std::sin (tau * 0.5 * t);
        const float x = (float) (0.15 * env * (std::sin (tau * 220.0 * t) + std::sin (tau * 277.2 * t) + std::sin (tau * 329.6 * t)));
        for (int c = 0; c < mainCh; ++c) b.setSample (c, i, x);
    }
}

static juce::AudioProcessorParameter* find (juce::AudioPluginInstance& inst, const char* name)
{
    for (auto* p : inst.getParameters()) if (p->getName (64) == name) return p;
    return nullptr;
}

/** A host that is playing at 128 BPM in 4/4. */
struct Head final : juce::AudioPlayHead
{
    double ppq = 0.0, bpm = 128.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setIsPlaying (true); i.setBpm (bpm); i.setPpqPosition (ppq);
        i.setTimeSignature (TimeSignature { 4, 4 }); return i;
    }
};

static int bufferChannels (juce::AudioPluginInstance& inst) { return std::max (inst.getTotalNumInputChannels(), inst.getTotalNumOutputChannels()); }
static int mainChannels (juce::AudioPluginInstance& inst) { return std::max (1, inst.getMainBusNumOutputChannels()); }

/** Plays for a while (moving the head if there is one) and returns the loudest output sample from `from` seconds on.
    `each` runs before every block with the block number, to press buttons or add MIDI. */
static float play (juce::AudioPluginInstance& inst, double sr, int block, double seconds, bool withInput, bool* ok = nullptr,
                   double from = 0.0, Head* head = nullptr, std::function<void (int, juce::MidiBuffer&)> each = {})
{
    juce::AudioBuffer<float> buf (bufferChannels (inst), block);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    const int outCh = std::max (1, inst.getMainBusNumOutputChannels());
    for (int k = 0; k < (int) (sr * seconds) / block; ++k)
    {
        midi.clear();
        if (each) each (k, midi);
        fillInput (buf, mainChannels (inst), sr, (long long) k * block, withInput);
        inst.processBlock (buf, midi);
        if (ok != nullptr) for (int c = 0; c < outCh; ++c) for (int i = 0; i < block; ++i) *ok = *ok && std::isfinite (buf.getSample (c, i));
        if ((double) k * block / sr >= from) for (int c = 0; c < outCh; ++c) peak = std::max (peak, buf.getMagnitude (c, 0, block));
        if (head != nullptr) head->ppq += block / sr * (head->bpm / 60.0);
    }
    return peak;
}

/** Sets ELV8's parameters inside its saved state and loads it back, the way a set or preset would. */
static void applyState (juce::AudioPluginInstance& inst, const std::vector<std::pair<std::string, float>>& values)
{
    juce::MemoryBlock s0; inst.getStateInformation (s0);
    auto ws = unwrap (s0);
    if (ws.plugin == nullptr) return;
    // a set is its parameters and nothing else: no samples of your own unless a test adds them
    if (auto* smp = ws.plugin->getChildByName ("SAMPLES")) ws.plugin->removeChildElement (smp, true);
    for (auto* e : ws.plugin->getChildIterator())
        if (e->hasTagName ("PARAM"))
            for (const auto& d : elv8::paramDefs())
                if (d.id == e->getStringAttribute ("id").toStdString())
                {
                    float v = d.def;
                    for (auto& kv : values) if (kv.first == d.id) v = kv.second;
                    e->setAttribute ("value", v);
                }
    auto s1 = rewrap (ws);
    inst.setStateInformation (s1.getData(), (int) s1.getSize());
    pump (20);
}

/** Presses GO for a moment, the way the button or a drawn automation clip would. */
static void pressGo (juce::AudioProcessorParameter* go) { go->setValueNotifyingHost (1.0f); pump (5); }
static void releaseGo (juce::AudioProcessorParameter* go) { go->setValueNotifyingHost (0.0f); pump (5); }

int main (int argc, char** argv)
{
    if (argc < 2) { std::printf ("usage: Elv8HostTest ELV8.vst3\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI gui;
    juce::AudioPluginFormatManager fm;
    fm.addFormat (new juce::VST3PluginFormat());

    juce::OwnedArray<juce::PluginDescription> types;
    juce::VST3PluginFormat vst3;
    vst3.findAllTypesForFile (types, juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getFullPathName());
    CHECK (types.size() == 1, "VST3 bundle scanned (%d plugin found)", types.size());
    if (types.isEmpty()) return 1;
    std::printf ("  plugin: %s by %s, category %s\n", types[0]->name.toRawUTF8(), types[0]->manufacturerName.toRawUTF8(), types[0]->category.toRawUTF8());
    CHECK (types[0]->isInstrument, "shows up as an instrument, for a MIDI track");
    CHECK (types[0]->manufacturerName == "McEastlandAudio", "made by McEastlandAudio");

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        juce::String err;
        auto inst = fm.createPluginInstance (*types[0], sr, 512, err);
        CHECK (inst != nullptr, "instantiated at %.0f Hz %s", sr, err.toRawUTF8());
        if (! inst) return 1;
        juce::Array<juce::AudioProcessorParameter*> params;
        for (auto* p : inst->getParameters()) if (! p->getName (64).startsWith ("MIDI CC")) params.add (p);
        auto* go = find (*inst, "Go");
        if (sr == 44100.0)
        {
            CHECK (params.size() >= 40 && params.size() < 110, "%d ELV8 parameters exposed to the host", params.size());
            CHECK (inst->getName() == "ELV8", "name is ELV8");
            CHECK (inst->acceptsMidi(), "takes MIDI, so your keys play it");
            CHECK (inst->getBusCount (true) == 0 && inst->getMainBusNumOutputChannels() == 2, "no audio in, stereo out (%d input buses, %d out)",
                   inst->getBusCount (true), inst->getMainBusNumOutputChannels());
            CHECK (go != nullptr && find (*inst, "Length") != nullptr, "GO and LENGTH can be automated");
            juce::String firstEight;
            for (int i = 0; i < 8 && i < params.size(); ++i) firstEight << params[i]->getName (16) << (i < 7 ? ", " : "");
            CHECK (firstEight == "Cutoff, Resonance, Chorus, Flanger, Delay, Reverb, Wobble, Vibrato", "the first eight parameters are the FX knobs (%s)", firstEight.toRawUTF8());
        }
        if (go == nullptr) return 1;

        inst->prepareToPlay (sr, 512);
        {
            bool ok = true;
            const float silent = play (*inst, sr, 512, 0.5, false, &ok);
            CHECK (ok && silent < 1.0e-5f, "%.0f Hz: silent until you play it (peak %g)", sr, silent);
            const float stray = play (*inst, sr, 512, 2.0, true, &ok, 0.5);
            CHECK (ok && stray < 1.0e-5f, "%.0f Hz: whatever is in the host's buffer is never heard, only ELV8's own sounds (peak %g)", sr, stray);
        }
        inst->releaseResources();

        // GO in a playing host builds, drops and goes quiet again, at several block sizes, with automation
        for (int block : { 32, 441, 1024 })
        {
            inst->prepareToPlay (sr, block);
            Head head; inst->setPlayHead (&head);
            for (auto* p : params) p->setValueNotifyingHost (p->getDefaultValue());
            find (*inst, "Length")->setValueNotifyingHost (0.25f);   // 2 bars
            pump (20);
            bool ok = true;
            std::mt19937 rng ((unsigned) block);
            const int goAt = (int) (0.3 * sr) / block, goOff = goAt + (int) (0.1 * sr) / block;
            const float peak = play (*inst, sr, block, 6.0, false, &ok, 0.0, &head, [&] (int k, juce::MidiBuffer&)
            {
                if (k == goAt) pressGo (go);
                if (k == goOff) releaseGo (go);
                if (k % 9 == 0)
                {
                    auto* p = params[(int) (rng() % (unsigned) params.size())];
                    const auto nm = p->getName (64);
                    if (p->isAutomatable() && ! nm.containsIgnoreCase ("put") && nm != "Bypass" && nm != "Go" && nm != "Trigger" && nm != "Loop" && nm != "Mode" && nm != "Length")
                        p->setValue (std::uniform_real_distribution<float> (0, 1) (rng));
                }
            });
            CHECK (ok && peak > 0.02f && peak <= kPeakLimit, "%.0f Hz / %d-sample blocks: GO builds into the drop, with automation (peak %.3f)", sr, block, peak);
            for (auto* p : params) p->setValueNotifyingHost (p->getDefaultValue());
            pump (20);
            // GO waits for the next bar, so the 2-bar build lands about 5.6 s in; give the impact and tail time to ring out
            const float after = play (*inst, sr, block, 7.0, false, &ok, 6.0, &head);
            CHECK (ok && after < 1.0e-3f, "%.0f Hz / %d-sample blocks: quiet again once the build and its tail are over (peak %g)", sr, block, after);
            inst->setPlayHead (nullptr);
            inst->releaseResources();
        }

        // a mono track
        {
            juce::AudioProcessor::BusesLayout mono;
            mono.outputBuses.add (juce::AudioChannelSet::mono());
            const bool took = inst->setBusesLayout (mono);
            CHECK (took, "%.0f Hz: plays on a mono output", sr);
            if (took)
            {
                inst->prepareToPlay (sr, 512);
                Head head; inst->setPlayHead (&head);
                bool ok = true;
                const float pk = play (*inst, sr, 512, 4.0, true, &ok, 0.0, &head, [&] (int k, juce::MidiBuffer&)
                { if (k == 10) pressGo (go); if (k == 20) releaseGo (go); });
                CHECK (ok && pk > 0.05f && pk <= kPeakLimit, "%.0f Hz: a mono output builds too (peak %.3f)", sr, pk);
                inst->setPlayHead (nullptr);
                inst->releaseResources();
            }
            juce::AudioProcessor::BusesLayout stereo;
            stereo.outputBuses.add (juce::AudioChannelSet::stereo());
            CHECK (inst->setBusesLayout (stereo), "%.0f Hz: back to stereo", sr);
        }

        if (sr == 48000.0)
        {
            for (auto* p : params) p->setValueNotifyingHost (p->getDefaultValue());
            inst->prepareToPlay (sr, 512);

            // your keys: every key you play fires a build in its own key
            {
                Head head; inst->setPlayHead (&head);
                auto stateValue = [&] (const char* id)
                {
                    juce::MemoryBlock st; inst->getStateInformation (st);
                    auto w = unwrap (st);
                    if (w.plugin != nullptr)
                        for (auto* e : w.plugin->getChildIterator())
                            if (e->hasTagName ("PARAM") && e->getStringAttribute ("id") == id) return (float) e->getDoubleAttribute ("value");
                    return -1.0f;
                };
                auto key = [&] (int note, double seconds)
                {
                    bool ok = true;
                    const float pk = play (*inst, sr, 512, seconds, false, &ok, 0.0, &head, [note] (int k, juce::MidiBuffer& m)
                    { if (k == 10) m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 3); if (k == 14) m.addEvent (juce::MidiMessage::noteOff (1, note), 0); });
                    pump (60);   // the screen side catches up with the key you played
                    return ok ? pk : -1.0f;
                };
                auto rest = [&] { play (*inst, sr, 512, 4.0, false, nullptr, 0.0, &head); };

                applyState (*inst, { { "length", 0.0f }, { "riser_key", 3.0f } });
                const float e = key (40, 3.0);   // E1
                CHECK (e > 0.02f && e <= kPeakLimit, "any key fires a build: E (peak %.3f)", e);
                CHECK (std::abs (stateValue ("riser_key") - 5.0f) < 0.5f, "E puts the risers in E (%.0f)", stateValue ("riser_key"));
                rest();
                const float d = key (62, 3.0);   // D3
                CHECK (d > 0.02f && d <= kPeakLimit, "a key in another octave fires a build too: D (peak %.3f)", d);
                CHECK (std::abs (stateValue ("riser_key") - 3.0f) < 0.5f, "D puts the risers in D (%.0f)", stateValue ("riser_key"));
                rest();
                const float c = key (36, 3.0);   // C1
                CHECK (c > 0.02f && std::abs (stateValue ("riser_key") - 1.0f) < 0.5f, "C plays in C (peak %.3f, key %.0f)", c, stateValue ("riser_key"));
                rest();

                applyState (*inst, {});
                rest();
                inst->setPlayHead (nullptr);
            }

            // every factory preset builds: loaded the way a saved set would bring it back, then GO
            {
                int good = 0, total = 0, drums = 0; juce::String bad;
                for (const auto& fp : elv8::factoryPresets())
                {
                    ++total;
                    for (auto& kv : fp.values) if ((kv.first == "kick_on" || kv.first == "snare_on") && kv.second > 0.5f) { ++drums; break; }
                    applyState (*inst, fp.values);
                    Head head; inst->setPlayHead (&head);
                    bool ok = true;
                    // 1 bar at 128 BPM is 1.875 s, so 16 bars is 30 s; play past the drop of the longest
                    const float pk = play (*inst, sr, 512, 34.0, true, &ok, 0.0, &head, [&] (int k, juce::MidiBuffer&)
                    { if (k == 5) pressGo (go); if (k == 12) releaseGo (go); });
                    inst->setPlayHead (nullptr);
                    if (ok && pk > 0.05f && pk <= kPeakLimit) ++good;
                    else bad << fp.name << " (" << juce::String (pk, 3) << ") ";
                    std::printf ("    %-20s peak %.3f\n", fp.name, pk);
                }
                CHECK (total >= 15 && good == total, "all %d factory presets build cleanly %s", total, bad.toRawUTF8());
                CHECK (drums >= 5, "%d factory presets use the drum roll", drums);
                applyState (*inst, {});
            }

            // a set saved with ELV8 0.4: its one ROLL PITCH knob opens as PITCH UP on the kick and the snare
            if (sr == 48000.0)
            {
                auto open04 = [&] (float rollPitch)
                {
                    applyState (*inst, {});
                    juce::MemoryBlock s0; inst->getStateInformation (s0);
                    auto ws = unwrap (s0);
                    if (ws.plugin == nullptr) return;
                    juce::Array<juce::XmlElement*> gone;
                    for (auto* e : ws.plugin->getChildIterator())
                        if (e->hasTagName ("PARAM"))
                        {
                            const auto id = e->getStringAttribute ("id");
                            if (id == "roll_pitch") e->setAttribute ("value", rollPitch);
                            if (id.contains ("_pitch") || id == "pitch_steps") if (id != "roll_pitch") gone.add (e);
                        }
                    for (auto* e : gone) ws.plugin->removeChildElement (e, true);
                    auto s1 = rewrap (ws);
                    inst->setStateInformation (s1.getData(), (int) s1.getSize());
                    pump (20);
                };
                auto byName = [&] (const juce::String& n) -> juce::AudioProcessorParameter*
                { for (auto* p : params) if (p->getName (64) == n) return p; return nullptr; };
                auto* kOn = byName ("Kick Pitch Up"); auto* sOn = byName ("Snare Pitch Up");
                auto* kAmt = byName ("Kick Pitch Semitones"); auto* steps = byName ("Pitch Steps");
                CHECK (kOn != nullptr && sOn != nullptr && kAmt != nullptr && steps != nullptr, "the PITCH UP controls are there for the host to automate");
                if (kOn != nullptr && sOn != nullptr && kAmt != nullptr && steps != nullptr)
                {
                    open04 (7.0f);
                    CHECK (kOn->getValue() > 0.5f && sOn->getValue() > 0.5f && kAmt->getCurrentValueAsText() == "7" && steps->getCurrentValueAsText() == "Free",
                           "a 0.4 set with ROLL PITCH 7 opens with PITCH UP +7 on both drums, gliding (%s, %s)",
                           kAmt->getCurrentValueAsText().toRawUTF8(), steps->getCurrentValueAsText().toRawUTF8());
                    open04 (0.0f);
                    CHECK (kOn->getValue() < 0.5f && sOn->getValue() < 0.5f, "a 0.4 set with no ROLL PITCH opens with PITCH UP off, as it played");
                    applyState (*inst, {});
                }
            }

            // state round trip (what a DAW saves in a set)
            for (auto* p : params)
                if (p->isAutomatable() && p != go)
                    p->setValueNotifyingHost ((p->isBoolean() || p->getNumSteps() == 2) ? 1.0f : 0.37f);
            pump (200);
            play (*inst, sr, 512, 0.05, false);
            juce::MemoryBlock state; inst->getStateInformation (state);
            inst->setStateInformation (state.getData(), (int) state.getSize());   // lets choices settle on their steps
            pump (200);
            std::vector<float> saved; for (auto* p : params) saved.push_back (p->getValue());
            for (auto* p : params) if (p->isAutomatable() && p != go) p->setValueNotifyingHost ((p->isBoolean() || p->getNumSteps() == 2) ? 0.0f : 0.9f);
            pump (200);
            inst->setStateInformation (state.getData(), (int) state.getSize());
            pump (200);
            float maxDiff = 0; int checked = 0;
            for (int i = 0; i < params.size(); ++i)
            {
                const float d = std::abs (params[i]->getValue() - saved[(size_t) i]);
                if (d > 1.0e-3f) std::printf ("    differs: %s (%g vs %g)\n", params[i]->getName (64).toRawUTF8(), params[i]->getValue(), saved[(size_t) i]);
                maxDiff = std::max (maxDiff, d);
                if (std::abs (saved[(size_t) i] - 0.9f) > 1.0e-3f) ++checked;
            }
            CHECK (maxDiff < 1.0e-3f && checked >= 30, "save and reload restores every parameter (max diff %g, %d checked, %zu bytes)", maxDiff, checked, state.getSize());

            // GO is a moment: a session saved mid-build opens with no build under way
            {
                pressGo (go);
                pump (20);
                juce::MemoryBlock s; inst->getStateInformation (s);
                auto ws = unwrap (s);
                bool goZero = false;
                if (ws.plugin != nullptr)
                    for (auto* e : ws.plugin->getChildIterator())
                        if (e->hasTagName ("PARAM") && e->getStringAttribute ("id") == "go") goZero = e->getDoubleAttribute ("value") < 0.5;
                CHECK (ws.plugin != nullptr && ws.plugin->hasTagName ("ELV8"), "ELV8's own state is readable XML inside the VST3 state");
                CHECK (goZero, "a session saved mid-build stores GO as off");
                releaseGo (go);
            }

            for (auto* p : params) p->setValueNotifyingHost (p->getDefaultValue());
            pump (100);

            // a set saved with ELV8 0.1: its START choices become where each bar comes in and stops
            {
                applyState (*inst, {});
                juce::MemoryBlock s0; inst->getStateInformation (s0);
                auto ws = unwrap (s0);
                if (ws.plugin != nullptr)
                {
                    // 0.1 had START and no IN, OUT or AFTER DROP
                    for (auto* e : ws.plugin->getChildIterator())
                        if (e->hasTagName ("PARAM"))
                        {
                            const auto id = e->getStringAttribute ("id");
                            if (id.endsWith ("_in") || id.endsWith ("_out") || id.endsWith ("_drop")) e->setAttribute ("id", "gone_" + id);
                        }
                    auto old = [&] (const char* id, float v)
                    { auto* e = ws.plugin->createNewChildElement ("PARAM"); e->setAttribute ("id", id); e->setAttribute ("value", v); };
                    old ("riser1_start", 2.0f); old ("sweep1_start", 4.0f); old ("snare_start", 1.0f);
                    auto s1 = rewrap (ws);
                    inst->setStateInformation (s1.getData(), (int) s1.getSize());
                    pump (50);
                }
                juce::MemoryBlock s2; inst->getStateInformation (s2);
                auto back = unwrap (s2);
                auto value = [&] (const char* id)
                {
                    if (back.plugin != nullptr)
                        for (auto* e : back.plugin->getChildIterator())
                            if (e->hasTagName ("PARAM") && e->getStringAttribute ("id") == id) return (float) e->getDoubleAttribute ("value");
                    return -1.0f;
                };
                CHECK (ws.plugin != nullptr && std::abs (value ("riser1_in") - 50.0f) < 0.5f && std::abs (value ("riser1_out") - 100.0f) < 0.5f
                           && value ("sweep1_drop") > 0.5f && std::abs (value ("snare_in") - 25.0f) < 0.5f,
                       "a set saved with ELV8 0.1 opens with its START choices as bars (riser 1 from %.0f%% to %.0f%%, sweep 1 after drop %.0f, snare from %.0f%%)",
                       value ("riser1_in"), value ("riser1_out"), value ("sweep1_drop"), value ("snare_in"));
                applyState (*inst, {});
            }

            // a set saved with ELV8 0.2 has no MANUAL roll settings: it opens in AUTO, the way it played;
            // a set saved with MANUAL keeps its blocks
            {
                auto valueIn = [] (const juce::MemoryBlock& st, const char* id)
                {
                    auto w = unwrap (st);
                    if (w.plugin != nullptr)
                        for (auto* e : w.plugin->getChildIterator())
                            if (e->hasTagName ("PARAM") && e->getStringAttribute ("id") == id) return (float) e->getDoubleAttribute ("value");
                    return -1.0f;
                };
                applyState (*inst, { { "roll_mode", 1.0f }, { "kick_at3", 60.0f }, { "snare_rate2", 3.0f }, { "kick_on", 1.0f } });
                juce::MemoryBlock manualSet; inst->getStateInformation (manualSet);
                inst->setStateInformation (manualSet.getData(), (int) manualSet.getSize());
                pump (20);
                juce::MemoryBlock again; inst->getStateInformation (again);
                CHECK (valueIn (again, "roll_mode") > 0.5f && std::abs (valueIn (again, "kick_at3") - 60.0f) < 0.5f && std::abs (valueIn (again, "snare_rate2") - 3.0f) < 0.5f,
                       "a set saved with MANUAL opens with MANUAL and its blocks (kick line 3 at %.0f%%, snare block 2 rate %.0f)",
                       valueIn (again, "kick_at3"), valueIn (again, "snare_rate2"));

                auto ws = unwrap (manualSet);
                if (ws.plugin != nullptr)
                {
                    for (auto* e : ws.plugin->getChildIterator())
                        if (e->hasTagName ("PARAM"))
                            if (auto* d = elv8::findDef (e->getStringAttribute ("id").toStdString()); d != nullptr && d->version >= 3)
                                e->setAttribute ("id", "gone_" + e->getStringAttribute ("id"));
                    auto s1 = rewrap (ws);
                    inst->setStateInformation (s1.getData(), (int) s1.getSize());
                    pump (20);
                }
                juce::MemoryBlock s2; inst->getStateInformation (s2);
                CHECK (ws.plugin != nullptr && valueIn (s2, "roll_mode") == 0.0f && std::abs (valueIn (s2, "kick_at3") - 75.0f) < 0.5f && valueIn (s2, "kick_on") > 0.5f,
                       "a set saved with ELV8 0.2 opens with its roll in AUTO, as it played (mode %.0f)", valueIn (s2, "roll_mode"));
                applyState (*inst, {});
            }

            // your own kick goes inside the set, so it opens with it, and it's what plays in the roll
            {
                Head head; inst->setPlayHead (&head);
                const std::vector<std::pair<std::string, float>> kickOnly {
                    { "length", 0.0f }, { "riser1_type", 0.0f }, { "riser2_type", 0.0f }, { "riser3_type", 0.0f },
                    { "sweep1_type", 0.0f }, { "sweep2_type", 0.0f }, { "sweep3_type", 0.0f }, { "impact", 0.0f }, { "tail", 0.0f },
                    { "kick_on", 1.0f }, { "kick_sound", 4.0f }, { "kick_level", 100.0f }, { "snare_on", 0.0f } };
                auto build = [&]
                {
                    bool ok = true;
                    const float pk = play (*inst, sr, 512, 4.5, false, &ok, 0.0, &head, [&] (int k, juce::MidiBuffer&)
                    { if (k == 5) pressGo (go); if (k == 12) releaseGo (go); });
                    return ok ? pk : -1.0f;
                };
                applyState (*inst, kickOnly);
                const float builtIn = build();   // SAMPLE with nothing loaded falls back to the built-in kick

                juce::MemoryBlock s0; inst->getStateInformation (s0);
                auto ws = unwrap (s0);
                juce::String flacText;
                {
                    // a very quiet "kick", so it's easy to tell from the built-in one
                    juce::AudioBuffer<float> kick (1, 22050);
                    for (int i = 0; i < kick.getNumSamples(); ++i) kick.setSample (0, i, 0.004f * std::sin ((float) i * 0.0114f));
                    juce::MemoryBlock mb;
                    juce::FlacAudioFormat flac;
                    std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (new juce::MemoryOutputStream (mb, false), 44100.0, 1, 24, {}, 0));
                    if (w != nullptr) { w->writeFromAudioSampleBuffer (kick, 0, kick.getNumSamples()); w.reset(); }
                    flacText = mb.toBase64Encoding();
                }
                if (ws.plugin != nullptr)
                {
                    auto* samples = ws.plugin->createNewChildElement ("SAMPLES");
                    auto* e = samples->createNewChildElement ("SAMPLE");
                    e->setAttribute ("slot", "kick"); e->setAttribute ("name", "MyKick.wav"); e->setAttribute ("rate", 44100.0);
                    e->setAttribute ("flac", flacText);
                    auto s1 = rewrap (ws);
                    inst->setStateInformation (s1.getData(), (int) s1.getSize());
                    pump (50);
                }
                const float own = build();
                juce::MemoryBlock s2; inst->getStateInformation (s2);
                auto back = unwrap (s2);
                bool kept = false;
                if (back.plugin != nullptr)
                    if (auto* smp = back.plugin->getChildByName ("SAMPLES"))
                        for (auto* e : smp->getChildIterator())
                            kept = kept || (e->getStringAttribute ("slot") == "kick" && e->getStringAttribute ("name") == "MyKick.wav"
                                            && e->getStringAttribute ("flac").length() > 100);
                CHECK (builtIn > 0.05f && own >= 0.0f && own < 0.02f, "a set with your own kick plays your kick, not the built-in one (peak %.4f vs %.3f)", own, builtIn);
                CHECK (kept, "saving the set again keeps your kick inside it (%d bytes)", (int) s2.getSize());
                applyState (*inst, {});
                // a set without a sample clears it again
                juce::MemoryBlock s3; inst->getStateInformation (s3);
                auto cleared = unwrap (s3);
                CHECK (cleared.plugin != nullptr && cleared.plugin->getChildByName ("SAMPLES") == nullptr, "opening a set without a sample leaves the built-in drums");
                inst->setPlayHead (nullptr);
            }

            // RISERS ON and SWEEPS ON off: a build with only risers and sweeps is silent
            {
                Head head; inst->setPlayHead (&head);
                applyState (*inst, { { "length", 0.0f }, { "risers_on", 0.0f }, { "sweeps_on", 0.0f }, { "impact", 0.0f }, { "tail", 0.0f } });
                bool ok = true;
                const float pk = play (*inst, sr, 512, 4.5, false, &ok, 0.0, &head, [&] (int k, juce::MidiBuffer&)
                { if (k == 5) pressGo (go); if (k == 12) releaseGo (go); });
                CHECK (ok && pk < 1.0e-4f, "with RISERS and SWEEPS off, the build makes no sound of its own (peak %g)", pk);
                applyState (*inst, {});
                inst->setPlayHead (nullptr);
            }

            // editor opens, resizes and closes while audio runs
            std::unique_ptr<juce::AudioProcessorEditor> ed (inst->createEditorIfNeeded());
            CHECK (ed != nullptr && std::abs (ed->getWidth() - 900) <= 2 && std::abs (ed->getHeight() - 943) <= 2, "editor opens at 900 x 943 (%d x %d)",
                   ed ? ed->getWidth() : 0, ed ? ed->getHeight() : 0);
            if (ed)
            {
                Head head; inst->setPlayHead (&head);
                play (*inst, sr, 512, 3.0, true, nullptr, 0.0, &head, [&] (int k, juce::MidiBuffer&)
                { if (k == 3) pressGo (go); if (k == 8) releaseGo (go); if (k % 4 == 0) pump (10); });
                ed->setSize (700, 734); pump (200);
                CHECK (std::abs (ed->getHeight() - 734) <= 3, "editor scales down and keeps its shape (%d x %d)", ed->getWidth(), ed->getHeight());
                ed->setSize (1500, 1572); pump (200);
                inst->setPlayHead (nullptr);
                ed.reset();
            }
            inst->releaseResources();
        }
        inst.reset();
        pump (50);
    }
    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
