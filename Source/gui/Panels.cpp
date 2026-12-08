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

// ============================================================================ KeysStrip (KEYS)
namespace
{
constexpr int kWhites[] = { 0, 2, 4, 5, 7, 9, 11 };
bool isBlack (int k) { k %= 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
constexpr int kOctaves = 3;
const juce::Rectangle<float> kKeys (262.0f, 6.0f, 520.0f, 32.0f);
}

KeysStrip::KeysStrip (Elv8AudioProcessor& p) : proc (p), onBar (p.apvts, "on_bar", "ON BAR")
{
    onBar.getProperties().set ("radius", 11.0);
    onBar.getProperties().set ("fontSize", 10.0f);
    onBar.setTooltip (def ("on_bar").tip);
    addAndMakeVisible (onBar);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void KeysStrip::resized() { onBar.setBounds (884, 11, 72, 22); }

juce::Rectangle<float> KeysStrip::keyRect (int n) const
{
    const float ww = kKeys.getWidth() / (7.0f * kOctaves);
    const int oct = n / 12, k = n % 12;
    if (! isBlack (k))
    {
        int w = 0;
        while (kWhites[w] != k) ++w;
        return { kKeys.getX() + (float) (oct * 7 + w) * ww, kKeys.getY(), ww, kKeys.getHeight() };
    }
    int w = 0;
    while (kWhites[w] != k - 1) ++w;
    const float bw = ww * 0.6f;
    return { kKeys.getX() + (float) (oct * 7 + w + 1) * ww - bw * 0.5f, kKeys.getY(), bw, kKeys.getHeight() * 0.6f };
}

int KeysStrip::keyAt (juce::Point<float> pt) const
{
    for (int n = 0; n < 12 * kOctaves; ++n) if (isBlack (n) && keyRect (n).contains (pt)) return n;
    for (int n = 0; n < 12 * kOctaves; ++n) if (! isBlack (n) && keyRect (n).contains (pt)) return n;
    return -1;
}

void KeysStrip::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const int n = keyAt (e.position);
    if (n < 0) return;
    pressed = n;
    proc.playKey (n % 12);
    repaint();
}

void KeysStrip::update()
{
    const int h = proc.getKeyHits();
    const float f = h != hitsSeen ? 1.0f : flash * 0.8f;
    hitsSeen = h;
    const int k = (int) std::lround (proc.getPlain ("riser_key"));
    if (k != shownKey || f > 0.02f || flash > 0.02f) { shownKey = k; flash = f; repaint(); }
}

void KeysStrip::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat(), false);
    text (g, 16.0f, 15.5f, "KEYS", col::acc, 10.5f, W::extraBold, -1, 3.0f);
    text (g, 82.0f, 11.0f, "play any key: a build in that key", col::ink, 8.5f, W::bold);
    text (g, 82.0f, 23.0f, "on your keyboard, in a MIDI clip, or click one here", col::muted, 7.5f, W::regular);

    // every C, F, ... of the key you last played lights up, and flashes when it fires a build
    const int key = shownKey - 1;   // -1: nothing played yet
    auto drawKey = [&] (int n)
    {
        const auto kr = keyRect (n).reduced (isBlack (n) ? 0.0f : 0.6f, 0.0f);
        const bool on = key >= 0 && n % 12 == key;
        if (on)
        {
            g.setGradientFill (col::orange (kr));
            g.fillRoundedRectangle (kr, 2.5f);
            if (flash > 0.02f || n == pressed) { g.setColour (juce::Colours::white.withAlpha (std::max (flash, n == pressed ? 0.3f : 0.0f) * 0.5f)); g.fillRoundedRectangle (kr, 2.5f); }
        }
        else
        {
            g.setColour (isBlack (n) ? col::bg : col::panel2.brighter (0.25f));
            g.fillRoundedRectangle (kr, 2.5f);
        }
        g.setColour (col::edge);
        g.drawRoundedRectangle (kr, 2.5f, 1.0f);
        if (n % 12 == 0)
            text (g, kr.getCentreX(), kr.getBottom() - 11.0f, "C" + juce::String (n / 12 + 1), on ? col::onInk : col::muted, 6.5f, W::bold, 0);
    };
    for (int n = 0; n < 12 * kOctaves; ++n) if (! isBlack (n)) drawKey (n);
    for (int n = 0; n < 12 * kOctaves; ++n) if (isBlack (n)) drawKey (n);

    // the readout: which key you're in
    smallLabel (g, 800.0f, 11.0f, "PLAYING", -1, col::label);
    text (g, 800.0f, 21.0f, key >= 0 ? juce::String (keyNames()[(size_t) key + 1]).toUpperCase() : juce::String ("-"),
          key >= 0 ? col::acc : col::faint, 13.0f, W::extraBold, -1, 1.0f);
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
        more.setTooltip ("All " + juce::String (kNumRiserSounds) + " risers.");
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
    }
    else
    {
        lfoRate = std::make_unique<ChoiceChips> (p.apvts, "lfo_rate");
        lfoShape = std::make_unique<ChoiceChips> (p.apvts, "lfo_shape", juce::StringArray { "SINE", "SQR", "SAW" });
        depth = std::make_unique<LevelBar> (p.apvts, "lfo_depth");
        grows = std::make_unique<ParamToggle> (p.apvts, "lfo_grows", "GROWS");
        lfoRate->setBlue(); lfoRate->setFontSize (8.5f); lfoRate->gap = 3;
        lfoShape->setBlue(); lfoShape->setFontSize (8.0f); lfoShape->gap = 3;
        depth->setBlue();
        makeBlue (*grows); grows->getProperties().set ("fontSize", 8.0f);
        for (juce::Component* c : std::initializer_list<juce::Component*> { lfoRate.get(), lfoShape.get(), depth.get(), grows.get() })
            addAndMakeVisible (c);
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
        lfoRate->setBounds (14, 184, 134, 18);
        lfoShape->setBounds (152, 184, 92, 18);
        grows->setBounds (248, 184, 50, 18);
        depth->setBounds (52, 210, 160, 14);
    }
}

void LayerPanel::update()
{
    for (auto& r : rows) r->update();
    if (sweep)
    {
        const float l = proc.getEngine().lfoNow.load();
        if (std::abs (l - lfoNow) > 0.002f) { lfoNow = l; repaint (214, 202, 90, 26); }
        return;
    }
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
        const juce::String pill = juce::String (kNumSweepSounds) + " SOUNDS";
        const auto f = LnF::inter (W::bold, 7.0f, 1.4f);
        const float pw = juce::GlyphArrangement::getStringWidth (f, pill) + 16.0f;
        const juce::Rectangle<float> pr (232.0f - pw, 12.0f, pw, 15.0f);
        g.setColour (col::blue.withAlpha (0.22f));
        g.fillRoundedRectangle (pr, 7.5f);
        text (g, pr.getCentreX(), pr.getY() + 3.5f, pill, col::blueHi, 7.0f, W::bold, 0, 1.4f);
    }
    if (! sweep) smallLabel (g, 14.0f, 172.0f, "LIBRARY");
    else
    {
        text (g, 14.0f, 168.0f, "LFO", col::blue, 9.0f, W::extraBold, -1, 2.5f);
        text (g, 42.0f, 169.0f, "tempo-synced wobble on the sweeps", col::muted, 7.5f, W::regular);
        smallLabel (g, 14.0f, 213.0f, "DEPTH");
        // a little picture of the wave, moving with the LFO
        const int shape = (int) std::lround (proc.getPlain ("lfo_shape"));
        const float d = 0.25f + 0.75f * proc.getPlain ("lfo_depth") * 0.01f;
        juce::Path wave;
        const juce::Rectangle<float> wr (220.0f, 206.0f, 78.0f, 18.0f);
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
}

// ============================================================================ ImpactsPanel
namespace
{
const char* const kImpactNames[] = { "NONE", "SUB BOOM", "CRASH", "GLITCH", "BIG HIT" };
const char* const kImpactTips[] = { "no hit, the build just stops", "a deep 808-style boom", "a wide cymbal crash",
                                    "a stuttered, chopped hit", "boom and crash together" };
}

ImpactsPanel::ImpactsPanel (Elv8AudioProcessor& p)
    : proc (p), level (p.apvts, "impact_level"), tail (p.apvts, "tail"),
      lock ([&p] { return p.isLocked (3); }, [&p] (bool b) { p.setLocked (3, b); })
{
    for (int i = 0; i < 5; ++i)
    {
        auto* b = tiles.add (new juce::TextButton (kImpactNames[i]));
        b->getProperties().set ("fontSize", 9.5f);
        b->getProperties().set ("radius", 7.0);
        b->setTooltip (juce::String ("IMPACT: ") + kImpactTips[i] + ".");
        b->onClick = [this, i] { if (attach) attach->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    attach = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter ("impact"), [this] (float v)
    {
        current = (int) std::lround (v);
        for (int i = 0; i < tiles.size(); ++i) tiles[i]->setToggleState (i == current, juce::dontSendNotification);
        repaint();
    });
    attach->sendInitialUpdate();
    for (juce::Component* c : std::initializer_list<juce::Component*> { &level, &tail, &lock }) addAndMakeVisible (c);
}

void ImpactsPanel::resized()
{
    lock.setBounds (298, 12, 14, 16);
    // NONE on its own row of two with BIG HIT under the three sounds
    const int w = 96, h = 30;
    tiles[1]->setBounds (14, 44, w, h);
    tiles[2]->setBounds (14 + w + 6, 44, w, h);
    tiles[3]->setBounds (14 + 2 * (w + 6), 44, w, h);
    tiles[4]->setBounds (14, 80, w * 2 + 6, h);
    tiles[0]->setBounds (14 + 2 * (w + 6), 80, w, h);
    level.setBounds (60, 178, 250, 14);
    tail.setBounds (60, 204, 250, 14);
}

void ImpactsPanel::update()
{
    const int d = proc.getEngine().dropCount.load();
    const float f = d != drops ? 1.0f : flash * 0.88f;
    drops = d;
    if (f > 0.02f || flash > 0.02f) { flash = f; repaint (12, 116, getWidth() - 24, 54); }
}

void ImpactsPanel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    drawPanel (g, r, true, false);
    panelTitle (g, 14.0f, 14.0f, "IMPACTS", "the hit that lands on the drop", -1);

    // a picture of the hit: a burst on the drop that rings out as long as the TAIL
    const juce::Rectangle<float> pic (12.0f, 118.0f, r.getWidth() - 24.0f, 50.0f);
    g.setColour (col::panel2);
    g.fillRoundedRectangle (pic, 7.0f);
    g.setColour (col::edge);
    g.drawRoundedRectangle (pic, 7.0f, 1.0f);
    const float dropX = pic.getX() + 40.0f;
    g.setColour (col::acc.withAlpha (0.55f));
    g.drawVerticalLine ((int) dropX, pic.getY() + 6.0f, pic.getBottom() - 6.0f);
    text (g, dropX - 5.0f, pic.getCentreY() - 4.0f, "DROP", col::acc, 7.0f, W::extraBold, 1, 1.0f);
    if (current > 0)
    {
        const float lvl = 0.45f + 0.55f * proc.getPlain ("impact_level") * 0.01f;
        const float ring = 0.35f + 0.65f * proc.getPlain ("tail") * 0.01f;
        const float len = (pic.getRight() - 10.0f - dropX) * ring;
        juce::Path env;
        const float cy = pic.getCentreY(), hh = (pic.getHeight() * 0.5f - 6.0f) * lvl;
        env.startNewSubPath (dropX, cy);
        for (int i = 0; i <= 80; ++i)
        {
            const float u = (float) i / 80.0f;
            const float a = std::exp (-u * 2.4f) * hh;
            const float wob = current == 3 ? ((i / 4) % 2 == 0 ? 1.0f : 0.35f) : 1.0f;   // GLITCH chops it up
            env.lineTo (dropX + u * len, cy - a * wob);
        }
        for (int i = 80; i >= 0; --i)
        {
            const float u = (float) i / 80.0f;
            const float a = std::exp (-u * 2.4f) * hh;
            const float wob = current == 3 ? ((i / 4) % 2 == 0 ? 1.0f : 0.35f) : 1.0f;
            env.lineTo (dropX + u * len, cy + a * wob);
        }
        env.closeSubPath();
        g.setGradientFill (col::orange (pic));
        g.setOpacity (0.55f + 0.45f * flash);
        g.fillPath (env);
        g.setOpacity (1.0f);
        text (g, pic.getRight() - 10.0f, pic.getY() + 7.0f, kImpactNames[current], col::label, 7.5f, W::bold, 1, 1.2f);
    }
    else text (g, dropX + 14.0f, pic.getCentreY() - 5.0f, "no hit: the build just stops on the drop", col::faint, 8.0f, W::regular);
    if (flash > 0.02f)
    {
        g.setColour (juce::Colours::white.withAlpha (flash * 0.18f));
        g.fillRoundedRectangle (pic, 7.0f);
    }

    smallLabel (g, 14.0f, 181.0f, "LEVEL");
    smallLabel (g, 14.0f, 207.0f, "TAIL");
}

// ============================================================================ DrumsPanel
DrumsPanel::Strip::Strip (Elv8AudioProcessor& p, const std::string& n)
    : name (n), on (p.apvts, n + "_on", n == "kick" ? "KICK" : "SNARE"), sound (p.apvts, n + "_sound"),
      level (p.apvts, n + "_level", "LVL"), tone (p.apvts, n + "_tone", "TONE"),
      rate (p.apvts, n + "_rate"), pitchOn (p.apvts, n + "_pitch_on", juce::String::fromUTF8 ("PITCH \xe2\x86\x91")),
      pitch (p.apvts, n + "_pitch")
{
    pitchOn.getProperties().set ("fontSize", 8.5f);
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
      filter (p.apvts, "roll_filter", "FILTER"), pitchSteps (p.apvts, "pitch_steps", { "FREE", "IN TUNE" }),
      lock ([&p] { return p.isLocked (5); }, [&p] (bool b) { p.setLocked (5, b); })
{
    for (int k = 0; k < 2; ++k)
    {
        auto* s = k == 0 ? &kick : &snare;
        for (juce::Component* c : std::initializer_list<juce::Component*> { &s->on, &s->sound, &s->level, &s->tone, &s->rate, &s->load, &s->pitchOn, &s->pitch })
            addAndMakeVisible (c);
        addChildComponent (s->clear);
        s->load.onClick = [this, k] { openChooser (k); };
        s->clear.onClick = [this, k] { proc.clearDrumSample (k); update(); };
    }
    curve.setFontSize (8.5f);
    curve.gap = 3;
    filter.titleSize = 7.0f; filter.valueSize = 8.0f; filter.titleH = 11; filter.valueH = 12;
    mode.setFontSize (8.5f);
    mode.gap = 3;
    pitchSteps.setFontSize (8.0f);
    pitchSteps.gap = 3;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &curve, &mode, &filter, &pitchSteps, &lock }) addAndMakeVisible (c);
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
        s->pitchOn.setBounds (x + 8, 122, 66, 20);
        s->pitch.setBounds (x + 118, 124, 124, 16);
        x += 394;
    }
    curve.setBounds (812, 50, 142, 18);
    mode.setBounds (764, 9, 134, 18);
    filter.setBounds (845, 72, 66, 42);
    pitchSteps.setBounds (812, 128, 142, 18);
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

    // PITCH UP: the UP TO slider dims while it's off, and the little climb picture follows the settings
    for (int k = 0; k < 2; ++k)
    {
        auto& s = k == 0 ? kick : snare;
        const bool on = s.pitchOn.getToggleState();
        s.pitch.setAlpha (on ? 1.0f : 0.35f);
        const auto sig = juce::String ((int) on) + "/" + juce::String (juce::roundToInt (proc.getPlain (s.name + "_pitch"))) + "/"
                       + juce::String (juce::roundToInt (proc.getPlain ("curve"))) + "/" + juce::String (juce::roundToInt (proc.getPlain ("pitch_steps"))) + "/"
                       + juce::String (juce::roundToInt (proc.getPlain ("mode")));
        if (sig != s.shownClimb) { s.shownClimb = sig; repaint (14 + 394 * k, 114, 384, 38); }
    }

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
                                        : "a kick and a snare that speed up and climb into the drop, then stop dead on it", col::muted, 8.5f, W::regular);
    smallLabel (g, 758.0f, 16.0f, "SPEED", 1);
    float x = 14.0f;
    for (int k = 0; k < 2; ++k)
    {
        const juce::Rectangle<float> sr (x, 40.0f, 384.0f, 112.0f);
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
        // PITCH UP: how far it climbs, and a little picture of the hits stepping up the build's curve
        {
            g.setColour (col::edge);
            g.fillRect (x + 8.0f, 114.0f, 368.0f, 1.0f);
            const auto& s = k == 0 ? kick : snare;
            const bool on = s.pitchOn.getToggleState();
            smallLabel (g, x + 84.0f, 129.0f, "UP TO");
            const int amt = juce::roundToInt (proc.getPlain (s.name + "_pitch"));
            text (g, x + 250.0f, 127.0f, "+" + juce::String (amt) + " st", on ? col::acc : col::faint, 9.0f, W::extraBold);
            paintClimb (g, { x + 300.0f, 119.0f, 74.0f, 27.0f }, k);
        }
        // a light that flashes on every hit
        const float fl = k == 0 ? kickFlash : snareFlash;
        g.setColour (col::track.interpolatedWith (col::hi, fl));
        g.fillEllipse (x + 270.0f, 86.0f, 8.0f, 8.0f);
        x += 394.0f;
    }
    smallLabel (g, 812.0f, 30.0f, "THE ROLL");
    smallLabel (g, 812.0f, 120.0f, "PITCH STEPS");
}

void DrumsPanel::paintClimb (juce::Graphics& g, juce::Rectangle<float> r, int which) const
{
    const auto& s = which == 0 ? kick : snare;
    const bool on = s.pitchOn.getToggleState();
    const int amt = juce::roundToInt (proc.getPlain (s.name + "_pitch"));
    const int cv = juce::roundToInt (proc.getPlain ("curve"));
    const bool inTune = proc.getPlain ("pitch_steps") > 0.5f, fall = proc.getPlain ("mode") > 0.5f;
    g.setColour (col::track.withAlpha (0.5f));
    g.fillRoundedRectangle (r, 4.0f);
    // the hits, one bar each, rising (or falling, in a FALL) on the build's curve; flat when PITCH UP is off
    const int hits = 12;
    const float bw = (r.getWidth() - 8.0f) / (float) hits;
    for (int i = 0; i < hits; ++i)
    {
        const float t = ((float) i + 0.5f) / (float) hits;
        const float cu = buildCurve (cv, t);
        float st = on ? (float) amt * (fall ? 1.0f - cu : cu) : 0.0f;
        if (inTune) st = std::floor (st + 0.5f);
        const float v = amt > 0 ? st / 12.0f : 0.0f;
        const float h = 3.0f + (r.getHeight() - 8.0f) * v;
        const juce::Rectangle<float> b (r.getX() + 4.0f + bw * (float) i + 1.0f, r.getBottom() - 4.0f - h, bw - 2.0f, h);
        g.setColour (on ? col::acc.withAlpha (0.45f + 0.55f * (float) (i + 1) / (float) hits) : col::faint.withAlpha (0.5f));
        g.fillRoundedRectangle (b, 1.0f);
    }
}

// ============================================================================ ControllerPanel (FX)
ControllerPanel::ControllerPanel (Elv8AudioProcessor& p) : proc (p)
{
    const auto& defs = paramDefs();
    for (int i = 0; i < kNumControllerParams; ++i)
    {
        auto* k = knobs.add (new Knob (p.apvts, defs[(size_t) i].id, juce::String (defs[(size_t) i].name).toUpperCase()));
        k->titleSize = 8.5f; k->valueSize = 10.0f; k->titleH = 15; k->valueH = 16;
        if (i == 6 || i == 7) k->setBlue();   // the two movers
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
    learn.setBounds (getWidth() - 118, 10, 104, 22);
    const int n = knobs.size(), w = 84, x0 = 40, step = (getWidth() - 2 * x0 - w) / (n - 1);
    for (int i = 0; i < n; ++i) knobs[i]->setBounds (x0 + i * step, 40, w, 84);
}

void ControllerPanel::update()
{
    if (learn.getToggleState() != proc.isLearning()) learn.setToggleState (proc.isLearning(), juce::dontSendNotification);
}

void ControllerPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat());
    panelTitle (g, 14.0f, 14.0f, "FX", "on everything ELV8 plays, and the 8 knobs on your keyboard land here");
    for (int i = 0; i < knobs.size(); ++i)
    {
        const auto kb = knobs[i]->getBounds().toFloat();
        numberBadge (g, { kb.getCentreX() - 34.0f, kb.getBottom() - 15.0f, 14.0f, 13.0f }, i + 1, i >= 6);
    }
    // a divider before the two movers
    const auto a = knobs[5]->getBounds().toFloat(), b = knobs[6]->getBounds().toFloat();
    const float x = (a.getRight() + b.getX()) * 0.5f;
    g.setColour (col::edge);
    g.drawVerticalLine ((int) x, 46.0f, 118.0f);
    smallLabel (g, b.getX() + 10.0f, 36.0f - 9.0f, "MOVEMENT", -1, col::blue);
}
} // namespace elv8::ui
