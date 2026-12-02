#pragma once
#include "PluginProcessor.h"
#include "gui/Elv8LookAndFeel.h"
#include "gui/Widgets.h"
#include "gui/Display.h"
#include "gui/Panels.h"
#include "gui/PresetBar.h"
#include "gui/AboutSplash.h"

/** ELV8's window. Everything sits on a 1000 x 1008 board that scales with the window. */
class Elv8AudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer, private elv8::ui::LearnHost
{
public:
    explicit Elv8AudioProcessorEditor (Elv8AudioProcessor&);
    ~Elv8AudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int designW = 1000, designH = 1008;

private:
    class Board final : public juce::Component
    {
    public:
        explicit Board (Elv8AudioProcessorEditor& e) : ed (e) {}
        void paint (juce::Graphics& g) override { ed.paintBoard (g); }
        Elv8AudioProcessorEditor& ed;
    };
    /** Marks every control while MIDI learn is on, and shows which knob moves each one. */
    class LearnOverlay final : public juce::Component
    {
    public:
        explicit LearnOverlay (Elv8AudioProcessorEditor& e) : ed (e) { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics&) override;
        Elv8AudioProcessorEditor& ed;
    };

    void paintBoard (juce::Graphics&);
    mcea::AboutInfo makeAboutInfo();
    void timerCallback() override;
    juce::String hoverText() const;
    void learnMenu (const std::string& paramId, juce::Component& target) override;

    Elv8AudioProcessor& proc;
    elv8::ui::Elv8LookAndFeel lnf;
    Board board { *this };
    elv8::ui::ChoiceChips mode;
    elv8::ui::Knob input, output;
    elv8::ui::PresetBar presetBar;
    elv8::ui::Display display;
    elv8::ui::TriggerStrip trigger;
    elv8::ui::LayerPanel risers, sweeps;
    elv8::ui::MotionPanel motion;
    elv8::ui::DrumsPanel drums;
    elv8::ui::LaunchPanel launch;
    elv8::ui::ControllerPanel controller;
    elv8::ui::LockButton buildLock;
    LearnOverlay overlay { *this };
    mcea::LogoHotspot logoHotspot;
    std::unique_ptr<mcea::AboutSplash> about;
    juce::TooltipWindow tooltips { nullptr, 900 };

    juce::String info, tempoText, sigText;
    bool tempoSync = false, learning = false;
    int learnTarget = -2;
    std::array<int, 128> shownMap {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Elv8AudioProcessorEditor)
};
