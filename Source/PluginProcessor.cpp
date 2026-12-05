#include "PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginEditor.h"
#include "Presets.h"

using namespace elv8;

namespace
{
juce::String formatValue (const ParamDef& d, float v)
{
    if (d.unit == "%")  return juce::String (juce::roundToInt (v)) + "%";
    if (d.unit == "dB") return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB";
    if (d.unit == "st") return (v > 0.05f ? "+" : "") + juce::String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1) + " st";
    return juce::String (v, 2);
}

/** A press, not a setting: undo, presets and snapshots leave it alone. */
bool isAction (const std::string& id) { return id == "go"; }
/** Parameters that belong to the session rather than to a sound. */
bool isSession (const std::string& id)
{
    return id == "in_gain" || id == "out_gain" || id == "trigger" || id == "trig_note" || id == "sc_thresh" || id == "on_bar"
        || id == "riser_key";   // your song's key stays put when you change presets
}
/** How long a GO press holds the GO parameter down, so the audio thread always sees it. */
constexpr double kGoHoldMs = 80.0;
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout Elv8AudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& d : paramDefs())
    {
        const juce::ParameterID id { d.id, d.version };
        switch (d.kind)
        {
            case ParamDef::Float:
            {
                juce::NormalisableRange<float> range (d.min, d.max);
                if (d.centre > 0.0f) range.setSkewForCentre (d.centre);
                auto def = d;
                layout.add (std::make_unique<juce::AudioParameterFloat> (id, d.name, range, d.def,
                    juce::AudioParameterFloatAttributes()
                        .withLabel (d.unit)
                        .withStringFromValueFunction ([def] (float v, int) { return formatValue (def, v); })));
                break;
            }
            case ParamDef::Bool:
                layout.add (std::make_unique<juce::AudioParameterBool> (id, d.name, d.def > 0.5f));
                break;
            case ParamDef::Choice:
            {
                juce::StringArray items;
                for (auto& c : d.choices) items.add (c);
                layout.add (std::make_unique<juce::AudioParameterChoice> (id, d.name, items, (int) d.def));
                break;
            }
            case ParamDef::Int:
                layout.add (std::make_unique<juce::AudioParameterInt> (id, d.name, (int) d.min, (int) d.max, (int) d.def));
                break;
        }
    }
    return layout;
}

Elv8AudioProcessor::Elv8AudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "ELV8", createLayout())
{
    for (auto& c : ccToParam) c.store (-1);
    for (const auto& d : paramDefs())
    {
        paramMap[d.id] = apvts.getRawParameterValue (d.id);
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (d.id));
        params.add (param);
        param->addListener (this);
    }
    refreshUserPresets();
    startTimerHz (30);
}

Elv8AudioProcessor::~Elv8AudioProcessor()
{
    stopTimer();
    for (auto* param : params) param->removeListener (this);
}

bool Elv8AudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    const bool inOk = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    if (! (outOk && inOk && in.size() <= out.size())) return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! (sc.isDisabled() || sc == juce::AudioChannelSet::mono() || sc == juce::AudioChannelSet::stereo())) return false;
    }
    return true;
}

void Elv8AudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, std::max (32, samplesPerBlock));
    monoSidechain.setSize (2, std::max (32, samplesPerBlock));
}

EngineParams Elv8AudioProcessor::readParams() const
{
    auto v = [this] (const std::string& id) { return p (id)->load(); };
    auto b = [&v] (const std::string& id) { return v (id) > 0.5f; };
    auto i = [&v] (const std::string& id) { return (int) std::lround (v (id)); };
    EngineParams e;
    e.lengthIndex = i ("length");
    e.riserLevel = v ("riser_level") * 0.01f; e.sweepLevel = v ("sweep_level") * 0.01f;
    e.filter = v ("filter") * 0.01f; e.wash = v ("wash") * 0.01f; e.pitchSt = v ("pitch");
    e.lfoDepth = v ("lfo_depth") * 0.01f; e.mix = v ("mix") * 0.01f;
    e.go = b ("go"); e.mode = i ("mode"); e.loop = b ("loop"); e.curve = i ("curve");
    e.trigger = i ("trigger"); e.scThreshDb = v ("sc_thresh"); e.onBar = b ("on_bar");
    for (int k = 0; k < kNumLayers; ++k)
    {
        const auto kk = (size_t) k;
        e.riserType[kk] = i (riserType (k)); e.riserLvl[kk] = v (riserLevel (k)) * 0.01f;
        e.riserIn[kk] = v (riserIn (k)) * 0.01f; e.riserOut[kk] = v (riserOut (k)) * 0.01f;
        e.sweepType[kk] = i (sweepType (k)); e.sweepLvl[kk] = v (sweepLevel (k)) * 0.01f;
        e.sweepIn[kk] = v (sweepIn (k)) * 0.01f; e.sweepOut[kk] = v (sweepOut (k)) * 0.01f; e.sweepDrop[kk] = b (sweepDrop (k));
    }
    e.impact = i ("impact"); e.impactLevel = v ("impact_level") * 0.01f; e.tail = i ("tail");
    auto drum = [&] (const std::string& n)
    {
        EngineParams::Drum d;
        d.on = b (n + "_on"); d.sound = i (n + "_sound"); d.level = v (n + "_level") * 0.01f; d.tone = v (n + "_tone") * 0.01f;
        d.in = v (n + "_in") * 0.01f; d.out = v (n + "_out") * 0.01f; d.rate = i (n + "_rate");
        const int k = n == "kick" ? 0 : 1;
        for (int bl = 0; bl < kNumRollBlocks; ++bl)
        {
            d.blockRate[(size_t) bl] = i (rollBlockRate (k, bl));
            d.blockAt[(size_t) bl] = bl == 0 ? 0.0f : v (rollBlockAt (k, bl)) * 0.01f;
        }
        return d;
    };
    e.kick = drum ("kick"); e.snare = drum ("snare");
    e.rollCurve = i ("roll_curve"); e.rollMode = i ("roll_mode"); e.rollPitchSt = v ("roll_pitch"); e.rollFilter = v ("roll_filter") * 0.01f;
    e.filterType = i ("filter_type"); e.washType = i ("wash_type"); e.tails = b ("tails");
    e.lfoRate = i ("lfo_rate"); e.lfoShape = i ("lfo_shape"); e.lfoGrows = b ("lfo_grows");
    e.inGainDb = v ("in_gain"); e.outGainDb = v ("out_gain");
    e.risersOn = b ("risers_on"); e.sweepsOn = b ("sweeps_on");
    e.riserKey = i ("riser_key") - 1;
    return e;
}

void Elv8AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int ins = getMainBusNumInputChannels(), outs = getMainBusNumOutputChannels();

    // the sidechain, if the host sends one: copied out before the main bus is touched
    const juce::AudioBuffer<float>* sc = nullptr;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled() && getBus (true, 1)->getNumberOfChannels() > 0)
    {
        auto side = getBusBuffer (buffer, true, 1);
        if (side.getNumChannels() > 0 && monoSidechain.getNumSamples() >= n)
        {
            monoSidechain.copyFrom (0, 0, side, 0, 0, n);
            monoSidechain.copyFrom (1, 0, side, side.getNumChannels() > 1 ? 1 : 0, 0, n);
            sidechainView = juce::AudioBuffer<float> (monoSidechain.getArrayOfWritePointers(), 2, n);
            sc = &sidechainView;
        }
    }

    auto main = getBusBuffer (buffer, false, 0);
    if (ins == 1 && outs > 1) main.copyFrom (1, 0, main, 0, 0, n);
    for (int c = std::max (ins, ins == 1 && outs > 1 ? 2 : ins); c < outs; ++c) main.clear (c, 0, n);

    // MIDI: the GO key, and controller knobs moving learned controls
    Triggers trig;
    const int goNote = (int) std::lround (p ("trig_note")->load());
    const bool noteMode = std::lround (p ("trigger")->load()) == 1;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())
        {
            if (learningKey.load()) { learnedKey = m.getNoteNumber(); learningKey = false; keyHits.fetch_add (1); continue; }
            if (noteMode && m.getNoteNumber() == goNote) { trig.add (juce::jlimit (0, std::max (0, n - 1), meta.samplePosition)); keyHits.fetch_add (1); }
        }
        else if (m.isController())
        {
            const int cc = m.getControllerNumber();
            if (learning.load() && learnTarget.load() >= 0) { learnedCc = cc; continue; }
            const int target = ccToParam[(size_t) juce::jlimit (0, 127, cc)].load();
            if (target >= 0)
            {
                const auto scope = ccFifo.write (1);
                if (scope.blockSize1 > 0) ccQueue[(size_t) scope.startIndex1] = { target, (float) m.getControllerValue() / 127.0f };
                else if (scope.blockSize2 > 0) ccQueue[(size_t) scope.startIndex2] = { target, (float) m.getControllerValue() / 127.0f };
            }
        }
    }
    midi.clear();

    Transport t;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            t.hasHost = wrapperType != wrapperType_Standalone;
            t.playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) t.bpm = *bpm;
            if (auto q = pos->getPpqPosition()) t.ppq = *q; else t.playing = false;
            if (auto sig = pos->getTimeSignature()) { t.numerator = std::max (1, sig->numerator); t.denominator = std::max (1, sig->denominator); }
        }
    // your own kick and snare: read once per block, then the block says which ones it saw
    const int gen = sampleGen.load (std::memory_order_acquire);
    engine.setSamples (activeSample[0].load (std::memory_order_acquire), activeSample[1].load (std::memory_order_acquire));
    engine.process (main, sc, readParams(), t, trig);
    engine.setSamples (nullptr, nullptr);
    sampleSeen.store (gen, std::memory_order_release);
}

//==============================================================================
// Your own kick and snare
juce::String Elv8AudioProcessor::loadDrumSample (int which, const juce::File& file)
{
    which = juce::jlimit (0, 1, which);
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr) return "ELV8 can't read " + file.getFileName() + ". Try a WAV, AIFF or FLAC file.";
    if (reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0) return file.getFileName() + " has no audio in it.";
    auto smp = juce::ReferenceCountedObjectPtr<DrumSample> (new DrumSample());
    const int maxLen = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (DrumSample::kMaxSeconds * reader->sampleRate));
    const int ch = (int) std::min<unsigned int> (2u, reader->numChannels);
    smp->audio.setSize (ch, maxLen);
    reader->read (&smp->audio, 0, maxLen, 0, true, ch > 1);
    smp->rate = reader->sampleRate;
    smp->name = file.getFileNameWithoutExtension();
    smp->path = file.getFullPathName();
    finishSample (*smp, reader->lengthInSamples > maxLen);
    installSample (which, smp);

    // load it and you want to hear it: SAMPLE on, and the drum on
    const std::string n = which == 0 ? "kick" : "snare";
    const auto before = captureValues();
    applyingBulk = true;
    setParamPlain (n + "_sound", 4.0f);
    setParamPlain (n + "_on", 1.0f);
    applyingBulk = false;
    pushUndo (before);
    return {};
}

void Elv8AudioProcessor::finishSample (DrumSample& smp, bool trimmed)
{
    // a sample that was cut short at the time limit gets a 20 ms fade, so it never ends on a click
    if (trimmed)
    {
        const int n = smp.audio.getNumSamples();
        const int fade = std::min (n, (int) (0.02 * smp.rate));
        for (int c = 0; c < smp.audio.getNumChannels(); ++c) smp.audio.applyGainRamp (c, n - fade, fade, 1.0f, 0.0f);
    }
}

void Elv8AudioProcessor::installSample (int which, juce::ReferenceCountedObjectPtr<DrumSample> smp)
{
    const juce::ScopedLock sl (sampleLock);
    // keep the old one alive until the audio thread has finished a block without it
    if (ownedSample[(size_t) which] != nullptr) retired.push_back ({ ownedSample[(size_t) which], sampleGen.load() + 1 });
    ownedSample[(size_t) which] = smp;
    activeSample[(size_t) which].store (smp.get(), std::memory_order_release);
    sampleGen.fetch_add (1, std::memory_order_acq_rel);
    pruneRetired();
}

void Elv8AudioProcessor::pruneRetired()
{
    const int seen = sampleSeen.load (std::memory_order_acquire);
    retired.erase (std::remove_if (retired.begin(), retired.end(), [seen] (const Retired& r) { return seen >= r.gen; }), retired.end());
}

void Elv8AudioProcessor::clearDrumSample (int which)
{
    which = juce::jlimit (0, 1, which);
    installSample (which, nullptr);
    const std::string n = which == 0 ? "kick" : "snare";
    if (std::lround (p (n + "_sound")->load()) >= 4) setParamPlain (n + "_sound", 0.0f);
}

juce::String Elv8AudioProcessor::getSampleName (int which) const
{
    const juce::ScopedLock sl (sampleLock);
    const auto& s = ownedSample[(size_t) juce::jlimit (0, 1, which)];
    return s != nullptr ? s->name : juce::String();
}

void Elv8AudioProcessor::releaseResources()
{
    const juce::ScopedLock sl (sampleLock);
    sampleSeen.store (sampleGen.load());   // the audio thread has stopped, so nothing old is in use
    pruneRetired();
}

//==============================================================================
void Elv8AudioProcessor::setParamPlain (const juce::String& id, float plain)
{
    if (auto* param = apvts.getParameter (id))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
        param->endChangeGesture();
    }
}

void Elv8AudioProcessor::pressGo()
{
    if (p ("go")->load() > 0.5f) setParamPlain ("go", 0.0f);   // let go of a held GO first, so this press counts
    setParamPlain ("go", 1.0f);
    goPressedAt = juce::Time::getMillisecondCounterHiRes();
}

void Elv8AudioProcessor::timerCallback()
{
    // let go of replaced samples once the audio thread is done with them
    {
        const juce::ScopedTryLock sl (sampleLock);
        if (sl.isLocked() && ! retired.empty()) pruneRetired();
    }

    // a GO press lets go after a moment, ready for the next one
    if (goPressedAt > 0.0 && juce::Time::getMillisecondCounterHiRes() - goPressedAt > kGoHoldMs)
    {
        goPressedAt = 0.0;
        if (p ("go")->load() > 0.5f) setParamPlain ("go", 0.0f);
    }

    // a learned key becomes the GO key, and switches the trigger to MIDI NOTE
    if (const int key = learnedKey.exchange (-1); key >= 0)
    {
        setParamPlain ("trig_note", (float) key);
        setParamPlain ("trigger", 1.0f);
    }

    // a knob turned while a control waits for one: tie them together
    if (const int cc = learnedCc.exchange (-1); cc >= 0)
    {
        const int target = learnTarget.exchange (-1);
        if (target >= 0)
        {
            for (auto& c : ccToParam) if (c.load() == target) c.store (-1);   // one knob per control
            ccToParam[(size_t) cc].store (target);
            saveMidiMap();
        }
    }

    // knob moves from the audio thread
    const auto scope = ccFifo.read (ccFifo.getNumReady());
    auto apply = [this] (int start, int size)
    {
        for (int k = start; k < start + size; ++k)
        {
            const auto mv = ccQueue[(size_t) k];
            if (mv.param < 0 || mv.param >= params.size()) continue;
            auto* param = params[mv.param];
            if (paramDefs()[(size_t) mv.param].id == "go")
            {
                // a pad or button on CC: press on the way down past halfway
                const bool down = mv.value >= 0.5f;
                if (down && ! ccGoDown) pressGo();
                ccGoDown = down;
                continue;
            }
            param->setValueNotifyingHost (mv.value);
        }
    };
    apply (scope.startIndex1, scope.blockSize1);
    apply (scope.startIndex2, scope.blockSize2);
}

//==============================================================================
// MIDI learn
void Elv8AudioProcessor::setLearning (bool on)
{
    learning = on;
    if (! on) learnTarget = -1;
}

void Elv8AudioProcessor::learnFor (const juce::String& paramId)
{
    const auto& defs = paramDefs();
    for (int i = 0; i < (int) defs.size(); ++i)
        if (paramId == juce::String (defs[(size_t) i].id)) { learning = true; learnTarget = i; return; }
}

void Elv8AudioProcessor::forget (const juce::String& paramId)
{
    const auto& defs = paramDefs();
    for (int i = 0; i < (int) defs.size(); ++i)
        if (paramId == juce::String (defs[(size_t) i].id))
            for (auto& c : ccToParam) if (c.load() == i) c.store (-1);
    saveMidiMap();
}

void Elv8AudioProcessor::clearMidiMap()
{
    for (auto& c : ccToParam) c.store (-1);
    saveMidiMap();
}

int Elv8AudioProcessor::ccFor (const juce::String& paramId) const
{
    const auto& defs = paramDefs();
    for (int cc = 0; cc < 128; ++cc)
    {
        const int t = ccToParam[(size_t) cc].load();
        if (t >= 0 && t < (int) defs.size() && paramId == juce::String (defs[(size_t) t].id)) return cc;
    }
    return -1;
}

void Elv8AudioProcessor::saveMidiMap()
{
    auto map = apvts.state.getChildWithName ("MIDIMAP");
    if (map.isValid()) apvts.state.removeChild (map, nullptr);
    juce::ValueTree m ("MIDIMAP");
    const auto& defs = paramDefs();
    for (int cc = 0; cc < 128; ++cc)
    {
        const int t = ccToParam[(size_t) cc].load();
        if (t < 0 || t >= (int) defs.size()) continue;
        juce::ValueTree e ("CC");
        e.setProperty ("cc", cc, nullptr);
        e.setProperty ("param", juce::String (defs[(size_t) t].id), nullptr);
        m.appendChild (e, nullptr);
    }
    apvts.state.appendChild (m, nullptr);
}

void Elv8AudioProcessor::loadMidiMap()
{
    for (auto& c : ccToParam) c.store (-1);
    const auto m = apvts.state.getChildWithName ("MIDIMAP");
    const auto& defs = paramDefs();
    for (auto e : m)
    {
        const int cc = (int) e.getProperty ("cc", -1);
        const auto id = e.getProperty ("param").toString();
        if (cc < 0 || cc > 127) continue;
        for (int i = 0; i < (int) defs.size(); ++i)
            if (id == juce::String (defs[(size_t) i].id)) ccToParam[(size_t) cc].store (i);
    }
}

//==============================================================================
// Undo and redo keep whole settings, so one step puts back a knob move, a preset, RANDOMISE or a snapshot.
Elv8AudioProcessor::Values Elv8AudioProcessor::captureValues() const
{
    Values v;
    v.reserve (paramDefs().size());
    for (const auto& d : paramDefs()) v.push_back (p (d.id)->load());
    return v;
}

void Elv8AudioProcessor::applyValues (const Values& v, bool keepSession)
{
    const auto& defs = paramDefs();
    if (v.size() != defs.size()) return;
    applyingBulk = true;
    for (size_t i = 0; i < defs.size(); ++i)
    {
        const auto& d = defs[i];
        if (isAction (d.id) || (keepSession && isSession (d.id))) continue;
        if (std::abs (p (d.id)->load() - v[i]) > 1.0e-6f) setParamPlain (d.id, v[i]);
    }
    applyingBulk = false;
}

void Elv8AudioProcessor::applyPresetValues (const Pairs& given)
{
    // presets saved by ELV8 0.1 (and the factory list) give START choices: turn them into IN and OUT
    Pairs values = given;
    translateLegacyStarts ([&values] (const std::string& id, float& out)
                           {
                               for (const auto& [k, val] : values) if (k == id) { out = val; return true; }
                               return false;
                           },
                           [&values] (const std::string& id, float val) { values.emplace_back (id, val); });
    Values v;
    for (const auto& d : paramDefs())
    {
        float x = d.def;
        for (const auto& [id, val] : values) if (id == d.id) x = val;
        v.push_back (x);
    }
    applyValues (v, true);
}

void Elv8AudioProcessor::pushUndo (Values before, juce::String beforeName)
{
    if (before == captureValues()) return;
    undoStack.push_back ({ std::move (before), beforeName.isNotEmpty() ? beforeName : getPresetName() });
    if (undoStack.size() > 64) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void Elv8AudioProcessor::parameterGestureChanged (int index, bool starting)
{
    if (applyingBulk || ! juce::MessageManager::existsAndIsCurrentThread()) return;
    const auto& defs = paramDefs();
    if (index < 0 || index >= (int) defs.size()) return;
    // in MIDI learn, touching a control picks it as the one the next knob will move
    if (starting && learning.load()) learnTarget = index;
    if (isAction (defs[(size_t) index].id)) return;
    if (starting)
    {
        if (gestureDepth++ == 0) gestureStart = captureValues();
    }
    else if (gestureDepth > 0 && --gestureDepth == 0)
        pushUndo (std::move (gestureStart));
}

void Elv8AudioProcessor::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back ({ captureValues(), getPresetName() });
    auto e = std::move (undoStack.back());
    undoStack.pop_back();
    applyValues (e.values, false);
    apvts.state.setProperty ("presetName", e.name, nullptr);
}

void Elv8AudioProcessor::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back ({ captureValues(), getPresetName() });
    auto e = std::move (redoStack.back());
    redoStack.pop_back();
    applyValues (e.values, false);
    apvts.state.setProperty ("presetName", e.name, nullptr);
}

//==============================================================================
juce::File Elv8AudioProcessor::presetFolder()
{
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Presets/McEastlandAudio/ELV8");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("McEastlandAudio/ELV8/Presets");
   #endif
}

void Elv8AudioProcessor::refreshUserPresets()
{
    presets.clear();
    const auto& f = factoryPresets();
    for (int i = 0; i < (int) f.size(); ++i)
        presets.push_back ({ f[(size_t) i].name, f[(size_t) i].category, f[(size_t) i].tag, i, {} });
    auto files = presetFolder().findChildFiles (juce::File::findFiles, false, "*.elv8preset");
    files.sort();
    for (const auto& file : files)
        if (auto xml = juce::XmlDocument::parse (file))
            presets.push_back ({ xml->getStringAttribute ("name", file.getFileNameWithoutExtension()), "YOURS",
                                 xml->getStringAttribute ("tag", "YOUR PRESET"), -1, file });
}

int Elv8AudioProcessor::getPresetIndex() const
{
    const auto name = getPresetName();
    for (int i = 0; i < (int) presets.size(); ++i) if (presets[(size_t) i].name == name) return i;
    return -1;
}

juce::String Elv8AudioProcessor::getPresetTag() const
{
    const int i = getPresetIndex();
    if (i >= 0) return presets[(size_t) i].tag;
    return getPresetName().startsWith ("RANDOM") ? "ROLLED THE DICE" : "EDITED";
}

void Elv8AudioProcessor::loadPreset (int index)
{
    if (index < 0 || index >= (int) presets.size()) return;
    const auto& pr = presets[(size_t) index];
    const auto before = captureValues();
    const auto beforeName = getPresetName();
    if (pr.factoryIndex >= 0)
        applyPresetValues (factoryPresets()[(size_t) pr.factoryIndex].values);
    else if (auto xml = juce::XmlDocument::parse (pr.file))
    {
        Pairs vals;
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
            vals.emplace_back (e->getStringAttribute ("id").toStdString(), (float) e->getDoubleAttribute ("value"));
        applyPresetValues (vals);
    }
    apvts.state.setProperty ("presetName", pr.name, nullptr);
    pushUndo (before, beforeName);
}

void Elv8AudioProcessor::stepPreset (int delta)
{
    if (presets.empty()) return;
    const int n = (int) presets.size();
    int i = getPresetIndex();
    i = i < 0 ? (delta > 0 ? 0 : n - 1) : ((i + delta) % n + n) % n;
    loadPreset (i);
}

juce::String Elv8AudioProcessor::saveUserPreset (const juce::String& rawName)
{
    const auto name = rawName.trim();
    if (name.isEmpty()) return "Give the preset a name first.";
    const auto folder = presetFolder();
    if (! folder.createDirectory()) return "Couldn't create the preset folder " + folder.getFullPathName();
    juce::XmlElement xml ("Elv8Preset");
    xml.setAttribute ("name", name);
    xml.setAttribute ("tag", p ("mode")->load() > 0.5f ? "YOUR FALL" : "YOUR BUILD");
    xml.setAttribute ("version", JucePlugin_VersionString);
    for (const auto& d : paramDefs())
    {
        if (isAction (d.id) || isSession (d.id)) continue;
        auto* e = xml.createNewChildElement ("PARAM");
        e->setAttribute ("id", juce::String (d.id));
        e->setAttribute ("value", (double) p (d.id)->load());
    }
    const auto file = folder.getChildFile (juce::File::createLegalFileName (name) + ".elv8preset");
    if (! xml.writeTo (file)) return "Couldn't write " + file.getFullPathName();
    refreshUserPresets();
    apvts.state.setProperty ("presetName", name, nullptr);
    return {};
}

//==============================================================================
// RANDOMISE: a fresh build that still sounds like a build. Locked parts stay as they are.
void Elv8AudioProcessor::randomise()
{
    const auto before = captureValues();
    const auto beforeName = getPresetName();
    auto& r = random;
    auto uni = [&r] (float lo, float hi) { return lo + (hi - lo) * r.nextFloat(); };
    auto pick = [&r] (int n) { return (float) r.nextInt (n); };
    std::vector<std::pair<std::string, float>> v;

    if (! isLocked (0)) { v.push_back ({ "length", (float) (1 + r.nextInt (3)) }); v.push_back ({ "curve", pick (3) }); }
    if (! isLocked (1))
    {
        v.push_back ({ "riser_level", uni (55, 85) });
        const int layers = 1 + r.nextInt (3);
        for (int i = 0; i < kNumLayers; ++i)
        {
            v.push_back ({ riserType (i), i < layers ? (float) (1 + r.nextInt (kNumRiserSounds)) : 0.0f });
            v.push_back ({ riserLevel (i), uni (45, 85) });
            v.push_back ({ riserIn (i), i == 0 ? 0.0f : 25.0f * pick (3) });
            v.push_back ({ riserOut (i), 100.0f });
        }
    }
    if (! isLocked (2))
    {
        v.push_back ({ "sweep_level", uni (45, 75) });
        const int layers = 1 + r.nextInt (2);
        for (int i = 0; i < kNumLayers; ++i)
        {
            v.push_back ({ sweepType (i), i < layers ? (float) (1 + r.nextInt (kNumSweepSounds)) : 0.0f });
            v.push_back ({ sweepLevel (i), uni (40, 75) });
            const bool afterDrop = i > 0 && r.nextBool();
            v.push_back ({ sweepDrop (i), afterDrop ? 1.0f : 0.0f });
            v.push_back ({ sweepIn (i), i == 0 || afterDrop ? 0.0f : 25.0f * pick (3) });
            v.push_back ({ sweepOut (i), 100.0f });
        }
        v.push_back ({ "impact", (float) (1 + r.nextInt (4)) });
        v.push_back ({ "tail", (float) (1 + r.nextInt (4)) });
    }
    if (! isLocked (3))
    {
        v.push_back ({ "filter", uni (20, 85) }); v.push_back ({ "wash", uni (0, 55) }); v.push_back ({ "pitch", r.nextFloat() < 0.4f ? (float) r.nextInt (8) : 0.0f });
        v.push_back ({ "filter_type", r.nextFloat() < 0.6f ? 0.0f : pick (3) }); v.push_back ({ "wash_type", pick (4) });
    }
    if (! isLocked (4))
    {
        v.push_back ({ "lfo_depth", r.nextFloat() < 0.5f ? 0.0f : uni (15, 60) }); v.push_back ({ "lfo_rate", pick (4) });
        v.push_back ({ "lfo_shape", pick (3) }); v.push_back ({ "lfo_grows", r.nextFloat() < 0.75f ? 1.0f : 0.0f });
    }
    if (! isLocked (5))
    {
        // a loaded sample stays the sound of its drum; RANDOMISE only picks among the built-in ones otherwise
        const bool kickSample = std::lround (p ("kick_sound")->load()) >= 4, snareSample = std::lround (p ("snare_sound")->load()) >= 4;
        v.push_back ({ "kick_on", r.nextFloat() < 0.5f ? 1.0f : 0.0f }); v.push_back ({ "kick_sound", kickSample ? 4.0f : pick (4) });
        v.push_back ({ "kick_level", uni (60, 85) }); v.push_back ({ "kick_tone", uni (25, 75) });
        v.push_back ({ "kick_in", 25.0f * pick (3) }); v.push_back ({ "kick_out", 100.0f }); v.push_back ({ "kick_rate", pick (4) });
        v.push_back ({ "snare_on", r.nextFloat() < 0.6f ? 1.0f : 0.0f }); v.push_back ({ "snare_sound", snareSample ? 4.0f : pick (4) });
        v.push_back ({ "snare_level", uni (55, 80) }); v.push_back ({ "snare_tone", uni (25, 75) });
        v.push_back ({ "snare_in", 25.0f * pick (3) }); v.push_back ({ "snare_out", 100.0f }); v.push_back ({ "snare_rate", pick (4) });
        v.push_back ({ "roll_curve", pick (2) }); v.push_back ({ "roll_pitch", r.nextFloat() < 0.5f ? (float) r.nextInt (13) : 0.0f });
        v.push_back ({ "roll_filter", uni (0, 70) });
        // AUTO or MANUAL stays as you set it; MANUAL's blocks get a fresh pattern that still speeds up into the drop
        for (int k = 0; k < 2; ++k)
        {
            int rate = r.nextInt (2);
            float at = 0.0f;
            for (int bl = 0; bl < kNumRollBlocks; ++bl)
            {
                if (bl > 0)
                {
                    rate = std::min (3, rate + (r.nextFloat() < 0.75f ? 1 : 0));
                    at = std::min (100.0f, at + 12.5f * (float) (1 + r.nextInt (bl == 1 ? 4 : 2)));
                    v.push_back ({ rollBlockAt (k, bl), at });
                }
                v.push_back ({ rollBlockRate (k, bl), (float) rate });
            }
        }
    }

    applyingBulk = true;
    for (const auto& [id, val] : v)
        if (std::abs (p (id)->load() - val) > 1.0e-6f) setParamPlain (id, val);
    applyingBulk = false;
    apvts.state.setProperty ("presetName", "RANDOM", nullptr);
    pushUndo (before, beforeName);
}

//==============================================================================
// Snapshots: four complete settings you can flip between. The active one follows your edits.
juce::ValueTree Elv8AudioProcessor::snapshotTree (int i, bool create)
{
    auto snaps = apvts.state.getChildWithName ("SNAPSHOTS");
    if (! snaps.isValid())
    {
        if (! create) return {};
        snaps = juce::ValueTree ("SNAPSHOTS");
        apvts.state.appendChild (snaps, nullptr);
    }
    for (auto c : snaps) if ((int) c.getProperty ("slot", -1) == i) return c;
    if (! create) return {};
    juce::ValueTree c ("SNAP");
    c.setProperty ("slot", i, nullptr);
    snaps.appendChild (c, nullptr);
    return c;
}

bool Elv8AudioProcessor::snapshotHasData (int i) const
{
    return const_cast<Elv8AudioProcessor*> (this)->snapshotTree (i, false).isValid();
}

static void storeSnapshot (juce::ValueTree t, int slot, const std::vector<float>& v, const juce::String& presetName)
{
    t.removeAllProperties (nullptr);
    t.setProperty ("slot", slot, nullptr);
    const auto& defs = paramDefs();
    for (size_t i = 0; i < defs.size(); ++i) t.setProperty (juce::Identifier (defs[i].id), v[i], nullptr);
    t.setProperty ("presetName", presetName, nullptr);
}

void Elv8AudioProcessor::selectSnapshot (int i)
{
    i = juce::jlimit (0, 3, i);
    const int cur = getActiveSnapshot();
    if (i == cur) return;
    const auto now = captureValues();
    const auto nowName = getPresetName();
    storeSnapshot (snapshotTree (cur, true), cur, now, nowName);
    auto t = snapshotTree (i, false);
    apvts.state.setProperty ("snapshot", i, nullptr);
    if (! t.isValid()) return;   // an empty snapshot starts as a copy of what you have now
    translateLegacyStarts ([&t] (const std::string& id, float& out)
                           {
                               if (! t.hasProperty (juce::Identifier (id))) return false;
                               out = (float) t.getProperty (juce::Identifier (id));
                               return true;
                           },
                           [&t] (const std::string& id, float val) { t.setProperty (juce::Identifier (id), val, nullptr); });
    Values v = now;
    const auto& defs = paramDefs();
    for (size_t k = 0; k < defs.size(); ++k)
    {
        if (t.hasProperty (juce::Identifier (defs[k].id))) v[k] = (float) t.getProperty (juce::Identifier (defs[k].id));
        else if (defs[k].version >= 3) v[k] = defs[k].def;   // a snapshot from before 0.3 plays its roll as it did: AUTO
    }
    applyValues (v, true);
    apvts.state.setProperty ("presetName", t.getProperty ("presetName", nowName), nullptr);
    pushUndo (now, nowName);
}

void Elv8AudioProcessor::copySnapshotTo (int i)
{
    i = juce::jlimit (0, 3, i);
    storeSnapshot (snapshotTree (i, true), i, captureValues(), getPresetName());
}

//==============================================================================
void Elv8AudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("pluginVersion", JucePlugin_VersionString, nullptr);
    // GO is a moment, so a session opens with no build under way
    for (auto c : state)
        if (c.hasType ("PARAM") && c.getProperty ("id").toString() == "go")
            c.setProperty ("value", 0.0f, nullptr);
    // your own kick and snare go inside the set, so it opens with them wherever it goes
    state.removeChild (state.getChildWithName ("SAMPLES"), nullptr);
    {
        juce::ValueTree samples ("SAMPLES");
        const juce::ScopedLock sl (sampleLock);
        for (int k = 0; k < 2; ++k)
            if (const auto& smp = ownedSample[(size_t) k]; smp != nullptr)
            {
                auto e = encodeSample (*smp);
                e.setProperty ("slot", k == 0 ? "kick" : "snare", nullptr);
                samples.appendChild (e, nullptr);
            }
        if (samples.getNumChildren() > 0) state.appendChild (samples, nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

juce::ValueTree Elv8AudioProcessor::encodeSample (const DrumSample& smp)
{
    // stored as FLAC, which is lossless and about half the size of plain audio
    juce::ValueTree e ("SAMPLE");
    e.setProperty ("name", smp.name, nullptr);
    e.setProperty ("path", smp.path, nullptr);
    e.setProperty ("rate", smp.rate, nullptr);
    juce::MemoryBlock flacData;
    {
        juce::FlacAudioFormat flac;
        std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (new juce::MemoryOutputStream (flacData, false),
                                                                           std::clamp (smp.rate, 8000.0, 192000.0), (unsigned int) smp.audio.getNumChannels(),
                                                                           24, {}, 0));
        if (w != nullptr) w->writeFromAudioSampleBuffer (smp.audio, 0, smp.audio.getNumSamples());
    }
    e.setProperty ("flac", flacData.toBase64Encoding(), nullptr);
    return e;
}

juce::ReferenceCountedObjectPtr<DrumSample> Elv8AudioProcessor::decodeSample (const juce::ValueTree& e)
{
    juce::MemoryBlock mb;
    if (! mb.fromBase64Encoding (e.getProperty ("flac").toString()) || mb.getSize() == 0) return nullptr;
    juce::FlacAudioFormat flac;
    std::unique_ptr<juce::AudioFormatReader> reader (flac.createReaderFor (new juce::MemoryInputStream (mb, true), true));
    if (reader == nullptr || reader->lengthInSamples <= 0) return nullptr;
    auto smp = juce::ReferenceCountedObjectPtr<DrumSample> (new DrumSample());
    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (DrumSample::kMaxSeconds * reader->sampleRate) + 1);
    const int ch = (int) std::min<unsigned int> (2u, reader->numChannels);
    smp->audio.setSize (ch, len);
    reader->read (&smp->audio, 0, len, 0, true, ch > 1);
    smp->rate = (double) e.getProperty ("rate", reader->sampleRate);
    smp->name = e.getProperty ("name").toString();
    smp->path = e.getProperty ("path").toString();
    return smp;
}

void Elv8AudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            // a set saved with ELV8 0.1 has START choices: turn them into IN and OUT
            auto paramChild = [&tree] (const std::string& id)
            {
                for (auto c : tree) if (c.hasType ("PARAM") && c.getProperty ("id").toString() == juce::String (id)) return c;
                return juce::ValueTree();
            };
            translateLegacyStarts ([&] (const std::string& id, float& out)
                                   {
                                       auto c = paramChild (id);
                                       if (! c.isValid()) return false;
                                       out = (float) c.getProperty ("value");
                                       return true;
                                   },
                                   [&] (const std::string& id, float val)
                                   {
                                       juce::ValueTree c ("PARAM");
                                       c.setProperty ("id", juce::String (id), nullptr);
                                       c.setProperty ("value", val, nullptr);
                                       tree.appendChild (c, nullptr);
                                   });
            // your own drums, back from the set
            std::array<juce::ReferenceCountedObjectPtr<DrumSample>, 2> loaded;
            for (auto e : tree.getChildWithName ("SAMPLES"))
                loaded[e.getProperty ("slot").toString() == "snare" ? 1 : 0] = decodeSample (e);
            tree.removeChild (tree.getChildWithName ("SAMPLES"), nullptr);
            apvts.replaceState (tree);
            for (int k = 0; k < 2; ++k) installSample (k, loaded[(size_t) k]);
            undoStack.clear(); redoStack.clear();
            loadMidiMap();
        }
}

juce::AudioProcessorEditor* Elv8AudioProcessor::createEditor() { return new Elv8AudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Elv8AudioProcessor(); }
