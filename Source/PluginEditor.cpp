#include "PluginEditor.h"

using namespace elv8;
using namespace elv8::ui;

Elv8AudioProcessorEditor::Elv8AudioProcessorEditor (Elv8AudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      mode (p.apvts, "mode", { juce::String (juce::CharPointer_UTF8 ("BUILD  \xe2\x86\x91")), juce::String (juce::CharPointer_UTF8 ("FALL  \xe2\x86\x93")) }),
      input (p.apvts, "in_gain", "INPUT"), output (p.apvts, "out_gain", "OUTPUT"),
      presetBar (p), display (p), trigger (p), risers (p, false), sweeps (p, true), motion (p), drums (p), launch (p), controller (p),
      buildLock ([&p] { return p.isLocked (0); }, [&p] (bool b) { p.setLocked (0, b); })
{
    setLookAndFeel (&lnf);
    board.setLookAndFeel (&lnf);
    tooltips.setLookAndFeel (&lnf);
    addAndMakeVisible (board);
    Learnable::host() = this;

    for (juce::Component* c : std::initializer_list<juce::Component*> { &mode, &input, &output, &presetBar, &display, &trigger,
                                                                         &risers, &sweeps, &motion, &drums, &launch, &controller, &buildLock })
        board.addAndMakeVisible (c);
    board.addAndMakeVisible (overlay);

    mode.setFontSize (12.0f);
    mode.gap = 4;
    for (auto* b : mode.buttons) b->getProperties().set ("radius", 8.0);
    for (auto* k : { &input, &output }) { k->titleSize = 7.5f; k->valueSize = 8.5f; k->titleH = 12; k->valueH = 13; }
    buildLock.setTooltip ("LOCK: RANDOMISE leaves LENGTH and CURVE alone while it's locked.");

    mode.setBounds (504, 22, 140, 32);
    input.setBounds (834, 4, 58, 68);
    output.setBounds (910, 4, 58, 68);
    presetBar.setBounds (16, 82, 968, 26);
    display.setBounds (16, 118, 968, 256);
    buildLock.setBounds (964, 120, 14, 16);
    trigger.setBounds (16, 384, 968, 44);
    risers.setBounds (16, 438, 312, 232);
    sweeps.setBounds (338, 438, 312, 232);
    motion.setBounds (660, 438, 324, 232);
    drums.setBounds (16, 680, 968, 120);
    launch.setBounds (16, 810, 540, 132);
    controller.setBounds (566, 810, 418, 132);
    overlay.setBounds (0, 0, designW, designH);

    // the ELV8 logo opens About: the version, and how to use ELV8 with a MIDI controller
    logoHotspot.setTooltip ("About ELV8: the version, and how to use ELV8 with a MIDI controller.");
    logoHotspot.onClick = [this] { if (about != nullptr) about->show(); };
    logoHotspot.setBounds (16, 6, 214, 70);
    board.addAndMakeVisible (logoHotspot);
    about = std::make_unique<mcea::AboutSplash> (makeAboutInfo());
    about->setBounds (0, 0, designW, designH);
    board.addChildComponent (*about);

    setResizable (true, true);
    setResizeLimits (designW * 5 / 10, designH * 5 / 10, designW * 2, designH * 2);
    getConstrainer()->setFixedAspectRatio ((double) designW / designH);
    setSize (designW * 9 / 10, designH * 9 / 10);
    shownMap.fill (-2);
    startTimerHz (30);
}

Elv8AudioProcessorEditor::~Elv8AudioProcessorEditor()
{
    stopTimer();
    if (Learnable::host() == this) Learnable::host() = nullptr;
    tooltips.setLookAndFeel (nullptr);
    board.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void Elv8AudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / designW;
    board.setBounds (0, 0, designW, designH);
    board.setTransform (juce::AffineTransform::scale (s));
}

void Elv8AudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (col::bg); }

juce::String Elv8AudioProcessorEditor::hoverText() const
{
    auto* c = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    if (c == nullptr || ! board.isParentOf (c)) return {};
    for (; c != nullptr && c != &board && c != this; c = c->getParentComponent())
        if (auto* t = dynamic_cast<juce::TooltipClient*> (c))
        {
            auto s = t->getTooltip();
            if (s.isNotEmpty()) return s;
        }
    return {};
}

void Elv8AudioProcessorEditor::learnMenu (const std::string& id, juce::Component& target)
{
    const auto* d = findDef (id);
    if (d == nullptr) return;
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (d->name).toUpperCase());
    const int cc = proc.ccFor (id);
    m.addItem (1, "MIDI learn: turn a knob to move this");
    if (cc >= 0) m.addItem (2, "Forget CC " + juce::String (cc));
    if (id == "go" || id == "trig_note") m.addItem (4, "Learn the GO key: play a key or pad");
    m.addSeparator();
    m.addItem (3, "Clear all MIDI learn");
    juce::Component::SafePointer<Elv8AudioProcessorEditor> safe (this);
    const juce::String pid (id);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target), [safe, pid] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) safe->proc.learnFor (pid);
        if (r == 2) safe->proc.forget (pid);
        if (r == 3) safe->proc.clearMidiMap();
        if (r == 4) safe->proc.learnGoKey (true);
        safe->overlay.repaint();
    });
}

void Elv8AudioProcessorEditor::timerCallback()
{
    presetBar.refresh();
    display.update();
    trigger.update();
    risers.update();
    sweeps.update();
    motion.update();
    drums.update();
    launch.update();
    controller.update();

    auto& e = proc.getEngine();
    const juce::String t1 = juce::String (e.bpm.load(), 1);
    const juce::String sig = juce::String (e.sigNum.load()) + "/" + juce::String (e.sigDen.load());
    const bool sync = e.hostSync.load();
    auto i = hoverText();
    if (i.isEmpty())
        i = proc.isLearning() ? "MIDI LEARN is on: click a control, then turn a knob on your keyboard. Press MIDI again when you're done."
                              : "Pick risers, sweeps and the drum roll, drag their bars to set where each one plays, then hit GO. Everything lands on the drop.";
    if (t1 != tempoText || sync != tempoSync || sig != sigText) { tempoText = t1; tempoSync = sync; sigText = sig; board.repaint (680, 18, 130, 44); }
    if (i != info) { info = i; board.repaint (16, 952, 968, 24); }

    // MIDI learn marks
    bool changed = proc.isLearning() != learning || proc.getLearnTarget() != learnTarget;
    learning = proc.isLearning(); learnTarget = proc.getLearnTarget();
    if (learning)
        for (const auto& d : paramDefs())
        {
            const int idx = (int) (&d - paramDefs().data());
            const int cc = proc.ccFor (d.id);
            if (idx < 128 && shownMap[(size_t) idx] != cc) { shownMap[(size_t) idx] = cc; changed = true; }
        }
    if (changed) overlay.repaint();
}

void Elv8AudioProcessorEditor::LearnOverlay::paint (juce::Graphics& g)
{
    if (! ed.learning) return;
    const auto& defs = paramDefs();
    const int target = ed.learnTarget;
    for (auto* l : Learnable::all())
    {
        if (! l->comp.isShowing() || ! ed.board.isParentOf (&l->comp)) continue;
        const auto r = getLocalArea (&l->comp, l->comp.getLocalBounds()).toFloat().expanded (1.5f);
        const bool isTarget = target >= 0 && target < (int) defs.size() && defs[(size_t) target].id == l->learnId;
        g.setColour (col::acc.withAlpha (isTarget ? 0.25f : 0.06f));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (col::acc.withAlpha (isTarget ? 1.0f : 0.55f));
        g.drawRoundedRectangle (r, 5.0f, isTarget ? 1.6f : 1.0f);
        const int cc = ed.proc.ccFor (l->learnId);
        const juce::String tag = isTarget ? juce::String ("TURN A KNOB") : (cc >= 0 ? "CC " + juce::String (cc) : juce::String());
        if (tag.isNotEmpty())
        {
            const auto f = LnF::inter (W::bold, 6.5f, 0.6f);
            const float tw = juce::GlyphArrangement::getStringWidth (f, tag) + 8.0f;
            const juce::Rectangle<float> tr (r.getRight() - tw, r.getY() - 5.0f, tw, 11.0f);
            g.setColour (col::acc);
            g.fillRoundedRectangle (tr, 3.0f);
            text (g, tr.getCentreX(), tr.getY() + 1.5f, tag, col::onInk, 6.5f, W::bold, 0, 0.6f);
        }
    }
}

mcea::AboutInfo Elv8AudioProcessorEditor::makeAboutInfo()
{
    mcea::AboutInfo i;
    i.name = "ELV8";
    i.tagline = "Build-to-the-drop engine";
    i.version = JucePlugin_VersionString;
    // the logo as it sits at the top left (the word, its level bars and ELEVATE), centred in the card
    i.drawLogo = [] (juce::Graphics& g, juce::Rectangle<float> box)
    {
        const juce::Rectangle<float> logo (22.0f, 12.0f, 176.0f, 58.0f);
        juce::Graphics::ScopedSaveState s (g);
        g.addTransform (juce::AffineTransform::translation (box.getCentreX() - logo.getCentreX(), box.getCentreY() - logo.getCentreY()));
        drawWordmark (g, 24.0f, 14.0f, 38.0f);
        text (g, 25.0f, 60.0f, "ELEVATE", col::label, 7.5f, W::bold, -1, 5.0f);
    };
    juce::StringArray eight;
    for (size_t k = 0; k < 8 && k < paramDefs().size(); ++k) eight.add (paramDefs()[k].name);
    i.tips = mcea::standardMidiTips ("ELV8", eight,
        "Press MIDI at the top, click a control, then turn a knob, fader or button on your controller. Or right-click any control and pick MIDI learn.",
        "Right-click a control to forget its knob, or pick Clear all MIDI learn.");
    auto& s = i.style;
    s.card = col::panel; s.edge = col::edge;
    s.ink = col::ink; s.label = col::label; s.muted = col::muted;
    s.heading = col::acc; s.accentLo = col::lo; s.accentHi = col::hi;
    s.font = [] (mcea::AboutWeight w, float size, float tracking)
    {
        const W ew = w == mcea::AboutWeight::regular ? W::regular : w == mcea::AboutWeight::medium ? W::medium
                   : w == mcea::AboutWeight::bold ? W::bold : W::extraBold;
        return LnF::inter (ew, size, tracking);
    };
    s.drawCompanyLogo = [] (juce::Graphics& g, float cx, float cy) { drawCompanyLogo (g, cx, cy, 9.0f); };
    return i;
}

void Elv8AudioProcessorEditor::paintBoard (juce::Graphics& g)
{
    // a warm glow behind the wordmark
    {
        juce::ColourGradient glow (col::lo.withAlpha (0.16f), 90.0f, 30.0f, col::bg.withAlpha (0.0f), 420.0f, 120.0f, true);
        g.setGradientFill (glow);
        g.fillRect (0, 0, designW, 110);
    }
    drawWordmark (g, 24.0f, 14.0f, 38.0f);
    text (g, 25.0f, 60.0f, "ELEVATE", col::label, 7.5f, W::bold, -1, 5.0f);

    text (g, 262.0f, 18.0f, "BUILD-TO-THE-DROP ENGINE", col::ink, 10.0f, W::extraBold, -1, 2.6f);
    g.setGradientFill (col::orange ({ 262.0f, 35.0f, 98.0f, 2.0f }));
    g.fillRoundedRectangle (262.0f, 35.0f, 98.0f, 2.0f, 1.0f);
    text (g, 262.0f, 44.0f, "risers  +  sweeps  +  drum rolls  +  falls", col::muted, 8.5f, W::regular);

    smallLabel (g, 504.0f, 9.0f, "MODE");
    text (g, 504.0f, 60.0f, "fall = the build in reverse, out of a drop", col::muted, 7.5f, W::regular);

    smallLabel (g, 680.0f, 9.0f, "TEMPO");
    {
        const juce::Rectangle<float> tb (680.0f, 20.0f, 128.0f, 36.0f);
        g.setColour (col::panel2);
        g.fillRoundedRectangle (tb, 8.0f);
        g.setColour (col::edge);
        g.drawRoundedRectangle (tb.reduced (0.5f), 8.0f, 1.0f);
        g.setColour (tempoSync ? col::acc : col::muted);
        g.fillEllipse (690.0f, 28.0f, 6.0f, 6.0f);
        const float bx = text (g, 701.0f, 22.5f, tempoText, col::ink, 12.0f, W::bold);
        text (g, bx + 4.0f, 25.0f, "BPM", col::ink, 9.0f, W::bold);
        text (g, 690.0f, 42.0f, (tempoSync ? "HOST  " : "INTERNAL  ") + sigText, col::muted, 6.5f, W::bold, -1, 1.8f);
    }

    // info bar
    {
        const juce::Rectangle<float> r (16.0f, 952.0f, 968.0f, 24.0f);
        g.setColour (col::panel);
        g.fillRoundedRectangle (r, 7.0f);
        g.setColour (col::edge);
        g.drawRoundedRectangle (r.reduced (0.5f), 7.0f, 1.0f);
        g.setColour (col::acc);
        g.fillEllipse (28.0f, 961.0f, 6.0f, 6.0f);
        g.setColour (col::ink);
        g.setFont (LnF::inter (W::regular, 9.0f));
        g.drawFittedText (info, r.withTrimmedLeft (26.0f).withTrimmedRight (12.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
    }

    drawCompanyLogo (g, 500.0f, 992.0f, 9.0f);
    text (g, 984.0f, 987.0f, "v" JucePlugin_VersionString, col::muted, 7.0f, W::bold, 1, 1.6f);
}
