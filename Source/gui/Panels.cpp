#include "Panels.h"
#include "../PluginProcessor.h"

namespace elv8::ui
{
juce::String noteName (int n) { return juce::MidiMessage::getMidiNoteName (juce::jlimit (0, 127, n), true, true, 3); }

namespace
{
void numberBadge (juce::Graphics& g, juce::Rectangle<float> r, int n, bool blue, bool on = true)
{
    if (on) { g.setGradientFill (blue ? col::blueGrad (r) : col::orange (r)); g.fillRoundedRectangle (r, 3.5f); }
    else { g.setColour (col::track); g.fillRoundedRectangle (r, 3.5f); }
    text (g, r.getCentreX(), r.getY() + r.getHeight() * 0.5f - 5.5f, juce::String (n), on ? (blue ? juce::Colours::white : col::onInk) : col::muted,
          9.0f, W::extraBold, 0);
}
}

// ============================================================================ NoteBox
NoteBox::NoteBox (Elv8AudioProcessor& p) : Learnable (*this, "trig_note"), proc (p)
{
    attach = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter ("trig_note"), [this] (float v) { note = (int) std::lround (v); repaint(); });
    attach->sendInitialUpdate();
    setTooltip (def ("trig_note").tip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void NoteBox::update()
{
    const int h = proc.getKeyHits();
    flash = h != hitsSeen ? 1.0f : flash * 0.8f;
    hitsSeen = h;
    const bool l = proc.isLearningKey();
    if (l != learning || flash > 0.02f) { learning = l; repaint(); }
}

void NoteBox::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::panel2.interpolatedWith (col::lo, flash * 0.5f));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (learning ? col::acc : (isMouseOver() ? col::edge.brighter (0.5f) : col::edge));
    g.drawRoundedRectangle (r, 6.0f, learning ? 1.4f : 1.0f);
    if (learning) text (g, r.getCentreX(), r.getCentreY() - 5.0f, "PLAY A KEY", col::acc, 8.0f, W::bold, 0, 1.0f);
    else text (g, r.getCentreX(), r.getCentreY() - 7.0f, noteName (note), col::ink, 11.5f, W::bold, 0);
}

void NoteBox::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    juce::PopupMenu m;
    m.addItem (1, proc.isLearningKey() ? "Stop listening" : "LEARN: play the key or pad you want");
    m.addSeparator();
    for (int oct = -2; oct <= 8; ++oct)
    {
        juce::PopupMenu sub;
        for (int k = 0; k < 12; ++k)
        {
            const int n = (oct + 2) * 12 + k;
            if (n > 127) break;
            sub.addItem (100 + n, noteName (n), true, n == note);
        }
        m.addSubMenu ("Octave " + juce::String (oct), sub, true, nullptr, note / 12 == oct + 2);
    }
    juce::Component::SafePointer<NoteBox> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r == 1) { safe->proc.learnGoKey (! safe->proc.isLearningKey()); safe->repaint(); return; }
        if (r >= 100 && safe->attach) safe->attach->setValueAsCompleteGesture ((float) (r - 100));
    });
}

// ============================================================================ SidechainMeter
SidechainMeter::SidechainMeter (Elv8AudioProcessor& p) : Learnable (*this, "sc_thresh"), proc (p)
{
    attach = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter ("sc_thresh"), [this] (float v) { thresh = v; repaint(); });
    attach->sendInitialUpdate();
    setTooltip (def ("sc_thresh").tip + " Drag the marker. Route your kick to ELV8's sidechain input.");
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    history.fill (-100.0f);
}

float SidechainMeter::xAt (float db) const { return 4.0f + (float) (getWidth() - 8) * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); }
float SidechainMeter::dbAt (float x) const { return juce::jlimit (-48.0f, 0.0f, -60.0f + 60.0f * (x - 4.0f) / (float) (getWidth() - 8)); }

void SidechainMeter::mouseDown (const juce::MouseEvent& e) { if (! e.mods.isPopupMenu() && attach) { attach->beginGesture(); mouseDrag (e); } }
void SidechainMeter::mouseDrag (const juce::MouseEvent& e) { if (! e.mods.isPopupMenu() && attach) attach->setValueAsPartOfGesture (dbAt ((float) e.x)); }
void SidechainMeter::mouseUp (const juce::MouseEvent& e) { if (! e.mods.isPopupMenu() && attach) attach->endGesture(); }
void SidechainMeter::mouseDoubleClick (const juce::MouseEvent&) { if (attach) attach->setValueAsCompleteGesture (def ("sc_thresh").def); }

void SidechainMeter::update()
{
    auto& e = proc.getEngine();
    level = e.sidechainDb.load();
    history[(size_t) head] = level;
    head = (head + 1) % (int) history.size();
    const int f = e.fireCount.load();
    flash = f != fires ? 1.0f : flash * 0.8f;
    fires = f;
    repaint();
}

void SidechainMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::bg);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (col::edge);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    // the last second and a half as ticks, newest on the right
    const int n = (int) history.size();
    for (int i = 0; i < n; ++i)
    {
        const float v = history[(size_t) ((head + i) % n)];
        const float h = juce::jlimit (0.0f, 1.0f, (v + 60.0f) / 60.0f) * (r.getHeight() - 6.0f);
        const float x = r.getX() + 4.0f + (r.getWidth() - 8.0f) * (float) i / (float) (n - 1);
        g.setColour (v > thresh ? col::acc : col::muted.withAlpha (0.6f));
        g.fillRect (x - 0.6f, r.getBottom() - 3.0f - h, 1.2f, std::max (1.0f, h));
    }
    const float tx = xAt (thresh);
    g.setColour (col::acc.interpolatedWith (juce::Colours::white, flash * 0.6f));
    g.fillRect (tx - 1.0f, r.getY() + 1.0f, 2.0f, r.getHeight() - 2.0f);
}

// ============================================================================ TriggerStrip
TriggerStrip::TriggerStrip (Elv8AudioProcessor& p)
    : proc (p), mode (p.apvts, "trigger"), key (p), meter (p), onBar (p.apvts, "on_bar", "ON BAR")
{
    mode.setFontSize (10.0f);
    mode.gap = 6;
    for (auto* b : mode.buttons) b->getProperties().set ("radius", 11.0);
    onBar.getProperties().set ("radius", 11.0);
    onBar.getProperties().set ("fontSize", 10.0f);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &mode, &key, &meter, &onBar }) addAndMakeVisible (c);
}

void TriggerStrip::resized()
{
    mode.setBounds (104, 11, 268, 22);
    key.setBounds (450, 11, 56, 22);
    meter.setBounds (604, 12, 150, 20);
    onBar.setBounds (884, 11, 72, 22);
}

void TriggerStrip::update()
{
    key.update();
    meter.update();
    const int m = (int) std::lround (proc.getPlain ("trigger"));
    if (m != shownMode) { shownMode = m; repaint(); }
}

void TriggerStrip::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat(), false);
    text (g, 16.0f, 15.5f, "TRIGGER", col::acc, 10.5f, W::extraBold, -1, 3.0f);
    smallLabel (g, 444.0f, 18.0f, "KEY / PAD", 1, shownMode == 1 ? col::label : col::muted);
    smallLabel (g, 598.0f, 18.0f, "SIDECHAIN IN", 1, shownMode == 2 ? col::label : col::muted);
    text (g, 679.0f, 2.0f, "THRESH", col::faint, 6.0f, W::bold, 0, 1.2f);
    static const char* hint[] = { "press GO or automate it", "your key or pad fires it", "a kick after a quiet bar" };
    text (g, 764.0f, 16.0f, hint[juce::jlimit (0, 2, shownMode)], col::muted, 8.0f, W::regular);
}

// ============================================================================ LayerRow
juce::String barsText (Elv8AudioProcessor& p, int element)
{
    if (element >= 3 && element < 6 && p.getPlain ("mode") < 0.5f && p.getPlain (sweepDrop (element - 3)) > 0.5f) return "AFTER DROP";
    const int bars = lengthBars ((int) std::lround (p.getPlain ("length")));
    auto at = [bars] (float pct)
    {
        if (pct >= 99.9f) return juce::String ("DROP");
        const float b = 1.0f + pct * 0.01f * (float) bars;
        if (std::abs (b - std::round (b)) < 0.01f) return juce::String (juce::roundToInt (b));
        return juce::String (b, 2).trimCharactersAtEnd ("0");
    };
    const float in = p.getPlain (elementIn (element)), out = std::max (in, p.getPlain (elementOut (element)));
    return "BAR " + at (in) + juce::String (juce::CharPointer_UTF8 (" \xe2\x86\x92 ")) + at (out);
}

LayerRow::LayerRow (Elv8AudioProcessor& p, bool sw, int i)
    : type (p.apvts, sw ? sweepType (i) : riserType (i)),
      level (p.apvts, sw ? sweepLevel (i) : riserLevel (i)), sweep (sw), index (i), proc (p)
{
    type.plain = true; type.big = true; type.fontSize = 11.0f;
    if (sweep) level.setBlue();
    setTooltip ("WHERE IT PLAYS: drag this layer's bar in the event window above to move it, or drag its ends to change where it comes in and stops.");
    for (juce::Component* c : std::initializer_list<juce::Component*> { &type, &level }) addAndMakeVisible (c);
    update();
}

void LayerRow::update()
{
    const auto t = barsText (proc, (sweep ? 3 : 0) + index);
    if (t != range) { range = t; repaint (176, 0, getWidth() - 176, 22); }
}

void LayerRow::resized()
{
    type.setBounds (30, 3, 150, 20);
    level.setBounds (30, 23, 248, 12);
}

void LayerRow::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::panel2);
    g.fillRoundedRectangle (r, 6.0f);
    const auto accent = sweep ? col::blue : col::acc;
    g.setColour (selected ? accent : col::edge);
    g.drawRoundedRectangle (r, 6.0f, selected ? 1.4f : 1.0f);
    numberBadge (g, { 7.0f, 5.0f, 16.0f, 16.0f }, index + 1, sweep, type.value() > 0);
    if (type.value() > 0) text (g, 278.0f, 8.0f, range, col::label, 7.5f, W::bold, 1, 0.8f);
    text (g, 7.0f, 25.0f, "LVL", col::faint, 6.5f, W::bold, -1, 1.0f);
}

// ============================================================================ LayerPanel
LayerPanel::LayerPanel (Elv8AudioProcessor& p, bool sw)
    : proc (p), sweep (sw), on (p.apvts, sw ? "sweeps_on" : "risers_on", "ON"),
      lock ([&p, sw] { return p.isLocked (sw ? 2 : 1); }, [&p, sw] (bool b) { p.setLocked (sw ? 2 : 1, b); })
{
    for (int i = 0; i < kNumLayers; ++i)
    {
        rows[(size_t) i] = std::make_unique<LayerRow> (p, sw, i);
        rows[(size_t) i]->onSelect = [this, i] { select (i); };
        addAndMakeVisible (*rows[(size_t) i]);
    }
    if (! sweep)
    {
        for (int s = 0; s < 8; ++s)
        {
            auto* b = library.add (new juce::TextButton (riserNames()[(size_t) s]));
            b->getProperties().set ("fontSize", 8.5f);
            b->getProperties().set ("radius", 9.0);
            b->getProperties().set ("outline", false);
            b->setTooltip ("LIBRARY: puts " + juce::String (riserNames()[(size_t) s]) + " on the layer you picked (click a layer to pick it).");
            b->onClick = [this, s] { rows[(size_t) selected]->type.set (s + 1); };
            addAndMakeVisible (b);
        }
        more.getProperties().set ("fontSize", 8.0f);
        more.getProperties().set ("radius", 9.0);
        more.setTooltip ("All 16 risers.");
        more.onClick = [this]
        {
            juce::PopupMenu m;
            for (int s = 8; s < kNumRiserSounds; ++s) m.addItem (s + 1, riserNames()[(size_t) s]);
            juce::Component::SafePointer<LayerPanel> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&more), [safe] (int r)
            {
                if (safe != nullptr && r > 0) safe->rows[(size_t) safe->selected]->type.set (r);
            });
        };
        addAndMakeVisible (more);
        key = std::make_unique<ChoiceBox> (p.apvts, "riser_key");
        key->format = [] (int k) { return k == 0 ? juce::String ("FREE") : juce::String (keyNames()[(size_t) juce::jlimit (0, 12, k)]); };
        key->fontSize = 8.5f; key->big = true;
        key->setTooltip (def ("riser_key").tip);
        addAndMakeVisible (*key);
    }
    else
    {
        impact = std::make_unique<ChoiceChips> (p.apvts, "impact", juce::StringArray { "NONE", "SUB BOOM", "CRASH", "GLITCH", "BIG HIT" });
        impact->setFontSize (8.5f);
        impact->gap = 4;
        for (auto* b : impact->buttons) b->getProperties().set ("radius", 10.0);
        tail = std::make_unique<LevelBar> (p.apvts, "tail");
        addAndMakeVisible (*impact);
        addAndMakeVisible (*tail);
    }
    on.getProperties().set ("fontSize", 8.5f);
    on.setTooltip (def (sweep ? "sweeps_on" : "risers_on").tip);
    if (sweep) makeBlue (on);
    addAndMakeVisible (on);
    addAndMakeVisible (lock);
    select (0);
}

void LayerPanel::select (int i)
{
    selected = i;
    for (int k = 0; k < kNumLayers; ++k) { rows[(size_t) k]->selected = k == i; rows[(size_t) k]->repaint(); }
    shownType = -1;
    update();
}

void LayerPanel::resized()
{
    for (int i = 0; i < kNumLayers; ++i) rows[(size_t) i]->setBounds (14, 46 + i * 42, 284, 38);
    lock.setBounds (288, 12, 14, 16);
    on.setBounds (238, 10, 42, 18);
    if (key != nullptr) key->setBounds (180, 10, 52, 18);
    if (! sweep)
    {
        // two rows of chips, sized to their names
        float x = 14.0f, y = 184.0f;
        for (auto* b : library)
        {
            const float w = juce::GlyphArrangement::getStringWidth (LnF::inter (W::bold, 8.5f), b->getButtonText()) + 16.0f;
            if (x + w > 296.0f) { x = 14.0f; y += 22.0f; }
            b->setBounds (juce::roundToInt (x), juce::roundToInt (y), juce::roundToInt (w), 18);
            x += w + 5.0f;
        }
        more.setBounds (juce::roundToInt (x), juce::roundToInt (y), juce::roundToInt (std::min (60.0f, 296.0f - x)), 18);
    }
    else
    {
        impact->setBounds (14, 184, 284, 20);
        tail->setBounds (48, 210, 248, 14);
    }
}

void LayerPanel::update()
{
    for (auto& r : rows) r->update();
    if (sweep) return;
    const int t = rows[(size_t) selected]->type.value();
    if (t == shownType) return;
    shownType = t;
    for (int s = 0; s < library.size(); ++s) library[s]->setToggleState (t == s + 1, juce::dontSendNotification);
    more.setToggleState (t > 8, juce::dontSendNotification);
}

void LayerPanel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    drawPanel (g, r, true, sweep);
    panelTitle (g, 14.0f, 14.0f, sweep ? "SWEEPS" : "RISERS", sweep ? "whooshes and air, stack up to 3" : "built in, locked to tempo, stack up to 3", sweep ? -1 : 1);
    if (sweep)
    {
        const juce::String pill = "12 SOUNDS";
        const auto f = LnF::inter (W::bold, 7.0f, 1.4f);
        const float pw = juce::GlyphArrangement::getStringWidth (f, pill) + 16.0f;
        const juce::Rectangle<float> pr (232.0f - pw, 12.0f, pw, 15.0f);
        g.setColour (col::blue.withAlpha (0.22f));
        g.fillRoundedRectangle (pr, 7.5f);
        text (g, pr.getCentreX(), pr.getY() + 3.5f, pill, col::blueHi, 7.0f, W::bold, 0, 1.4f);
    }
    else smallLabel (g, 176.0f, 15.0f, "KEY", 1);
    if (! sweep) smallLabel (g, 14.0f, 172.0f, "LIBRARY");
    else
    {
        smallLabel (g, 14.0f, 172.0f, "IMPACT ON THE DROP");
        smallLabel (g, 14.0f, 213.0f, "TAIL");
    }
}

// ============================================================================ MotionPanel
MotionPanel::MotionPanel (Elv8AudioProcessor& p)
    : proc (p), filter (p.apvts, "filter", "FILTER"), wash (p.apvts, "wash", "WASH"), pitch (p.apvts, "pitch", "PITCH"),
      filterType (p.apvts, "filter_type", { "HP", "LP", "BP" }), washType (p.apvts, "wash_type"),
      lfoRate (p.apvts, "lfo_rate"), lfoShape (p.apvts, "lfo_shape", { "SINE", "SQR", "SAW" }), depth (p.apvts, "lfo_depth"),
      grows (p.apvts, "lfo_grows", "GROWS"),
      lock ([&p] { return p.isLocked (3); }, [&p] (bool b) { p.setLocked (3, b); }),
      lfoLock ([&p] { return p.isLocked (4); }, [&p] (bool b) { p.setLocked (4, b); })
{
    for (auto* k : { &filter, &wash, &pitch })
    {
        k->setBlue();
        k->titleSize = 8.5f; k->valueSize = 10.0f; k->titleH = 15; k->valueH = 16;
    }
    filter.format = [this] (float v)
    {
        static const char* t[] = { "HP", "LP", "BP" };
        return juce::String (t[juce::jlimit (0, 2, (int) std::lround (proc.getPlain ("filter_type")))]) + " " + juce::String (juce::roundToInt (v)) + "%";
    };
    filterType.setBlue(); filterType.setFontSize (8.0f); filterType.gap = 3;
    washType.fontSize = 8.5f;
    lfoRate.setBlue(); lfoRate.setFontSize (8.5f); lfoRate.gap = 3;
    lfoShape.setBlue(); lfoShape.setFontSize (8.0f); lfoShape.gap = 3;
    depth.setBlue();
    makeBlue (grows); grows.getProperties().set ("fontSize", 8.0f);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &filter, &wash, &pitch, &filterType, &washType, &lfoRate, &lfoShape,
                                                                         &depth, &grows, &lock, &lfoLock })
        addAndMakeVisible (c);
}

void MotionPanel::resized()
{
    filter.setBounds (14, 44, 96, 88);
    wash.setBounds (116, 44, 96, 88);
    pitch.setBounds (218, 44, 96, 88);
    filterType.setBounds (22, 134, 80, 16);
    washType.setBounds (124, 134, 80, 16);
    lock.setBounds (300, 12, 14, 16);
    lfoLock.setBounds (296, 164, 12, 14);
    lfoRate.setBounds (22, 182, 136, 17);
    lfoShape.setBounds (164, 182, 96, 17);
    grows.setBounds (266, 182, 44, 17);
    depth.setBounds (60, 205, 150, 14);
}

void MotionPanel::update()
{
    const float l = proc.getEngine().lfoNow.load();
    if (std::abs (l - lfoNow) > 0.002f) { lfoNow = l; repaint (210, 198, 100, 26); }
    filter.repaint();
}

void MotionPanel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    drawPanel (g, r, true, false);
    panelTitle (g, 14.0f, 14.0f, "TRACK MOTION", "what the build does to your track", -1);
    text (g, 266.0f, 137.0f, "by the drop", col::faint, 7.5f, W::regular, 0);

    const juce::Rectangle<float> lfoBox (12.0f, 158.0f, r.getWidth() - 24.0f, 66.0f);
    g.setColour (col::panel2);
    g.fillRoundedRectangle (lfoBox, 7.0f);
    g.setColour (col::edge);
    g.drawRoundedRectangle (lfoBox, 7.0f, 1.0f);
    text (g, 22.0f, 164.0f, "LFO", col::blue, 9.5f, W::extraBold, -1, 2.5f);
    text (g, 52.0f, 165.0f, "tempo-synced wobble on the sweeps", col::muted, 8.0f, W::regular);
    smallLabel (g, 22.0f, 208.0f, "DEPTH");

    // a little picture of the wave, moving with the LFO
    const int shape = (int) std::lround (proc.getPlain ("lfo_shape"));
    const float d = 0.25f + 0.75f * proc.getPlain ("lfo_depth") * 0.01f;
    juce::Path wave;
    const juce::Rectangle<float> wr (218.0f, 202.0f, 86.0f, 18.0f);
    for (int i = 0; i <= 60; ++i)
    {
        const float u = (float) i / 60.0f;
        const float y = wr.getCentreY() - elv8::lfoShape (shape, std::fmod (u * 3.0f, 1.0f)) * wr.getHeight() * 0.5f * d;
        if (i == 0) wave.startNewSubPath (wr.getX(), y); else wave.lineTo (wr.getX() + u * wr.getWidth(), y);
    }
    g.setColour (col::blue.withAlpha (0.2f));
    g.strokePath (wave, juce::PathStrokeType (4.0f));
    g.setColour (col::blueHi);
    g.strokePath (wave, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float dotY = wr.getCentreY() - lfoNow * wr.getHeight() * 0.5f;
    g.setColour (juce::Colours::white);
    g.fillEllipse (wr.getRight() - 2.5f, juce::jlimit (wr.getY(), wr.getBottom(), dotY) - 2.5f, 5.0f, 5.0f);
}

// ============================================================================ DrumsPanel
DrumsPanel::Strip::Strip (Elv8AudioProcessor& p, const std::string& n)
    : name (n), on (p.apvts, n + "_on", n == "kick" ? "KICK" : "SNARE"), sound (p.apvts, n + "_sound"),
      level (p.apvts, n + "_level", "LVL"), tone (p.apvts, n + "_tone", "TONE"),
      rate (p.apvts, n + "_rate")
{
    on.getProperties().set ("fontSize", 10.0f);
    sound.setFontSize (8.0f);
    sound.gap = 3;
    for (auto* k : { &level, &tone }) { k->titleSize = 7.0f; k->valueSize = 8.0f; k->titleH = 11; k->valueH = 12; }
    rate.fontSize = 8.5f; rate.big = true;
    const juce::String drum = n == "kick" ? "kick" : "snare";
    load.setTooltip ("LOAD: pick your own " + drum + " sample (WAV, AIFF or FLAC), or drag one onto this side of the panel. "
                     "It's saved inside your set. SAMPLE plays it; the four built-in sounds are still there.");
    styleChip (load, 8.5f);
    clear.setTooltip ("Remove your " + drum + " sample. The roll goes back to a built-in sound.");
    styleChip (clear, 7.5f);
}

DrumsPanel::DrumsPanel (Elv8AudioProcessor& p)
    : proc (p), kick (p, "kick"), snare (p, "snare"), curve (p.apvts, "roll_curve"), mode (p.apvts, "roll_mode", { "AUTO", "MANUAL" }),
      pitch (p.apvts, "roll_pitch", "PITCH"), filter (p.apvts, "roll_filter", "FILTER"),
      lock ([&p] { return p.isLocked (5); }, [&p] (bool b) { p.setLocked (5, b); })
{
    for (int k = 0; k < 2; ++k)
    {
        auto* s = k == 0 ? &kick : &snare;
        for (juce::Component* c : std::initializer_list<juce::Component*> { &s->on, &s->sound, &s->level, &s->tone, &s->rate, &s->load })
            addAndMakeVisible (c);
        addChildComponent (s->clear);
        s->load.onClick = [this, k] { openChooser (k); };
        s->clear.onClick = [this, k] { proc.clearDrumSample (k); update(); };
    }
    curve.setFontSize (8.5f);
    curve.gap = 3;
    for (auto* k : { &pitch, &filter }) { k->titleSize = 7.0f; k->valueSize = 8.0f; k->titleH = 11; k->valueH = 12; }
    mode.setFontSize (8.5f);
    mode.gap = 3;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &curve, &mode, &pitch, &filter, &lock }) addAndMakeVisible (c);
    update();
}

void DrumsPanel::resized()
{
    int x = 14;
    for (auto* s : { &kick, &snare })
    {
        s->on.setBounds (x + 8, 50, 58, 20);
        s->sound.setBounds (x + 72, 50, 214, 20);
        s->load.setBounds (x + 8, 80, 40, 20);
        s->clear.setBounds (x + 128, 82, 16, 16);
        s->rate.setBounds (x + 182, 80, 80, 20);
        s->level.setBounds (x + 294, 44, 40, 64);
        s->tone.setBounds (x + 336, 44, 40, 64);
        x += 394;
    }
    curve.setBounds (812, 50, 142, 18);
    mode.setBounds (764, 9, 134, 18);
    pitch.setBounds (812, 72, 66, 42);
    filter.setBounds (884, 72, 66, 42);
    lock.setBounds (940, 12, 14, 16);
}

void DrumsPanel::update()
{
    auto& e = proc.getEngine();
    const int kh = e.kickHits.load(), sh = e.snareHits.load();
    kickFlash = kh != kickSeen ? 1.0f : kickFlash * 0.7f;
    snareFlash = sh != snareSeen ? 1.0f : snareFlash * 0.7f;
    kickSeen = kh; snareSeen = sh;
    if (kickFlash > 0.02f || snareFlash > 0.02f) repaint (0, 40, 800, 70);
    for (int k = 0; k < 2; ++k)
    {
        auto& s = k == 0 ? kick : snare;
        const auto nm = proc.getSampleName (k);
        const auto bars = barsText (proc, 6 + k);
        if (nm != s.shownName || bars != s.shownBars)
        {
            s.shownName = nm; s.shownBars = bars;
            s.clear.setVisible (nm.isNotEmpty());
            repaint();
        }
    }
    if (messageTicks > 0 && --messageTicks == 0) { message.clear(); messageFor = -1; repaint(); }

    // MANUAL: the rates live on the timeline, so RATE and STEPS/SMOOTH step aside
    const bool manual = proc.getPlain ("roll_mode") > 0.5f;
    if (manual != shownManual)
    {
        shownManual = manual;
        for (auto* s : { &kick, &snare }) s->rate.setVisible (! manual);
        curve.setEnabled (! manual);
        curve.setAlpha (manual ? 0.35f : 1.0f);
        repaint();
    }
}

void DrumsPanel::openChooser (int which)
{
    chooser = std::make_unique<juce::FileChooser> (which == 0 ? "Load a kick" : "Load a snare",
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    juce::Component::SafePointer<DrumsPanel> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe, which] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              const auto f = fc.getResult();
                              if (f.existsAsFile()) safe->loaded (which, safe->proc.loadDrumSample (which, f));
                          });
}

void DrumsPanel::loaded (int which, const juce::String& error)
{
    message = error;
    messageFor = error.isNotEmpty() ? which : -1;
    messageTicks = error.isNotEmpty() ? 150 : 0;
    update();
    repaint();
}

bool DrumsPanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) return true;
    return false;
}

void DrumsPanel::filesDropped (const juce::StringArray& files, int x, int)
{
    const int which = x < 404 ? 0 : 1;
    dragOver = -1;
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) { loaded (which, proc.loadDrumSample (which, juce::File (f))); return; }
    repaint();
}

void DrumsPanel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    drawPanel (g, r);
    panelTitle (g, 14.0f, 14.0f, "DRUM ROLL", {}, 1);
    text (g, 132.0f, 15.0f, shownManual ? "a kick and a snare at the rates you set on the timeline, then stop dead on the drop"
                                        : "a kick and a snare that speed up into the drop, then stop dead on it", col::muted, 8.5f, W::regular);
    smallLabel (g, 758.0f, 16.0f, "SPEED", 1);
    float x = 14.0f;
    for (int k = 0; k < 2; ++k)
    {
        const juce::Rectangle<float> sr (x, 40.0f, 384.0f, 72.0f);
        g.setColour (col::panel2);
        g.fillRoundedRectangle (sr, 7.0f);
        g.setColour (col::edge);
        g.drawRoundedRectangle (sr, 7.0f, 1.0f);
        smallLabel (g, x + 176.0f, 86.0f, "RATE", 1);
        if (shownManual)
        {
            // MANUAL: each block's rate is set on the drum's bar in the event window
            text (g, x + 184.0f, 81.0f, "ON THE TIMELINE", col::acc, 7.0f, W::extraBold, -1, 0.6f);
            text (g, x + 184.0f, 91.0f, "click a block", col::muted, 7.0f, W::regular);
        }
        // your own sample: its name, or how to get one in
        {
            const auto& s = k == 0 ? kick : snare;
            const bool has = s.shownName.isNotEmpty();
            const bool err = messageFor == k && message.isNotEmpty();
            const auto t = err ? message : has ? s.shownName : juce::String ("your own, or drop a file");
            g.setColour (err ? col::lo : has ? col::ink : col::faint);
            g.setFont (LnF::inter (has ? W::bold : W::regular, 7.5f));
            g.drawFittedText (t, juce::Rectangle<int> ((int) x + 52, 80, has ? 74 : 98, 20), juce::Justification::centredLeft, 2, 0.8f);
            // where the roll plays, set by dragging its bar in the event window
            text (g, x + 286.0f, 103.0f, s.shownBars, col::muted, 6.5f, W::bold, 1, 0.6f);
        }
        if (dragOver == k)
        {
            g.setColour (col::acc.withAlpha (0.12f));
            g.fillRoundedRectangle (sr, 7.0f);
            g.setColour (col::acc);
            g.drawRoundedRectangle (sr.reduced (1.0f), 7.0f, 1.6f);
        }
        // a light that flashes on every hit
        const float fl = k == 0 ? kickFlash : snareFlash;
        g.setColour (col::track.interpolatedWith (col::hi, fl));
        g.fillEllipse (x + 270.0f, 86.0f, 8.0f, 8.0f);
        x += 394.0f;
    }
    const juce::Rectangle<float> rr (802.0f, 40.0f, 152.0f, 72.0f);
    smallLabel (g, 812.0f, 30.0f, "THE ROLL");
    juce::ignoreUnused (rr);
}

// ============================================================================ GoPad
GoPad::GoPad (Elv8AudioProcessor& p) : Learnable (*this, "go"), proc (p)
{
    setTooltip (def ("go").tip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void GoPad::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    down = true;
    proc.pressGo();
    repaint();
}

void GoPad::update()
{
    auto& e = proc.getEngine();
    state = e.buildState.load();
    progress = e.buildProgress.load();
    const int d = e.dropCount.load();
    flash = d != drops ? 1.0f : flash * 0.9f;
    drops = d;
    repaint();
}

void GoPad::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    for (int i = 4; i > 0; --i)
    {
        g.setColour (col::acc.withAlpha (0.04f + 0.05f * flash));
        g.fillRoundedRectangle (r.expanded ((float) i * 1.5f), 10.0f + (float) i);
    }
    g.setGradientFill (col::orange (r, down ? 0.8f : 1.0f));
    g.fillRoundedRectangle (r, 10.0f);
    if (state == (int) Engine::Build::building)
    {
        // a darker band shows how far through the build you are
        g.setColour (col::onInk.withAlpha (0.18f));
        g.fillRoundedRectangle (r.withWidth (r.getWidth() * progress), 10.0f);
    }
    g.setColour (juce::Colours::white.withAlpha (0.18f + 0.4f * flash));
    g.drawRoundedRectangle (r, 10.0f, 1.0f);
    text (g, r.getCentreX(), r.getY() + 12.0f, "GO", col::onInk, 26.0f, W::displayBlack, 0, 0.5f);
    const bool onBar = proc.getPlain ("on_bar") > 0.5f;
    juce::String sub = onBar ? "STARTS ON THE NEXT BAR" : "STARTS THE MOMENT YOU PRESS";
    if (state == (int) Engine::Build::armed) sub = "WAITING FOR THE BAR";
    else if (state == (int) Engine::Build::building) sub = "BUILDING  " + juce::String (juce::roundToInt (progress * 100.0f)) + "%  ·  PRESS TO STOP";
    else if (state == (int) Engine::Build::tail) sub = "DROP!";
    text (g, r.getCentreX(), r.getBottom() - 18.0f, sub, col::onInk, 7.5f, W::extraBold, 0, 2.2f);
}

// ============================================================================ LaunchPanel
LaunchPanel::LaunchPanel (Elv8AudioProcessor& p)
    : proc (p), pad (p), tails (p.apvts, "tails", "TAILS"), loop (p.apvts, "loop", "LOOP"), mix (p.apvts, "mix", "MIX")
{
    for (auto* t : { &tails, &loop }) { t->getProperties().set ("radius", 11.0); t->getProperties().set ("fontSize", 10.0f); }
    mix.titleSize = 9.0f; mix.valueSize = 11.0f; mix.titleH = 16; mix.valueH = 18;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &pad, &tails, &loop, &mix }) addAndMakeVisible (c);
}

void LaunchPanel::resized()
{
    pad.setBounds (14, 48, 300, 74);
    tails.setBounds (332, 98, 62, 22);
    loop.setBounds (402, 98, 62, 22);
    mix.setBounds (468, 30, 66, 96);
}

void LaunchPanel::update()
{
    pad.update();
    const int bars = lengthBars ((int) std::lround (proc.getPlain ("length")));
    const int trig = (int) std::lround (proc.getPlain ("trigger"));
    const auto s = juce::String (bars) + (bars == 1 ? " bar" : " bars") + "|" + juce::String (trig) + "|" + noteName ((int) std::lround (proc.getPlain ("trig_note")))
                 + (proc.getPlain ("mode") > 0.5f ? "F" : "B");
    if (s != shown) { shown = s; repaint(); }
}

void LaunchPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat());
    const int trig = (int) std::lround (proc.getPlain ("trigger"));
    const auto key = noteName ((int) std::lround (proc.getPlain ("trig_note")));
    const juce::String line = trig == 0 ? "tap it live, or draw GO in your automation"
                            : trig == 1 ? "tap it live, or play " + key + " to fire it"
                                        : "tap it live, or let the kick on the sidechain fire it";
    panelTitle (g, 14.0f, 14.0f, "LAUNCH", line);
    const int bars = lengthBars ((int) std::lround (proc.getPlain ("length")));
    const bool fall = proc.getPlain ("mode") > 0.5f;
    const auto barsText = juce::String (bars) + (bars == 1 ? " bar" : " bars");
    text (g, 332.0f, 56.0f, fall ? "Hits first, falls away over " + barsText + "," : "Drop lands " + barsText + " later,", col::ink, 9.5f, W::regular);
    text (g, 332.0f, 71.0f, "in time with your song.", col::ink, 9.5f, W::regular);
}

// ============================================================================ ControllerPanel
ControllerPanel::ControllerPanel (Elv8AudioProcessor& p) : proc (p)
{
    const auto& defs = paramDefs();
    for (int i = 0; i < kNumControllerParams; ++i)
    {
        auto* k = knobs.add (new Knob (p.apvts, defs[(size_t) i].id));
        k->showTitle = false; k->showValue = false;
        addAndMakeVisible (k);
    }
    learn.getProperties().set ("outline", true);
    learn.getProperties().set ("radius", 11.0);
    learn.getProperties().set ("fontSize", 9.0f);
    learn.setClickingTogglesState (true);
    learn.setTooltip ("MIDI LEARN: press, click a control, then turn a knob on your keyboard. Press again when you're done.");
    learn.onClick = [this] { proc.setLearning (learn.getToggleState()); };
    addAndMakeVisible (learn);
}

void ControllerPanel::resized()
{
    learn.setBounds (300, 10, 104, 22);
    for (int i = 0; i < knobs.size(); ++i) knobs[i]->setBounds (10 + i * 50, 58, 48, 40);
}

void ControllerPanel::update()
{
    if (learn.getToggleState() != proc.isLearning()) learn.setToggleState (proc.isLearning(), juce::dontSendNotification);
    const auto f = "GO on key " + noteName ((int) std::lround (proc.getPlain ("trig_note")));
    if (f != footer) { footer = f; repaint(); }
}

void ControllerPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat());
    panelTitle (g, 14.0f, 14.0f, "CONTROLLER", "8 key controls land on any keyboard's knobs");
    const auto& defs = paramDefs();
    for (int i = 0; i < knobs.size(); ++i)
    {
        const float cx = 34.0f + (float) i * 50.0f;
        numberBadge (g, { cx - 7.0f, 42.0f, 14.0f, 13.0f }, i + 1, false);
        juce::String n = juce::String (defs[(size_t) i].name).toUpperCase();
        if (n == "LFO DEPTH") n = "LFO";
        text (g, cx, 100.0f, n, col::label, 7.0f, W::bold, 0, 1.2f);
    }
    text (g, 14.0f, 115.0f, footer + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  right-click any control to learn it")), col::muted, 8.0f, W::regular);
}
} // namespace elv8::ui
