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
    for (juce::Component* c : std::initializer_list<juce::Component*> { &loop, &length, &curve }) addAndMakeVisible (c);
}

void Display::resized()
{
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

    if (pendingDrum >= 0 && juce::Time::getMillisecondCounter() - pendingAt > (juce::uint32) juce::MouseEvent::getDoubleClickTimeout())
    {
        // a single click on a MANUAL block: the next rate up, round from 1/32 back to 1/4
        setBlockRate (pendingDrum, pendingBlock, (blockRate (pendingDrum, pendingBlock) + 1) % (int) manualRateNames().size());
        pendingDrum = pendingBlock = -1;
    }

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
    paintLanes (g, { kPlotX, kLanesY, kPlotW, kLanesH });
    paintMeters (g, { 808.0f, 40.0f, 148.0f, 206.0f });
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
        g.fillRect (x, r.getY(), 1.0f, r.getHeight() + 6.0f + kLanesH);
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
        g.fillRect (x - 0.5f, r.getY(), 1.4f, r.getHeight() + 6.0f + kLanesH);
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

std::vector<Display::Lane> Display::buildLanes()
{
    // a bar for every element that's on: risers orange, sweeps blue, drums with a tick on every hit
    std::vector<Lane> out;
    const bool risersOn = proc.getPlain ("risers_on") > 0.5f, sweepsOn = proc.getPlain ("sweeps_on") > 0.5f;
    const bool fall = proc.getPlain ("mode") > 0.5f;
    for (int k = 0; k < kNumLayers; ++k)
        if (proc.getPlain (riserType (k)) > 0.5f)
        {
            Lane l; l.element = k; l.name = "R" + juce::String (k + 1);
            l.from = proc.getPlain (riserIn (k)) * 0.01f; l.to = proc.getPlain (riserOut (k)) * 0.01f;
            l.muted = ! risersOn; l.act = actR[(size_t) k];
            out.push_back (l);
        }
    for (int k = 0; k < kNumLayers; ++k)
        if (proc.getPlain (sweepType (k)) > 0.5f)
        {
            Lane l; l.element = 3 + k; l.name = "S" + juce::String (k + 1); l.blue = true;
            l.afterDrop = ! fall && proc.getPlain (sweepDrop (k)) > 0.5f;
            l.from = l.afterDrop ? 1.0f : proc.getPlain (sweepIn (k)) * 0.01f;
            l.to = l.afterDrop ? 1.05f : proc.getPlain (sweepOut (k)) * 0.01f;
            l.muted = ! sweepsOn; l.act = actS[(size_t) k];
            out.push_back (l);
        }
    for (int k = 0; k < 2; ++k)
    {
        const std::string n = k == 0 ? "kick" : "snare";
        if (proc.getPlain (n + "_on") < 0.5f) continue;
        Lane l; l.element = 6 + k; l.name = k == 0 ? "KICK" : "SNARE"; l.drum = k;
        l.from = proc.getPlain (n + "_in") * 0.01f; l.to = proc.getPlain (n + "_out") * 0.01f;
        l.act = k == 0 ? kickFlash : snareFlash;
        l.manual = manualRoll();
        out.push_back (l);
    }
    for (auto& l : out) if (! l.afterDrop) l.to = std::max (l.to, l.from + 0.005f);

    // MANUAL drum lanes are a little taller, so their blocks are easy to click and their lines easy to grab
    const float span = lanesArea.getWidth() * 0.95f;
    const float gap = 2.0f;
    float weights = 0.0f;
    for (const auto& l : out) weights += l.manual ? 1.5f : 1.0f;
    const float unit = out.empty() ? 0.0f : (lanesArea.getHeight() - gap * (float) (out.size() - 1)) / weights;
    float y = lanesArea.getY();
    for (auto& l : out)
    {
        const float h = l.manual ? std::min (18.0f, unit * 1.5f) : std::min (12.0f, unit);
        l.rect = { lanesArea.getX() + span * l.from, y, std::max (6.0f, span * (l.to - l.from)), h };
        y += h + gap;
    }
    return out;
}

bool Display::manualRoll() const { return proc.getPlain ("roll_mode") > 0.5f; }

std::array<float, kNumRollBlocks> Display::blockStarts (int drum) const
{
    std::array<float, kNumRollBlocks> a {};
    for (int b = 1; b < kNumRollBlocks; ++b) a[(size_t) b] = proc.getPlain (rollBlockAt (drum, b)) * 0.01f;
    return a;
}

int Display::blockRate (int drum, int block) const { return (int) std::lround (proc.getPlain (rollBlockRate (drum, block))); }

int Display::blockAtFraction (int drum, float f) const
{
    const auto a = blockStarts (drum);
    return manualBlockAt (a.data(), f);
}

void Display::setPlain (const std::string& id, float plain)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        const float v = prm->convertTo0to1 (plain);
        if (std::abs (prm->getValue() - v) > 1.0e-6f) prm->setValueNotifyingHost (v);
    }
}

void Display::gesture (const std::string& id, bool begin)
{
    if (auto* prm = proc.apvts.getParameter (id)) { if (begin) prm->beginChangeGesture(); else prm->endChangeGesture(); }
}

void Display::blockGestures (int drum, bool begin)
{
    for (int b = 1; b < kNumRollBlocks; ++b) gesture (rollBlockAt (drum, b), begin);
}

void Display::setBlockRate (int drum, int block, int rate)
{
    const auto id = rollBlockRate (drum, block);
    gesture (id, true);
    setPlain (id, (float) rate);
    gesture (id, false);
    repaint();
}

void Display::spreadBlocks (int drum)
{
    // the four blocks share the drum's bar evenly, each start on the nearest beat
    const float in = proc.getPlain (drum == 0 ? "kick_in" : "snare_in") * 0.01f;
    const float out = std::max (in, proc.getPlain (drum == 0 ? "kick_out" : "snare_out") * 0.01f);
    const float step = snapStep();
    blockGestures (drum, true);
    for (int b = 1; b < kNumRollBlocks; ++b)
    {
        const float f = in + (out - in) * (float) b / (float) kNumRollBlocks;
        setPlain (rollBlockAt (drum, b), juce::jlimit (0.0f, 100.0f, std::round (f / step) * step * 100.0f));
    }
    blockGestures (drum, false);
    repaint();
}

void Display::showBlockMenu (const Lane& l, float f)
{
    const int drum = l.drum, block = blockAtFraction (drum, f);
    juce::PopupMenu m;
    m.addSectionHeader ((drum == 0 ? "KICK" : "SNARE") + juce::String (" BLOCK ") + juce::String (block + 1));
    const auto& names = manualRateNames();
    for (int i = 0; i < (int) names.size(); ++i) m.addItem (1 + i, names[(size_t) i], true, blockRate (drum, block) == i);
    m.addSeparator();
    m.addItem (100, "Spread the blocks evenly over the bar");
    m.addItem (101, "Switch the roll back to AUTO");
    juce::Component::SafePointer<Display> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                     [safe, drum, block] (int r)
                     {
                         if (safe == nullptr || r == 0) return;
                         if (r == 100) safe->spreadBlocks (drum);
                         else if (r == 101) { safe->gesture ("roll_mode", true); safe->setPlain ("roll_mode", 0.0f); safe->gesture ("roll_mode", false); }
                         else safe->setBlockRate (drum, block, r - 1);
                     });
}

int Display::laneBoundaryAt (const Lane& l, juce::Point<float> p, std::vector<int>& all) const
{
    // the line before block b, where it sits inside the bar; lines at the bar's very ends leave those to the bar
    all.clear();
    if (! l.manual || l.drum < 0) return -1;
    const auto a = blockStarts (l.drum);
    const float span = lanesArea.getWidth() * 0.95f;
    float best = 1.0e9f;
    for (int b = 1; b < kNumRollBlocks; ++b)
    {
        if (a[(size_t) b] < l.from - 1.0e-4f || a[(size_t) b] > l.to + 1.0e-4f) continue;
        const float bx = lanesArea.getX() + span * a[(size_t) b];
        if (bx < l.rect.getX() + 6.0f || bx > l.rect.getRight() - 6.0f) continue;
        const float d = std::abs (p.x - bx);
        if (d <= 4.0f) { all.push_back (b); best = std::min (best, d); }
    }
    return all.empty() ? -1 : all.front();
}

float Display::fractionAt (float x) const
{
    const float span = lanesArea.getWidth() * 0.95f;
    return (x - lanesArea.getX()) / span;
}

float Display::snapStep() const
{
    // a beat at a time, or coarser for long builds, so there are never more than 32 steps
    const int bars = lengthBars ((int) std::lround (proc.getPlain ("length")));
    int steps = bars * std::max (1, proc.getEngine().sigNum.load());
    while (steps > 32) steps /= 2;
    return 1.0f / (float) std::max (1, steps);
}

const Display::Lane* Display::laneAt (juce::Point<float> p, Grab& grab)
{
    grab = Grab::none;
    grabBoundaries.clear();
    for (const auto& l : lanes)
    {
        const auto hit = l.rect.expanded (3.0f, 1.0f);
        if (! hit.contains (p)) continue;
        if (l.afterDrop) grab = Grab::move;   // after the drop a sweep only moves back into the build
        else if (p.x <= l.rect.getX() + 5.0f) grab = Grab::start;
        else if (p.x >= l.rect.getRight() - 5.0f) grab = Grab::end;
        else if (laneBoundaryAt (l, p, grabBoundaries) > 0) grab = Grab::boundary;
        else grab = Grab::move;
        return &l;
    }
    return nullptr;
}

void Display::setElement (int element, float in, float out, int drop)
{
    auto set = [this] (const std::string& id, float plain)
    {
        if (auto* prm = proc.apvts.getParameter (id))
        {
            const float v = prm->convertTo0to1 (plain);
            if (std::abs (prm->getValue() - v) > 1.0e-6f) prm->setValueNotifyingHost (v);
        }
    };
    set (elementIn (element), juce::jlimit (0.0f, 100.0f, in * 100.0f));
    set (elementOut (element), juce::jlimit (0.0f, 100.0f, out * 100.0f));
    if (drop >= 0 && element >= 3 && element < 6) set (sweepDrop (element - 3), (float) drop);
}

void Display::mouseMove (const juce::MouseEvent& e)
{
    Grab g;
    const auto* l = laneAt (e.position, g);
    const int el = l != nullptr ? l->element : -1;
    const int hb = g == Grab::boundary && ! grabBoundaries.empty() ? grabBoundaries.front() : -1;
    if (el != hoverElement || g != hoverGrab || hb != hoverBoundary) { hoverElement = el; hoverGrab = g; hoverBoundary = hb; repaint(); }
    setMouseCursor (g == Grab::start || g == Grab::end || g == Grab::boundary ? juce::MouseCursor::LeftRightResizeCursor
                  : g == Grab::move ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void Display::mouseExit (const juce::MouseEvent&)
{
    if (hoverElement >= 0 && dragElement < 0) { hoverElement = -1; hoverGrab = Grab::none; repaint(); }
}

void Display::mouseDown (const juce::MouseEvent& e)
{
    Grab g;
    const auto* l = laneAt (e.position, g);
    if (l == nullptr) return;
    if (e.mods.isPopupMenu())
    {
        if (l->manual && l->drum >= 0) showBlockMenu (*l, fractionAt (e.position.x));
        return;
    }
    dragElement = l->element;
    dragGrab = g;
    dragBoundary = -1;
    dragBoundaries.clear();
    if (l->manual && l->drum >= 0)
    {
        dragAt = blockStarts (l->drum);
        blockGestures (l->drum, true);
        if (g == Grab::boundary)
        {
            dragBoundaries = grabBoundaries;
            dragBoundary = dragBoundaries.size() == 1 ? dragBoundaries.front() : -1;   // lines on top of each other: the drag's direction picks
            dragDownFrac = fractionAt (e.position.x);
            return;
        }
    }
    dragIn = proc.getPlain (elementIn (dragElement)) * 0.01f;
    dragOut = proc.getPlain (elementOut (dragElement)) * 0.01f;
    dragWasDrop = l->afterDrop;
    dragDownFrac = fractionAt (e.position.x);
    for (const auto& id : { elementIn (dragElement), elementOut (dragElement) })
        if (auto* prm = proc.apvts.getParameter (id)) prm->beginChangeGesture();
    if (dragElement >= 3 && dragElement < 6)
        if (auto* prm = proc.apvts.getParameter (sweepDrop (dragElement - 3))) prm->beginChangeGesture();
}

void Display::mouseDrag (const juce::MouseEvent& e)
{
    if (dragElement < 0) return;
    const bool fine = e.mods.isShiftDown();
    const float step = fine ? 0.0025f : snapStep();
    auto snap = [step] (float v) { return std::round (v / step) * step; };
    const float minLen = fine ? 0.01f : step;
    const float f = fractionAt (e.position.x);
    const int drum = dragElement >= 6 ? dragElement - 6 : -1;
    const bool manualDrum = drum >= 0 && manualRoll();
    if (dragGrab == Grab::boundary && manualDrum)
    {
        // the line between two MANUAL blocks: where the next rate takes over, between its neighbours and inside the bar
        if (dragBoundary < 0)
        {
            if (std::abs (f - dragDownFrac) < 1.0e-4f || dragBoundaries.empty()) return;
            dragBoundary = f < dragDownFrac ? dragBoundaries.front() : dragBoundaries.back();
        }
        const float in = proc.getPlain (elementIn (dragElement)) * 0.01f, out = proc.getPlain (elementOut (dragElement)) * 0.01f;
        const int b = dragBoundary;
        const float lo = std::max (in, b > 1 ? dragAt[(size_t) b - 1] : 0.0f);
        const float hi = std::min (out, b + 1 < kNumRollBlocks ? dragAt[(size_t) b + 1] : 1.0f);
        const float v = juce::jlimit (std::min (lo, hi), std::max (lo, hi), snap (f));
        setPlain (rollBlockAt (drum, b), v * 100.0f);
        repaint();
        return;
    }
    const bool isSweep = dragElement >= 3 && dragElement < 6;
    const bool fall = proc.getPlain ("mode") > 0.5f;
    float in = dragIn, out = dragOut;
    int drop = -1;
    if (dragGrab == Grab::start) in = juce::jlimit (0.0f, out - minLen, snap (f));
    else if (dragGrab == Grab::end) out = juce::jlimit (in + minLen, 1.0f, snap (f));
    else
    {
        const float len = std::max (minLen, dragOut - dragIn);
        if (isSweep && ! fall && f > 1.0f)
            drop = 1;                                               // past the drop line: plays after the drop
        else if (dragWasDrop)
        {
            drop = 0;                                               // back into the build: its end follows the mouse
            out = juce::jlimit (len, 1.0f, snap (f));
            in = out - len;
        }
        else
        {
            if (isSweep) drop = 0;
            in = juce::jlimit (0.0f, 1.0f - len, snap (dragIn + (f - dragDownFrac)));
            out = in + len;
        }
    }
    setElement (dragElement, in, out, drop);
    if (manualDrum && dragGrab == Grab::move)
    {
        // moving a MANUAL drum's bar takes its blocks along with it
        const float delta = in - dragIn;
        for (int b = 1; b < kNumRollBlocks; ++b) setPlain (rollBlockAt (drum, b), juce::jlimit (0.0f, 100.0f, (dragAt[(size_t) b] + delta) * 100.0f));
    }
    repaint();
}

void Display::mouseUp (const juce::MouseEvent& e)
{
    if (dragElement < 0) return;
    const int drum = dragElement >= 6 ? dragElement - 6 : -1;
    if (drum >= 0 && manualRoll())
    {
        blockGestures (drum, false);
        // a click on a block, not a drag: its rate goes up one, once it's clear this isn't a double-click
        if (dragGrab == Grab::move && ! e.mouseWasDraggedSinceMouseDown() && e.getNumberOfClicks() == 1)
        {
            pendingDrum = drum;
            pendingBlock = blockAtFraction (drum, fractionAt (e.position.x));
            pendingAt = juce::Time::getMillisecondCounter();
        }
        if (dragGrab == Grab::boundary)
        {
            dragElement = -1; dragGrab = Grab::none; dragBoundary = -1; dragBoundaries.clear();
            repaint();
            return;
        }
    }
    for (const auto& id : { elementIn (dragElement), elementOut (dragElement) })
        if (auto* prm = proc.apvts.getParameter (id)) prm->endChangeGesture();
    if (dragElement >= 3 && dragElement < 6)
        if (auto* prm = proc.apvts.getParameter (sweepDrop (dragElement - 3))) prm->endChangeGesture();
    dragElement = -1;
    dragGrab = Grab::none;
    dragBoundary = -1;
    dragBoundaries.clear();
    repaint();
}

void Display::mouseDoubleClick (const juce::MouseEvent& e)
{
    // a double-click stretches a bar over the whole build
    pendingDrum = pendingBlock = -1;
    Grab g;
    const auto* l = laneAt (e.position, g);
    if (l == nullptr) return;
    const int el = l->element;
    for (const auto& id : { elementIn (el), elementOut (el) })
        if (auto* prm = proc.apvts.getParameter (id)) prm->beginChangeGesture();
    setElement (el, 0.0f, 1.0f, el >= 3 && el < 6 ? 0 : -1);
    for (const auto& id : { elementIn (el), elementOut (el) })
        if (auto* prm = proc.apvts.getParameter (id)) prm->endChangeGesture();
    repaint();
}

juce::String Display::rangeText (const Lane& l) const
{
    if (l.afterDrop) return "AFTER THE DROP";
    const int bars = lengthBars ((int) std::lround (proc.getPlain ("length")));
    auto barAt = [bars] (float f)
    {
        if (f >= 0.999f) return juce::String ("DROP");
        const float b = 1.0f + f * (float) bars;
        if (std::abs (b - std::round (b)) < 0.01f) return "BAR " + juce::String (juce::roundToInt (b));
        return "BAR " + juce::String (b, 2).trimCharactersAtEnd ("0");
    };
    return barAt (l.from) + juce::String (juce::CharPointer_UTF8 (" \xe2\x86\x92 ")) + barAt (l.to);
}

juce::String Display::getTooltip()
{
    const auto pos = getMouseXYRelative().toFloat();
    Grab g;
    if (const auto* l = laneAt (pos, g))
    {
        static const char* names[] = { "RISER 1", "RISER 2", "RISER 3", "SWEEP 1", "SWEEP 2", "SWEEP 3", "KICK", "SNARE" };
        juce::String t = juce::String (names[juce::jlimit (0, 7, l->element)]) + ", " + rangeText (*l).toLowerCase() + ". ";
        if (l->afterDrop) return t + "Drag it back left into the build to play it on the way up.";
        if (l->manual)
            return t + "MANUAL roll: each block plays at its own rate. Click a block to change its rate (1/4, 1/8, 1/16, 1/32), "
                       "drag the line between two blocks to set where the next rate takes over, right-click for more. "
                       "Drag the bar to move it with its blocks, drag either end to change where the roll comes in and stops.";
        t += "Drag to move it, drag either end to change where it comes in and where it stops, hold Shift for fine moves, double-click to fill the build.";
        if (l->element >= 3 && l->element < 6) t += " Drag it past the drop to play it after the drop.";
        return t;
    }
    if (lanesArea.contains (pos)) return "Every riser, sweep and drum you switch on gets a bar here. Drag the bars to set where each one plays.";
    return {};
}

void Display::paintLanes (juce::Graphics& g, juce::Rectangle<float> r)
{
    lanesArea = r;
    lanes = buildLanes();
    if (lanes.empty())
    {
        text (g, r.getX() + 4.0f, r.getY() + 16.0f, "no layers on: pick a riser, a sweep or the drums below", col::faint, 8.0f, W::regular);
        return;
    }
    const bool fall = proc.getPlain ("mode") > 0.5f;
    const int bars = lengthBars ((int) std::lround (proc.getPlain ("length")));
    for (const auto& l : lanes)
    {
        const auto lr = l.rect;
        const float h = lr.getHeight();
        const bool active = l.element == dragElement || (dragElement < 0 && l.element == hoverElement);
        const float alpha = l.muted ? 0.22f : 0.55f + 0.45f * std::min (1.0f, l.act * 3.0f);
        // the lane's track, so you can see the room it can move in
        g.setColour (col::track.withAlpha (0.45f));
        g.fillRoundedRectangle (r.getX(), lr.getY(), r.getWidth() * 0.95f, h, h * 0.5f);
        g.setGradientFill (l.blue ? col::blueGrad (lr, alpha) : col::orange (lr, alpha));
        g.fillRoundedRectangle (lr, h * 0.5f);
        if (active)
        {
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            g.drawRoundedRectangle (lr.reduced (0.5f), h * 0.5f, 1.2f);
            // grab handles at both ends
            if (! l.afterDrop)
                for (float hx : { lr.getX() + 3.0f, lr.getRight() - 4.0f })
                {
                    g.setColour (juce::Colours::white.withAlpha (dragGrab != Grab::move || hoverGrab != Grab::move ? 0.95f : 0.6f));
                    g.fillRoundedRectangle (hx - 0.5f, lr.getY() + 2.0f, 2.0f, h - 4.0f, 1.0f);
                }
        }
        if (l.manual)
        {
            // MANUAL: the bar split into its rate blocks, faster ones brighter, a tick on every hit, a line where each rate takes over
            const auto a = blockStarts (l.drum);
            const float spanW = r.getWidth() * 0.95f;
            const double totalQ = (double) bars * 4.0;
            g.saveState();
            juce::Path clip; clip.addRoundedRectangle (lr, h * 0.5f);
            g.reduceClipRegion (clip);
            for (int b = 0; b < kNumRollBlocks; ++b)
            {
                const float b0 = std::max (l.from, b == 0 ? 0.0f : a[(size_t) b]);
                const float b1 = std::min (l.to, b + 1 < kNumRollBlocks ? std::max (a[(size_t) b + 1], b == 0 ? 0.0f : a[(size_t) b]) : 1.0f);
                if (b1 <= b0 + 1.0e-5f) continue;
                const int rate = blockRate (l.drum, b);
                const juce::Rectangle<float> br (r.getX() + spanW * b0, lr.getY(), spanW * (b1 - b0), h);
                const float t = (float) rate / 3.0f;
                g.setColour (col::lo.darker (0.3f).interpolatedWith (col::hi.brighter (0.1f), t).withAlpha (alpha));
                g.fillRect (br);
                // the hits: on the song's grid, from the build's first bar
                const double hq = 1.0 / manualRateHits (rate);
                g.setColour (col::onInk.withAlpha (0.55f));
                for (double q = std::ceil (b0 * totalQ / hq - 1.0e-6) * hq; q < b1 * totalQ - 1.0e-6; q += hq)
                {
                    const float x = r.getX() + spanW * (float) (q / totalQ);
                    g.fillRect (x - 0.5f, lr.getY() + h - 4.0f, 1.0f, 3.0f);
                }
                if (b > 0 && b0 > l.from + 1.0e-4f)
                {
                    const bool hot = (dragElement == l.element && dragBoundary == b) || (dragElement < 0 && hoverElement == l.element && hoverBoundary == b);
                    g.setColour (hot ? juce::Colours::white : col::bg.withAlpha (0.9f));
                    g.fillRect (br.getX() - (hot ? 1.0f : 0.75f), lr.getY(), hot ? 2.0f : 1.5f, h);
                }
                const auto name = juce::String (manualRateNames()[(size_t) rate]);
                const auto f = LnF::inter (W::extraBold, 7.0f, 0.4f);
                const float nw = juce::GlyphArrangement::getStringWidth (f, name);
                // the first block shown leaves room for the lane's name
                const float nameW = juce::GlyphArrangement::getStringWidth (LnF::inter (W::extraBold, 7.0f, 0.6f), l.muted ? l.name + "  OFF" : l.name);
                const float labelX = std::max (br.getX() + 4.0f, lr.getX() + nameW + 14.0f);
                if (br.getRight() - labelX > nw + 3.0f)
                    text (g, labelX, lr.getY() + h * 0.5f - 6.0f, name, l.muted ? col::ink.withAlpha (0.6f) : col::onInk, 7.0f, W::extraBold, -1, 0.4f);
            }
            g.restoreState();
        }
        else if (l.drum >= 0 && ! l.muted)
        {
            // where the hits fall: they get closer together towards the bar's end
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
        if (l.drum >= 0 && ! l.muted)
        {
            // PITCH UP: a line that climbs with the build's CURVE, and how far it goes by the drop
            const std::string n = l.drum == 0 ? "kick" : "snare";
            const int amt = (int) std::lround (proc.getPlain (n + "_pitch"));
            if (proc.getPlain (n + "_pitch_on") > 0.5f && amt > 0)
            {
                const int cv = (int) std::lround (proc.getPlain ("curve"));
                const bool inTune = proc.getPlain ("pitch_steps") > 0.5f;
                juce::Path climb;
                const float bottom = lr.getBottom() - 1.5f, top = lr.getY() + 1.5f;
                const int steps = 48;
                for (int i = 0; i <= steps; ++i)
                {
                    const float t = (float) i / (float) steps;
                    const float cu = buildCurve (cv, t);
                    float st = (float) amt * (fall ? 1.0f - cu : cu);
                    if (inTune) st = std::floor (st + 0.5f);
                    const juce::Point<float> pt (lr.getX() + lr.getWidth() * t, bottom - (bottom - top) * st / (float) amt);
                    if (i == 0) climb.startNewSubPath (pt); else climb.lineTo (pt);
                }
                g.setColour (juce::Colours::white.withAlpha (0.9f));
                g.strokePath (climb, juce::PathStrokeType (1.2f));
                const auto t = "+" + juce::String (amt) + " st";
                const float tw = juce::GlyphArrangement::getStringWidth (LnF::inter (W::extraBold, 7.0f, 0.4f), t);
                const float tx = lr.getRight() + 5.0f + tw < r.getRight() ? lr.getRight() + 5.0f : lr.getRight() - tw - 6.0f;
                text (g, tx, lr.getY() + h * 0.5f - 4.5f, t, col::acc, 7.0f, W::extraBold, -1, 0.4f);
            }
        }
        const auto label = l.muted ? l.name + "  OFF" : l.name;
        text (g, lr.getX() + 6.0f, lr.getY() + h * 0.5f - (l.manual ? 6.0f : 4.5f), label, l.muted ? col::ink.withAlpha (0.6f) : col::onInk, 7.0f, W::extraBold, -1, 0.6f);
        if (active)
        {
            // where it plays, in bars, while you hover or drag it; on a MANUAL line, the rate and where it takes over
            auto t = rangeText (l);
            const int line = dragElement == l.element ? dragBoundary : (dragElement < 0 && hoverGrab == Grab::boundary ? hoverBoundary : -1);
            if (l.manual && line > 0)
            {
                const float at = blockStarts (l.drum)[(size_t) line];
                const float bb = 1.0f + at * (float) bars;
                t = juce::String (manualRateNames()[(size_t) blockRate (l.drum, line)]) + " FROM BAR "
                  + (std::abs (bb - std::round (bb)) < 0.01f ? juce::String (juce::roundToInt (bb)) : juce::String (bb, 2).trimCharactersAtEnd ("0"));
            }
            const auto f = LnF::inter (W::bold, 7.0f, 0.8f);
            const float tw = juce::GlyphArrangement::getStringWidth (f, t) + 12.0f;
            const float tx = juce::jlimit (r.getX(), r.getRight() - tw, lr.getRight() + 6.0f > r.getX() + r.getWidth() * 0.95f - tw
                                                                            ? lr.getX() - tw - 6.0f : lr.getRight() + 6.0f);
            g.setColour (col::bg.withAlpha (0.92f));
            g.fillRoundedRectangle (tx, lr.getY() - 1.0f, tw, h + 2.0f, 4.0f);
            text (g, tx + 6.0f, lr.getY() + h * 0.5f - 4.5f, t, col::ink, 7.0f, W::bold, -1, 0.8f);
        }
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
    // an instrument: no track comes in, so only what ELV8 plays goes out
    meter (r.getX() + 112.0f, outL); meter (r.getX() + 124.0f, outR);
    for (auto db : { 0, -12, -24, -48 })
    {
        const float y = bottom - (float) (db + 60) / 60.0f * (bottom - top);
        text (g, r.getX() + 74.0f, y - 5.0f, juce::String (db), col::faint, 7.0f, W::medium, 0);
    }
    smallLabel (g, r.getX() + 123.0f, bottom + 8.0f, "OUT", 0, col::label);
}
} // namespace elv8::ui
