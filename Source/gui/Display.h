#pragma once
#include "Widgets.h"

class Elv8AudioProcessor;

namespace elv8::ui
{
/** BUILD TO THE DROP: the build's curve across the bars, the playhead, the drop, a bar for every element, and the meters.
    Drag a bar to move it through the build, or drag either end to change where it comes in and where it stops. */
class Display final : public juce::Component, public juce::TooltipClient
{
public:
    explicit Display (Elv8AudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    juce::String getTooltip() override;

    /** The lanes' area, inside this component. */
    static constexpr float kLanesY = 130.0f, kLanesH = 110.0f;

    juce::TextButton go { "GO" };
private:
    void paintPlot (juce::Graphics&, juce::Rectangle<float> r);
    void paintLanes (juce::Graphics&, juce::Rectangle<float> r);

    /** One bar in the event window: element 0-2 risers, 3-5 sweeps, 6 kick, 7 snare. */
    struct Lane
    {
        int element = 0;
        juce::String name;
        float from = 0, to = 1;     // 0..1 of the build; an after-drop sweep sits past 1
        bool blue = false, afterDrop = false, muted = false;
        int drum = -1;
        bool manual = false;        // a drum lane split into MANUAL rate blocks
        float act = 0;
        juce::Rectangle<float> rect;
    };
    enum class Grab { none, move, start, end, boundary };   // boundary: the line between two MANUAL rate blocks
    std::vector<Lane> buildLanes();
    const Lane* laneAt (juce::Point<float> p, Grab& grab);
    float fractionAt (float x) const;
    float snapStep() const;
    void setElement (int element, float in, float out, int drop);   // drop: -1 leaves it, else 0/1
    juce::String rangeText (const Lane&) const;

    // ---- the MANUAL drum roll's rate blocks
    bool manualRoll() const;
    std::array<float, kNumRollBlocks> blockStarts (int drum) const;   // 0..1 of the build; [0] is 0
    int blockRate (int drum, int block) const;
    int blockAtFraction (int drum, float f) const;
    void setPlain (const std::string& id, float plain);
    void gesture (const std::string& id, bool begin);
    void blockGestures (int drum, bool begin);                         // every block start of one drum
    void setBlockRate (int drum, int block, int rate);                  // one undoable change
    void spreadBlocks (int drum);
    void showBlockMenu (const Lane&, float f);
    int laneBoundaryAt (const Lane&, juce::Point<float> p, std::vector<int>& all) const;

    std::vector<Lane> lanes;
    juce::Rectangle<float> lanesArea;
    int dragElement = -1;
    Grab dragGrab = Grab::none;
    float dragIn = 0, dragOut = 1, dragDownFrac = 0;
    bool dragWasDrop = false;
    int hoverElement = -1;
    Grab hoverGrab = Grab::none;
    std::vector<int> grabBoundaries;          // the block lines under the mouse (more than one when they sit together)
    int dragBoundary = -1;                    // the block that starts at the line being dragged
    std::vector<int> dragBoundaries;
    std::array<float, kNumRollBlocks> dragAt {};
    int hoverBoundary = -1;
    // a single click on a block changes its rate, once it's clear it isn't the first half of a double-click
    int pendingDrum = -1, pendingBlock = -1;
    juce::uint32 pendingAt = 0;
    void paintMeters (juce::Graphics&, juce::Rectangle<float> r);

    Elv8AudioProcessor& proc;
    ParamToggle loop;
    ChoiceChips length;
    ChoiceBox curve;

    static constexpr int kBins = 192;
    std::array<float, kBins> wave {};
    int lastFifo = 0;
    float progress = 0.0f, lfo = 0.0f;
    int state = 0;
    float inL = 0, inR = 0, outL = 0, outR = 0;
    std::array<float, kNumLayers> actR {}, actS {};
    int kickSeen = 0, snareSeen = 0;
    float kickFlash = 0.0f, snareFlash = 0.0f;
};
} // namespace elv8::ui
