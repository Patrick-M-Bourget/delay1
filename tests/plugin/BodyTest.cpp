// The editor's body: the controls up front and in the advanced row, each on its host parameter and titled for a screen
// reader; the Time knob following Sync and Dual's channel; the footer's selectors; the footer's Advanced toggle and the
// visualizer's view,
// kept with the session but in no Preset and no undo step; Spread greyed outside Single and the Gate reading Off while
// off; the Key meter's Gate Threshold line; the visualizer's drags (Time and Feedback in Trail; Time, Feedback and Width
// in Field); its missing-Sidechain message; the level feed; Tap; Freeze's light; and the snapshots.

#include "Parameters.h"
#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "delay1/Tap.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/KeyMeter.h"
#include "plugkit/ui/PresetBrowser.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <catch2/catch_test_macros.hpp>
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

TEST_CASE ("Up front: Time with Tap and Sync, Feedback and Mix, Color, Duck & Gate, and Freeze on the view, each titled and with its hint")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    for (const auto* title : { "Note Value Left", "Feedback", "Mix", "Tone", "Drive", "Wow" })
    {
        CAPTURE (title);
        host.showing<staple::Knob> (title);
    }
    for (const auto* title : { "Sync", "Tap", "Freeze", "Advanced controls", "Global Bypass", "Duck & Gate", "View", "Trail", "Field", "Tone",
                               "Style", "Delay Mode" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }
    // What each control does is its help, which the help strip shows (Pat's plan of 2026-12-13): no hint line under it.
    const auto helpOf = [&body] (juce::Component& c) { return staple::helpAt (&c, &body).text; };
    CHECK (helpOf (body.timeControl().knob()) == "How far apart the echoes are. Tap sets it from your taps, Sync locks it to the beat.");
    CHECK (helpOf (body.feedbackControl().knob()) == "How many times the echoes repeat.");
    CHECK (helpOf (body.mixControl().knob()) == "How loud the echoes are against your dry sound.");
    CHECK (helpOf (body.labelledKnob (ids::toneId).knob()) == "Darker to brighter echoes.");
    CHECK (helpOf (body.labelledKnob (ids::driveId).knob()) == "Adds grit to the echoes.");
    CHECK (helpOf (body.labelledKnob (ids::wowId).knob()) == "Adds tape wobble to the echoes.");
    CHECK (helpOf (body.labelledKnob (ids::diffuseId).knob()) == "Smears each repeat a little more, from crisp echoes to a wash.");
    CHECK (helpOf (body.labelledKnob (ids::pitchId).knob()) == "Shifts the repeats up or down, in semitones.");
    CHECK (helpOf (body.pitchLoopButton()).startsWith ("In the loop, each repeat shifts again"));
    auto& panel = body.duckGatePanel();
    CHECK (helpOf (panel.firstKnob()).endsWith ("Listens to the Key."));
    CHECK (helpOf (panel.threshold()).startsWith ("Stops the echoes when the key falls under this."));
    CHECK (helpOf (panel.secondKnob()) == "How fast the gate closes once the key stops.");
    CHECK (helpOf (body.syncButton()).startsWith ("Locks Time to the beat"));
    CHECK (helpOf (body.tapButton()).startsWith ("Tap the beat"));
    CHECK (helpOf (body.freezeButton()).startsWith ("Holds the echoes"));
    CHECK (helpOf (body.gateButton()) == "Turns the Gate on or off.");
    CHECK (helpOf (body.keyChoice()).startsWith ("What Duck and the Gate listen to"));
    CHECK (helpOf (*body.mainRow().opener (body.mixControl())).startsWith ("Opens Duck and the Gate"));
    for (juce::Button* b : { static_cast<juce::Button*> (&body.syncButton()), static_cast<juce::Button*> (&body.tapButton()),
                             static_cast<juce::Button*> (&body.freezeButton()), static_cast<juce::Button*> (&body.gateButton()) })
        CHECK (b->getTooltip().isEmpty());
    // The defaults read as the spec has them.
    CHECK (body.timeControl().valueText() == "1/8 dotted");
    CHECK (body.feedbackControl().valueText() == "40%");
    CHECK (body.mixControl().valueText() == "30%");
    CHECK (body.labelledKnob (ids::toneId).valueText() == "6.00 kHz");
    // Spread, Width and Low Cut on Time's, Mix's and Tone's rings, titled as their parameters, each with its help.
    for (const auto* id : { ids::spreadId, ids::crossId, ids::widthId, ids::lowCutId })
    {
        CAPTURE (id);
        CHECK (body.ring (id).isShowing());
        CHECK (body.ring (id).getTitle() == host.parameter (id).getName (64));
        CHECK_FALSE (helpOf (body.ring (id)).startsWith (body.ring (id).getTitle() + ","));
    }
    CHECK (helpOf (body.ring (ids::spreadId)).endsWith ("in Single mode."));
    CHECK (helpOf (body.ring (ids::widthId)).contains ("At 0% they meet in the centre."));
    CHECK (helpOf (body.ring (ids::lowCutId)).startsWith ("Remove bass from each repeat."));
    // The advanced row waits for the footer's Advanced, and Dual's Left and Right switch for Dual.
    CHECK_FALSE (body.labelledKnob (ids::feelId).isShowing());
    // Duck & Gate waits, closed, behind the » beside Mix.
    CHECK_FALSE (panel.isShowing());
    CHECK_FALSE (body.timeChangeSwitch().isShowing());
    CHECK_FALSE (body.channelSwitch().isShowing());
    // The visualizer fills the top, the Key and Output meters at its right; the slab floats centred on the bottom in eq1's
    // floating shape, narrower than the window, the visualizer running on behind its bell and the meters stopping above
    // it; the view switch sits in the visualizer.
    const auto& slab = body.controlSlab();
    CHECK (slab.getBottom() == body.getHeight());
    CHECK (std::abs (slab.getBounds().getCentreX() - body.getLocalBounds().getCentreX()) <= 1);
    CHECK (slab.getWidth() < body.getWidth());
    CHECK (body.visualizer().getBottom() == staple::ControlSlab::displayBottom (slab.getBounds()));
    CHECK (body.visualizer().getY() < slab.getY());
    // One meter at the right edge, Out: the key's level is in the Gate's fader.
    CHECK (body.outputMeter().getBottom() <= slab.getY());
    CHECK (body.outputMeter().getX() >= body.visualizer().getRight());
    CHECK (harness::findChild<plugkit::ui::KeyMeter> (body) == nullptr);
    CHECK (body.viewSwitch().getParentComponent() == &body.visualizer());
    CHECK (body.visualizer().getLocalBounds().contains (body.viewSwitch().getBounds()));
    // The visualizer knows how much the slab covers, and in Field its floor's front (the Width arrows, the L and R
    // corners) stands above the slab, closed and open.
    CHECK (body.visualizer().coveredBottom() == staple::ControlSlab::coveredDisplay);
    body.setView (View::field);
    for (const bool open : { false, true })
    {
        CAPTURE (open);
        body.setExpanded (open);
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

TEST_CASE ("Every knob moves its own host parameter, the advanced row's too, and the buttons and Time Change theirs")
{
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true);
    body.mainRow().showPanel (body.mixControl(), true, false);
    host.settle();
    for (const auto* id : { ids::spreadId, ids::crossId, ids::widthId, ids::lowCutId })
    {
        CAPTURE (id);
        auto& ring = body.ring (id);
        ring.setValue (ring.getMinimum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (0.0, 1.0e-6));
        ring.setValue (ring.getMaximum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (1.0, 1.0e-6));
    }
    for (const auto* id : { ids::feedbackId, ids::mixId, ids::toneId, ids::driveId, ids::wowId, ids::diffuseId, ids::duckId, ids::feelId,
                            ids::gateReleaseId, ids::noteLeftId })
    {
        CAPTURE (id);
        auto& knob = host.showing<staple::Knob> (host.parameter (id).getName (64));
        knob.setValue (knob.getMinimum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (0.0, 1.0e-6));
        knob.setValue (knob.getMaximum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (1.0, 1.0e-6));
    }
    for (const auto* title : { "Time Change", "By Style", "Glide", "Jump" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }
    click (body.syncButton());
    CHECK (host.value (ids::syncId) < 0.5f);
    click (body.gateButton());
    CHECK (host.value (ids::gateId) > 0.5f);
    click (body.freezeButton());
    CHECK (host.processor.freezeOn());
    const int steps = host.processor.session().editHistory().undoSteps();
    click (body.timeChangeSwitch().segment (2));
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
    host.settleUntil ([&] { return body.timeControl().hintText().startsWith ("Held"); });
    CHECK (body.timeControl().hintText().startsWith ("Held at 8.00 s, the longest the line holds. How far apart"));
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
    CHECK (body.channelSwitch().segment (1).getTitle() == "Right");
    click (body.channelSwitch().segment (1));
    host.settle();
    CHECK (body.timeParameterId() == ids::timeRightId);
    CHECK (knob.getTitle() == "Time Right");
    knob.setValue (knob.getMaximum(), juce::sendNotificationSync);
    CHECK_THAT (host.value (ids::timeRightId), WithinAbs (4000.0, 0.1));
    CHECK_THAT (host.value (ids::timeLeftId), WithinAbs (1.0, 1.0e-3));
    // Out of Dual, it sets Left's again.
    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::pingPong));
    host.settleUntil ([&] { return ! body.channelSwitch().isShowing(); });
    CHECK (body.timeParameterId() == ids::timeLeftId);
}

TEST_CASE ("The Style selector chooses the Style with its Low Cut and Tone as one undo step; the Stereo selector picks its own")
{
    Editor host;
    auto& footer = editorOf (host).footer();
    host.settle();
    CHECK (footer.styleSelector().getLabel() == "Style");
    CHECK (footer.stereoSelector().getLabel() == "Stereo");
    CHECK (footer.styleSelector().chip().getButtonText() == "Tape");
    CHECK (footer.stereoSelector().chip().getButtonText() == "Single");
    host.set (ids::toneId, 15000.0f);
    const int steps = host.processor.session().editHistory().undoSteps();
    footer.styleSelector().chip().pick (static_cast<int> (delay1::Style::loFi));
    const auto voicing = delay1::voicing (delay1::Style::loFi);
    const auto held = host.processor.heldSettings();
    CHECK (held.style == delay1::Style::loFi);
    CHECK_THAT (held.lowCutHz, WithinAbs (voicing.lowCutHz, 0.5));
    CHECK_THAT (held.toneHz, WithinAbs (voicing.toneHz, 0.5));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    host.settleUntil ([&] { return footer.styleSelector().chip().getButtonText() == "Lo-Fi"; });
    CHECK (footer.styleSelector().chip().getButtonText() == "Lo-Fi");

    footer.stereoSelector().chip().pick (static_cast<int> (delay1::DelayMode::pingPong));
    host.settleUntil ([&] { return footer.stereoSelector().chip().getButtonText() == "Ping-Pong"; });
    CHECK (host.processor.heldSettings().delayMode == delay1::DelayMode::pingPong);
    CHECK (footer.stereoSelector().chip().getButtonText() == "Ping-Pong");
}

TEST_CASE ("The footer's Advanced opens the advanced row above the main row; it stays as the editor reopens, is saved with the session, and is in no Preset or undo step")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& advanced = editorOf (host).footer().advancedToggle();
    host.settle();
    CHECK_FALSE (advanced.isOpen());
    const auto mainRowTop = [&] { return bodyOf (host).getLocalArea (&bodyOf (host).timeControl(), bodyOf (host).timeControl().getLocalBounds()).getY(); };
    const int topBefore = mainRowTop();
    const int pictureHeight = body.visualizer().getHeight();
    const int steps = host.processor.session().editHistory().undoSteps();
    // As a click on it does (a test window gets no clicks: CODING_STANDARDS.md, "Editor behaviour").
    advanced.setToggleState (true, juce::sendNotificationSync);
    host.settle();
    CHECK (body.isExpanded());
    CHECK (host.processor.expandedView());
    CHECK (advanced.isOpen());
    CHECK (advanced.getTooltip() == "Hide the fine-tuning controls");
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
    auto& feel = body.labelledKnob (ids::feelId);
    CHECK (feel.isShowing());
    CHECK (feel.getBottom() <= mainRowTop());
    CHECK (feel.hintText() == "Pushes the echoes ahead of the beat or drags them behind.");
    CHECK (staple::helpAt (&body.timeChangeSwitch().segment (1), &body).text.startsWith ("How Time moves when you turn it"));
    CHECK (body.timeChangeSwitch().isShowing());
    // The slab grows up into the visualizer; the main row stays where it was.
    CHECK (body.visualizer().getHeight() < pictureHeight);
    CHECK (std::abs (mainRowTop() - topBefore) <= 1);

    reopen (host);
    CHECK (bodyOf (host).isExpanded());
    CHECK (bodyOf (host).labelledKnob (ids::feelId).isShowing());
    // The new editor's footer shows it open.
    CHECK (editorOf (host).footer().advancedToggle().isOpen());

    // Saved with the session: a new instance restored from it opens with the row.
    const auto session = savedSession (host.processor);
    {
        host::TemporaryProcessor other;
        CHECK_FALSE (other.expandedView());
        other.setStateInformation (session.getData(), static_cast<int> (session.getSize()));
        CHECK (other.expandedView());
    }
    // In no Preset: a Preset holds the parameters alone, and loading one leaves the row as it is.
    const auto preset = host.processor.session().presetState();
    CHECK_FALSE (preset.hasProperty ("advanced"));
    CHECK_FALSE (preset.hasProperty ("view"));
    host::TemporaryProcessor closed;
    const auto closedPreset = closed.session().presetState();
    REQUIRE (host.processor.session().loadPreset (closedPreset, "Test"));
    host.settle();
    CHECK (bodyOf (host).isExpanded());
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
    CHECK (body.labelledKnob (ids::wowId).knob().commitTypedText ("40%"));
    CHECK_THAT (host.value (ids::wowId), WithinAbs (40.0, 0.01));
}

TEST_CASE ("The window's layout: the selectors and Advanced in the footer, no side column, Tap and Sync on Time's caption line, Freeze compact on the view's top bar")
{
    namespace footerTokens = staple::tokens::footer;
    Editor host;
    auto& body = bodyOf (host);
    auto& footer = editorOf (host).footer();
    host.settle();

    // The footer: the selectors at the far left, and on the right Advanced, then the Output
    // readout and the UI Scale menu.
    CHECK (footer.styleSelector().getX() == footerTokens::inset);
    CHECK (footer.stereoSelector().getX() >= footer.styleSelector().getRight());
    CHECK (footer.advancedToggle().getX() > footer.stereoSelector().getRight());
    CHECK (footer.advancedToggle().getRight() + footerTokens::gap == footer.outputReadout().getX());
    CHECK (footer.outputReadout().getRight() < footer.uiScaleMenu().getX());
    CHECK (footer.advancedToggle().getHeight() == plugkit::ui::FooterAdvanced::height);
    // No "Show advanced" button is left in the body.
    CHECK (harness::findChild<juce::Button> (body, [] (juce::Button& b) { return b.getButtonText().containsIgnoreCase ("advanced"); }) == nullptr);

    // The main row sits centred on the slab, with no column of buttons at its right: as much room left of Time's column
    // as right of Color's last knob, Diffuse, a column right of Wow.
    const auto slabArea = body.controlSlab().getBounds();
    const auto& wow = body.labelledKnob (ids::diffuseId);
    CHECK (wow.getX() - body.labelledKnob (ids::wowId).getX() == staple::tokens::layout::controlColumn);
    const auto time = body.getLocalArea (&body.timeControl(), body.timeControl().getLocalBounds());
    CHECK (std::abs ((time.getX() - slabArea.getX()) - (slabArea.getRight() - wow.getRight())) <= 2);
    // Its groups keep their knobs close: Color's three knobs in a row, a column apart.
    CHECK (body.labelledKnob (ids::driveId).getX() - body.labelledKnob (ids::toneId).getX() == staple::tokens::layout::controlColumn);

    auto* timeLabel = body.timeControl().knob().getLabel();
    REQUIRE (timeLabel != nullptr);
    const auto labelY = body.getLocalArea (timeLabel, timeLabel->getLocalBounds()).getY();
    for (auto id : { ids::toneId, ids::driveId, ids::wowId, ids::diffuseId })
    {
        auto& k = body.labelledKnob (id);
        CAPTURE (id);
        CHECK (k.getY() + k.labelTop() == labelY);
        CHECK (k.getY() + k.knob().getBounds().getCentreY() == body.mainRow().getY() + body.mainRow().faceCentreY());
    }

    // Tap and Sync as icons above Time's knob, Tap left of its centre and Sync right of it; Time's name under its knob,
    // on the row's name line with the small knobs'.
    const auto knob = body.getLocalArea (&body.timeControl().knob(), body.timeControl().knob().getLocalBounds());
    for (auto* helper : { &body.tapButton(), &body.syncButton() })
    {
        const auto at = body.getLocalArea (helper, helper->getLocalBounds());
        CHECK (at.getBottom() <= knob.getY());
        CHECK (slabArea.contains (at));
    }
    // The label strips have different heights. Their text aligns at the top.
    CHECK (time.getBottom() - staple::HeroControl::titleHeight == labelY);
    CHECK (body.getLocalArea (&body.tapButton(), body.tapButton().getLocalBounds()).getRight() < knob.getCentreX());
    CHECK (body.getLocalArea (&body.syncButton(), body.syncButton().getLocalBounds()).getX() > knob.getCentreX());

    // Freeze: an icon on the visualizer's top bar, level with the view switch and right after it: no State Light
    // (Pat, 2026-12-13); it stays put as Freeze holds and lets go.
    auto& freeze = body.freezeButton();
    const auto& picture = body.visualizer();
    const auto views = body.viewSwitch().getBounds() + picture.getPosition();
    CHECK (body.timeControl().knob().paintFaceContent != nullptr);
    CHECK (body.feedbackControl().knob().getGlyph() == staple::Icon::restart);
    CHECK (body.mixControl().knob().getGlyph() == staple::Icon::mix);
    CHECK (body.ring (ids::widthId).getStyle() == staple::ParameterRing::Style::hairline);
    CHECK (body.tapsToggle().getTitle() == "Taps");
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
    // Opening the advanced row moves the view's top bar with the view, Freeze with it.
    body.setExpanded (true);
    host.settle();
    CHECK (freeze.getBounds().getCentreY() == (body.viewSwitch().getBounds() + picture.getPosition()).getCentreY());
}

TEST_CASE ("The footer's Advanced closes the advanced row it opened, and follows a row opened elsewhere")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& advanced = editorOf (host).footer().advancedToggle();
    host.settle();
    const auto footerTop = editorOf (host).footer().getY();
    const auto advancedAt = advanced.getBounds();
    advanced.setToggleState (true, juce::sendNotificationSync);
    host.settle();
    REQUIRE (body.isExpanded());
    // It stays put while the row opens.
    CHECK (advanced.getBounds() == advancedAt);
    CHECK (editorOf (host).footer().getY() == footerTop);
    advanced.setToggleState (false, juce::sendNotificationSync);
    host.settle();
    CHECK_FALSE (body.isExpanded());
    CHECK_FALSE (host.processor.expandedView());
    CHECK_FALSE (body.labelledKnob (ids::feelId).isShowing());
    CHECK_FALSE (body.timeChangeSwitch().isShowing());

    // Opened or closed by the body, the toggle shows it at once, with no tick in between.
    body.setExpanded (true);
    CHECK (advanced.isOpen());
    body.setExpanded (false);
    CHECK_FALSE (advanced.isOpen());
    // A restored session opens it: the body follows on its tick, and the toggle with it.
    host.processor.setExpandedView (true);
    host.settleUntil ([&] { return body.labelledKnob (ids::feelId).isShowing(); });
    CHECK (advanced.isOpen());
    host.processor.setExpandedView (false);
    host.settleUntil ([&] { return ! body.labelledKnob (ids::feelId).isShowing(); });
    CHECK_FALSE (advanced.isOpen());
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

TEST_CASE ("Pitch in the advanced row: its knob, and In Loop as an icon above it")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    CHECK_FALSE (body.labelledKnob (ids::pitchId).isShowing());
    CHECK_FALSE (body.pitchLoopButton().isShowing());
    body.setExpanded (true);
    host.settle();
    auto& pitch = body.labelledKnob (ids::pitchId);
    auto& loop = body.pitchLoopButton();
    CHECK (pitch.isShowing());
    CHECK (loop.isShowing());
    CHECK (delay1::readoutText (ids::pitchId, -12.0) == plugkit::ui::valueText::semitones (-12));
    // Above the knob's face, inside the slab, and lit by default (in the loop).
    const auto knob = body.getLocalArea (&pitch.knob(), pitch.knob().getLocalBounds());
    const auto icon = body.getLocalArea (&loop, loop.getLocalBounds());
    CHECK (icon.getBottom() <= knob.getY());
    CHECK (body.controlSlab().getBounds().contains (icon));
    CHECK (loop.getToggleState());
    click (loop);
    CHECK (host.value (ids::pitchInLoopId) < 0.5f);
    // Mirror left of In Loop on the same line, off by default, and named in the help strip.
    auto& mirror = body.pitchMirrorButton();
    CHECK (mirror.isShowing());
    const auto mirrorIcon = body.getLocalArea (&mirror, mirror.getLocalBounds());
    CHECK (mirrorIcon.getY() == icon.getY());
    CHECK (mirrorIcon.getRight() < icon.getX());
    CHECK (body.controlSlab().getBounds().contains (mirrorIcon));
    CHECK (staple::helpAt (&mirror, &body).text.startsWith ("The right side shifts the other way"));
    CHECK_FALSE (mirror.getToggleState());
    click (mirror);
    CHECK (host.value (ids::pitchMirrorId) > 0.5f);
    // Closed with the advanced row.
    body.setExpanded (false);
    CHECK_FALSE (mirror.isShowing());
}

TEST_CASE ("Resonance sits in the advanced row right of Pitch, as a percent, and the Tone view draws its peak")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& resonance = body.labelledKnob (ids::resonanceId);
    CHECK_FALSE (resonance.isShowing());
    body.setExpanded (true);
    host.settle();
    CHECK (resonance.isShowing());
    const auto pitch = body.getLocalArea (&body.labelledKnob (ids::pitchId), body.labelledKnob (ids::pitchId).getLocalBounds());
    const auto knob = body.getLocalArea (&resonance, resonance.getLocalBounds());
    CHECK (knob.getX() >= pitch.getRight());
    CHECK (knob.getY() == pitch.getY());
    CHECK (body.controlSlab().getBounds().contains (knob));
    CHECK (delay1::readoutText (ids::resonanceId, 45.0) == plugkit::ui::valueText::percent (45.0));
    CHECK (staple::helpAt (&resonance.knob(), &body).text.startsWith ("Makes Tone ring at its frequency"));
    // The loop's picture follows: Tone at 2 kHz rings there at the top of Resonance.
    host.set (ids::toneId, 2000.0f);
    host.set (ids::resonanceId, 100.0f);
    host.settle();
    const auto& held = host.processor.heldSettings();
    CHECK (held.toneResonance == 1.0);
    CHECK (delay1::Engine::loopFilterGain (held, 2000.0, 48000.0) > 3.0 * delay1::Engine::loopFilterGain (held, 200.0, 48000.0));
}

TEST_CASE ("Cross on Feedback's ring and Start Side in the advanced row work in Ping-Pong, greyed otherwise")
{
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true);
    host.settle();
    auto& cross = body.ring (ids::crossId);
    auto& start = body.startSideSwitch();
    CHECK (staple::helpAt (&cross, &body).text.endsWith ("in Ping-pong mode."));
    CHECK (staple::helpAt (&start, &body).text.startsWith ("Which side Ping-Pong's first echo plays on."));
    // Single, the default: greyed.
    CHECK_FALSE (cross.isEnabled());
    CHECK_FALSE (start.isEnabled());
    // Right of Time Change, level with it, inside the slab.
    const auto at = body.getLocalArea (&start, start.getLocalBounds());
    const auto timeChange = body.getLocalArea (&body.timeChangeSwitch(), body.timeChangeSwitch().getLocalBounds());
    CHECK (at.getX() > timeChange.getRight());
    CHECK (at.getCentreY() == timeChange.getCentreY());
    CHECK (body.controlSlab().getBounds().contains (at));

    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::pingPong));
    host.settleUntil ([&] { return cross.isEnabled(); });
    CHECK (start.isEnabled());
    CHECK (cross.ringValue() == "100%");

    // Right starts on the right, as one undo step.
    const int steps = host.processor.session().editHistory().undoSteps();
    click (start.segment (1));
    CHECK (juce::roundToInt (host.value (ids::startSideId)) == 1);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    host.set (ids::delayModeId, static_cast<float> (delay1::DelayMode::dual));
    host.settleUntil ([&] { return ! cross.isEnabled(); });
    CHECK_FALSE (start.isEnabled());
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

TEST_CASE ("Duck & Gate slides out beside Mix: the Gate's fader over the key's level, its switch, Key, Duck and Release; the opener lights while it is at work")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& row = body.mainRow();
    auto& mix = body.mixControl();
    auto& panel = body.duckGatePanel();
    REQUIRE (row.opener (mix) != nullptr);
    CHECK (row.opener (mix)->getTitle() == "Duck & Gate");
    // Only Mix has a panel.
    CHECK (row.opener (body.timeControl()) == nullptr);
    CHECK (row.opener (body.feedbackControl()) == nullptr);
    CHECK_FALSE (row.isPanelOpen (mix));
    CHECK_FALSE (host.processor.duckGateOpen());
    // Duck at 0% and the Gate off: the » rests.
    CHECK_FALSE (row.isSectionLit (mix));
    host.set (ids::duckId, 30.0f);
    host.settleUntil ([&] { return row.isSectionLit (mix); });
    CHECK (row.isSectionLit (mix));
    host.set (ids::duckId, 0.0f);
    host.settleUntil ([&] { return ! row.isSectionLit (mix); });
    CHECK_FALSE (row.isSectionLit (mix));
    host.set (ids::gateId, 1.0f);
    host.settleUntil ([&] { return row.isSectionLit (mix); });
    CHECK (row.isSectionLit (mix));

    // Open: the panel beside Mix, on the slab, with the Gate's switch and the Key choice in it.
    const int closedWidth = body.controlSlab().getWidth();
    click (*row.opener (mix));
    host.settleUntil ([&] { return row.isPanelOpen (mix) && panel.getWidth() == staple::tokens::slideOut::width; });
    CHECK (host.processor.duckGateOpen());
    CHECK (panel.isShowing());
    CHECK (body.controlSlab().getWidth() > closedWidth);
    const auto panelArea = body.getLocalArea (&panel, panel.getLocalBounds());
    CHECK (body.controlSlab().getBounds().contains (panelArea));
    CHECK (panelArea.getX() > body.getLocalArea (&mix, mix.getLocalBounds()).getCentreX());
    CHECK (body.gateButton().getParentComponent() == &panel);
    CHECK (body.keyChoice().getParentComponent() == &panel);
    CHECK (body.keyChoice().getButtonText() == "Input");
    for (const auto* title : { "Gate Threshold", "Duck", "Gate Release", "Gate", "Key Source" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }

    // It stays open as the editor closes and opens again, and is in no Preset and no session.
    reopen (host);
    CHECK (bodyOf (host).mainRow().isPanelOpen (bodyOf (host).mixControl()));
    CHECK (bodyOf (host).duckGatePanel().isShowing());
    CHECK_FALSE (host.processor.session().presetState().hasProperty ("duckGate"));
    const auto session = savedSession (host.processor);
    host::TemporaryProcessor other;
    other.setStateInformation (session.getData(), static_cast<int> (session.getSize()));
    CHECK_FALSE (other.duckGateOpen());
}

TEST_CASE ("The Duck & Gate panel's controls move their own parameters, one undo step each")
{
    Editor host;
    auto& body = bodyOf (host);
    body.mainRow().showPanel (body.mixControl(), true, false);
    host.settle();
    auto& panel = body.duckGatePanel();
    auto& history = host.processor.session().editHistory();

    int steps = history.undoSteps();
    click (body.gateButton());
    CHECK (host.value (ids::gateId) > 0.5f);
    CHECK (history.undoSteps() == steps + 1);
    host.settleUntil ([&] { return panel.threshold().isEnabled(); });

    for (auto [dial, id] : { std::pair { &panel.firstKnob(), ids::duckId }, std::pair { &panel.secondKnob(), ids::gateReleaseId } })
    {
        CAPTURE (id);
        CHECK (dial->getTitle() == host.parameter (id).getName (64));
        // A drag up is one gesture, one undo step.
        steps = history.undoSteps();
        const float before = host.parameter (id).getValue();
        const auto centre = dial->getLocalBounds().toFloat().getCentre();
        drag (*dial, centre, centre.translated (0.0f, -40.0f));
        CHECK (host.parameter (id).getValue() > before);
        CHECK (history.undoSteps() == steps + 1);
    }

    // The Gate's fader, dragged: a drag is one gesture, one undo step.
    auto& fader = panel.threshold();
    const float y = fader.thumbCentreY (fader.getValue());
    const juce::Point<float> from { fader.getWidth() / 2.0f, y };
    steps = history.undoSteps();
    drag (fader, from, from.translated (0.0f, -15.0f));
    CHECK (host.value (ids::gateThresholdId) > -40.0f);
    CHECK (history.undoSteps() == steps + 1);

    steps = history.undoSteps();
    body.keyChoice().pick (static_cast<int> (delay1::KeySource::sidechain));
    CHECK (host.processor.heldSettings().keySource == delay1::KeySource::sidechain);
    CHECK (history.undoSteps() == steps + 1);
    host.settleUntil ([&] { return body.keyChoice().getButtonText() == "Sidechain"; });
    CHECK (body.keyChoice().getButtonText() == "Sidechain");
}

TEST_CASE ("The Gate's fader shows the key's level, and its threshold and release grey while the Gate is off")
{
    Editor host;
    auto& body = bodyOf (host);
    body.mainRow().showPanel (body.mixControl(), true, false);
    host.settle();
    auto& panel = body.duckGatePanel();
    CHECK_FALSE (panel.threshold().isEnabled());
    CHECK_FALSE (panel.secondKnob().isEnabled());
    CHECK (panel.firstKnob().isEnabled());
    host.set (ids::gateId, 1.0f);
    host.settleUntil ([&] { return panel.threshold().isEnabled(); });
    CHECK (panel.secondKnob().isEnabled());
    playHits (host, 0.6);
    CHECK (panel.threshold().levelShown() > -20.0);
    CHECK (panel.threshold().levelShown() < 0.0);
}

TEST_CASE ("Tab reaches Mix's opener after Mix, and the open panel's controls after it")
{
    Editor host;
    auto& body = bodyOf (host);
    body.mainRow().showPanel (body.mixControl(), true, false);
    host.settle();
    auto& opener = *body.mainRow().opener (body.mixControl());
    juce::KeyboardFocusTraverser traverser;
    const auto all = traverser.getAllComponents (host.editor.get());
    const auto at = [&all] (juce::Component* c) { return std::find (all.begin(), all.end(), c) - all.begin(); };
    CHECK (at (&opener) < static_cast<long> (all.size()));
    CHECK (at (&body.mixControl().knob()) < at (&opener));
    // Duck, the panel's first knob (Gate Threshold and Release are skipped while the Gate is off, being disabled).
    auto& duck = body.duckGatePanel().firstKnob();
    CHECK (at (&opener) < at (&duck));
    CHECK (at (&duck) < at (&body.labelledKnob (ids::toneId).knob()));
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

TEST_CASE ("Tone draws Low Cut and Tone's curve after each of four passes, and its handles drag both cutoffs, one undo step each")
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
    // Only Tone's handles show here.
    CHECK (picture.lowCutControl().isVisible());
    CHECK (picture.toneControl().isVisible());
    const auto& curves = picture.toneCurves();
    CHECK (curves.passes() == 4);
    // The curve is the Engine's filters: at 1 kHz with Low Cut 80 Hz and Tone 6 kHz (the defaults), each pass a little
    // lower, the fourth four times the first in dB.
    const double one = curves.passDb (1000.0, 1), four = curves.passDb (1000.0, 4);
    CHECK (one < 0.0);
    CHECK (one > -1.0);
    CHECK_THAT (four, WithinAbs (4.0 * one, 1.0e-9));
    CHECK_THAT (std::pow (10.0, one / 20.0), Catch::Matchers::WithinRel (delay1::Engine::loopFilterGain (host.processor.heldSettings(), 1000.0, 48000.0), 0.02));

    // Tone's handle a tenth of the plot to the left: an octave or so down, as one undo step.
    const auto plot = picture.tonePlot();
    const int steps = host.processor.session().editHistory().undoSteps();
    const auto toneAt = picture.toneControl().centre();
    CHECK (picture.hitTest (juce::roundToInt (toneAt.x), juce::roundToInt (toneAt.y)));
    const float dx = -plot.getWidth() / 10.0f;
    drag (picture, toneAt, toneAt.translated (dx, 0.0f));
    const double expectedTone = curves.draggedHz (6000.0, dx, false);
    CHECK_THAT (host.value (ids::toneId), Catch::Matchers::WithinRel (expectedTone, 0.02));
    CHECK (host.value (ids::toneId) < 4000.0f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    // Low Cut's to the right, kept to its range (2 kHz at most).
    host.settle();
    const auto lowAt = picture.lowCutControl().centre();
    drag (picture, lowAt, lowAt.translated (plot.getWidth(), 0.0f));
    CHECK_THAT (host.value (ids::lowCutId), WithinAbs (2000.0, 1.0e-3));

    // Trail's handles are back on Trail.
    click (body.viewSwitch().segment (0));
    host.settle();
    CHECK_FALSE (picture.lowCutControl().isVisible());
    CHECK_FALSE (picture.toneControl().isVisible());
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
    drag (picture, first, first.translated (0.0f, -30.0f)); // up the floor: farther
    CHECK (host.value (ids::timeLeftId) > 330.0f);
    host.settle();
    const auto farther = picture.firstEchoHandle();
    drag (picture, farther, farther.translated (0.0f, 30.0f));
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
    host.settleUntil ([&] { return picture.message().isNotEmpty(); });
    CHECK (picture.message() == "No sidechain connected. Send one from your DAW, or set Key to Input.");
    // Once something arrives on the Sidechain, it is connected.
    playHits (host, 0.2, 0.5);
    host.settleUntil ([&] { return picture.message().isEmpty(); });
    CHECK (picture.message().isEmpty());

    // With no Sidechain bus at all, it isn't, whatever plays, and the Key meter reads nothing.
    host.editor.reset();
    removeSidechain (host);
    reopen (host);
    playHits (host, 0.2, 0.5);
    CHECK (juce::String (bodyOf (host).visualizer().message()) == delay1::Visualizer::missingSidechainText);
    CHECK (bodyOf (host).duckGatePanel().threshold().levelShown() < -59.0);
    host.set (ids::keySourceId, static_cast<float> (delay1::KeySource::input));
    host.settleUntil ([&] { return bodyOf (host).visualizer().message().isEmpty(); });
    CHECK (bodyOf (host).visualizer().message().isEmpty());
}

TEST_CASE ("The level feed: the input's peak, and the key's (the input, or the Sidechain on Key Source Sidechain)")
{
    Editor host;
    playHits (host, 0.6);

    // The processor's feed, read directly once the editor no longer reads it.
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
    CHECK_THAT (levels.inputDb, WithinAbs (-12.04, 0.05));
    CHECK_THAT (levels.keyDb, WithinAbs (-12.04, 0.05));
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
    CHECK (tap.getTitle() == "Tap");
    const int before = processor.session().editHistory().undoSteps();
    click (tap);
    CHECK (processor.session().editHistory().undoSteps() >= before);
}

TEST_CASE ("The editor's snapshots: Trail, advanced, Field, Field frozen on Lo-Fi, Ping-Pong with the Gate, a missing Sidechain, the preset menu")
{
    Editor host;
    auto& footer = editorOf (host).footer();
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

    bodyOf (host).setExpanded (true);
    playHits (host, 0.6);
    writeShot (host, "2-trail-advanced");
    bodyOf (host).setExpanded (false);

    // A lo-fi haze in Field: 1/4 dotted, Feedback 55%, Wow 40%, Tone 3 kHz, no Duck, still Ping-Pong.
    footer.styleSelector().chip().pick (static_cast<int> (delay1::Style::loFi));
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
    footer.styleSelector().chip().pick (static_cast<int> (delay1::Style::clean));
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
    CHECK (browser->getHintText() == "Try: Duck, then Mix.");
    writeShot (host, "7-preset-menu");
}

TEST_CASE ("The main row has no group captions, as eq1's panel has none; the advanced row keeps Motion")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    CHECK (body.captions().isEmpty());
    body.setExpanded (true);
    host.settle();
    CHECK (body.captions() == juce::StringArray { "Motion", "Pitch", "Tone" });
    // Tone, Drive, Wow and Diffuse still show, each with its hint, divided from the heroes by one hairline.
    for (const auto* id : { ids::toneId, ids::driveId, ids::wowId, ids::diffuseId })
    {
        CAPTURE (id);
        CHECK (body.labelledKnob (id).isShowing());
    }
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
