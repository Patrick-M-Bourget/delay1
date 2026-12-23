#include "plugkit/ui/TimeEffectActions.h"
#include "plugkit/ui/DelayControls.h"
#include "plugkit/ui/TimeEffectView.h"
#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/ParseValue.h"

#include <cstddef>
#include <cmath>

namespace delay1
{

namespace colour = staple::tokens::colour;
namespace ids = parameters;

namespace layout = staple::tokens::layout;
namespace refined = staple::tokens::knob::refined;
namespace controls = plugkit::ui::delay;

using plugkit::ui::delay::timeHelp;

Body::Body (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      picture (p),
      output (p),
      channels ("Time Channel", { "Left", "Right" }, [this] (int choice) {
          timeChannel = choice;
          picture.setTimeChannel (choice);
          attachTime (processor.heldSettings());
      }),
      wheel (parameter (ids::timeLeftId), "Time", refined::wheelCompact, {}, timeHelp),
      duckGate (parameterRanges::gateThresholdDb.low, parameterRanges::gateThresholdDb.high, "Gate Release", "RELEASE", "Unused", "")
{
    setName ("Body");
    for (auto* c : std::initializer_list<juce::Component*> { &picture, &output, &outputLabel, &strip, &wheel, &freeze, &keyListen, &tapsButton, &duckGateRow })
        addAndMakeVisible (*c);
    addChildComponent (channels);
    controls::configureWheel (wheel, parameter (ids::feedbackId), parameter (ids::styleId), tap, sync);
    wheel.choiceDots()->onPick = [&p] (int choice) { p.chooseStyle (styles[static_cast<std::size_t> (choice)]); };
    widthKnob = &addKnob (ids::widthId, plugkit::ui::WetGateBinding::widthCaption, "Set the stereo width of the echoes. Turn the ring to duck them.");
    monoDuck = &addKnob (ids::duckId, "Duck", {});
    controls::configureMonoDuck (*monoDuck);
    monoDuck->setVisible (false);
    toneKnob = &addKnob (ids::toneId, "Tone", "Filter the repeats. Drag Tone vertically in Frequency to set Resonance.");
    driveKnob = &addKnob (ids::driveId, "Drive", "Adds grit to the echoes.");
    diffuseKnob = &addKnob (ids::diffuseId, "Diffuse", "Smears each repeat a little more, from crisp echoes to a wash.");
    feelKnob = &addKnob (ids::feelId, "Feel", "Pushes the echoes ahead of the beat or drags them behind.");
    feelKnob->knob().setBipolar (true);
    pitchKnob = &addKnob (ids::pitchId, "Pitch", "Shifts the repeats up or down, in semitones.");
    pitchKnob->knob().setBipolar (true);
    addAndMakeVisible (pitchLoop);
    pitchLoop.setClickingTogglesState (true);
    pitchLoop.setTitle ("Pitch In Loop");
    staple::setHelp (pitchLoop, "In the loop, each repeat shifts again, for a shimmer; off, every echo is shifted once.", "Pitch In Loop");
    pitchLoopAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::pitchInLoopId), pitchLoop);
    addAndMakeVisible (pitchMirror);
    pitchMirror.setClickingTogglesState (true);
    pitchMirror.setTitle ("Pitch Mirror");
    staple::setHelp (pitchMirror, "The right side shifts the other way: a small shift widens like a chorus, and in the loop the sides climb and fall apart.",
                     "Pitch Mirror");
    pitchMirrorAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::pitchMirrorId), pitchMirror);

    using Fill = staple::ParameterRing::Fill;
    const auto makeRing = [this] (staple::Knob& dial, const char* id, const juce::String& help, Fill fill = Fill::fromStart) {
        auto made = std::make_unique<staple::ParameterRing> (dial, parameter (id), fill);
        const juce::String parameterId (id);
        made->textFromValueFunction = [parameterId] (double plain) { return readoutText (parameterId, plain); };
        made->spokenValue = made->textFromValueFunction;
        staple::setHelp (*made, help, parameter (id).getName (64));
        return made;
    };
    spreadRing = makeRing (wheel.knob(), ids::spreadId,
                           "Offset the left and right echoes in Single mode.");
    crossRing = makeRing (wheel.knob(), ids::crossId,
                          "Set how much of each repeat crosses to the other side in Ping-pong mode.");
    wowRing = makeRing (driveKnob->knob(), ids::wowId, "Add tape wobble to the echoes.");
    duckRing = makeRing (widthKnob->knob(), ids::duckId, "Turn down the echoes while the key plays.");
    lowCutRing = makeRing (toneKnob->knob(), ids::lowCutId, "Remove bass from each repeat. Turn fully left for Off.", Fill::band);
    // Low Cut and Tone on one scale, so the lit band is the echoes you hear, from Low Cut up to Tone. Off at either end
    // (Low Cut at 20 Hz, Tone at 20 kHz) leaves that end open.
    lowCutRing->setBandScale (juce::NormalisableRange<double> { 20.0, 20000.0,
                                                                [] (double s, double e, double fraction) { return s * std::pow (e / s, fraction); },
                                                                [] (double s, double e, double v) { return std::log (v / s) / std::log (e / s); } });
    controls::configureDrive (*driveKnob, *wowRing);
    plugkit::ui::WetGateBinding::configureWidth (*widthKnob, *duckRing);
    lowCutRing->setStyle (staple::ParameterRing::Style::hairline);
    toneKnob->setLook (staple::Knob::Look::refined, staple::Icon::tone);
    diffuseKnob->setLook (staple::Knob::Look::refined, staple::Icon::shimmer);
    feelKnob->setLook (staple::Knob::Look::refined, staple::Icon::lookahead);
    pitchKnob->setLook (staple::Knob::Look::refined);
    pitchKnob->knob().setNumericFace ([this] (double) { return pitchKnob->valueText(); });
    channels.setRefined (true);
    addAndMakeVisible (*wowRing);
    addAndMakeVisible (*duckRing);
    addAndMakeVisible (*lowCutRing);
    staple::useUnitEntry (feedbackControl(), "%");

    namespace action = plugkit::ui::timeEffect;
    syncAttachment = action::bindSync (sync, parameter (ids::syncId), action::Target::delay);
    action::bindFreeze (freeze, "Holds the echoes playing now.", processor.freezeOn(), [this] (bool on) { processor.setFreeze (on); });
    action::bindKeyListen (keyListen, [&p] (bool held) { p.setKeyListen (held); });
    controls::configureTaps (tapsButton);
    tapsAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::tapsId), tapsButton);

    duckGateRow.isOn = [this] { return processor.heldSettings().gateOn; };
    duckGate.setKnobs (staple::SlideOutPanel::Knobs::oneWithRing);
    addChildComponent (duckGate);
    using Binding = plugkit::ui::WetGateBinding;
    Binding::attachTab (duckGateRow, duckGate, picture, [this] (bool open) { processor.setDuckGateOpen (open); });
    wetGate = std::make_unique<Binding> (duckGate, gateOn,
                                         Binding::Parameters { parameter (ids::gateId), parameter (ids::gateThresholdId),
                                                               parameter (ids::gateReleaseId), nullptr, &parameter (ids::gateAutoId) },
                                         processor.session().editHistory());
    duckGate.threshold().readLevel = [this] { return keyDb; };
    auto& release = duckGate.firstKnob();
    holdRing = std::make_unique<staple::ParameterRing> (release, parameter (ids::gateHoldId));
    holdNoteRing = std::make_unique<staple::ParameterRing> (release, parameter (ids::gateHoldNoteId));
    wetGate->bindHold (*holdRing, *holdNoteRing, holdSync, parameter (ids::gateHoldSyncId), parameter (ids::gateHoldNoteId));
    tap.onClick = [this] { processor.tap (juce::Time::getMillisecondCounterHiRes() / 1000.0); };
    staple::setHelp (channels, "Choose the side that Time, Trail and Field edit in Dual.", "Time Channel");

    // Follow the face order, including the two pitch actions.
    int order = 0;
    for (auto* c : std::initializer_list<juce::Component*> { &picture, &freeze, &keyListen, &tapsButton, &pitchMirror, &pitchLoop, pitchKnob,
                                                             diffuseKnob, feelKnob, &channels, &wheel, toneKnob, lowCutRing.get(),
                                                             driveKnob, wowRing.get(), &duckGateRow, widthKnob, duckRing.get(), monoDuck, &duckGate })
        c->setExplicitFocusOrder (++order);

    picture.onViewPicked = [this] (int choice) { setView (static_cast<PluginProcessor::View> (juce::jlimit (0, 2, choice))); };
    setView (processor.view());
    tick (0.0);
}

Body::~Body()
{
    freeze.cancelMomentaryHold();
    processor.setKeyListen (false);
    duckGateRow.setOpener (nullptr);
}

juce::RangedAudioParameter& Body::parameter (const juce::String& id)
{
    auto* found = processor.parameterState().getParameter (id);
    jassert (found != nullptr);
    return *found;
}

LabelledKnob& Body::addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& hint)
{
    const float diameter = parameterId == ids::feelId || parameterId == ids::toneId ? refined::medium : refined::small;
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (parameterId), label, diameter,
                                                     [parameterId] (double plain) { return readoutText (parameterId, plain); }, hint));
    addAndMakeVisible (*knobs.back());
    return *knobs.back();
}

staple::ParameterRing& Body::ring (const juce::String& parameterId)
{
    if (parameterId == ids::gateHoldId)
        return *holdRing;
    if (parameterId == ids::gateHoldNoteId)
        return *holdNoteRing;
    if (parameterId == ids::spreadId)
        return *spreadRing;
    if (parameterId == ids::wowId)
        return *wowRing;
    if (parameterId == ids::duckId)
        return *duckRing;
    if (parameterId == ids::crossId)
        return *crossRing;
    jassert (parameterId == ids::lowCutId);
    return *lowCutRing;
}

LabelledKnob& Body::labelledKnob (const juce::String& parameterId)
{
    const auto name = parameter (parameterId).getName (64);
    for (auto& k : knobs)
        if (k->getName() == name)
            return *k;
    jassertfalse;
    return *knobs.front();
}

void Body::attachTime (const Settings& settings)
{
    const bool oneChannel = processor.getMainBusNumOutputChannels() == 1;
    const bool layoutChanged = mono != oneChannel;
    if (layoutChanged)
    {
        mono = oneChannel;
        pitchMirror.setVisible (! mono);
        widthKnob->setVisible (! mono);
        duckRing->setVisible (! mono);
        monoDuck->setVisible (mono);
        staple::setHelp (tap, mono ? controls::monoTapHelp : controls::tapHelp, "Tap tempo");
        for (auto* button : { &duckGateRow.face(), static_cast<juce::Button*> (duckGateRow.openButton()) })
            staple::setHelp (*button, mono ? controls::monoGateHelp : "Open the wet gate to set threshold and timing. Duck is on the Width ring.", "Gate");
        resized();
    }
    const bool right = ! mono && settings.delayMode == DelayMode::dual && timeChannel == 1;
    const juce::String id = settings.sync ? (right ? ids::noteRightId : ids::noteLeftId) : (right ? ids::timeRightId : ids::timeLeftId);
    const bool modeChanged = layoutChanged || timeAttachedTo.isEmpty() || settings.delayMode != shown.delayMode;
    if (modeChanged)
    {
        controls::selectRing (wheel, *spreadRing, *crossRing, ! mono && settings.delayMode == DelayMode::single,
                              ! mono && settings.delayMode == DelayMode::pingPong);
        if (mono) spreadRing->setVisible (false);
    }
    const bool targetChanged = id != timeAttachedTo;
    if (targetChanged)
    {
        controls::attachTime (wheel, parameter (id), settings.sync);
        timeAttachedTo = id;
    }

    // Switching modes can leave the same parameter attached. Tempo can also change independently.
    const auto note = right ? settings.noteRight : settings.noteLeft;
    const double seconds = settings.sync ? plugkit::noteSeconds (note, processor.tempo()) : 0.0;
    if (targetChanged || modeChanged || ! juce::approximatelyEqual (seconds, lastNoteSeconds))
    {
        lastNoteSeconds = seconds;
        const auto* hint = mono ? controls::monoTimeHelp : controls::timeHint (settings.delayMode == DelayMode::dual, right, settings.delayMode == DelayMode::pingPong);
        plugkit::ui::timeEffect::showTimeHelp (wheel.knob(), hint, seconds > longestDelaySeconds, longestDelaySeconds, seconds);
    }
}

PluginProcessor::View Body::view() const { return processor.view(); }

void Body::setView (PluginProcessor::View v)
{
    processor.setView (v);
    picture.setView (v);
}

void Body::visibilityChanged()
{
    if (! isShowing())
    {
        keyListen.setState (juce::Button::buttonNormal);
        processor.setKeyListen (false);
    }
}

void Body::tick (double seconds)
{
    if (picture.viewSwitch().chosen() != static_cast<int> (processor.view()))
        setView (processor.view());

    const auto levels = processor.readLevels();
    picture.update (levels, seconds);
    keyDb = levels.keyDb;
    duckRing->setLiveAmount (levels.duckReductionDb / Engine::fullDuckDb);

    const auto settings = processor.heldSettings();
    plugkit::ui::timeEffect::showFreeze (freeze, settings.freeze);
    const bool missingKey = settings.keySource == KeySource::sidechain && ! processor.sidechainConnected();
    if (! plugkit::ui::detector::updateAuditionAvailability (keyListen, settings.globalBypass, missingKey))
        processor.setKeyListen (false);
    const bool listening = processor.keyListen();
    outputLabel.setKeyListen (output, listening);
    if (keyListen.getToggleState() != listening)
        keyListen.setToggleState (listening, juce::dontSendNotification);
    attachTime (settings);
    const bool dual = ! mono && settings.delayMode == DelayMode::dual;
    if (channels.isVisible() != dual)
    {
        channels.setVisible (dual);
        resized();
    }

    if (! (settings == shown))
    {
        for (auto& k : knobs)
            k->repaint();
        duckGateRow.repaint();
        shown = settings;
    }
}

void Body::resized()
{
    auto area = getLocalBounds();
    if (area.isEmpty())
        return;
    const auto display = controls::layOut (area, strip, wheel,
                                           { pitchKnob, diffuseKnob, feelKnob, toneKnob, driveKnob, mono ? monoDuck : widthKnob },
                                           *lowCutRing, *wowRing, *duckRing, channels, pitchMirror, pitchLoop, duckGateRow);
    outputLabel.place (output, area.removeFromRight (layout::meterWidth).withBottom (strip.getY()));
    picture.setCoveredBottom (staple::ControlStrip::coveredDisplay (wheel.knob().getDiameter()));
    picture.setBounds (display);

    freeze.setBounds (picture.freezeTarget());
    tapsButton.setBounds (picture.tapsTarget());
    keyListen.setBounds (picture.keyListenTarget());

    if (! cardRestored)
    {
        cardRestored = true;
        if (processor.duckGateOpen())
            duckGateRow.setOpen (true);
    }
    else if (duckGate.isCard())
        duckGate.showAsCard (duckGateRow, picture.duckGateArea(), &duckGateRow);
}

} // namespace delay1
