#pragma once
#include "Widgets.h"

class Elv8AudioProcessor;

namespace elv8::ui
{
juce::String noteName (int n);

/** KEYS: a keyboard you can click. Every key plays a build in its own key, like a key played on your controller. */
class KeysStrip final : public juce::Component
{
public:
    explicit KeysStrip (Elv8AudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { pressed = -1; repaint(); }
    void update();
private:
    int keyAt (juce::Point<float>) const;
    juce::Rectangle<float> keyRect (int note) const;   // note 0..35, three octaves from C
    Elv8AudioProcessor& proc;
    ParamToggle onBar;
    int shownKey = -2, hitsSeen = 0, pressed = -1;
    float flash = 0.0f;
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

/** RISERS or SWEEPS: three layers, and under them the library (risers) or the LFO (sweeps). */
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
    juce::TextButton more { "+" + juce::String (kNumRiserSounds - 8) + " more" };
    std::unique_ptr<ChoiceChips> lfoRate, lfoShape;   // sweeps: the LFO
    std::unique_ptr<LevelBar> depth;
    std::unique_ptr<ParamToggle> grows;
    float lfoNow = 0.0f;
    ParamToggle on;
    LockButton lock;
    int shownType = -1;
};

/** IMPACTS: the hit that lands on the drop, how loud, and how long it rings. */
class ImpactsPanel final : public juce::Component
{
public:
    explicit ImpactsPanel (Elv8AudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
private:
    Elv8AudioProcessor& proc;
    juce::OwnedArray<juce::TextButton> tiles;
    std::unique_ptr<juce::ParameterAttachment> attach;
    LevelBar level, tail;
    LockButton lock;
    int current = 0, drops = 0;
    float flash = 0.0f;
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
        ParamToggle pitchOn;   // PITCH UP: climbs with the risers into the drop
        LevelBar pitch;        // UP TO: how far, in semitones
        juce::String shownName, shownBars;
        juce::String shownClimb;   // what the climb picture last drew
    };
    void paintClimb (juce::Graphics&, juce::Rectangle<float> r, int which) const;
    void openChooser (int which);
    void loaded (int which, const juce::String& error);
    Elv8AudioProcessor& proc;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message;   // what went wrong with the last file, shown for a moment
    int messageFor = -1, messageTicks = 0, dragOver = -1;
    Strip kick, snare;
    ChoiceChips curve, mode;   // mode: AUTO or MANUAL
    bool shownManual = false;
    Knob filter;
    ChoiceChips pitchSteps;    // FREE or IN TUNE
    LockButton lock;
    int kickSeen = 0, snareSeen = 0;
    float kickFlash = 0.0f, snareFlash = 0.0f;
};

/** FX: eight effects on everything ELV8 plays. They are also the eight knobs any MIDI keyboard lands on first, and MIDI LEARN. */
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
