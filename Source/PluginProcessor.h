#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Engine.h"
#include "ParamDefs.h"

class Elv8AudioProcessor final : public juce::AudioProcessor,
                                 private juce::AudioProcessorParameter::Listener,
                                 private juce::Timer
{
public:
    Elv8AudioProcessor();
    ~Elv8AudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    elv8::Engine& getEngine() { return engine; }

    float getPlain (const std::string& id) const { return paramMap.at (id)->load(); }
    /** Sets a parameter as one complete move (the host sees it, undo records it). */
    void setParamPlain (const juce::String& id, float plain);
    /** Presses GO once, as a complete move the host can record. */
    void pressGo();
    /** A key clicked on the screen: plays a build in that key, like a key played on your keyboard. */
    void playKey (int pitchClass) { setParamPlain ("riser_key", (float) (pitchClass % 12 + 1)); pressGo(); }

    // ---- presets
    struct PresetInfo { juce::String name, category, tag; int factoryIndex = -1; juce::File file; };
    const std::vector<PresetInfo>& getPresets() const { return presets; }
    void refreshUserPresets();
    void loadPreset (int index);
    void stepPreset (int delta);
    /** Saves the current settings as your own preset. Returns an empty string, or what went wrong. */
    juce::String saveUserPreset (const juce::String& name);
    juce::String getPresetName() const { return apvts.state.getProperty ("presetName", "Init").toString(); }
    juce::String getPresetTag() const;
    int getPresetIndex() const;
    static juce::File presetFolder();

    // ---- RANDOMISE, which leaves the locked parts alone
    void randomise();
    bool isLocked (int group) const { return (bool) apvts.state.getProperty (juce::Identifier (juce::String ("lock_") + elv8::lockName (group)), false); }
    void setLocked (int group, bool b) { apvts.state.setProperty (juce::Identifier (juce::String ("lock_") + elv8::lockName (group)), b, nullptr); }

    // ---- snapshots A to D
    int getActiveSnapshot() const { return juce::jlimit (0, 3, (int) apvts.state.getProperty ("snapshot", 0)); }
    bool snapshotHasData (int i) const;
    void selectSnapshot (int i);
    void copySnapshotTo (int i);

    // ---- undo and redo
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    void undo();
    void redo();

    // ---- MIDI learn: press LEARN, move a control on the screen, then turn a knob on your keyboard
    void setLearning (bool on);
    bool isLearning() const { return learning.load(); }
    /** The control waiting for a knob, or -1. */
    int getLearnTarget() const { return learnTarget.load(); }
    /** Arms one control for MIDI learn (from its right-click menu). */
    void learnFor (const juce::String& paramId);
    void forget (const juce::String& paramId);
    void clearMidiMap();
    /** The CC number that moves a control, or -1. */
    int ccFor (const juce::String& paramId) const;
    /** The next key you play becomes the GO key. */
    /** Goes up whenever a key or pad fires a build, for the screen. */
    int getKeyHits() const { return keyHits.load(); }

    elv8::EngineParams readParams() const;

    // ---- your own kick (0) and snare (1)
    /** Loads a WAV, AIFF, FLAC (or anything the system can read) as the kick or snare. Returns an empty string, or what went wrong. */
    juce::String loadDrumSample (int which, const juce::File& file);
    void clearDrumSample (int which);
    juce::String getSampleName (int which) const;
    bool hasSample (int which) const { return getSampleName (which).isNotEmpty(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    using Values = std::vector<float>;   // every parameter's plain value, in paramDefs() order
    using Pairs = std::vector<std::pair<std::string, float>>;
    Values captureValues() const;
    void applyValues (const Values& v, bool keepSession);
    void applyPresetValues (const Pairs& v);
    void pushUndo (Values before, juce::String beforeName = {});
    juce::ValueTree snapshotTree (int i, bool create);
    static void finishSample (elv8::DrumSample&, bool trimmed);
    void installSample (int which, juce::ReferenceCountedObjectPtr<elv8::DrumSample>);
    void pruneRetired();
    static juce::ValueTree encodeSample (const elv8::DrumSample&);
    static juce::ReferenceCountedObjectPtr<elv8::DrumSample> decodeSample (const juce::ValueTree&);
    void saveMidiMap();
    void loadMidiMap();

    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int index, bool starting) override;
    void timerCallback() override;

    elv8::Engine engine;
    std::unordered_map<std::string, std::atomic<float>*> paramMap;
    std::atomic<float>* p (const std::string& id) const { return paramMap.at (id); }
    juce::Array<juce::RangedAudioParameter*> params;

    std::vector<PresetInfo> presets;
    struct UndoEntry { Values values; juce::String name; };
    std::vector<UndoEntry> undoStack, redoStack;
    Values gestureStart;
    int gestureDepth = 0;
    bool applyingBulk = false;
    juce::Random random;
    double goPressedAt = 0.0;
    bool ccGoDown = false;

    // MIDI learn (the audio thread reads the map and queues moves; the message thread applies them)
    std::atomic<bool> learning { false };
    std::atomic<int> learnTarget { -1 }, learnedCc { -1 }, keyHits { 0 };
    std::atomic<int> playedKey { -1 }, keyToShow { -1 };   // 0 C .. 11 B: the key of the last key you played
    std::array<std::atomic<int>, 128> ccToParam;
    struct CcMove { int param; float value; };
    std::array<CcMove, 256> ccQueue {};
    juce::AbstractFifo ccFifo { 256 };

    // your own drums: the message thread owns them, the audio thread reads the plain pointers once a block
    juce::CriticalSection sampleLock;
    std::array<juce::ReferenceCountedObjectPtr<elv8::DrumSample>, 2> ownedSample;
    std::array<std::atomic<elv8::DrumSample*>, 2> activeSample { nullptr, nullptr };
    std::atomic<int> sampleGen { 0 }, sampleSeen { 0 };
    struct Retired { juce::ReferenceCountedObjectPtr<elv8::DrumSample> smp; int gen; };
    std::vector<Retired> retired;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Elv8AudioProcessor)
};
