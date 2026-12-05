#pragma once
#include "Widgets.h"

class Elv8AudioProcessor;

namespace elv8::ui
{
juce::String noteName (int n);

/** The GO KEY box: shows the key, click for a menu or LEARN, and flashes when a key fires GO. */
class NoteBox final : public juce::Component, public juce::SettableTooltipClient, public Learnable
{
public:
    explicit NoteBox (Elv8AudioProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void update();
private:
    Elv8AudioProcessor& proc;
    std::unique_ptr<juce::ParameterAttachment> attach;
    int note = 36, hitsSeen = 0;
    bool learning = false;
    float flash = 0.0f;
};

/** The sidechain's level, with the threshold you can drag. */
class SidechainMeter final : public juce::Component, public juce::SettableTooltipClient, public Learnable
{
public:
    explicit SidechainMeter (Elv8AudioProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void update();
private:
    float dbAt (float x) const;
    float xAt (float db) const;
    Elv8AudioProcessor& proc;
    std::unique_ptr<juce::ParameterAttachment> attach;
    float thresh = -18.0f, level = -100.0f;
    std::array<float, 48> history {};
    int head = 0, fires = 0;
    float flash = 0.0f;
    LearnClick learn { *this, "sc_thresh" };
};

/** TRIGGER: what starts a build. */
class TriggerStrip final : public juce::Component
{
public:
    explicit TriggerStrip (Elv8AudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
private:
    Elv8AudioProcessor& proc;
    ChoiceChips mode;
    NoteBox key;
    SidechainMeter meter;
    ParamToggle onBar;
    int shownMode = -1;
};

/** Where an element plays, in bars ("BAR 2 -> DROP"), for the rows under the event window. */
juce::String barsText (Elv8AudioProcessor& p, int element);

/** One riser or sweep layer: its sound, where it plays (drag its bar in the event window) and how loud it is. */
class LayerRow final : public juce::Component, public juce::SettableTooltipClient
{
public:
    LayerRow (Elv8AudioProcessor& p, bool sweep, int index);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override { if (onSelect) onSelect(); }
    void update();
    std::function<void()> onSelect;
    bool selected = false;
    ChoiceBox type;
    LevelBar level;
    const bool sweep;
    const int index;
private:
    Elv8AudioProcessor& proc;
    juce::String range;
};

/** RISERS or SWEEPS: three layers, and under them the library (risers) or the impact and tail (sweeps). */
class LayerPanel final : public juce::Component
{
public:
    LayerPanel (Elv8AudioProcessor& p, bool sweep);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
private:
    void select (int i);
    Elv8AudioProcessor& proc;
    const bool sweep;
    std::array<std::unique_ptr<LayerRow>, kNumLayers> rows;
    int selected = 0;
    juce::OwnedArray<juce::TextButton> library;   // risers: quick picks for the selected layer
    juce::TextButton more { "+8 more" };
    std::unique_ptr<ChoiceChips> impact;          // sweeps
    std::unique_ptr<LevelBar> tail;
    ParamToggle on;
    std::unique_ptr<ChoiceBox> key;               // risers: the song's key
    LockButton lock;
    int shownType = -1;
};

/** TRACK MOTION and its LFO. */
class MotionPanel final : public juce::Component
{
public:
    explicit MotionPanel (Elv8AudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
private:
    Elv8AudioProcessor& proc;
    Knob filter, wash, pitch;
    ChoiceChips filterType;
    ChoiceBox washType;
    ChoiceChips lfoRate, lfoShape;
    LevelBar depth;
    ParamToggle grows;
    LockButton lock, lfoLock;
    float lfoNow = 0.0f;
};

/** The DRUM ROLL: a kick and a snare that speed up into the drop and stop dead on it. */
class DrumsPanel final : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit DrumsPanel (Elv8AudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();

    // drop a kick or snare file from your DAW's browser or your desktop onto its side of the panel
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int x, int) override { dragOver = x < 404 ? 0 : 1; repaint(); }
    void fileDragMove (const juce::StringArray&, int x, int) override { const int d = x < 404 ? 0 : 1; if (d != dragOver) { dragOver = d; repaint(); } }
    void fileDragExit (const juce::StringArray&) override { dragOver = -1; repaint(); }
    void filesDropped (const juce::StringArray& files, int x, int y) override;
private:
    struct Strip
    {
        Strip (Elv8AudioProcessor& p, const std::string& n);
        std::string name;
        ParamToggle on;
        ChoiceChips sound;
        Knob level, tone;
        ChoiceBox rate;
        juce::TextButton load { "LOAD" }, clear { "X" };
        juce::String shownName, shownBars;
    };
    void openChooser (int which);
    void loaded (int which, const juce::String& error);
    Elv8AudioProcessor& proc;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message;   // what went wrong with the last file, shown for a moment
    int messageFor = -1, messageTicks = 0, dragOver = -1;
    Strip kick, snare;
    ChoiceChips curve, mode;   // mode: AUTO or MANUAL
    bool shownManual = false;
    Knob pitch, filter;
    LockButton lock;
    int kickSeen = 0, snareSeen = 0;
    float kickFlash = 0.0f, snareFlash = 0.0f;
};

/** The big GO pad. */
class GoPad final : public juce::Component, public juce::SettableTooltipClient, public Learnable
{
public:
    explicit GoPad (Elv8AudioProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { down = false; repaint(); }
    void update();
private:
    Elv8AudioProcessor& proc;
    int state = 0;
    float progress = 0.0f, flash = 0.0f;
    int drops = 0;
    bool down = false;
};

/** LAUNCH: the GO pad, TAILS, LOOP and MIX. */
class LaunchPanel final : public juce::Component
{
public:
    explicit LaunchPanel (Elv8AudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
private:
    Elv8AudioProcessor& proc;
    GoPad pad;
    ParamToggle tails, loop;
    Knob mix;
    juce::String shown;
};

/** CONTROLLER: the eight controls a keyboard's knobs land on first, and MIDI LEARN. */
class ControllerPanel final : public juce::Component
{
public:
    explicit ControllerPanel (Elv8AudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
    juce::TextButton learn { "MIDI LEARN" };
private:
    Elv8AudioProcessor& proc;
    juce::OwnedArray<Knob> knobs;
    juce::String footer;
};
} // namespace elv8::ui
