// The editor at its default size, at 2x, with echoes playing: the strip at rest, its rings and icons set, the Duck & Gate
// card open, and Freeze on, for checking the window's layout by hand against eq1's and reverb1's. Hidden; run it alone with DELAY1_SCREENS set (scripts/check.sh screens).

#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"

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

TEST_CASE ("The window's snapshots: the strip at rest, its rings and icons set, Duck & Gate open, Freeze on", "[.screens]")
{
    Editor host;
    namespace ids = delay1::parameters;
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
    // Tone: the loop's filters after each of four passes, darker tape echoes, then Resonance at 70% on Tone's ring.
    body.setView (delay1::PluginProcessor::View::tone);
    host.set (ids::toneId, 3000.0f);
    host.set (ids::lowCutId, 150.0f);
    playHits (host, 0.8);
    shot (host, "tone");
    host.set (ids::resonanceId, 70.0f);
    playHits (host, 0.8);
    shot (host, "tone-resonance");
    host.set (ids::resonanceId, 0.0f);
    host.set (ids::toneId, 6000.0f);
    host.set (ids::lowCutId, 80.0f);
    body.setView (delay1::PluginProcessor::View::trail);
    view.pointerOnScreen = nullptr;

    host.processor.setFreeze (true);
    playHits (host, 0.8);
    shot (host, "frozen");
    host.processor.setFreeze (false);

    // Taps on: their lane between the input and the first echo.
    host.set (ids::tapsId, 1.0f);
    host.set (ids::tapLevelId (0), 0.5f);
    host.set (ids::tapLevelId (2), 0.7f);
    playHits (host, 0.8);
    shot (host, "taps");
    host.set (ids::tapsId, 0.0f);

    // The rings set: Spread on Time, Wow on Drive, Feel on the wheel's rim; Sync on, Time as a note.
    host.set (ids::spreadId, 12.0f);
    host.set (ids::wowId, 40.0f);
    host.set (ids::driveId, 6.0f);
    host.set (ids::feelId, 6.0f);
    playHits (host, 0.8);
    shot (host, "rings-set");
    host.set (ids::syncId, 1.0f);
    playHits (host, 0.8);
    shot (host, "synced");
    host.set (ids::syncId, 0.0f);
    // Dual, with its channel switch over the wheel.
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::dual));
    playHits (host, 0.8);
    shot (host, "dual");
    // Ping-Pong: Cross on Feedback's ring at 60%, Start Side's icon over Feedback pointing right.
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::pingPong));
    host.set (ids::crossId, 60.0f);
    host.set (ids::startSideId, 1.0f);
    playHits (host, 0.8);
    shot (host, "ping-pong-cross");
    // Pitch up a fifth with Mirror, in the loop.
    host.set (ids::pitchId, 7.0f);
    host.set (ids::pitchMirrorId, 1.0f);
    playHits (host, 0.8);
    shot (host, "pitch-mirror");
    host.set (ids::pitchMirrorId, 0.0f);
    host.set (ids::pitchId, 0.0f);
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::single));

    // Duck & Gate: Duck on Mix's ring brings X, power and » over Mix; » opens the card, in Trail and in Field.
    host.set (ids::duckId, 40.0f);
    host.set (ids::gateId, 1.0f);
    host.set (ids::gateHoldId, 120.0f);
    playHits (host, 0.8);
    shot (host, "duck-on");
    body.duckGateIcons().setOpen (true);
    playHits (host, 1.2);
    shot (host, "duck-gate-open");
    body.setView (delay1::PluginProcessor::View::field);
    playHits (host, 1.2);
    shot (host, "duck-gate-open-field");
    body.duckGateIcons().setOpen (false);
}
