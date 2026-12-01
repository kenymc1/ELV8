#pragma once
#include "Widgets.h"

class Elv8AudioProcessor;

namespace elv8::ui
{
/** BUILD TO THE DROP: the build's curve across the bars, the playhead, the drop, a lane for every layer, and the meters. */
class Display final : public juce::Component
{
public:
    explicit Display (Elv8AudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();

    juce::TextButton go { "GO" };
private:
    void paintPlot (juce::Graphics&, juce::Rectangle<float> r);
    void paintLanes (juce::Graphics&, juce::Rectangle<float> r);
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
