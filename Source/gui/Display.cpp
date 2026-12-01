#include "Display.h"
#include "../PluginProcessor.h"

namespace elv8::ui
{
namespace
{
constexpr float kPlotX = 14.0f, kPlotW = 778.0f;   // the timeline, inside the panel
float toDb (float g) { return g > 1.0e-5f ? 20.0f * std::log10 (g) : -100.0f; }
}

Display::Display (Elv8AudioProcessor& p)
    : proc (p), loop (p.apvts, "loop", "LOOP"), length (p.apvts, "length", { "1", "2", "4", "8", "16" }), curve (p.apvts, "curve")
{
    go.setTooltip (def ("go").tip);
    go.onClick = [this] { proc.pressGo(); };
    styleChip (go, 10.5f);
    loop.getProperties().set ("fontSize", 10.0f);
    length.setFontSize (10.0f);
    length.gap = 4;
    curve.format = [] (int i) { static const char* t[] = { "LINEAR", "EXP", "S-CURVE" }; return juce::String (t[juce::jlimit (0, 2, i)]); };
    curve.fontSize = 8.0f;
    curve.big = true;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &go, &loop, &length, &curve }) addAndMakeVisible (c);
}

void Display::resized()
{
    go.setBounds (480, 10, 46, 20);
    loop.setBounds (532, 10, 46, 20);
    length.setBounds (642, 10, 150, 20);
    curve.setBounds (868, 10, 86, 20);
}

void Display::update()
{
    auto& e = proc.getEngine();
    const float x = e.buildProgress.load();
    const int st = e.buildState.load();
    lfo = e.lfoNow.load();

    // the track's level, laid out across the build as it plays
    const int fw = e.fifoWrite.load (std::memory_order_acquire);
    int n = (fw - lastFifo) & (Engine::fifoSize - 1);
    float pk = 0.0f;
    for (int i = 0; i < n; ++i) pk = std::max (pk, std::abs (e.fifo[(size_t) ((lastFifo + i) & (Engine::fifoSize - 1))]));
    lastFifo = fw;
    if (st == (int) Engine::Build::building)
    {
        if (state != st && x < 0.05f) wave.fill (0.0f);   // a new build starts with a clean picture
        const int bin = juce::jlimit (0, kBins - 1, (int) (x * kBins));
        wave[(size_t) bin] = std::max (wave[(size_t) bin] * 0.6f, pk);
    }
    progress = x;
    state = st;

    auto fall = [] (float& v, float target) { v = std::max (target, v * 0.82f); };
    fall (inL, e.inPeak[0].load()); fall (inR, e.inPeak[1].load());
    fall (outL, e.outPeak[0].load()); fall (outR, e.outPeak[1].load());
    for (int k = 0; k < kNumLayers; ++k) { actR[(size_t) k] = e.riserActivity[k].load(); actS[(size_t) k] = e.sweepActivity[k].load(); }
    const int kh = e.kickHits.load(), sh = e.snareHits.load();
    kickFlash = kh != kickSeen ? 1.0f : kickFlash * 0.7f;
    snareFlash = sh != snareSeen ? 1.0f : snareFlash * 0.7f;
    kickSeen = kh; snareSeen = sh;

    const bool live = st == (int) Engine::Build::building || st == (int) Engine::Build::armed;
    go.setToggleState (live, juce::dontSendNotification);
    go.setButtonText (st == (int) Engine::Build::armed ? "ARMED" : "GO");
    repaint();
}

void Display::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    drawPanel (g, r);
    text (g, 16.0f, 13.0f, "BUILD TO THE DROP", col::acc, 10.5f, W::extraBold, -1, 3.0f);
    text (g, 186.0f, 13.5f, "everything rides this curve, then lands on the drop", col::muted, 8.5f, W::regular);
    smallLabel (g, 634.0f, 16.0f, "LENGTH", 1);
    smallLabel (g, 862.0f, 16.0f, "CURVE", 1);

    paintPlot (g, { kPlotX, 38.0f, kPlotW, 86.0f });
    paintLanes (g, { kPlotX, 130.0f, kPlotW, 50.0f });
    paintMeters (g, { 808.0f, 40.0f, 148.0f, 146.0f });
}

void Display::paintPlot (juce::Graphics& g, juce::Rectangle<float> r)
{
    const int bars = lengthBars ((int) std::lround (proc.getPlain ("length")));
    const bool fall = proc.getPlain ("mode") > 0.5f;
    const int cv = (int) std::lround (proc.getPlain ("curve"));
    const float dropX = r.getX() + r.getWidth() * 0.95f;      // the drop, with room for the impact after it
    const float span = dropX - r.getX();

    // bar lines and numbers
    const int every = bars > 8 ? 4 : 1;
    for (int b = 0; b <= bars; ++b)
    {
        const float x = r.getX() + span * (float) b / (float) bars;
        g.setColour (col::edge.withAlpha (b % every == 0 ? 0.9f : 0.35f));
        g.fillRect (x, r.getY(), 1.0f, r.getHeight() + 56.0f);
        if (b < bars && b % every == 0) text (g, x + 5.0f, r.getY() + 2.0f, juce::String (b + 1), col::label, 8.0f, W::medium);
    }

    // the track's level as it played through the last build
    const float mid = r.getCentreY() + 4.0f;
    for (int i = 0; i < kBins; ++i)
    {
        const float x = r.getX() + span * ((float) i + 0.5f) / (float) kBins;
        const float h = std::min (1.0f, wave[(size_t) i] * 1.6f) * r.getHeight() * 0.42f + 1.0f;
        g.setColour (col::faint.withAlpha (0.55f));
        g.fillRect (x - 0.6f, mid - h, 1.3f, h * 2.0f);
    }

    // the curve: how far everything has moved at each point of the build
    auto yAt = [&] (float u)
    {
        const float m = fall ? 1.0f - buildCurve (cv, u) : buildCurve (cv, u);
        return r.getBottom() - 4.0f - m * (r.getHeight() - 22.0f);
    };
    const bool running = state == (int) Engine::Build::building;
    const float px = r.getX() + span * progress;
    juce::Path line, filled;
    filled.startNewSubPath (r.getX(), r.getBottom());
    for (int i = 0; i <= 120; ++i)
    {
        const float u = (float) i / 120.0f;
        const float x = r.getX() + span * u, y = yAt (u);
        if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
        if (running && x <= px) filled.lineTo (x, y);
    }
    if (running)
    {
        filled.lineTo (px, yAt (progress));
        filled.lineTo (px, r.getBottom());
        filled.closeSubPath();
        juce::ColourGradient fg (col::blueLo.withAlpha (0.65f), r.getX(), r.getBottom(), col::blue.withAlpha (0.35f), px, r.getY(), false);
        g.setGradientFill (fg);
        g.fillPath (filled);
    }
    juce::ColourGradient lg (col::blue, r.getX(), 0.0f, col::acc, dropX, 0.0f, false);
    g.setGradientFill (lg);
    g.strokePath (line, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // the LFO's wobble along the curve, growing with the build when GROWS is on
    const float depth = proc.getPlain ("lfo_depth") * 0.01f;
    if (depth > 0.0f)
    {
        const bool grows = proc.getPlain ("lfo_grows") > 0.5f;
        const int shape = (int) std::lround (proc.getPlain ("lfo_shape"));
        const double perBar = 4.0 / lfoQuarters ((int) std::lround (proc.getPlain ("lfo_rate")));
        const int dots = 140;
        for (int i = 0; i < dots; ++i)
        {
            const float u = (float) i / (float) dots;
            const float m = fall ? 1.0f - buildCurve (cv, u) : buildCurve (cv, u);
            const float d = depth * (grows ? m : std::min (1.0f, 20.0f * m));
            const double ph = std::fmod (u * bars * perBar / 4.0, 1.0);
            const float y = yAt (u) - 10.0f * d * lfoShape (shape, (float) ph);
            const float x = r.getX() + span * u;
            g.setColour (col::blueHi.withAlpha (0.65f));
            g.fillEllipse (x - 1.1f, y - 1.1f, 2.2f, 2.2f);
        }
    }

    // the drop
    {
        const float y = fall ? r.getBottom() - 4.0f : r.getY() + 18.0f;
        const float dx = fall ? r.getX() : dropX;
        juce::Path d; d.addPolygon ({ dx, y }, 4, 7.0f, juce::MathConstants<float>::pi * 0.25f);
        for (int i = 3; i > 0; --i) { g.setColour (col::acc.withAlpha (0.08f)); g.fillEllipse (dx - 6.0f - i * 3.0f, y - 6.0f - i * 3.0f, 12.0f + i * 6.0f, 12.0f + i * 6.0f); }
        g.setColour (col::acc);
        g.fillPath (d);
        text (g, fall ? dx + 12.0f : dx - 4.0f, fall ? r.getBottom() - 22.0f : r.getY() + 30.0f, fall ? "IMPACT FIRST" : "DROP", col::acc, 8.0f, W::extraBold, fall ? -1 : 1, 2.0f);
    }

    // the playhead
    if (running || state == (int) Engine::Build::armed)
    {
        const float x = running ? px : r.getX();
        g.setColour (state == (int) Engine::Build::armed ? col::acc.withAlpha (0.7f) : juce::Colours::white);
        g.fillRect (x - 0.5f, r.getY(), 1.4f, r.getHeight() + 56.0f);
        if (running)
        {
            g.setColour (col::blueHi);
            g.fillEllipse (x - 5.0f, yAt (progress) - 5.0f, 10.0f, 10.0f);
            g.setColour (juce::Colours::white);
            g.drawEllipse (x - 5.0f, yAt (progress) - 5.0f, 10.0f, 10.0f, 1.4f);
        }
        const float barPos = 1.0f + progress * (float) bars;
        const auto tag = state == (int) Engine::Build::armed ? juce::String ("WAITING FOR THE BAR")
                                                             : "BAR " + juce::String (barPos, 1) + "  " + juce::String (juce::roundToInt (progress * 100.0f)) + "%";
        const auto f = LnF::inter (W::bold, 7.5f, 1.0f);
        const float tw = juce::GlyphArrangement::getStringWidth (f, tag) + 14.0f;
        const float tx = juce::jlimit (r.getX(), r.getRight() - tw, x + 6.0f);
        g.setColour (col::bg.withAlpha (0.9f));
        g.fillRoundedRectangle (tx, r.getY() + 2.0f, tw, 15.0f, 4.0f);
        g.setColour (col::edge.brighter (0.3f));
        g.drawRoundedRectangle (tx, r.getY() + 2.0f, tw, 15.0f, 4.0f, 1.0f);
        text (g, tx + 7.0f, r.getY() + 5.0f, tag, col::ink, 7.5f, W::bold, -1, 1.0f);
    }
}

void Display::paintLanes (juce::Graphics& g, juce::Rectangle<float> r)
{
    // one lane per layer that is on: risers orange, sweeps blue, drums with a tick on every hit
    const bool fall = proc.getPlain ("mode") > 0.5f;
    const float span = r.getWidth() * 0.95f;
    struct Lane { juce::String name; float from, to; bool blue; int drum; float act; };
    std::vector<Lane> lanes;
    for (int k = 0; k < kNumLayers; ++k)
        if (proc.getPlain (riserType (k)) > 0.5f)
        {
            const float f = startFraction ((int) std::lround (proc.getPlain (riserStart (k))));
            lanes.push_back ({ "R" + juce::String (k + 1), fall ? 0.0f : f, fall ? 1.0f - f : 1.0f, false, -1, actR[(size_t) k] });
        }
    for (int k = 0; k < kNumLayers; ++k)
        if (proc.getPlain (sweepType (k)) > 0.5f)
        {
            const int s = (int) std::lround (proc.getPlain (sweepStart (k)));
            const float f = startFraction (s);
            if (s == 4) lanes.push_back ({ "S" + juce::String (k + 1), 1.0f, 1.05f, true, -1, actS[(size_t) k] });
            else lanes.push_back ({ "S" + juce::String (k + 1), fall ? 0.0f : f, fall ? 1.0f - f : 1.0f, true, -1, actS[(size_t) k] });
        }
    for (int k = 0; k < 2; ++k)
    {
        const std::string n = k == 0 ? "kick" : "snare";
        if (proc.getPlain (n + "_on") < 0.5f) continue;
        const float f = startFraction ((int) std::lround (proc.getPlain (n + "_start")));
        lanes.push_back ({ k == 0 ? "KICK" : "SNARE", fall ? 0.0f : f, fall ? 1.0f - f : 1.0f, false, k, k == 0 ? kickFlash : snareFlash });
    }
    if (lanes.empty())
    {
        text (g, r.getX() + 4.0f, r.getY() + 16.0f, "no layers on: pick a riser, a sweep or the drums below", col::faint, 8.0f, W::regular);
        return;
    }
    const float gap = 2.0f;
    const float h = std::min (8.0f, (r.getHeight() - gap * (float) (lanes.size() - 1)) / (float) lanes.size());
    const int bars = lengthBars ((int) std::lround (proc.getPlain ("length")));
    float y = r.getY();
    for (const auto& l : lanes)
    {
        const juce::Rectangle<float> lr (r.getX() + span * l.from, y, std::max (6.0f, span * (l.to - l.from)), h);
        g.setGradientFill (l.blue ? col::blueGrad (lr, 0.55f + 0.45f * std::min (1.0f, l.act * 3.0f))
                                  : col::orange (lr, 0.55f + 0.45f * std::min (1.0f, l.act * 3.0f)));
        g.fillRoundedRectangle (lr, h * 0.5f);
        if (l.drum >= 0)
        {
            // where the hits fall: they get closer together towards the drop
            const std::string n = l.drum == 0 ? "kick" : "snare";
            const int rate = (int) std::lround (proc.getPlain (n + "_rate"));
            const bool smooth = proc.getPlain ("roll_curve") > 0.5f;
            const double q = (double) bars * 4.0 * (l.to - l.from);
            double beat = 0.0;
            g.setColour (col::onInk.withAlpha (0.8f));
            for (int guard = 0; beat < q && guard < 600; ++guard)
            {
                const float u = (float) (beat / q);
                const float x = lr.getX() + lr.getWidth() * (fall ? 1.0f - u : u);
                g.fillRect (x - 0.5f, lr.getY() + 1.0f, 1.0f, lr.getHeight() - 2.0f);
                beat += 1.0 / DrumVoice::rateAt (rate, smooth, u);
            }
        }
        text (g, lr.getX() + 4.0f, y + h * 0.5f - 4.0f, l.name, col::onInk, 6.0f, W::extraBold, -1, 0.6f);
        y += h + gap;
    }
}

void Display::paintMeters (juce::Graphics& g, juce::Rectangle<float> r)
{
    const float top = r.getY(), bottom = r.getBottom() - 24.0f;
    auto meter = [&] (float x, float level)
    {
        const int segs = 24;
        const float sh = (bottom - top) / (float) segs;
        const float db = toDb (level);
        const int lit = juce::jlimit (0, segs, (int) std::ceil ((db + 60.0f) / 60.0f * (float) segs));
        for (int i = 0; i < segs; ++i)
        {
            const float y = bottom - (float) (i + 1) * sh;
            const float t = (float) i / (float) (segs - 1);
            const auto c = i < lit ? col::lo.interpolatedWith (col::hi, t) : col::track;
            g.setColour (c);
            g.fillRect (x, y + 1.0f, 9.0f, sh - 1.6f);
        }
    };
    meter (r.getX() + 6.0f, inL);  meter (r.getX() + 18.0f, inR);
    meter (r.getX() + 112.0f, outL); meter (r.getX() + 124.0f, outR);
    for (auto db : { 0, -12, -24, -48 })
    {
        const float y = bottom - (float) (db + 60) / 60.0f * (bottom - top);
        text (g, r.getX() + 74.0f, y - 5.0f, juce::String (db), col::faint, 7.0f, W::medium, 0);
    }
    smallLabel (g, r.getX() + 17.0f, bottom + 8.0f, "IN", 0, col::label);
    smallLabel (g, r.getX() + 123.0f, bottom + 8.0f, "OUT", 0, col::label);
}
} // namespace elv8::ui
