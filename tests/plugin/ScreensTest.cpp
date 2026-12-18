// The editor at its default size, at 2x, with echoes playing: the advanced row closed, open, and Freeze on, for checking
// the window's layout by hand against eq1's. Hidden; run it alone with DELAY1_SCREENS set (scripts/check.sh screens).

#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/HelpStrip.h"
#include "plugkit/ui/staple/Help.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

using Editor = harness::OpenEditor<host::TemporaryProcessor>;

namespace
{

// Hits into the main input, every 0.5 s a 440 Hz tone dying over a tenth of a second, block by block, the editor's
// tick taking the level feed as it comes.
void playHits (Editor& host, double seconds)
{
    constexpr int block = 960;
    host.processor.prepareToPlay (48000.0, block);
    const int mainChannels = host.processor.getMainBusNumInputChannels();
    juce::AudioBuffer<float> buffer (std::max (host.processor.getTotalNumInputChannels(), host.processor.getTotalNumOutputChannels()), block);
    juce::MidiBuffer midi;
    for (int b = 0, n = 0; b < static_cast<int> (seconds * 50.0); ++b)
    {
        buffer.clear();
        for (int i = 0; i < block; ++i, ++n)
        {
            const double t = n / 48000.0;
            const double hit = 0.5 * std::exp (-std::fmod (t, 0.5) / 0.1) * std::sin (2.0 * std::numbers::pi * 440.0 * t);
            for (int ch = 0; ch < mainChannels; ++ch)
                buffer.setSample (ch, i, static_cast<float> (hit));
        }
        host.processor.processBlock (buffer, midi);
        host.settle (20);
    }
}

void shot (Editor& host, const juce::String& name)
{
    host.settle (200);
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, name, {}, 2.0f);
}

} // namespace

TEST_CASE ("The window's snapshots: Advanced closed, Advanced open, Freeze on", "[.screens]")
{
    Editor host;
    auto& body = dynamic_cast<delay1::PluginEditor&> (*host.editor).body();
    host.settle();

    playHits (host, 1.6);
    // At rest the view shows its echoes and handles alone; the pointer over it brings its hints in.
    auto& view = body.visualizer();
    view.pointerOnScreen = [] { return juce::Point<int> (-10000, -10000); };
    shot (host, "closed");
    view.pointerOnScreen = [&view] { return view.getScreenBounds().getCentre(); };
    playHits (host, 0.6);
    shot (host, "closed-hovered");
    body.setView (delay1::PluginProcessor::View::field);
    playHits (host, 0.6);
    shot (host, "field-hovered");
    view.pointerOnScreen = [] { return juce::Point<int> (-10000, -10000); };
    playHits (host, 0.6);
    shot (host, "field-rest");
    // Tone: the loop's filters after each of four passes, darker tape echoes (Tone at 3 kHz), its Tone handle hovered.
    body.setView (delay1::PluginProcessor::View::tone);
    host.set (delay1::parameters::toneId, 3000.0f);
    host.set (delay1::parameters::lowCutId, 150.0f);
    playHits (host, 0.8);
    shot (host, "tone");
    {
        const auto at = view.toneControl().centre();
        view.toneControl().mouseEnter (harness::mouseEvent (view.toneControl(), view.toneControl().getLocalPoint (&view, at), {}, at));
        playHits (host, 0.2);
        shot (host, "tone-hovered");
        view.toneControl().mouseExit (harness::mouseEvent (view.toneControl(), {}, {}, {}));
    }
    // Resonance at 70%: the curve peaks at Tone's frequency, higher after each pass.
    host.set (delay1::parameters::resonanceId, 70.0f);
    playHits (host, 0.8);
    shot (host, "tone-resonance");
    body.setExpanded (true);
    playHits (host, 0.2);
    shot (host, "tone-resonance-advanced");
    body.setExpanded (false);
    host.set (delay1::parameters::resonanceId, 0.0f);
    host.set (delay1::parameters::toneId, 6000.0f);
    host.set (delay1::parameters::lowCutId, 80.0f);
    body.setView (delay1::PluginProcessor::View::trail);
    view.pointerOnScreen = nullptr;

    body.setExpanded (true);
    playHits (host, 1.2);
    shot (host, "advanced-open");

    body.setExpanded (false);
    host.processor.setFreeze (true);
    playHits (host, 0.8);
    shot (host, "frozen");
    host.processor.setFreeze (false);

    // Taps on: their lane between the input and the first echo, the pattern again after each echo; then one hovered,
    // with its pill.
    host.set (delay1::parameters::tapsId, 1.0f);
    host.set (delay1::parameters::tapLevelId (0), 0.5f);
    host.set (delay1::parameters::tapLevelId (2), 0.7f);
    playHits (host, 0.8);
    shot (host, "taps");
    {
        auto& lane = view.tapLane();
        const auto top = lane.topOf (1) - lane.getPosition().toFloat();
        lane.mouseMove (harness::mouseEvent (lane, top, {}, top));
        playHits (host, 0.2);
        shot (host, "taps-hovered");
        lane.mouseExit (harness::mouseEvent (lane, top, {}, top));
    }
    host.set (delay1::parameters::tapsId, 0.0f);

    // The rings set: Spread on Time, Width on Mix and Low Cut on Tone; then Dual, with its channel switch right of Sync.
    host.set (delay1::parameters::spreadId, 12.0f);
    host.set (delay1::parameters::widthId, 60.0f);
    host.set (delay1::parameters::lowCutId, 300.0f);
    playHits (host, 0.8);
    shot (host, "rings-set");
    host.set (delay1::parameters::delayModeId, static_cast<float> (delay1::DelayMode::dual));
    playHits (host, 0.8);
    shot (host, "rings-dual");
    // Ping-Pong: Cross on Feedback's ring at 60%, starting on the right; then the advanced row, with Start beside Time
    // Change.
    host.set (delay1::parameters::delayModeId, static_cast<float> (delay1::DelayMode::pingPong));
    host.set (delay1::parameters::crossId, 60.0f);
    host.set (delay1::parameters::startSideId, 1.0f);
    playHits (host, 0.8);
    shot (host, "ping-pong-cross");
    body.setExpanded (true);
    playHits (host, 0.8);
    shot (host, "ping-pong-cross-advanced");
    // Pitch up a fifth in the loop, then In Loop off.
    host.set (delay1::parameters::pitchId, 7.0f);
    playHits (host, 0.8);
    shot (host, "pitch-in-loop");
    host.set (delay1::parameters::pitchInLoopId, 0.0f);
    playHits (host, 0.8);
    shot (host, "pitch-out-of-loop");
    // Mirror on: the right side shifts down a fifth.
    host.set (delay1::parameters::pitchInLoopId, 1.0f);
    host.set (delay1::parameters::pitchMirrorId, 1.0f);
    playHits (host, 0.8);
    shot (host, "pitch-mirror");
    host.set (delay1::parameters::pitchMirrorId, 0.0f);
    host.set (delay1::parameters::pitchId, 0.0f);
    host.set (delay1::parameters::pitchInLoopId, 1.0f);
    body.setExpanded (false);
    host.set (delay1::parameters::delayModeId, static_cast<float> (delay1::DelayMode::single));
    // Tone's band ring with Tone down as well, then Low Cut Off, then both Off.
    host.set (delay1::parameters::toneId, 3000.0f);
    playHits (host, 0.8);
    shot (host, "tone-band-both");
    host.set (delay1::parameters::lowCutId, 20.0f);
    playHits (host, 0.8);
    shot (host, "tone-band-low-off");
    host.set (delay1::parameters::toneId, 20000.0f);
    playHits (host, 0.8);
    shot (host, "tone-band-both-off");

    // Duck & Gate open beside Mix, Duck up and the Gate on, in Trail and in Field.
    host.set (delay1::parameters::duckId, 40.0f);
    host.set (delay1::parameters::gateId, 1.0f);
    body.mainRow().showPanel (body.mixControl(), true, false);
    playHits (host, 1.2);
    shot (host, "duck-gate-open");
    body.setView (delay1::PluginProcessor::View::field);
    playHits (host, 1.2);
    shot (host, "duck-gate-open-field");
    // Tone, with the slide-out open over it as in the other views.
    body.setView (delay1::PluginProcessor::View::tone);
    playHits (host, 1.2);
    shot (host, "duck-gate-open-tone");
    body.setView (delay1::PluginProcessor::View::field);
    body.setExpanded (true);
    playHits (host, 1.2);
    shot (host, "duck-gate-open-advanced");
}

TEST_CASE ("Snapshots: the help strip under the pointer on the controls that gained a line", "[.screens]")
{
    Editor host;
    host.settleAnimations();
    auto* strip = harness::findChild<plugkit::ui::HelpStrip> (*host.editor);
    REQUIRE (strip != nullptr);
    for (const auto* title : { "Output Meter", "View", "Feedback", "Time", "Low Cut", "Tone", "Style", "Delay Mode" })
    {
        // The control whose own line has that title, as the pointer over it shows.
        auto* control = harness::findChild<juce::Component> (*host.editor, [title] (juce::Component& c) {
            return staple::helpTextOf (c).isNotEmpty() && staple::helpAt (&c).title == title;
        });
        REQUIRE (control != nullptr);
        strip->showHelpOf (control);
        if (juce::String (title) == "Output Meter")
            CHECK (strip->shown().text.endsWith ("dBFS"));
        host.settle();
        harness::writeSnapshot (*host.editor, juce::String ("help-") + juce::String (title).toLowerCase().replace (" ", "-"), {}, 2.0f);
    }
}
