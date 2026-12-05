// Checks the MANUAL drum roll in the event window with the mouse: dragging the line between two blocks,
// clicking a block for its next rate, a double-click not doing that, and moving the bar taking its blocks along.
// Run under a display (xvfb-run on Linux).
#include "PluginProcessor.h"
#include "gui/Display.h"
#include <cstdio>

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; const bool ok_ = (cond); if (! ok_) ++failures; std::printf ("  %s: ", ok_ ? "ok" : "FAIL"); std::printf (__VA_ARGS__); std::printf ("\n"); } while (0)

template <typename T> static T* findChild (juce::Component& c)
{
    if (auto* t = dynamic_cast<T*> (&c)) return t;
    for (auto* k : c.getChildren()) if (auto* t = findChild<T> (*k)) return t;
    return nullptr;
}

namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }
static void pump (int ms)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    while (juce::Time::getMillisecondCounter() < end)
        if (! juce::detail::dispatchNextMessageOnSystemQueue (true))
            juce::Thread::sleep (2);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    Elv8AudioProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    auto set = [&p] (const std::string& id, float plain)
    {
        auto* prm = p.apvts.getParameter (id);
        prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
    };
    // only the kick on, so its bar is the one lane: 4 bars, beats snap to 1/16 of the build
    for (int k = 0; k < elv8::kNumLayers; ++k) { set (elv8::riserType (k), 0); set (elv8::sweepType (k), 0); }
    set ("kick_on", 1); set ("snare_on", 0); set ("length", 2); set ("roll_mode", 1);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto* d = findChild<elv8::ui::Display> (*ed);
    CHECK (d != nullptr, "the editor has its event window");
    if (d == nullptr) return 1;
    auto paint = [&] { d->createComponentSnapshot (d->getLocalBounds()); };
    paint();

    // where a fraction of the build sits in the event window, on the kick's bar
    const float x0 = 14.0f, span = 778.0f * 0.95f, y = elv8::ui::Display::kLanesY + 8.0f;
    auto at = [&] (float f) { return juce::Point<float> (x0 + span * f, y); };
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    auto ev = [&] (juce::Point<float> pos, juce::Point<float> down, int clicks, bool dragged, juce::ModifierKeys mods = {})
    {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (src, pos, mods, 1.0f, 0, 0, 0, 0, d, d, now, down, now, clicks, dragged);
    };
    auto drag = [&] (float from, float to)
    {
        d->mouseDown (ev (at (from), at (from), 1, false));
        d->mouseDrag (ev (at ((from + to) * 0.5f), at (from), 1, true));
        d->mouseDrag (ev (at (to), at (from), 1, true));
        d->mouseUp (ev (at (to), at (from), 1, true));
        paint();
    };
    auto click = [&] (float f, int clicks = 1)
    {
        d->mouseDown (ev (at (f), at (f), clicks, false));
        d->mouseUp (ev (at (f), at (f), clicks, false));
    };
    auto settle = [&] { pump (juce::MouseEvent::getDoubleClickTimeout() + 150); d->update(); paint(); };

    std::printf ("MANUAL drum roll on the timeline\n");
    drag (0.5f, 0.625f);
    CHECK (std::abs (p.getPlain ("kick_at2") - 62.5f) < 0.01f, "dragging the line before block 2 moves where 1/8 takes over (now %.2f%%)", p.getPlain ("kick_at2"));
    drag (0.625f, 0.97f);
    CHECK (std::abs (p.getPlain ("kick_at2") - 75.0f) < 0.01f, "a line stops at the next one (%.2f%%, block 3 at %.2f%%)", p.getPlain ("kick_at2"), p.getPlain ("kick_at3"));
    // the two lines now sit together at 75%: dragging left takes block 2's, dragging right block 3's
    drag (0.75f, 0.6875f);
    CHECK (std::abs (p.getPlain ("kick_at2") - 68.75f) < 0.01f && std::abs (p.getPlain ("kick_at3") - 75.0f) < 0.01f,
           "two lines on top of each other: a drag to the left takes the earlier one (%.2f%%, %.2f%%)", p.getPlain ("kick_at2"), p.getPlain ("kick_at3"));

    click (0.25f);
    settle();
    CHECK ((int) std::lround (p.getPlain ("kick_rate1")) == 1, "a click on block 1 moves it from 1/4 to 1/8 (now %d)", (int) std::lround (p.getPlain ("kick_rate1")));
    for (int i = 0; i < 3; ++i) { click (0.25f); settle(); }
    CHECK ((int) std::lround (p.getPlain ("kick_rate1")) == 0, "four clicks go round 1/8, 1/16, 1/32 and back to 1/4");

    // a double-click stretches the bar over the build and doesn't change a rate
    set ("kick_out", 50.0f);
    paint();
    click (0.25f, 1);
    d->mouseDown (ev (at (0.25f), at (0.25f), 2, false));
    d->mouseDoubleClick (ev (at (0.25f), at (0.25f), 2, false));
    d->mouseUp (ev (at (0.25f), at (0.25f), 2, false));
    settle();
    CHECK ((int) std::lround (p.getPlain ("kick_rate1")) == 0 && p.getPlain ("kick_out") > 99.9f, "a double-click fills the build and leaves the rate alone");

    // moving the bar takes its blocks with it
    set ("kick_in", 0.0f); set ("kick_out", 50.0f); set ("kick_at2", 12.5f); set ("kick_at3", 25.0f); set ("kick_at4", 37.5f);
    paint();
    drag (0.3125f, 0.5625f);   // grabbed between two lines, so it moves the bar
    CHECK (std::abs (p.getPlain ("kick_in") - 25.0f) < 0.01f && std::abs (p.getPlain ("kick_at2") - 37.5f) < 0.01f && std::abs (p.getPlain ("kick_at4") - 62.5f) < 0.01f,
           "moving the kick's bar moves its blocks too (in %.1f%%, lines %.1f, %.1f, %.1f%%)", p.getPlain ("kick_in"), p.getPlain ("kick_at2"), p.getPlain ("kick_at3"), p.getPlain ("kick_at4"));
    CHECK ((int) std::lround (p.getPlain ("kick_rate1")) == 0, "a drag isn't a click: block 1 keeps its rate");

    // AUTO: the bar is one bar again, no lines to grab and a click changes nothing
    set ("roll_mode", 0);
    set ("kick_in", 0.0f); set ("kick_out", 100.0f);
    paint();
    const float before = p.getPlain ("kick_at2");
    drag (before * 0.01f, 0.9f);
    click (0.1f); settle();
    CHECK (std::abs (p.getPlain ("kick_at2") - before) < 0.01f && (int) std::lround (p.getPlain ("kick_rate1")) == 0,
           "in AUTO the blocks can't be touched (line 2 still at %.1f%%)", p.getPlain ("kick_at2"));

    ed.reset();
    p.releaseResources();
    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
