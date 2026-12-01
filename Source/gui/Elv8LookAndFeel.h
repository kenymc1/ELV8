#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "ParamDefs.h"

namespace elv8::ui
{
/** The Ember look: near-black panels, orange for the build and anything that is on, blue for the detail
    (sweeps, track motion and the LFO). */
namespace col
{
    const juce::Colour bg     { 11, 11, 14 };
    const juce::Colour panel  { 19, 19, 24 };
    const juce::Colour panel2 { 26, 26, 32 };
    const juce::Colour edge   { 46, 46, 56 };
    const juce::Colour ink    { 238, 238, 242 };
    const juce::Colour label  { 176, 176, 188 };
    const juce::Colour muted  { 128, 128, 142 };
    const juce::Colour faint  { 78, 78, 92 };
    const juce::Colour track  { 44, 44, 54 };

    const juce::Colour acc    { 255, 140, 40 };    // orange
    const juce::Colour lo     { 240, 84, 28 };
    const juce::Colour hi     { 255, 190, 80 };
    const juce::Colour blue   { 64, 156, 255 };
    const juce::Colour blueLo { 30, 96, 235 };
    const juce::Colour blueHi { 130, 205, 255 };
    const juce::Colour onInk  { 24, 14, 8 };       // text on an orange fill

    /** The orange gradient, left to right. */
    juce::ColourGradient orange (juce::Rectangle<float> r, float alpha = 1.0f);
    /** The blue gradient, left to right. */
    juce::ColourGradient blueGrad (juce::Rectangle<float> r, float alpha = 1.0f);
}

class Elv8LookAndFeel final : public juce::LookAndFeel_V4
{
public:
    Elv8LookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawTooltip (juce::Graphics&, const juce::String& text, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    juce::Font getAlertWindowTitleFont() override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowFont() override;

    enum class Weight { light, regular, medium, bold, extraBold, displayBlack };
    /** Inter (embedded) at a given point height, with optional letter spacing in points. */
    static juce::Font inter (Weight w, float size, float tracking = 0.0f);
    static juce::Typeface::Ptr typeface (Weight w);
};

using W = Elv8LookAndFeel::Weight;
using LnF = Elv8LookAndFeel;
/** Marks a component as blue (the detail colour) instead of orange. */
inline void makeBlue (juce::Component& c) { c.getProperties().set ("blue", true); }
inline bool isBlue (const juce::Component& c) { return (bool) c.getProperties().getWithDefault ("blue", false); }

/** Draws text whose top sits at y. align: -1 left of x, 0 centred on x, 1 right of x. Returns the right edge. */
float text (juce::Graphics& g, float x, float y, const juce::String& t, juce::Colour c, float size, W w, int align = -1, float tracking = 0.0f);
/** A dark rounded panel with a hairline of colour along its top. */
void drawPanel (juce::Graphics&, juce::Rectangle<float> r, bool topLine = true, bool blue = false, float radius = 9.0f);
/** A panel's heading, with its coloured dot, and a one-line explanation under it. */
void panelTitle (juce::Graphics&, float x, float y, const juce::String& title, const juce::String& line = {}, int dot = 0);
/** A small spaced label, like LENGTH or START. */
void smallLabel (juce::Graphics&, float x, float y, const juce::String& t, int align = -1, juce::Colour c = col::muted);
/** The ELV8 wordmark with its level bars, top-left at (x, y). */
void drawWordmark (juce::Graphics&, float x, float y, float height);
/** The McEastlandAudio name (McEastland bold, Audio light, one word) with level bars on each side, centred on cx. */
void drawCompanyLogo (juce::Graphics&, float cx, float cy, float height);
/** A padlock, open or shut, in a w x h box. */
void drawLock (juce::Graphics&, juce::Rectangle<float> r, bool locked, bool over);
} // namespace elv8::ui
