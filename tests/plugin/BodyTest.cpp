// The editor's body: the controls up front and in the main panel, each on its host parameter and titled for a screen
// reader. Time follows Sync and Dual. The footer holds mode choices. The visualizer view is session state.
// Spread is available in Single and the Gate reads Off while disabled.
// The graph also exposes Time, Feedback and Width drags.

#include "Parameters.h"
#include "PluginEditor.h"
#include "plugkit/ui/display/DisplayGeometry.h"
#include "TemporaryProcessor.h"
#include "delay1/Tap.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/Accessibility.h"
#include "plugkit/ui/KeyMeter.h"
#include "plugkit/ui/PresetBrowser.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

using Catch::Matchers::WithinAbs;
using Editor = harness::OpenEditor<host::TemporaryProcessor>;
namespace ids = delay1::parameters;
using View = delay1::PluginProcessor::View;

namespace
{

delay1::PluginEditor& editorOf (Editor& host) { return dynamic_cast<delay1::PluginEditor&> (*host.editor); }
delay1::Body& bodyOf (Editor& host) { return editorOf (host).body(); }

// A Note Value's choice, as its host parameter holds it.
int noteIndex (plugkit::NoteLength length, plugkit::NoteFeel feel = plugkit::NoteFeel::straight)
{
    return plugkit::noteValueIndex ({ length, feel }, delay1::noteValueCount);
}
float noteChoice (plugkit::NoteLength length, plugkit::NoteFeel feel = plugkit::NoteFeel::straight)
{
    return static_cast<float> (noteIndex (length, feel));
}

// A press and a release at the centre of target, as the mouse makes them (Button's own are protected).
void click (juce::Component& target)
{
    const auto at = target.getLocalBounds().toFloat().getCentre();
    target.mouseDown (harness::mouseEvent (target, at, juce::ModifierKeys::leftButtonModifier, at));
    target.mouseUp (harness::mouseEvent (target, at, {}, at));
}

// A drag on target from one point to another: one press, one move and one release.
void drag (juce::Component& target, juce::Point<float> from, juce::Point<float> to)
{
    target.mouseDown (harness::mouseEvent (target, from, juce::ModifierKeys::leftButtonModifier, from));
    target.mouseDrag (harness::mouseEvent (target, to, juce::ModifierKeys::leftButtonModifier, from));
    target.mouseUp (harness::mouseEvent (target, to, {}, from));
}

// Plays seconds of hits into the main input as a host would, block by block: every 0.5 s a 440 Hz tone at -6 dBFS that
// dies away over a tenth of a second, with a 60 Hz tone at sidechain (a gain) on the Sidechain. Each 20 ms block lets
// the editor's tick take the level feed as it comes.
void playHits (Editor& host, double seconds, double sidechain = 0.0)
{
    constexpr int block = 960;
    host.processor.prepareToPlay (48000.0, block);
    const int mainChannels = host.processor.getMainBusNumInputChannels();
    const int keyChannels = host.processor.getChannelCountOfBus (true, 1);
    juce::AudioBuffer<float> buffer (std::max (host.processor.getTotalNumInputChannels(), host.processor.getTotalNumOutputChannels()), block);
    juce::MidiBuffer midi;
    for (int b = 0, n = 0; b < static_cast<int> (seconds * 50.0); ++b)
    {
        buffer.clear();
        for (int i = 0; i < block; ++i, ++n)
        {
            const double t = n / 48000.0;
            const double hit = 0.5 * std::exp (-std::fmod (t, 0.5) / 0.1) * std::sin (2.0 * std::numbers::pi * 440.0 * t);
            const double key = sidechain * std::sin (2.0 * std::numbers::pi * 60.0 * t);
            for (int ch = 0; ch < mainChannels; ++ch)
                buffer.setSample (ch, i, static_cast<float> (hit));
            for (int ch = 0; ch < keyChannels; ++ch)
                buffer.setSample (mainChannels + ch, i, static_cast<float> (key));
        }
        host.processor.processBlock (buffer, midi);
        host.settle (20);
    }
}

// Closes the editor and opens a new one on the same processor, as a host does.
void reopen (Editor& host)
{
    host.editor.reset (host.processor.createEditor());
    host.editor->addToDesktop (0);
    host.editor->setVisible (true);
    host.settle();
}

juce::MemoryBlock savedSession (juce::AudioProcessor& processor)
{
    juce::MemoryBlock state;
    processor.getStateInformation (state);
    return state;
}

// Takes the Sidechain away, as a host with none connected does.
void removeSidechain (Editor& host)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::stereo());
    layout.inputBuses.add (juce::AudioChannelSet::disabled());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    REQUIRE (host.processor.setBusesLayout (layout));
}

// The window at its default size, at 100%, for check.sh screens (DELAY1_SCREENS).
void writeShot (Editor& host, const juce::String& name)
{
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, name, {}, 1.0f);
}

} // namespace

TEST_CASE ("Up front: Time with Tap and Sync, Feedback and Width, Drive, Gate, and Freeze on the view, each titled and with its hint")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    for (const auto* title : { "Note Value Left", "Feedback", "Width", "Tone", "Drive", "Pitch" })
    {
        CAPTURE (title);
        host.showing<staple::Knob> (title);
    }
    for (const auto* title : { "Sync", "Tap tempo", "Freeze", "Global Bypass", "Gate controls", "View", "Trail", "Field", "Tone",
                               "Style", "Delay Mode" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }
    // What each control does is its help, which the help strip shows (Pat's plan of 2026-12-13): no hint line under it.
    const auto helpOf = [&body] (juce::Component& c) { return staple::helpAt (&c, &body).text; };
    CHECK (helpOf (body.timeControl().knob()).contains ("Spread"));
    CHECK (helpOf (body.feedbackControl()).contains ("first echo"));
    CHECK (helpOf (body.feedbackControl()).contains ("sustain"));
    CHECK (helpOf (body.labelledKnob (ids::widthId).knob()).containsIgnoreCase ("duck"));
    CHECK (helpOf (body.labelledKnob (ids::toneId).knob()).contains ("Resonance"));
    CHECK (helpOf (body.labelledKnob (ids::driveId).knob()).containsIgnoreCase ("wow"));
    CHECK (helpOf (body.ring (ids::wowId)).isNotEmpty());
    CHECK (helpOf (body.labelledKnob (ids::diffuseId).knob()) == "Smears each repeat a little more, from crisp echoes to a wash.");
    CHECK (helpOf (body.labelledKnob (ids::pitchId).knob()) == "Shifts the repeats up or down, in semitones.");
    CHECK (helpOf (body.pitchLoopButton()).startsWith ("In the loop, each repeat shifts again"));
    auto& panel = body.duckGatePanel();
    CHECK (helpOf (panel.threshold()).containsIgnoreCase ("key"));
    CHECK (helpOf (panel.firstKnob()).containsIgnoreCase ("gate"));
    CHECK (helpOf (body.syncButton()).startsWith ("Locks Time to the beat"));
    CHECK (helpOf (body.tapButton()).contains ("both channels"));
    CHECK (helpOf (body.freezeButton()).startsWith ("Holds the echoes"));
    CHECK (helpOf (body.gateButton()).containsIgnoreCase ("gate"));
    CHECK (staple::helpAt (&editorOf (host).footer().keySelector().chip()).text.containsIgnoreCase ("duck"));
    CHECK (helpOf (*body.duckGateTab().openButton()).containsIgnoreCase ("gate"));
    for (juce::Button* b : { static_cast<juce::Button*> (&body.syncButton()), static_cast<juce::Button*> (&body.tapButton()),
                             static_cast<juce::Button*> (&body.freezeButton()), static_cast<juce::Button*> (&body.gateButton()) })
        CHECK (b->getTooltip().isEmpty());
    // The defaults read as the spec has them.
    CHECK (body.timeControl().valueText() == "1/8 dotted");
    CHECK (body.timeControl().satelliteValueText() == "40%");
    CHECK (body.labelledKnob (ids::widthId).valueText() == "100%");
    REQUIRE (editorOf (host).footer().outputPopover().mixKnob() != nullptr);
    CHECK_THAT (editorOf (host).footer().outputPopover().mixKnob()->getValue(), WithinAbs (30.0, 0.01));
    CHECK (body.labelledKnob (ids::toneId).valueText() == "6.00 kHz");
    // Time, Drive, Width and Tone rings, titled as their parameters, each with its help.
    for (const auto* id : { ids::spreadId, ids::crossId, ids::duckId, ids::wowId, ids::lowCutId })
    {
        CAPTURE (id);
        CHECK (body.ring (id).isShowing() == (juce::String (id) != ids::crossId));
        CHECK (body.ring (id).getTitle() == host.parameter (id).getName (64));
        CHECK_FALSE (helpOf (body.ring (id)).startsWith (body.ring (id).getTitle() + ","));
    }
    CHECK (helpOf (body.ring (ids::spreadId)).endsWith ("in Single mode."));
    CHECK (helpOf (body.ring (ids::duckId)).isNotEmpty());
    CHECK (helpOf (body.ring (ids::lowCutId)).startsWith ("Remove bass from each repeat."));
    CHECK (body.labelledKnob (ids::feelId).isShowing());
    // Gate waits, closed, above Width.
    CHECK_FALSE (panel.isShowing());
    CHECK (editorOf (host).footer().timeChangeSelector().isShowing());
    CHECK_FALSE (body.channelSwitch().isShowing());
    // Time rises into the curved strip, with the visualizer behind the shoulder.
    const auto& slab = body.controlStrip();
    CHECK (slab.getBottom() == body.getHeight());
    CHECK (std::abs (slab.getBounds().getCentreX() - body.getLocalBounds().getCentreX()) <= 1);
    CHECK (slab.bulgeHeight() > 0.0f);
    CHECK (body.visualizer().getBottom() == staple::ControlStrip::displayBottom (slab.getBounds(), body.timeControl().knob().getDiameter()));
    CHECK (body.visualizer().getY() < slab.getY());
    // One meter at the right edge, Out: the key's level is in the Gate's fader.
    CHECK (body.outputMeter().getBottom() <= slab.getY());
    CHECK (body.outputMeter().getX() >= body.visualizer().getRight());
    CHECK (harness::findChild<plugkit::ui::KeyMeter> (body) == nullptr);
    CHECK (body.viewSwitch().getParentComponent() == &body.visualizer());
    CHECK (body.visualizer().getLocalBounds().contains (body.viewSwitch().getBounds()));
    // The visualizer knows how much the slab covers, and in Field its floor's front (the Width arrows, the L and R
    // corners) stands above the slab, closed and open.
    CHECK (body.visualizer().coveredBottom() == staple::ControlStrip::coveredDisplay (body.timeControl().knob().getDiameter()));
    body.setView (View::field);
    for (const bool open : { false, true })
    {
        CAPTURE (open);
        body.duckGateTab().setOpen (open);
        host.settle();
        CHECK (body.visualizer().openArea().getBottom() + static_cast<float> (body.visualizer().getY()) <= static_cast<float> (slab.getY()));
        for (const bool right : { false, true })
            CHECK (body.visualizer().widthArrow (right).y + static_cast<float> (body.visualizer().getY()) < static_cast<float> (slab.getY()));
    }
}

TEST_CASE ("Tone's ring lights the band of the echoes you hear, from Low Cut up to Tone, open where a cut is Off")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& ring = body.ring (ids::lowCutId);
    CHECK (ring.getFill() == staple::ParameterRing::Fill::band);
    // On one 20 Hz to 20 kHz log scale, each corner sits at log10 (Hz / 20) / 3 of the sweep.
    const auto at = [] (double hz) { return std::log10 (hz / 20.0) / 3.0; };
    host.set (ids::lowCutId, 200.0f);
    host.set (ids::toneId, 2000.0f);
    host.settle();
    CHECK_THAT (ring.filled().getStart(), WithinAbs (at (200.0), 1.0e-3));
    CHECK_THAT (ring.filled().getEnd(), WithinAbs (at (2000.0), 1.0e-3));
    // Low Cut Off opens the bottom, Tone Off the top.
    host.set (ids::lowCutId, 20.0f);
    host.settle();
    CHECK_THAT (ring.filled().getStart(), WithinAbs (0.0, 1.0e-3));
    host.set (ids::toneId, 20000.0f);
    host.settle();
    CHECK_THAT (ring.filled().getEnd(), WithinAbs (1.0, 1.0e-3));
    // The ring sets Low Cut, not Tone.
    ring.setValue (500.0, juce::sendNotificationSync);
    CHECK_THAT (host.parameter (ids::lowCutId).convertFrom0to1 (host.parameter (ids::lowCutId).getValue()), WithinAbs (500.0, 0.5));
    CHECK (host.parameter (ids::toneId).getCurrentValueAsText() == "Off");
}

TEST_CASE ("Every knob moves its own host parameter, and the buttons and Time Change theirs")
{
    Editor host;
    auto& body = bodyOf (host);
    body.duckGateTab().setOpen (true);
    host.settle();
    for (const auto* id : { ids::spreadId, ids::crossId, ids::duckId, ids::wowId, ids::lowCutId })
    {
        CAPTURE (id);
        auto& ring = body.ring (id);
        ring.setValue (ring.getMinimum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (0.0, 1.0e-6));
        ring.setValue (ring.getMaximum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (1.0, 1.0e-6));
    }
    for (const auto* id : { ids::feedbackId, ids::widthId, ids::toneId, ids::driveId, ids::diffuseId, ids::pitchId, ids::feelId,
                            ids::gateReleaseId, ids::noteLeftId })
    {
        CAPTURE (id);
        auto& knob = host.showing<staple::Knob> (host.parameter (id).getName (64));
        knob.setValue (knob.getMinimum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (0.0, 1.0e-6));
        knob.setValue (knob.getMaximum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (1.0, 1.0e-6));
    }
    CHECK (editorOf (host).footer().timeChangeSelector().chip().getButtonText() == "Auto");
    click (body.syncButton());
    CHECK (host.value (ids::syncId) < 0.5f);
    click (body.gateButton());
    CHECK (host.value (ids::gateId) > 0.5f);
    click (body.freezeButton());
    CHECK (host.processor.freezeOn());
    const int steps = host.processor.session().editHistory().undoSteps();
    editorOf (host).footer().timeChangeSelector().chip().pick (2);
    CHECK (juce::roundToInt (host.value (ids::timeChangeId)) == static_cast<int> (delay1::TimeChange::jump));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
}

TEST_CASE ("A synced Time longer than the line holds says it is held at the longest, written as every time is")
{
    // A play head at 20 BPM, where a bar lasts 12 s.
    struct SlowPlayHead : juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo position;
            position.setBpm (20.0);
            position.setIsPlaying (true);
            return position;
        }
    } playHead;
    Editor host;
    auto& body = bodyOf (host);
    host.processor.setPlayHead (&playHead);
    host.set (ids::noteLeftId, noteChoice (plugkit::NoteLength::bar));
    playHits (host, 0.1);
    host.settleUntil ([&] { return staple::helpAt (&body.timeControl().knob(), &body).text.startsWith ("Limited"); });
    CHECK (staple::helpAt (&body.timeControl().knob(), &body).text.startsWith ("Limited to 8.00 s at this tempo"));
    const auto hint = [&] { return staple::helpAt (&body.timeControl().knob(), &body).text; };
    CHECK (hint().contains ("12.0 s"));
    CHECK (body.timeControl().valueText() == "1 bar");
    // A vertical-only drag changes Feedback without quantising the stored 12-second note to 8 seconds.
    auto& graph = body.visualizer();
    const auto at = graph.firstEchoHandle();
    const auto before = host.value (ids::feedbackId);
    drag (graph, at, at.translated (0, -24));
    CHECK (host.value (ids::feedbackId) > before);
    CHECK (juce::roundToInt (host.value (ids::noteLeftId)) == noteIndex (plugkit::NoteLength::bar));
    host.set (ids::noteLeftId, noteChoice (plugkit::NoteLength::quarter));
    host.settleUntil ([&] { return hint().startsWith ("3.00 s at this tempo"); });
    CHECK (hint().startsWith ("3.00 s at this tempo"));
    host.set (ids::noteLeftId, noteChoice (plugkit::NoteLength::sixteenth));
    host.settleUntil ([&] { return hint().startsWith ("750 ms at this tempo"); });
    CHECK (hint().startsWith ("750 ms at this tempo"));
    CHECK (body.timeControl().knob().getDescription() == hint());
    host.set (ids::syncId, 0.0f);
    host.settleUntil ([&] { return staple::helpAt (&body.timeControl().knob(), &body).text.startsWith ("How far apart"); });
    CHECK (staple::helpAt (&body.timeControl().knob(), &body).text.startsWith ("How far apart"));
    host.processor.setPlayHead (nullptr);
}

TEST_CASE ("The Time knob sets the Note Value while Sync is on, the time in ms while off, and in Dual the channel picked")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& knob = body.timeControl().knob();
    CHECK (body.timeParameterId() == ids::noteLeftId);
    CHECK (knob.getTitle() == "Note Value Left");
    host.set (ids::noteLeftId, noteChoice (plugkit::NoteLength::quarter));
    host.settleUntil ([&] { return body.timeControl().valueText() == "1/4"; });
    CHECK (body.timeControl().valueText() == "1/4");

    host.set (ids::syncId, 0.0f);
    host.settleUntil ([&] { return body.timeParameterId() == ids::timeLeftId; });
    CHECK (knob.getTitle() == "Time Left");
    host.set (ids::timeLeftId, 500.0f);
    host.settleUntil ([&] { return body.timeControl().valueText() == "500 ms"; });
    CHECK (body.timeControl().valueText() == "500 ms");
    knob.setValue (knob.getMinimum(), juce::sendNotificationSync);
    CHECK_THAT (host.value (ids::timeLeftId), WithinAbs (1.0, 1.0e-3));

    // Dual: the Left and Right switch shows under the knob, and Right sets Time Right.
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::dual));
    host.settleUntil ([&] { return body.channelSwitch().isShowing(); });
    REQUIRE (body.channelSwitch().isShowing());
    const auto hint = [&] { return staple::helpAt (&knob, &body).text; };
    CHECK (hint().contains ("Left only"));
    CHECK (hint().contains ("both channels"));
    CHECK (body.channelSwitch().segment (1).getTitle() == "Right");
    auto& feel = body.labelledKnob (ids::feelId);
    CHECK (body.channelSwitch().getBounds().getCentreX() == feel.getBounds().getCentreX());
    CHECK (body.channelSwitch().getBottom() <= feel.getY() + feel.knob().getBounds().getCentreY() - feel.knob().getFaceRadius());
    click (body.channelSwitch().segment (1));
    host.settle();
    CHECK (body.timeParameterId() == ids::timeRightId);
    CHECK (knob.getTitle() == "Time Right");
    CHECK (hint().contains ("Right only"));
    knob.setValue (knob.getMaximum(), juce::sendNotificationSync);
    CHECK_THAT (host.value (ids::timeRightId), WithinAbs (4000.0, 0.1));
    CHECK_THAT (host.value (ids::timeLeftId), WithinAbs (1.0, 1.0e-3));
    // Out of Dual, it sets Left's again.
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::pingPong));
    host.settleUntil ([&] { return ! body.channelSwitch().isShowing(); });
    CHECK (body.timeParameterId() == ids::timeLeftId);
    CHECK (hint().contains ("Cross"));
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::single));
    host.settleUntil ([&] { return hint().contains ("Spread"); });
    CHECK (hint().contains ("Spread"));
}

TEST_CASE ("Arrow keys on the Style dots apply a voicing in one undo step independently of footer Mode")
{
    Editor host;
    auto& footer = editorOf (host).footer();
    auto* dots = bodyOf (host).timeControl().choiceDots();
    REQUIRE (dots != nullptr);
    host.settle();
    CHECK (dots->chosenName() == "Tape");
    CHECK (staple::helpAt (dots).text.contains ("Low Cut and Tone"));
    const auto before = host.processor.heldSettings();
    CHECK (footer.stereoSelector().getLabel() == "Mode");
    CHECK (footer.stereoSelector().getName() == "Mode");
    CHECK (footer.stereoSelector().chip().getButtonText() == "Single");
    const int steps = host.processor.session().editHistory().undoSteps();
    REQUIRE (dots->keyPressed (juce::KeyPress (juce::KeyPress::rightKey)));
    host.settle();
    const auto held = host.processor.heldSettings();
    CHECK (held.style == delay1::Style::analog);
    CHECK_THAT (held.lowCutHz, WithinAbs (before.lowCutHz, 0.5));
    CHECK_THAT (held.toneHz, WithinAbs (before.toneHz, 0.5));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    CHECK (dots->chosenName() == "Analog");

    footer.stereoSelector().chip().pick (static_cast<int> (delay1::DelayMode::pingPong));
    host.settleUntil ([&] { return footer.stereoSelector().chip().getButtonText() == "Ping-Pong"; });
    CHECK (host.processor.heldSettings().delayMode == delay1::DelayMode::pingPong);
    CHECK (footer.stereoSelector().chip().getButtonText() == "Ping-Pong");
}

TEST_CASE ("The timing controls stay available across editor reopen and preset load")
{
    Editor host;
    const auto preset = host.processor.session().presetState();
    CHECK_FALSE (preset.hasProperty ("advanced"));
    CHECK_FALSE (preset.hasProperty ("view"));
    const auto bounds = bodyOf (host).controlStrip().getBounds();
    reopen (host);
    REQUIRE (host.processor.session().loadPreset (preset, "Test"));
    host.settle();
    auto& feel = bodyOf (host).labelledKnob (ids::feelId);
    CHECK (feel.isShowing());
    CHECK (feel.hintText() == "Pushes the echoes ahead of the beat or drags them behind.");
    CHECK (editorOf (host).footer().timeChangeSelector().isShowing());
    CHECK (bodyOf (host).controlStrip().getBounds() == bounds);
}

TEST_CASE ("Typing into Time: a note while Sync is on, dotted or triplet; a time in ms or s while off; k and % on the small knobs")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& knob = body.timeControl().knob();
    const auto noteOf = [&] { return plugkit::noteValueAt (juce::roundToInt (host.value (ids::noteLeftId)), delay1::noteValueCount); };

    CHECK (knob.commitTypedText ("1/8"));
    CHECK (noteOf() == plugkit::NoteValue { plugkit::NoteLength::eighth, plugkit::NoteFeel::straight });
    CHECK (knob.commitTypedText ("d"));
    CHECK (noteOf() == plugkit::NoteValue { plugkit::NoteLength::eighth, plugkit::NoteFeel::dotted });
    CHECK (knob.commitTypedText ("1/4t"));
    CHECK (noteOf() == plugkit::NoteValue { plugkit::NoteLength::quarter, plugkit::NoteFeel::triplet });
    CHECK (knob.commitTypedText ("2 bars"));
    CHECK (noteOf().length == plugkit::NoteLength::twoBars);
    // The parameter's own text still reads.
    CHECK (knob.commitTypedText ("1/16"));
    CHECK (noteOf() == plugkit::NoteValue { plugkit::NoteLength::sixteenth, plugkit::NoteFeel::straight });

    host.set (ids::syncId, 0.0f);
    host.settleUntil ([&] { return body.timeParameterId() == ids::timeLeftId; });
    CHECK (knob.commitTypedText ("250"));
    CHECK_THAT (host.value (ids::timeLeftId), WithinAbs (250.0, 0.01));
    CHECK (knob.commitTypedText ("1.5 s"));
    CHECK_THAT (host.value (ids::timeLeftId), WithinAbs (1500.0, 0.01));
    CHECK (knob.commitTypedText ("375 ms"));
    CHECK_THAT (host.value (ids::timeLeftId), WithinAbs (375.0, 0.01));

    // Tone reads "2k" as 2000 Hz, Wow "40%" as 40%.
    CHECK (body.labelledKnob (ids::toneId).knob().commitTypedText ("2k"));
    CHECK_THAT (host.value (ids::toneId), WithinAbs (2000.0, 0.5));
    CHECK (body.ring (ids::wowId).commitTypedText ("40%"));
    CHECK_THAT (host.value (ids::wowId), WithinAbs (40.0, 0.01));
}

TEST_CASE ("The window's layout: the selectors in the footer, no side column, Tap and Sync at Time's lower corners, Freeze compact on the view's top bar")
{
    namespace footerTokens = staple::tokens::footer;
    Editor host;
    auto& body = bodyOf (host);
    auto& footer = editorOf (host).footer();
    host.settle();

    CHECK (footer.inputReadout().getX() == footerTokens::inset);
    CHECK (footer.keySelector().getX() >= footer.inputReadout().getRight() + footerTokens::gap);
    CHECK (footer.stereoSelector().getX() > footer.keySelector().getRight());
    CHECK (footer.timeChangeSelector().getX() > footer.stereoSelector().getRight());
    CHECK_FALSE (footer.startSelector().isShowing());
    CHECK (footer.timeChangeSelector().getRight() + footerTokens::gap <= footer.outputReadout().getX());
    CHECK (footer.outputReadout().getRight() < footer.uiScaleMenu().getX());
    CHECK (harness::findChild<juce::Button> (footer, [] (juce::Button& b) { return b.getButtonText().containsIgnoreCase ("advanced"); }) == nullptr);


    const auto slabArea = body.controlStrip().getBounds();
    auto& wheel = body.timeControl();
    CHECK (wheel.getLook() == staple::Knob::Look::refined);
    CHECK (wheel.satellite() == &body.feedbackControl());
    REQUIRE (wheel.choiceDots() != nullptr);
    CHECK (wheel.choiceDots()->chosenName() == "Tape");
    CHECK (wheel.cornerIcon (staple::Wheel::Corner::lowerLeft) == &body.tapButton());
    CHECK (wheel.cornerIcon (staple::Wheel::Corner::lowerRight) == &body.syncButton());
    const auto time = body.getLocalArea (&wheel, wheel.getLocalBounds());
    auto* timeLabel = body.timeControl().knob().getLabel();
    REQUIRE (timeLabel != nullptr);
    const auto labelY = body.getLocalArea (timeLabel, timeLabel->getLocalBounds()).getY();
    for (auto id : { ids::feelId, ids::toneId, ids::driveId, ids::diffuseId, ids::pitchId })
    {
        auto& k = body.labelledKnob (id);
        CAPTURE (id);
        CHECK (k.getY() + k.labelTop() == labelY);
        CHECK (k.knob().getDiameter() < wheel.knob().getDiameter());
    }

    // Tap and Sync at Time's lower corners, Tap left of its centre and Sync right of it; Time's name under its knob,
    // on the row's name line with the small knobs'.
    const auto knob = body.getLocalArea (&body.timeControl().knob(), body.timeControl().knob().getLocalBounds());
    for (auto* helper : { &body.tapButton(), &body.syncButton() })
    {
        const auto at = body.getLocalArea (helper, helper->getLocalBounds());
        CHECK (at.getCentreY() > knob.getCentreY());
        CHECK (at.getCentre().getDistanceFrom (knob.getCentre()) > body.timeControl().knob().getFaceRadius());
        CHECK (slabArea.contains (at));
    }
    // The label strips have different heights. Their text aligns at the top.
    CHECK (time.getY() + wheel.labelTop() == labelY);
    CHECK (std::abs (knob.getCentreX() - slabArea.getCentreX()) <= 1);
    const auto satellite = body.getLocalArea (&body.feedbackControl(), body.feedbackControl().getLocalBounds());
    CHECK (satellite.getCentreX() > knob.getCentreX());
    CHECK (satellite.getCentreY() < knob.getCentreY());
    CHECK (body.labelledKnob (ids::widthId).getY() + body.labelledKnob (ids::widthId).labelTop() == labelY);
    CHECK (body.getLocalArea (&body.tapButton(), body.tapButton().getLocalBounds()).getRight() < knob.getCentreX());
    CHECK (body.getLocalArea (&body.syncButton(), body.syncButton().getLocalBounds()).getX() > knob.getCentreX());

    // Freeze: an icon on the visualizer's top bar, level with the view switch and right after it: no State Light
    // (Pat, 2026-12-13); it stays put as Freeze holds and lets go.
    auto& freeze = body.freezeButton();
    const auto& picture = body.visualizer();
    const auto views = body.viewSwitch().getBounds() + picture.getPosition();
    CHECK (body.timeControl().knob().getLook() == staple::Knob::Look::refined);
    CHECK (body.feedbackControl().getLook() == staple::Knob::Look::refined);
    CHECK (body.labelledKnob (ids::widthId).knob().getGlyph() == staple::Icon::width);
    CHECK (body.ring (ids::duckId).getStyle() == staple::ParameterRing::Style::hairline);
    CHECK (body.tapsToggle().getTitle() == "Edit taps");
    CHECK (freeze.getIcon() == staple::Icon::freeze);
    CHECK (freeze.getTitle() == "Freeze");
    CHECK (freeze.hasMomentaryHold());
    CHECK (freeze.getHeight() == 26);
    CHECK (body.syncButton().getIcon() == staple::Icon::note);
    CHECK (body.tapsToggle().getIcon() == staple::Icon::predelay);
    CHECK (picture.getBounds().contains (freeze.getBounds()));
    CHECK (freeze.getBounds().getCentreY() == views.getCentreY());
    CHECK (freeze.getX() == picture.getX() + plugkit::ui::TimeEffectView::afterSwitch (body.viewSwitch().getRight()));
    const auto placed = freeze.getBounds();
    click (freeze);
    host.settleUntil ([&] { return host.processor.heldSettings().freeze; });
    CHECK (freeze.getToggleState());
    CHECK (freeze.getBounds() == placed);
    body.duckGateTab().setOpen (true);
    host.settle();
    CHECK (freeze.getBounds().getCentreY() == (body.viewSwitch().getBounds() + picture.getPosition()).getCentreY());
}


TEST_CASE ("Time Change edits one parameter without resizing the graph or moving the controls")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& change = editorOf (host).footer().timeChangeSelector();
    const auto graph = body.visualizer().getBounds();
    CHECK (change.chip().getInlineLabel() == "Time Change");
    CHECK (change.chip().getButtonText() == "Auto");
    CHECK (change.chip().choiceNames()[0] == "By Style");
    auto menu = change.chip().menu();
    juce::PopupMenu::MenuItemIterator item (menu);
    REQUIRE (item.next());
    CHECK (item.getItem().text == "Auto");
    CHECK (item.getItem().isTicked);
    const auto before = host.value (ids::timeChangeId);
    auto& history = host.processor.session().editHistory();
    const int steps = history.undoSteps();
    change.chip().pick (2);
    host.settle();
    CHECK (host.value (ids::timeChangeId) == 2.0f);
    CHECK (history.undoSteps() == steps + 1);
    CHECK (body.visualizer().getBounds() == graph);
    history.undo();
    CHECK (host.value (ids::timeChangeId) == before);
}

TEST_CASE ("The Trail and Field switch picks the view, which stays as the editor reopens and is saved with the session, in no undo step")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    CHECK (body.view() == View::trail);
    CHECK (body.viewSwitch().chosen() == 0);
    const int steps = host.processor.session().editHistory().undoSteps();
    click (body.viewSwitch().segment (1));
    host.settle();
    CHECK (host.processor.view() == View::field);
    CHECK (body.visualizer().view() == View::field);
    CHECK (body.viewSwitch().chosen() == 1);
    CHECK (host.processor.session().editHistory().undoSteps() == steps);

    reopen (host);
    CHECK (bodyOf (host).view() == View::field);
    CHECK (bodyOf (host).viewSwitch().chosen() == 1);

    const auto session = savedSession (host.processor);
    {
        host::TemporaryProcessor other;
        CHECK (other.view() == View::trail);
        other.setStateInformation (session.getData(), static_cast<int> (session.getSize()));
        CHECK (other.view() == View::field);
    }
    // A session restored while the editor is open switches it back.
    {
        host::TemporaryProcessor other;
        const auto trail = savedSession (other);
        host.processor.setStateInformation (trail.getData(), static_cast<int> (trail.getSize()));
    }
    host.settleUntil ([&] { return bodyOf (host).viewSwitch().chosen() == 0; });
    CHECK (bodyOf (host).view() == View::trail);
    CHECK (bodyOf (host).visualizer().view() == View::trail);
}

TEST_CASE ("Time routes outer drags to the active stereo setting without changing rhythm or feedback")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& dial = body.timeControl().knob();
    host.set (ids::spreadId, 0.0f);
    host.set (ids::crossId, 50.0f);
    host.settle();
    const auto note = host.value (ids::noteLeftId);
    const auto feedback = host.value (ids::feedbackId);
    const auto dragRing = [&] {
        const auto point = dial.getFaceCentre().translated (0, -dial.getFaceRadius() - 4.0f);
        drag (dial, point, point.translated (0, -25.0f));
        CHECK (host.value (ids::noteLeftId) == note);
        CHECK (host.value (ids::feedbackId) == feedback);
    };
    dragRing();
    const auto spread = host.value (ids::spreadId);
    CHECK (spread > 0.0f);
    CHECK_THAT (host.value (ids::crossId), WithinAbs (50, 0.01));
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::pingPong));
    REQUIRE (host.settleUntil ([&] { return body.ring (ids::crossId).isShowing(); }));
    dragRing();
    const auto cross = host.value (ids::crossId);
    CHECK (cross > 50.0f);
    CHECK (host.value (ids::spreadId) == spread);
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::dual));
    REQUIRE (host.settleUntil ([&] { return body.channelSwitch().isShowing(); }));
    CHECK_FALSE (body.ring (ids::crossId).isEnabled());
    CHECK_FALSE (body.ring (ids::spreadId).isEnabled());
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::single));
    REQUIRE (host.settleUntil ([&] { return body.ring (ids::spreadId).isEnabled(); }));
    dragRing();
    CHECK (host.value (ids::spreadId) > spread);
    CHECK (host.value (ids::crossId) == cross);
}

TEST_CASE ("Choosing the current Style or stepping past its end dot keeps custom filters and Redo")
{
    Editor host;
    auto& dots = *bodyOf (host).timeControl().choiceDots();
    auto& history = host.processor.session().editHistory();
    const auto loFi = static_cast<int> (delay1::Style::loFi);
    host.set (ids::toneId, 8750.0f);
    host.set (ids::lowCutId, 155.0f);
    host.settle();
    const int steps = history.undoSteps();
    const auto tape = dots.centreOf (dots.chosen());
    dots.mouseDown (harness::mouseEvent (dots, tape, juce::ModifierKeys::leftButtonModifier));
    dots.mouseUp (harness::mouseEvent (dots, tape));
    CHECK (history.undoSteps() == steps);
    CHECK_THAT (host.value (ids::toneId), WithinAbs (8750, 0.5));
    CHECK_THAT (host.value (ids::lowCutId), WithinAbs (155, 0.5));

    dots.pick (loFi);
    host.settle();
    REQUIRE (history.undoSteps() == steps + 1);
    history.undo();
    host.settle();
    dots.pick (static_cast<int> (delay1::Style::tape));
    CHECK_THAT (host.value (ids::toneId), WithinAbs (8750, 0.5));
    CHECK_THAT (host.value (ids::lowCutId), WithinAbs (155, 0.5));
    REQUIRE (history.canRedo());
    history.redo();
    host.settle();
    REQUIRE (dots.chosen() == loFi);
    host.set (ids::toneId, 3250.0f);
    host.set (ids::lowCutId, 250.0f);
    host.settle();
    const auto before = history.undoSteps();
    CHECK (dots.keyPressed (juce::KeyPress (juce::KeyPress::rightKey)));
    CHECK (history.undoSteps() == before);
    CHECK_THAT (host.value (ids::toneId), WithinAbs (3250, 0.5));
    CHECK_THAT (host.value (ids::lowCutId), WithinAbs (250, 0.5));
}

TEST_CASE ("Style dots preserve custom filters in a single undo step")
{
    Editor host;
    auto& body = bodyOf (host);
    auto* dots = body.timeControl().choiceDots();
    REQUIRE (dots != nullptr);
    host.set (ids::toneId, 15000.0f);
    host.set (ids::lowCutId, 170.0f);
    host.settle();
    auto& history = host.processor.session().editHistory();
    const auto steps = history.undoSteps();
    dots->pick (static_cast<int> (delay1::Style::loFi));
    host.settle();
    CHECK (history.undoSteps() == steps + 1);
    CHECK (dots->chosenName() == "Lo-Fi");
    CHECK_THAT (host.value (ids::toneId), WithinAbs (15000, 0.5));
    CHECK_THAT (host.value (ids::lowCutId), WithinAbs (170, 0.5));
    history.undo();
    host.settle();
    CHECK (dots->chosenName() == "Tape");
    CHECK_THAT (host.value (ids::toneId), WithinAbs (15000, 0.5));
}

TEST_CASE ("Spread is greyed outside Single, and its help says where it works")
{
    Editor host;
    auto& body = bodyOf (host);
    host.set (ids::spreadId, 10.0f);
    host.settle();
    auto& spread = body.ring (ids::spreadId);
    CHECK (spread.isEnabled());
    CHECK (spread.ringValue() == "10 ms");
    for (const auto mode : { delay1::DelayMode::dual, delay1::DelayMode::pingPong })
    {
        CAPTURE (delay1::delayModeName (mode));
        host.set (ids::delayModeId, static_cast<float> (mode));
        host.settleUntil ([&] { return ! spread.isEnabled(); });
        CHECK_FALSE (spread.isEnabled());
        CHECK (staple::helpAt (&spread, &body).text.endsWith ("in Single mode."));
    }
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::single));
    host.settleUntil ([&] { return spread.isEnabled(); });
    CHECK (spread.isEnabled());
    CHECK (spread.ringValue() == "10 ms");
}

TEST_CASE ("Pitch in the main panel: its knob, and In Loop as an icon above it")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& pitch = body.labelledKnob (ids::pitchId);
    auto& loop = body.pitchLoopButton();
    CHECK (pitch.isShowing());
    CHECK (loop.isShowing());
    CHECK (delay1::readoutText (ids::pitchId, -12.0) == plugkit::ui::valueText::semitones (-12));
    // Above the knob's face, inside the slab, and lit by default (in the loop).
    const auto knob = body.getLocalArea (&pitch.knob(), pitch.knob().getLocalBounds());
    const auto icon = body.getLocalArea (&loop, loop.getLocalBounds());
    CHECK (icon == staple::Wheel::cornerBounds (pitch.knob(), body, staple::Wheel::Corner::upperRight));
    CHECK (icon.getCentre().getDistanceFrom (knob.getCentre()) > pitch.knob().getFaceRadius());
    CHECK (body.controlStrip().getBounds().contains (icon));
    CHECK (loop.getToggleState());
    click (loop);
    CHECK (host.value (ids::pitchInLoopId) < 0.5f);
    // Mirror left of In Loop on the same line, off by default, and named in the help strip.
    auto& mirror = body.pitchMirrorButton();
    CHECK (mirror.isShowing());
    const auto mirrorIcon = body.getLocalArea (&mirror, mirror.getLocalBounds());
    CHECK (mirrorIcon == staple::Wheel::cornerBounds (pitch.knob(), body, staple::Wheel::Corner::upperLeft));
    CHECK (mirrorIcon.getY() == icon.getY());
    CHECK (mirrorIcon.getRight() < icon.getX());
    CHECK (body.controlStrip().getBounds().contains (mirrorIcon));
    CHECK (staple::helpAt (&mirror, &body).text.startsWith ("The right side shifts the other way"));
    CHECK_FALSE (mirror.getToggleState());
    click (mirror);
    CHECK (host.value (ids::pitchMirrorId) > 0.5f);
    CHECK (mirror.isShowing());
}

TEST_CASE ("Frequency owns Resonance, with Mix available only in the Output tray")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    for (const auto* title : { "Resonance", "Mix" })
        CHECK (harness::findChild<delay1::LabelledKnob> (body, [title] (auto& dial) { return dial.getName() == title; }) == nullptr);
    CHECK (staple::helpAt (&body.labelledKnob (ids::toneId).knob(), &body).text.contains ("Frequency"));
    CHECK (delay1::readoutText (ids::resonanceId, 45.0) == plugkit::ui::valueText::percent (45.0));
    body.setView (View::tone);
    // The loop's picture follows: Tone at 2 kHz rings there at the top of Resonance.
    host.set (ids::toneId, 2000.0f);
    host.set (ids::resonanceId, 100.0f);
    host.settle();
    const auto& held = host.processor.heldSettings();
    CHECK (held.toneResonance == 1.0);
    CHECK (delay1::Engine::loopFilterGain (held, 2000.0, 48000.0) > 3.0 * delay1::Engine::loopFilterGain (held, 200.0, 48000.0));
}

TEST_CASE ("Cross on Time's ring and Start Side in the footer work in Ping-Pong")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& cross = body.ring (ids::crossId);
    auto& footer = editorOf (host).footer();
    auto& start = footer.startSelector();
    const auto modeBounds = footer.stereoSelector().getBounds();
    CHECK (staple::helpAt (&cross, &body).text.endsWith ("in Ping-pong mode."));
    CHECK (staple::helpAt (&start).text.contains ("Ping-Pong"));
    // Single, the default: greyed.
    CHECK_FALSE (cross.isEnabled());
    CHECK_FALSE (start.isShowing());

    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::pingPong));
    host.settleUntil ([&] { return cross.isEnabled(); });
    CHECK (start.isShowing());
    CHECK (footer.stereoSelector().getBounds() == modeBounds);
    CHECK (cross.ringValue() == "100%");

    // Right starts on the right, as one undo step.
    const int steps = host.processor.session().editHistory().undoSteps();
    start.chip().pick (1);
    CHECK (juce::roundToInt (host.value (ids::startSideId)) == 1);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    start.chip().grabKeyboardFocus();
    REQUIRE (start.hasKeyboardFocus (true));
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::dual));
    host.settleUntil ([&] { return ! cross.isEnabled(); });
    CHECK_FALSE (start.isShowing());
    CHECK (footer.stereoSelector().chip().hasKeyboardFocus (false));
}

TEST_CASE ("Trail draws Ping-Pong from Start's side, and a Cross under 100% as an echo on each side")
{
    Editor host;
    auto& body = bodyOf (host);
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::pingPong));
    host.set (ids::feedbackId, 50.0f);
    host.set (ids::startSideId, 1.0f);
    host.settle();
    const auto& bounced = body.visualizer().drawnEchoes();
    REQUIRE (bounced.size() >= 3);
    // All of each repeat bounces: one echo a repeat, the first on the right.
    CHECK (bounced[0].channel == 1);
    CHECK (bounced[1].channel == 0);
    CHECK (bounced[1].number == 2);
    CHECK (bounced[2].channel == 1);

    host.set (ids::crossId, 25.0f);
    host.settle();
    const auto& split = body.visualizer().drawnEchoes();
    REQUIRE (split.size() >= 3);
    // The second repeat: 75% of it stays on the right, the louder, listed first; 25% crosses to the left beside it.
    CHECK (split[0].channel == 1);
    CHECK (split[1].number == 2);
    CHECK (split[1].channel == 1);
    CHECK (std::abs (split[1].level - 0.5 * 0.75) < 1.0e-9);
    CHECK (split[2].number == 2);
    CHECK (split[2].channel == 0);
    CHECK (std::abs (split[2].level - 0.5 * 0.25) < 1.0e-9);
}

TEST_CASE ("Gate opens above Width and the opener reflects only Gate")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& tab = body.duckGateTab();
    auto& panel = body.duckGatePanel();
    REQUIRE (tab.openButton() != nullptr);
    CHECK (tab.getBounds().contains (body.labelledKnob (ids::widthId).getBounds().getCentreX(), tab.getY()));
    CHECK_FALSE (tab.isOpen());
    CHECK_FALSE (host.processor.duckGateOpen());
    CHECK_FALSE (tab.isActive());
    host.set (ids::duckId, 30.0f);
    host.settle();
    CHECK_FALSE (tab.isActive());
    host.set (ids::gateId, 1.0f);
    host.settleUntil ([&] { return tab.isActive(); });
    CHECK (tab.isActive());

    // Opening the floating card leaves the strip and Time wheel in place.
    const auto strip = body.controlStrip().getBounds();
    const auto wheel = body.timeControl().getBounds();
    click (*tab.openButton());
    host.settleUntil ([&] { return tab.isOpen() && panel.isShowing(); });
    CHECK (host.processor.duckGateOpen());
    REQUIRE (panel.isCard());
    CHECK (panel.isShowing());
    CHECK (body.controlStrip().getBounds() == strip);
    CHECK (body.timeControl().getBounds() == wheel);
    const auto panelArea = body.getLocalArea (&panel, panel.getLocalBounds());
    CHECK (body.visualizer().getBounds().contains (panelArea));
    CHECK (panelArea.getBottom() <= tab.getY());
    CHECK (body.gateButton().getParentComponent() == &panel);
    CHECK (editorOf (host).footer().keySelector().isShowing());
    CHECK (editorOf (host).footer().keySelector().chip().getButtonText() == "Internal");
    for (const auto* title : { "Gate Threshold", "Duck", "Gate Release", "Gate", "Key Source" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }

    // It stays open as the editor closes and opens again, and is in no Preset and no session.
    reopen (host);
    CHECK (bodyOf (host).duckGateTab().isOpen());
    CHECK (bodyOf (host).duckGatePanel().isShowing());
    CHECK_FALSE (host.processor.session().presetState().hasProperty ("duckGate"));
    const auto session = savedSession (host.processor);
    host::TemporaryProcessor other;
    other.setStateInformation (session.getData(), static_cast<int> (session.getSize()));
    CHECK_FALSE (other.duckGateOpen());
}

TEST_CASE ("Duck, Gate and footer Key move their own parameters, one undo step each")
{
    Editor host;
    auto& body = bodyOf (host);
    body.duckGateTab().setOpen (true);
    host.settle();
    auto& panel = body.duckGatePanel();
    auto& history = host.processor.session().editHistory();

    CHECK (body.gateButton().isEnabled());
    CHECK (editorOf (host).footer().keySelector().chip().isEnabled());
    CHECK (body.ring (ids::duckId).isEnabled());
    CHECK_FALSE (panel.threshold().isEnabled());
    CHECK_FALSE (panel.firstKnob().isEnabled());
    int steps = history.undoSteps();
    REQUIRE (body.ring (ids::duckId).commitTypedText ("40%"));
    CHECK_THAT (host.value (ids::duckId), WithinAbs (40.0, 0.01));
    CHECK (history.undoSteps() == steps + 1);
    steps = history.undoSteps();
    click (body.gateButton());
    CHECK (host.value (ids::gateId) > 0.5f);
    CHECK_THAT (host.value (ids::duckId), WithinAbs (40.0, 0.01));
    CHECK (history.undoSteps() == steps + 1);
    host.settleUntil ([&] { return panel.threshold().isEnabled(); });

    // Release drags independently of Duck and records one undo step.
    auto& release = panel.firstKnob();
    CHECK (release.getTitle() == host.parameter (ids::gateReleaseId).getName (64));
    steps = history.undoSteps();
    const float before = host.parameter (ids::gateReleaseId).getValue();
    const auto centre = release.getLocalBounds().toFloat().getCentre();
    drag (release, centre, centre.translated (0.0f, -40.0f));
    CHECK (host.parameter (ids::gateReleaseId).getValue() > before);
    CHECK (history.undoSteps() == steps + 1);

    // The Gate's fader, dragged: a drag is one gesture, one undo step.
    auto& fader = panel.threshold();
    const float y = fader.thumbCentreY (fader.getValue());
    const juce::Point<float> from { fader.getWidth() / 2.0f, y };
    steps = history.undoSteps();
    drag (fader, from, from.translated (0.0f, -15.0f));
    CHECK (host.value (ids::gateThresholdId) > -40.0f);
    CHECK (history.undoSteps() == steps + 1);

    steps = history.undoSteps();
    editorOf (host).footer().keySelector().chip().pick (static_cast<int> (delay1::KeySource::sidechain));
    CHECK (host.processor.heldSettings().keySource == delay1::KeySource::sidechain);
    CHECK (history.undoSteps() == steps + 1);
    host.settleUntil ([&] { return editorOf (host).footer().keySelector().chip().getButtonText() == "External"; });
    CHECK (editorOf (host).footer().keySelector().chip().getButtonText() == "External");
}

TEST_CASE ("The Gate's fader shows the key's level, and its threshold and release grey while the Gate is off")
{
    Editor host;
    auto& body = bodyOf (host);
    body.duckGateTab().setOpen (true);
    host.settle();
    auto& panel = body.duckGatePanel();
    CHECK_FALSE (panel.threshold().isEnabled());
    CHECK_FALSE (panel.firstKnob().isEnabled());
    CHECK (body.ring (ids::duckId).isEnabled());
    host.set (ids::gateId, 1.0f);
    host.settleUntil ([&] { return panel.threshold().isEnabled(); });
    CHECK (panel.firstKnob().isEnabled());
    playHits (host, 0.6);
    CHECK (panel.threshold().levelShown() > -20.0);
    CHECK (panel.threshold().levelShown() < 0.0);
}

TEST_CASE ("Gate Auto keeps Hold available, Sync swaps its ring and manual values survive")
{
    Editor host;
    auto& body = bodyOf (host);
    body.duckGateTab().setOpen (true);
    host.set (ids::gateId, 1.0f);
    host.settle();
    auto& panel = body.duckGatePanel();
    auto& time = body.ring (ids::gateHoldId);
    auto& note = body.ring (ids::gateHoldNoteId);
    REQUIRE (time.isShowing());
    CHECK_FALSE (note.isShowing());
    CHECK (panel.firstKnob().isEnabled());
    host.set (ids::gateAutoId, 1.0f);
    host.settle();
    CHECK_FALSE (panel.threshold().isEnabled());
    CHECK_FALSE (panel.firstKnob().isEnabled());
    CHECK (time.isEnabled());
    CHECK (body.holdSyncButton().isEnabled());
    REQUIRE (time.commitTypedText ("0.25 s"));
    CHECK_FALSE (time.commitTypedText ("3 dB"));
    click (body.holdSyncButton());
    host.settle();
    CHECK (host.processor.heldSettings().gateHoldSync);
    CHECK_FALSE (time.isShowing());
    CHECK (note.isShowing());
    CHECK (note.isEnabled());
    CHECK (note.commitTypedText ("1/8"));
    click (body.holdSyncButton());
    host.settle();
    CHECK (time.isShowing());
    CHECK_FALSE (note.isShowing());
    CHECK_THAT (time.getValue(), WithinAbs (250.0, 0.01));
    host.set (ids::gateAutoId, 0.0f);
    host.settle();
    CHECK (panel.threshold().isEnabled());
    CHECK (panel.firstKnob().isEnabled());
    CHECK_THAT (host.value (ids::gateReleaseId), WithinAbs (150.0, 0.01));
}

TEST_CASE ("Tab reaches Gate, Width and Duck in visual order")
{
    Editor host;
    auto& body = bodyOf (host);
    body.duckGateTab().setOpen (true);
    host.settle();
    auto& opener = *body.duckGateTab().openButton();
    juce::KeyboardFocusTraverser traverser;
    const auto all = traverser.getAllComponents (host.editor.get());
    const auto at = [&all] (juce::Component* c) { return std::find (all.begin(), all.end(), c) - all.begin(); };
    CHECK (at (&opener) < static_cast<long> (all.size()));
    CHECK (at (&opener) < at (&body.labelledKnob (ids::widthId).knob()));
    auto& duck = body.ring (ids::duckId);
    CHECK (at (&body.labelledKnob (ids::widthId).knob()) < at (&duck));
    CHECK (at (&duck) < static_cast<long> (all.size()));
}

TEST_CASE ("In Trail, dragging the first echo sideways sets Time: to a Note Value while Sync is on, else in ms")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    host.set (ids::noteLeftId, noteChoice (plugkit::NoteLength::quarter));
    host.settle();
    CHECK (picture.timeReadout() == juce::String::fromUTF8 ("1/4 \xc2\xb7 500 ms"));
    const auto from = picture.firstEchoHandle();
    CHECK (picture.hitTest (juce::roundToInt (from.x), juce::roundToInt (from.y)));
    // At 120 BPM the first echo stands 0.5 s along; 0.52 s further on is nearest a half note (1 s).
    const float perSecond = (from.x - picture.plotArea().getX()) / 0.5f;
    const int steps = host.processor.session().editHistory().undoSteps();
    drag (picture, from, from.translated (perSecond * 0.52f, 0.0f));
    CHECK (juce::roundToInt (host.value (ids::noteLeftId)) == noteIndex (plugkit::NoteLength::half));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    host.settle();
    CHECK (picture.timeReadout() == juce::String::fromUTF8 ("1/2 \xc2\xb7 1.00 s"));

    // Sync off: the time in ms, as dragged.
    host.set (ids::syncId, 0.0f);
    host.set (ids::timeLeftId, 400.0f);
    host.settle();
    const auto at = picture.firstEchoHandle();
    const float perMs = (at.x - picture.plotArea().getX()) / 400.0f;
    drag (picture, at, at.translated (perMs * 123.0f, 0.0f));
    CHECK_THAT (host.value (ids::timeLeftId), WithinAbs (523.0, 3.0));
    host.settle();
    CHECK (picture.timeReadout().endsWith (" ms"));
}

TEST_CASE ("Trail and typed Time agree on a dotted eighth with a single right-hand repeat")
{
    struct PlayHead : juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo position;
            position.setBpm (90.0);
            position.setIsPlaying (true);
            return position;
        }
    } playHead;
    Editor host;
    auto& body = bodyOf (host);
    auto& graph = body.visualizer();
    auto& wheel = body.timeControl();
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::pingPong));
    host.set (ids::startSideId, 1.0f);
    host.set (ids::feedbackId, 0.0f);
    host.set (ids::noteLeftId, noteChoice (plugkit::NoteLength::quarter));
    REQUIRE (host.settleUntil ([&] { return graph.timeReadout().endsWith ("500 ms"); }));
    const auto quarter = graph.firstEchoHandle();
    drag (graph, quarter, quarter.translated ((graph.plotArea().getX() - quarter.x) * 0.25f, 0.0f));
    REQUIRE (host.settleUntil ([&] { return wheel.valueText() == "1/8 dotted" && graph.timeReadout().endsWith ("375 ms"); }));
    REQUIRE_FALSE (graph.drawnEchoes().empty());
    CHECK (graph.drawnEchoes().front().channel == 1);
    CHECK_THAT (graph.drawnEchoes().front().seconds, WithinAbs (0.375, 0.0001));
    for (const auto& echo : graph.drawnEchoes())
        if (echo.number > 1)
            CHECK_THAT (echo.level, WithinAbs (0.0, 0.0001));

    REQUIRE (wheel.knob().commitTypedText ("1/4"));
    REQUIRE (wheel.knob().commitTypedText ("1/8d"));
    REQUIRE (host.settleUntil ([&] { return graph.timeReadout().endsWith ("375 ms"); }));
    host.processor.setPlayHead (&playHead);
    playHits (host, 0.1);
    REQUIRE (host.settleUntil ([&] { return graph.timeReadout().endsWith ("500 ms"); }));
    CHECK (staple::helpAt (&wheel.knob()).text.startsWith ("500 ms"));
    CHECK (wheel.valueText() == "1/8 dotted");
    CHECK_THAT (graph.drawnEchoes().front().seconds, WithinAbs (0.5, 0.0001));
    host.processor.setPlayHead (nullptr);
}

TEST_CASE ("Dual keeps the wheel and both graph handles on the selected channel while taps follow Left")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& graph = body.visualizer();
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::dual));
    host.set (ids::noteLeftId, noteChoice (plugkit::NoteLength::eighth));
    host.set (ids::noteRightId, noteChoice (plugkit::NoteLength::quarter));
    host.set (ids::tapsId, 1.0f);
    REQUIRE (host.settleUntil ([&] { return body.channelSwitch().isShowing() && graph.tapLane().isVisible(); }));
    const auto left = graph.firstEchoHandle();
    const auto taps = graph.tapLane().getBounds();
    CHECK (graph.timeReadout().startsWith ("L 1/8"));
    click (body.channelSwitch().segment (1));
    REQUIRE (host.settleUntil ([&] { return body.timeParameterId() == ids::noteRightId; }));
    REQUIRE (graph.timeReadout().startsWith ("R 1/4"));
    CHECK (graph.timeControl().getTitle() == "Time Right");
    CHECK (graph.tapLane().getBounds() == taps);
    const auto right = graph.firstEchoHandle();
    CHECK_THAT (right.x - graph.plotArea().getX(), WithinAbs (2 * (left.x - graph.plotArea().getX()), 0.1));
    const auto steps = host.processor.session().editHistory().undoSteps();
    drag (graph, right, right.translated (right.x - graph.plotArea().getX(), 0.0f));
    CHECK (juce::roundToInt (host.value (ids::noteRightId)) == noteIndex (plugkit::NoteLength::half));
    CHECK (juce::roundToInt (host.value (ids::noteLeftId)) == noteIndex (plugkit::NoteLength::eighth));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    host.set (ids::syncId, 0.0f);
    host.set (ids::timeLeftId, 275.0f);
    REQUIRE (host.settleUntil ([&] { return body.timeParameterId() == ids::timeRightId; }));
    REQUIRE (body.timeControl().knob().commitTypedText ("0.4 s"));
    REQUIRE (host.settleUntil ([&] { return graph.timeReadout() == "R 400 ms"; }));
    const auto start = graph.firstEchoHandle();
    drag (graph, start, start.translated ((start.x - graph.plotArea().getX()) / 2.0f, 0.0f));
    CHECK_THAT (host.value (ids::timeRightId), WithinAbs (600.0, 3.0));
    CHECK_THAT (host.value (ids::timeLeftId), WithinAbs (275.0, 0.1));

    body.setView (View::field);
    const auto field = graph.firstEchoHandle();
    const auto previous = host.value (ids::timeRightId);
    drag (graph, field, field.translated (0.0f, -20.0f));
    CHECK (host.value (ids::timeRightId) > previous);
    CHECK_THAT (host.value (ids::timeLeftId), WithinAbs (275.0, 0.1));
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::pingPong));
    REQUIRE (host.settleUntil ([&] { return graph.timeReadout() == "275 ms"; }));
    CHECK (graph.timeControl().getTitle() == "Time");
    CHECK (&graph.timeControl().parameter() == host.processor.parameterState().getParameter (ids::timeLeftId));
}

TEST_CASE ("Automating Sync and routing during a Trail gesture never moves the edit to the other side")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& graph = body.visualizer();
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::dual));
    host.set (ids::syncId, 0.0f);
    host.set (ids::timeRightId, 400.0f);
    REQUIRE (host.settleUntil ([&] { return body.channelSwitch().isShowing(); }));
    click (body.channelSwitch().segment (1));
    REQUIRE (host.settleUntil ([&] { return graph.timeReadout() == "R 400 ms"; }));
    const auto noteBefore = host.value (ids::noteLeftId);
    const auto first = graph.firstEchoHandle();
    const auto to = first.translated (32, 0);
    const auto held = juce::ModifierKeys::leftButtonModifier;
    graph.mouseDown (harness::mouseEvent (graph, first, held, first));
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::single));
    host.set (ids::syncId, 1.0f);
    CHECK (host.settleUntil ([&] { return body.timeParameterId() == ids::noteLeftId; }));
    CHECK (graph.timeReadout() == "R 400 ms");
    graph.mouseDrag (harness::mouseEvent (graph, to, held, first));
    graph.mouseUp (harness::mouseEvent (graph, to, {}, first));
    CHECK (host.value (ids::timeRightId) > 400.0f);
    CHECK (host.value (ids::noteLeftId) == noteBefore);
    CHECK (&graph.timeControl().parameter() == host.processor.parameterState().getParameter (ids::noteLeftId));
}

TEST_CASE ("In Trail, dragging the tail up raises Feedback and down lowers it, one undo step each, and a double-click resets it")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    host.settle();
    CHECK (picture.feedbackReadout() == juce::String::fromUTF8 ("Feedback \xc2\xb7 40%"));
    const auto from = picture.tailHandle();
    CHECK (picture.hitTest (juce::roundToInt (from.x), juce::roundToInt (from.y)));
    const int steps = host.processor.session().editHistory().undoSteps();
    // The view's height is the whole range, 0 to 200%: a tenth of it up is 20% more.
    drag (picture, from, from.translated (0.0f, -picture.plotArea().getHeight() / 10.0f));
    CHECK_THAT (host.value (ids::feedbackId), WithinAbs (60.0, 1.0));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    host.settle();
    const auto at = picture.tailHandle();
    drag (picture, at, at.translated (0.0f, picture.plotArea().getHeight() / 5.0f));
    CHECK_THAT (host.value (ids::feedbackId), WithinAbs (20.0, 1.5));
    host.settle();
    CHECK (picture.feedbackReadout() == juce::String::fromUTF8 ("Feedback \xc2\xb7 ") + juce::String (juce::roundToInt (host.value (ids::feedbackId))) + "%");
    picture.mouseDoubleClick (harness::mouseEvent (picture, picture.tailHandle(), juce::ModifierKeys::leftButtonModifier));
    CHECK_THAT (host.value (ids::feedbackId), WithinAbs (40.0, 0.01));
}

TEST_CASE ("Trail and Field report Feedback through fine drag, reset and undo", "[delay59]")
{
    const bool field = GENERATE (false, true);
    CAPTURE (field);
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    if (field) click (body.viewSwitch().segment (1));
    host.settle();
    auto& picture = body.visualizer();
    REQUIRE (picture.view() == (field ? View::field : View::trail));
    auto& history = host.processor.session().editHistory();
    const int depth = history.undoSteps();
    auto* feedback = host.processor.parameterState().getParameter (ids::feedbackId);
    REQUIRE (feedback != nullptr);
    const auto checkValue = [&] (double expected)
    {
        host.settle();
        auto& handle = picture.feedbackControl();
        REQUIRE (&handle.parameter() == feedback);
        auto* handler = handle.getAccessibilityHandler();
        REQUIRE (handler != nullptr);
        CHECK (handler->getRole() == juce::AccessibilityRole::slider);
        auto* value = handler->getValueInterface();
        REQUIRE (value != nullptr);
        const float actual = host.value (ids::feedbackId);
        CHECK_THAT (actual, WithinAbs (expected, 0.01));
        CHECK_THAT (value->getCurrentValue(), WithinAbs (actual, 0.01));
        const auto spoken = value->getCurrentValueAsString();
        CHECK (spoken.isNotEmpty());
        CHECK (spoken == plugkit::ui::accessibility::spokenValue (*feedback, feedback->getValue()));
    };

    checkValue (40.0);
    const auto move = [&] (bool fine)
    {
        const auto from = picture.tailHandle();
        const auto to = from.translated (0.0f, -picture.plotArea().getHeight() / 10.0f);
        const juce::ModifierKeys held (juce::ModifierKeys::leftButtonModifier | (fine ? juce::ModifierKeys::shiftModifier : 0));
        picture.mouseDown (harness::mouseEvent (picture, from, held, from));
        picture.mouseDrag (harness::mouseEvent (picture, (from + to) * 0.5f, held, from));
        picture.mouseDrag (harness::mouseEvent (picture, to, held, from));
        picture.mouseUp (harness::mouseEvent (picture, to, {}, from));
        REQUIRE (history.undoSteps() == depth + 1);
        return host.value (ids::feedbackId);
    };

    const auto ordinary = move (false);
    REQUIRE_THAT (ordinary, WithinAbs (60.0, 1.0));
    checkValue (ordinary);
    history.undo();
    checkValue (40.0);

    // Same pointer travel from the same value. Shift quarters the delta.
    const auto fine = move (true);
    REQUIRE_THAT (fine - 40.0f, WithinAbs ((ordinary - 40.0f) * 0.25f, 0.25));
    checkValue (fine);
    picture.mouseDoubleClick (harness::mouseEvent (picture, picture.tailHandle(), juce::ModifierKeys::leftButtonModifier));
    REQUIRE (history.undoSteps() == depth + 2);
    checkValue (40.0);
    history.undo();
    checkValue (fine);
    history.undo();
    checkValue (40.0);
    CHECK (history.undoSteps() == depth);
}

TEST_CASE ("In Trail, the first echo drags both ways: sideways for Time and up for Feedback, as one undo step; in Field only Time")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& picture = body.visualizer();
    host.set (ids::syncId, 0.0f);
    host.set (ids::timeLeftId, 400.0f);
    host.settle();
    CHECK (picture.timeControl().alsoDragged() == &picture.feedbackControl());
    const auto from = picture.firstEchoHandle();
    const float perMs = (from.x - picture.plotArea().getX()) / 400.0f;
    const int steps = host.processor.session().editHistory().undoSteps();
    // Right 100 ms and up a tenth of the view: 500 ms, and 20% more Feedback.
    drag (picture, from, from.translated (perMs * 100.0f, -picture.plotArea().getHeight() / 10.0f));
    CHECK_THAT (host.value (ids::timeLeftId), WithinAbs (500.0, 3.0));
    CHECK_THAT (host.value (ids::feedbackId), WithinAbs (60.0, 1.0));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    // Sideways only: Feedback stays.
    host.settle();
    const auto at = picture.firstEchoHandle();
    drag (picture, at, at.translated (-perMs * 100.0f, 0.0f));
    CHECK_THAT (host.value (ids::feedbackId), WithinAbs (60.0, 1.0));

    // Field drags the first echo for Time alone; Tone hides it.
    body.setView (delay1::PluginProcessor::View::field);
    host.settle();
    CHECK (picture.timeControl().alsoDragged() == nullptr);
    body.setView (delay1::PluginProcessor::View::trail);
    host.settle();
    CHECK (picture.timeControl().alsoDragged() == &picture.feedbackControl());
}

TEST_CASE ("Taps: a pill beside Freeze turns them on, and Trail shows their lane between the input and the first echo")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& picture = body.visualizer();
    auto& pill = body.tapsToggle();
    auto& lane = picture.tapLane();
    host.settle();
    CHECK (pill.isShowing());
    CHECK (staple::helpAt (&pill, &body).text.startsWith ("Adds taps between the echoes"));
    // Right of Freeze, level with it.
    const auto at = body.getLocalArea (&pill, pill.getLocalBounds());
    const auto freeze = body.getLocalArea (&body.freezeButton(), body.freezeButton().getLocalBounds());
    CHECK (at.getX() > freeze.getRight());
    CHECK (at.getCentreY() == freeze.getCentreY());
    // Off by default: no lane.
    CHECK_FALSE (lane.isVisible());

    click (pill);
    host.settle();
    CHECK (host.value (ids::tapsId) > 0.5f);
    CHECK (lane.isVisible());
    // From the input (the plot's left edge) to the first echo.
    CHECK (std::abs (static_cast<float> (lane.getX()) - picture.plotArea().getX()) <= 1.0f);
    CHECK (std::abs (static_cast<float> (lane.getRight()) - picture.firstEchoHandle().x) <= 1.0f);
    CHECK (lane.count() == 4);

    // A tap dragged right and up: its Time and Level, one step.
    const int steps = host.processor.session().editHistory().undoSteps();
    // topOf is in the view; the lane takes presses in its own pixels.
    const auto top = lane.topOf (1) - lane.getPosition().toFloat();
    REQUIRE (lane.tapAt (top).value_or (-1) == 1);
    drag (lane, top, top.translated (lane.getWidth() * 0.1f, 0.0f));
    CHECK_THAT (host.value (delay1::parameters::tapTimeId (1)), WithinAbs (0.5, 0.02));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    // Field and Tone hide it.
    body.setView (delay1::PluginProcessor::View::field);
    host.settle();
    CHECK_FALSE (lane.isVisible());
}

TEST_CASE ("The visualizer draws more echoes with more Feedback, and holds every one under Freeze, its button lit")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& picture = body.visualizer();
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::pingPong));
    host.set (ids::feedbackId, 20.0f);
    host.settle();
    const int few = picture.echoCount();
    host.set (ids::feedbackId, 80.0f);
    host.settle();
    CHECK (picture.echoCount() > few);

    host.set (ids::feedbackId, 20.0f);
    host.processor.setFreeze (true);
    host.settleUntil ([&] { return body.freezeButton().getToggleState(); });
    CHECK (body.freezeButton().getToggleState());
    CHECK (picture.echoCount() > few);
    host.processor.setFreeze (false);
    host.settleUntil ([&] { return ! body.freezeButton().getToggleState(); });
    CHECK_FALSE (body.freezeButton().getToggleState());
}

TEST_CASE ("Frequency draws Low Cut and Tone's curve after each of four passes, and its handles drag both cutoffs, one undo step each")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    const int viewSteps = host.processor.session().editHistory().undoSteps();
    click (body.viewSwitch().segment (2));
    host.settle();
    auto& picture = body.visualizer();
    REQUIRE (picture.view() == View::tone);
    CHECK (host.processor.session().editHistory().undoSteps() == viewSteps);
    auto& display = picture.frequencyDisplay();
    REQUIRE (display.isVisible());
    const plugkit::ui::display::DisplayGeometry plot { display.getWidth(), display.getHeight() };
    // The curve is the Engine's filters: at 1 kHz with Low Cut 80 Hz and Tone 6 kHz (the defaults), each pass a little
    // lower, the fourth four times the first in dB.
    const double one = picture.passDb (1000.0, 1), four = picture.passDb (1000.0, 4);
    CHECK (one < 0.0);
    CHECK (one > -1.0);
    CHECK_THAT (four, WithinAbs (4.0 * one, 1.0e-9));
    CHECK_THAT (std::pow (10.0, one / 20.0), Catch::Matchers::WithinRel (delay1::Engine::loopFilterGain (host.processor.heldSettings(), 1000.0, 48000.0), 0.02));

    // Tone's handle a tenth of the plot to the left: an octave or so down, as one undo step.
    const int steps = host.processor.session().editHistory().undoSteps();
    const juce::Point<float> toneAt { plot.xOf (6000), plot.yOf (0) };
    const float dx = -static_cast<float> (plot.width) / 10.0f;
    drag (display, toneAt, toneAt.translated (dx, plot.yOf (6) - plot.yOf (0)));
    const double expectedTone = plot.frequencyAt (toneAt.x + dx);
    CHECK_THAT (host.value (ids::resonanceId), WithinAbs (50.0, 0.1));
    CHECK_THAT (host.value (ids::toneId), Catch::Matchers::WithinRel (expectedTone, 0.02));
    CHECK (host.value (ids::toneId) < 4000.0f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    // Arrow keys adjust resonance after the Tone node is selected.
    CHECK (display.keyPressed (juce::KeyPress (juce::KeyPress::upKey)));
    display.keyStateChanged (false);
    CHECK (host.value (ids::resonanceId) > 50.0f);
    host.processor.session().editHistory().undo();

    // Grab the raised Tone node again. A vertical move must not shift the cutoff.
    host.settle();
    const juce::Point<float> raised { plot.xOf (expectedTone), plot.yOf (6) };
    drag (display, raised, { raised.x, plot.yOf (3) });
    CHECK_THAT (host.value (ids::resonanceId), WithinAbs (25.0, 0.1));
    CHECK_THAT (host.value (ids::toneId), WithinAbs (expectedTone, 0.1));
    host.processor.session().editHistory().undo();

    // Low Cut's to the right, kept to its range (2 kHz at most).
    host.settle();
    const juce::Point<float> lowAt { plot.xOf (80), plot.yOf (0) };
    drag (display, lowAt, lowAt.translated (static_cast<float> (plot.width), 0.0f));
    CHECK_THAT (host.value (ids::lowCutId), WithinAbs (2000.0, 1.0e-3));

    host.processor.session().editHistory().undo();
    host.processor.session().editHistory().undo();
    CHECK_THAT (host.value (ids::toneId), WithinAbs (6000, 0.1));
    CHECK_THAT (host.value (ids::resonanceId), WithinAbs (0, 0.01));
    for (const float resonance : { 0.0f, 70.0f, 100.0f })
    {
        host.set (ids::resonanceId, resonance);
        for (const float cutoff : { 3000.0f, 20000.0f })
        {
            host.set (ids::toneId, cutoff);
            host.set (ids::lowCutId, cutoff > 10000 ? 20.0f : 150.0f);
            for (double hz : { 80.0, 1000.0, 3000.0, 16000.0 })
            {
                const double magnitude = delay1::Engine::loopFilterGain (host.processor.heldSettings(), hz, 48000.0);
                CHECK_THAT (picture.passDb (hz, 4), WithinAbs (80 * std::log10 (magnitude), 0.001));
            }
        }
    }

    // Trail's handles are back on Trail.
    click (body.viewSwitch().segment (0));
    host.settle();
    CHECK_FALSE (display.isVisible());
}

TEST_CASE ("Tone is saved with the session as the other views are")
{
    Editor host;
    bodyOf (host).setView (View::tone);
    host.settle();
    const auto session = savedSession (host.processor);
    host::TemporaryProcessor other;
    other.setStateInformation (session.getData(), static_cast<int> (session.getSize()));
    CHECK (other.view() == View::tone);
}

TEST_CASE ("In Field, dragging the first echo farther sets a longer Time, the farthest echo sets Feedback, and the edge arrows set Width")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    click (body.viewSwitch().segment (1));
    host.set (ids::syncId, 0.0f);
    host.set (ids::timeLeftId, 300.0f);
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::pingPong));
    host.settle();
    auto& picture = body.visualizer();
    REQUIRE (picture.view() == View::field);
    const auto first = picture.firstEchoHandle();
    CHECK (picture.hitTest (juce::roundToInt (first.x), juce::roundToInt (first.y)));
    // Field holds its depth scale during a gesture and re-scales on release. Drag back
    // before releasing so that returning to the starting pixel restores the original time.
    const auto held = juce::ModifierKeys::leftButtonModifier;
    picture.mouseDown (harness::mouseEvent (picture, first, held, first));
    picture.mouseDrag (harness::mouseEvent (picture, first.translated (0.0f, -30.0f), held, first));
    CHECK (host.value (ids::timeLeftId) > 330.0f);
    host.settle();
    CHECK (picture.firstEchoHandle().y < first.y);
    picture.mouseDrag (harness::mouseEvent (picture, first, held, first));
    picture.mouseUp (harness::mouseEvent (picture, first, {}, first));
    CHECK_THAT (host.value (ids::timeLeftId), WithinAbs (300.0, 15.0));

    host.settle();
    const auto tail = picture.tailHandle();
    CHECK (picture.hitTest (juce::roundToInt (tail.x), juce::roundToInt (tail.y)));
    drag (picture, tail, tail.translated (0.0f, -picture.plotArea().getHeight() / 10.0f));
    CHECK_THAT (host.value (ids::feedbackId), WithinAbs (60.0, 1.0));

    // Width, at its 100% default: the right arrow dragged half its throw inwards narrows it to 50%, and the left a
    // quarter outwards widens it to 75%.
    host.settle();
    CHECK (picture.widthReadout() == juce::String::fromUTF8 ("Width \xc2\xb7 100%"));
    const float throw_ = picture.plotArea().getWidth() * 0.35f;
    const auto right = picture.widthArrow (true);
    CHECK (picture.hitTest (juce::roundToInt (right.x), juce::roundToInt (right.y)));
    drag (picture, right, right.translated (-throw_ * 0.5f, 0.0f));
    CHECK_THAT (host.value (ids::widthId), WithinAbs (50.0, 1.0));
    host.settle();
    const auto left = picture.widthArrow (false);
    drag (picture, left, left.translated (-throw_ * 0.25f, 0.0f));
    CHECK_THAT (host.value (ids::widthId), WithinAbs (75.0, 1.0));
}

TEST_CASE ("With Key on Sidechain and no Sidechain connected, the visualizer says so")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    host.settle();
    CHECK (picture.message().isEmpty());
    host.set (ids::keySourceId, static_cast<float> (delay1::KeySource::sidechain));
    // An enabled sidechain with no audio yet is a valid external key.
    playHits (host, 0.2, 0.0);
    CHECK (bodyOf (host).keyListenButton().isEnabled());
    CHECK (picture.message().isEmpty());
    CHECK (editorOf (host).footer().keySelector().chip().getButtonText() == "External");
    // Listening to a silent send is still an audition. The meter must
    // identify the signal even with the helper closed and the bars empty.
    auto& wet = bodyOf (host);
    auto* caption = harness::findChild<plugkit::ui::MeterLabel> (wet, [] (auto& c) { return c.getName() == "OUT"; });
    REQUIRE (caption != nullptr);
    const auto bounds = caption->getBounds();
    wet.keyListenButton().setState (juce::Button::buttonDown);
    REQUIRE (host.processor.keyListen());
    CHECK (host.settleUntil ([&] { return caption->getName() == "KEY"; }));
    CHECK (wet.outputMeter().getTitle() == "Key Listen Output Meter");
    CHECK (caption->getBounds() == bounds);
    wet.keyListenButton().setState (juce::Button::buttonNormal);
    CHECK (host.settleUntil ([&] { return caption->getName() == "OUT"; }));
    CHECK (wet.outputMeter().getTitle() == "Output Meter");
    playHits (host, 0.2, 0.5);
    host.settleUntil ([&] { return picture.message().isEmpty(); });
    CHECK (picture.message().isEmpty());

    // With no Sidechain bus at all, it isn't, whatever plays, and the Key meter reads nothing.
    host.editor.reset();
    removeSidechain (host);
    reopen (host);
    playHits (host, 0.2, 0.5);
    CHECK (editorOf (host).footer().keySelector().chip().getButtonText() == "No bus");
    auto& listen = bodyOf (host).keyListenButton();
    CHECK_FALSE (listen.isEnabled());
    CHECK (staple::helpTextOf (listen).contains ("Enable the sidechain"));
    CHECK (juce::String (bodyOf (host).visualizer().message()) == delay1::Visualizer::missingSidechainText);
    CHECK (bodyOf (host).duckGatePanel().threshold().levelShown() < -59.0);
    host.set (ids::keySourceId, static_cast<float> (delay1::KeySource::input));
    host.settleUntil ([&] { return bodyOf (host).visualizer().message().isEmpty(); });
    CHECK (bodyOf (host).visualizer().message().isEmpty());
    REQUIRE (listen.isEnabled());
    CHECK (staple::helpTextOf (listen).contains ("Hold to hear"));
    listen.setState (juce::Button::buttonDown);
    REQUIRE (host.processor.keyListen());
    REQUIRE (host.settleUntil ([&] { return bodyOf (host).outputMeter().getTitle() == "Key Listen Output Meter"; }));
    host.set (ids::keySourceId, static_cast<float> (delay1::KeySource::sidechain));
    host.settleUntil ([&] { return ! listen.isEnabled(); });
    CHECK_FALSE (host.processor.keyListen());
    CHECK (bodyOf (host).outputMeter().getTitle() == "Output Meter");
    CHECK (harness::findChild<plugkit::ui::MeterLabel> (bodyOf (host), [] (auto& c) { return c.getName() == "OUT"; }) != nullptr);
    CHECK_FALSE (listen.getToggleState());
}

TEST_CASE ("The Duck meter reports the processed key and clears in bypass")
{
    Editor host;
    host.set (ids::duckId, 50.0f);
    host.processor.prepareToPlay (48000.0, 960);
    juce::AudioBuffer<float> block (4, 960);
    juce::MidiBuffer midi;
    for (int b = 0; b < 20; ++b)
    {
        block.clear();
        for (int i = 0; i < 960; ++i)
            block.setSample (0, i, 0.5f);
        host.processor.processBlock (block, midi);
    }
    CHECK_THAT (host.processor.readLevels().duckReductionDb, WithinAbs (12.0, 0.05));
    host.processor.processBlockBypassed (block, midi);
    CHECK (host.processor.readLevels().duckReductionDb == 0.0);
}

TEST_CASE ("The level feed: the input's peak, and the key's (the input, or the Sidechain on Key Source Sidechain)")
{
    Editor host;
    host.set (ids::inputGainId, -6.0f);
    playHits (host, 0.6);
    host.editor.reset();
    host.processor.readLevels();
    juce::AudioBuffer<float> buffer (4, 960);
    juce::MidiBuffer midi;
    buffer.clear();
    for (int i = 0; i < 960; ++i)
    {
        buffer.setSample (0, i, 0.25f);
        buffer.setSample (1, i, 0.25f);
        buffer.setSample (2, i, 0.05f); // the Sidechain
    }
    host.processor.processBlock (buffer, midi);
    auto levels = host.processor.readLevels();
    CHECK_THAT (levels.inputDb, WithinAbs (-18.04, 0.05));
    CHECK_THAT (levels.keyDb, WithinAbs (-18.04, 0.05));
    host.set (ids::keySourceId, static_cast<float> (delay1::KeySource::sidechain));
    for (int ch = 0; ch < 2; ++ch)
        buffer.clear (ch, 0, 960);
    for (int i = 0; i < 960; ++i)
        buffer.setSample (2, i, 0.05f);
    host.processor.processBlock (buffer, midi);
    levels = host.processor.readLevels();
    CHECK_THAT (levels.keyDb, WithinAbs (-26.02, 0.05));
    // A read takes them: the next one, with nothing played, is at the floor.
    levels = host.processor.readLevels();
    CHECK (levels.inputDb <= plugkit::levelFloorDb);
    CHECK (levels.keyDb <= plugkit::levelFloorDb);
}

TEST_CASE ("Tap sets the time between taps on both channels: in ms with Sync off, the nearest Note Value with it on, one undo step")
{
    Editor host;
    auto& processor = host.processor;
    host.set (ids::syncId, 0.0f);
    host.set (ids::timeRightId, 100.0f);
    const int steps = processor.session().editHistory().undoSteps();
    processor.tap (10.0);
    CHECK (processor.session().editHistory().undoSteps() == steps);
    processor.tap (10.48);
    CHECK_THAT (host.value (ids::timeLeftId), WithinAbs (480.0, 0.1));
    CHECK_THAT (host.value (ids::timeRightId), WithinAbs (480.0, 0.1));
    CHECK (processor.session().editHistory().undoSteps() == steps + 1);

    host.set (ids::syncId, 1.0f);
    host.set (ids::noteRightId, noteChoice (plugkit::NoteLength::sixteenth));
    processor.tap (10.98); // 0.49 s on average, at 120 BPM: a quarter note
    CHECK (juce::roundToInt (host.value (ids::noteLeftId)) == noteIndex (plugkit::NoteLength::quarter));
    CHECK (juce::roundToInt (host.value (ids::noteRightId)) == noteIndex (plugkit::NoteLength::quarter));

    // The Tap button taps.
    auto& tap = bodyOf (host).tapButton();
    CHECK (tap.getTitle() == "Tap tempo");
    const int before = processor.session().editHistory().undoSteps();
    click (tap);
    CHECK (processor.session().editHistory().undoSteps() >= before);
}

TEST_CASE ("The editor's snapshots: Trail, Field, Field frozen on Lo-Fi, Ping-Pong with the Gate, a missing Sidechain, the preset menu")
{
    Editor host;
    // A vocal throw: 1/4 at 120 BPM, Feedback 35%, Mix 35%, Tone 4 kHz, Drive 2 dB, Wow 15%, Duck 60%, Ping-Pong.
    host.set (ids::noteLeftId, noteChoice (plugkit::NoteLength::quarter));
    host.set (ids::feedbackId, 35.0f);
    host.set (ids::mixId, 35.0f);
    host.set (ids::toneId, 4000.0f);
    host.set (ids::driveId, 2.0f);
    host.set (ids::wowId, 15.0f);
    host.set (ids::duckId, 60.0f);
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::pingPong));
    playHits (host, 1.6);
    writeShot (host, "1-trail");



    // A lo-fi haze in Field: 1/4 dotted, Feedback 55%, Wow 40%, Tone 3 kHz, no Duck, still Ping-Pong.
    bodyOf (host).timeControl().choiceDots()->pick (static_cast<int> (delay1::Style::loFi));
    host.set (ids::noteLeftId, noteChoice (plugkit::NoteLength::quarter, plugkit::NoteFeel::dotted));
    host.set (ids::feedbackId, 55.0f);
    host.set (ids::wowId, 40.0f);
    host.set (ids::toneId, 3000.0f);
    host.set (ids::driveId, 0.0f);
    host.set (ids::duckId, 0.0f);
    bodyOf (host).setView (View::field);
    playHits (host, 1.2);
    writeShot (host, "3-field");
    host.processor.setFreeze (true);
    playHits (host, 0.6);
    writeShot (host, "4-field-frozen-lofi");
    host.processor.setFreeze (false);

    // Gated drums in Trail: Clean, 1/8, Feedback 40%, Mix 40%, Tone 12 kHz, the Gate on at -30 dB, Ping-Pong.
    bodyOf (host).setView (View::trail);
    bodyOf (host).timeControl().choiceDots()->pick (static_cast<int> (delay1::Style::clean));
    host.set (ids::noteLeftId, noteChoice (plugkit::NoteLength::eighth));
    host.set (ids::feedbackId, 40.0f);
    host.set (ids::mixId, 40.0f);
    host.set (ids::toneId, 12000.0f);
    host.set (ids::wowId, 0.0f);
    host.set (ids::gateId, 1.0f);
    host.set (ids::gateThresholdId, -30.0f);
    playHits (host, 1.6);
    writeShot (host, "5-trail-pingpong-gate");

    // Key on Sidechain with none connected.
    host.editor.reset();
    removeSidechain (host);
    host.set (ids::gateId, 0.0f);
    host.set (ids::duckId, 40.0f);
    host.set (ids::keySourceId, static_cast<float> (delay1::KeySource::sidechain));
    reopen (host);
    playHits (host, 1.0);
    CHECK (bodyOf (host).visualizer().message().isNotEmpty());
    writeShot (host, "6-missing-sidechain");

    // The preset menu, open on the Vocals group with Vocal Throw highlighted: its Try note under the list.
    auto* browser = harness::findChild<plugkit::ui::PresetBrowser> (*host.editor);
    REQUIRE (browser != nullptr);
    const plugkit::ui::PresetLibrary::Entry loaded { "Slapback", "Factory/Vocals", {}, {} };
    browser->open ("Slapback", &loaded);
    auto* list = harness::findChild<juce::ListBox> (*browser);
    REQUIRE (list != nullptr);
    list->selectRow (1);
    CHECK (browser->getListTitle() == "Vocals");
    CHECK (browser->getHintText() == "Try: Duck on Width, then Mix in Out.");
    writeShot (host, "7-preset-menu");
}

TEST_CASE ("The tone and timing controls fit alongside the open Gate panel at minimum width")
{
    Editor host;
    auto& body = bodyOf (host);
    const auto size = delay1::PluginProcessor::window.minimum;
    host.editor->setSize (size.x, size.y);
    body.duckGateTab().setOpen (true);
    host.settle();
    const auto bounds = body.controlStrip().getBounds();
    int previous = bounds.getX();
    for (auto* k : { &body.labelledKnob (ids::pitchId).knob(),
                     &body.labelledKnob (ids::diffuseId).knob(), &body.labelledKnob (ids::feelId).knob(),
                     &body.timeControl().knob(), &body.labelledKnob (ids::toneId).knob(),
                     &body.labelledKnob (ids::driveId).knob(), &body.labelledKnob (ids::widthId).knob() })
    {
        CAPTURE (k->getTitle());
        CHECK (k->isShowing());
        const auto face = body.getLocalArea (k, k->getLocalBounds()).getCentre();
        const int radius = juce::roundToInt (k->getFaceRadius());
        CHECK (face.x - radius >= previous);
        CHECK (face.x + radius <= bounds.getRight());
        CHECK (body.getLocalBounds().contains (face));
        previous = face.x + radius;
    }
    REQUIRE (body.duckGatePanel().isShowing());
    CHECK_FALSE (body.duckGatePanel().getBounds().intersects (body.timeControl().getBounds()));
}

TEST_CASE ("The view's hints show only while the pointer is over it: at rest Trail shows its echoes and handles alone")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& view = body.visualizer();
    juce::Point<int> pointer { -10000, -10000 };
    view.pointerOnScreen = [&pointer] { return pointer; };
    host.settle (40);
    CHECK (view.hintAlpha() == 0.0f);
    // The pointer over the view: the hints ease in.
    pointer = view.getScreenBounds().getCentre();
    host.settleUntil ([&] { return view.hintAlpha() >= 1.0f; });
    CHECK (view.hintAlpha() == 1.0f);
    // Away again, they fade out.
    pointer = { -10000, -10000 };
    host.settleUntil ([&] { return view.hintAlpha() <= 0.0f; });
    CHECK (view.hintAlpha() == 0.0f);
    view.pointerOnScreen = nullptr;
}

TEST_CASE ("Loading a preset releases the pressed icon and key repeat cannot restart the hold")
{
    Editor host;
    host.settle();
    auto& body = bodyOf (host);
    const bool freeze = GENERATE (false, true);
    auto& button = freeze ? body.freezeButton() : body.keyListenButton();
    const auto active = [&] { return freeze ? host.processor.freezeOn() : host.processor.keyListen(); };
    const auto preset = host.processor.session().presetState();
    const juce::KeyPress space (juce::KeyPress::spaceKey);
    button.grabKeyboardFocus();
    REQUIRE (host.hold (space));
    REQUIRE (active());
    REQUIRE (button.isDown());
    REQUIRE (host.processor.session().loadPreset (preset, "Reset"));
    host.settleUntil ([&] { return ! button.getToggleState(); });
    CHECK_FALSE (button.isDown());
    CHECK_FALSE (button.getToggleState());
    CHECK_FALSE (active());
    REQUIRE (host.hold (space));
    CHECK_FALSE (active());
    host.release();
    CHECK_FALSE (active());
    REQUIRE (host.hold (space));
    CHECK (active());
    host.release();
}

TEST_CASE ("Key Listen is momentary across pointer, keyboard, focus changes and closing the editor")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& listen = body.keyListenButton();
    CHECK (listen.isShowing());
    CHECK_FALSE (listen.getBounds().intersects (body.freezeButton().getBounds()));
    host.processor.setKeyListen (true);
    host.settleUntil ([&] { return listen.getToggleState(); });
    CHECK (listen.getToggleState());
    CHECK (staple::helpTextOf (listen).contains ("Release"));
    CHECK (listen.getDescription() == staple::helpTextOf (listen));
    host.set (ids::globalBypassId, 1.0f);
    host.settle();
    CHECK_FALSE (host.processor.keyListen());
    host.set (ids::globalBypassId, 0.0f);
    host.settle();
    CHECK_FALSE (listen.getToggleState());
    listen.grabKeyboardFocus();
    REQUIRE (host.hold (juce::KeyPress (juce::KeyPress::spaceKey)));
    CHECK (host.processor.keyListen());
    host.release();
    CHECK_FALSE (host.processor.keyListen());
    REQUIRE (host.hold (juce::KeyPress (juce::KeyPress::spaceKey)));
    body.tapButton().grabKeyboardFocus();
    CHECK_FALSE (host.processor.keyListen());
    host.release();
    listen.setState (juce::Button::buttonDown);
    REQUIRE (host.processor.keyListen());
    listen.setState (juce::Button::buttonOver);
    CHECK_FALSE (host.processor.keyListen());
    listen.setState (juce::Button::buttonDown);
    REQUIRE (host.processor.keyListen());
    body.setVisible (false);
    CHECK_FALSE (host.processor.keyListen());
    body.setVisible (true);
    listen.setState (juce::Button::buttonDown);
    REQUIRE (host.processor.keyListen());
    host.editor.reset();
    CHECK_FALSE (host.processor.keyListen());
}

TEST_CASE ("Mono follows one interval and keeps Duck on the face without rewriting stored stereo settings")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& graph = body.visualizer();
    auto& footer = editorOf (host).footer();
    const auto layout = [&host] (juce::AudioChannelSet channels) {
        auto buses = host.processor.getBusesLayout();
        buses.inputBuses.set (0, channels);
        buses.outputBuses.set (0, channels);
        REQUIRE (host.processor.setBusesLayout (buses));
        host.processor.prepareToPlay (48000.0, 512);
    };
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::dual));
    host.set (ids::syncId, 0.0f);
    host.set (ids::timeLeftId, 250.0f);
    host.set (ids::timeRightId, 780.0f);
    host.set (ids::noteRightId, noteChoice (plugkit::NoteLength::sixteenth));
    host.set (ids::widthId, 35.0f);
    host.set (ids::pitchMirrorId, 1.0f);
    REQUIRE (host.settleUntil ([&] { return body.channelSwitch().isShowing(); }));
    click (body.channelSwitch().segment (1));
    REQUIRE (host.settleUntil ([&] { return graph.timeReadout() == "R 780 ms"; }));
    const int before = host.processor.session().editHistory().undoSteps();
    footer.stereoSelector().chip().grabKeyboardFocus();
    REQUIRE (footer.stereoSelector().hasKeyboardFocus (true));
    layout (juce::AudioChannelSet::mono());
    REQUIRE (host.settleUntil ([&] { return ! footer.stereoSelector().isShowing() && graph.timeReadout() == "250 ms"; }));
    CHECK (footer.timeChangeSelector().chip().hasKeyboardFocus (false));
    CHECK_FALSE (footer.startSelector().isShowing());
    CHECK (footer.timeChangeSelector().isShowing());
    CHECK_FALSE (body.channelSwitch().isShowing());
    CHECK_FALSE (body.pitchMirrorButton().isShowing());
    CHECK (body.pitchLoopButton().isShowing());
    CHECK_FALSE (body.ring (ids::spreadId).isShowing());
    CHECK_FALSE (body.ring (ids::crossId).isShowing());
    CHECK_FALSE (body.labelledKnob (ids::widthId).isShowing());
    CHECK_FALSE (body.ring (ids::duckId).isShowing());
    CHECK (body.timeParameterId() == ids::timeLeftId);
    CHECK (host.processor.session().editHistory().undoSteps() == before);
    auto& duck = body.labelledKnob (ids::duckId);
    REQUIRE (duck.isShowing());
    CHECK (duck.labelText() == "Duck");
    CHECK (duck.knob().commitTypedText ("27%"));
    CHECK_THAT (host.value (ids::duckId), WithinAbs (27.0, 0.01));
    CHECK_THAT (host.value (ids::widthId), WithinAbs (35.0, 0.01));
    body.setView (View::field);
    REQUIRE (host.settleUntil ([&] { return ! graph.widthControl (false).isShowing() && ! graph.widthControl (true).isShowing(); }));
    CHECK_THAT (graph.firstEchoHandle().x, WithinAbs (graph.openArea().getCentreX(), 1.0));
    host.processor.tap (10.0);
    host.processor.tap (10.48);
    CHECK_THAT (host.value (ids::timeLeftId), WithinAbs (480.0, 0.1));
    CHECK_THAT (host.value (ids::timeRightId), WithinAbs (780.0, 0.1));
    host.set (ids::syncId, 1.0f);
    host.processor.tap (10.98);
    CHECK (juce::roundToInt (host.value (ids::noteLeftId)) == noteIndex (plugkit::NoteLength::quarter));
    CHECK (juce::roundToInt (host.value (ids::noteRightId)) == noteIndex (plugkit::NoteLength::sixteenth));
    host.set (ids::syncId, 0.0f);
    layout (juce::AudioChannelSet::stereo());
    REQUIRE (host.settleUntil ([&] { return footer.stereoSelector().isShowing() && graph.timeReadout() == "R 780 ms"; }));
    CHECK (body.channelSwitch().chosen() == 1);
    CHECK (body.timeParameterId() == ids::timeRightId);
    CHECK (body.pitchMirrorButton().isShowing());
    CHECK (body.pitchMirrorButton().getToggleState());
    CHECK (graph.widthControl (true).isShowing());
    CHECK (body.labelledKnob (ids::widthId).isShowing());
    CHECK (body.ring (ids::duckId).isShowing());
    CHECK_THAT (body.ring (ids::duckId).getValue(), WithinAbs (27.0, 0.01));
    CHECK_FALSE (duck.isShowing());
}

TEST_CASE ("Freeze keeps a deliberate latch but releases an interrupted mouse hold")
{
    Editor host;
    host.settle();
    auto& body = bodyOf (host);
    auto& freeze = body.freezeButton();
    const auto centre = freeze.getLocalBounds().getCentre().toFloat();
    const juce::ModifierKeys left { juce::ModifierKeys::leftButtonModifier };
    const auto begin = [&] {
        freeze.mouseDown (harness::mouseEvent (freeze, centre, left));
        REQUIRE (host.processor.freezeOn());
        REQUIRE (freeze.isHeldOn());
        CHECK (staple::helpTextOf (freeze).contains ("Holding"));
    };
    freeze.mouseDown (harness::mouseEvent (freeze, centre, juce::ModifierKeys::rightButtonModifier));
    freeze.mouseUp (harness::mouseEvent (freeze, centre));
    CHECK_FALSE (host.processor.freezeOn());

    begin();
    body.setVisible (false);
    CHECK_FALSE (host.processor.freezeOn());
    CHECK_FALSE (freeze.isHeldOn());
    body.setVisible (true);
    freeze.mouseUp (harness::mouseEvent (freeze, centre));
    CHECK_FALSE (host.processor.freezeOn());

    begin();
    SECTION ("Interrupted hold")
    {
        host.editor.reset();
        CHECK_FALSE (host.processor.freezeOn());
    }
    SECTION ("Completed latch")
    {
        freeze.mouseUp (harness::mouseEvent (freeze, centre));
        REQUIRE (host.processor.freezeOn());
        CHECK (staple::helpTextOf (freeze).contains ("Latched"));
        host.editor.reset();
        CHECK (host.processor.freezeOn());
    }
}
