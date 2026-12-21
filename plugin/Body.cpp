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
          attachTime (processor.heldSettings());
      }),
      wheel (parameter (ids::timeLeftId), "Time", refined::wheelCompact, {}, timeHelp),
      duckGate (parameterRanges::gateThresholdDb.low, parameterRanges::gateThresholdDb.high, "Duck", "Duck", "Gate Release", "Release"),
      keyChip (parameter (ids::keySourceId), p.session().editHistory(), {})
{
    setName ("Body");
    for (auto* c : std::initializer_list<juce::Component*> { &picture, &output, &outputLabel, &strip, &wheel, &freeze, &tapsButton, &duckGateRow })
        addAndMakeVisible (*c);
    addChildComponent (channels);
    controls::configureWheel (wheel, parameter (ids::feedbackId), parameter (ids::styleId), tap, sync);
    wheel.choiceDots()->onPick = [&p] (int choice) { p.chooseStyle (styles[static_cast<std::size_t> (choice)]); };
    mixKnob = &addKnob (ids::mixId, "Mix", "How loud the echoes are against your dry sound.");
    toneKnob = &addKnob (ids::toneId, "Tone", "Darker to brighter echoes.");
    driveKnob = &addKnob (ids::driveId, "Drive", "Adds grit to the echoes.");
    wowKnob = &addKnob (ids::wowId, "Wow", "Adds tape wobble to the echoes.");
    diffuseKnob = &addKnob (ids::diffuseId, "Diffuse", "Smears each repeat a little more, from crisp echoes to a wash.");
    feelKnob = &addKnob (ids::feelId, "Feel", "Pushes the echoes ahead of the beat or drags them behind.");
    feelKnob->knob().setBipolar (true);
    resonanceKnob = &addKnob (ids::resonanceId, "Resonance", "Makes Tone ring at its frequency, a little more on each repeat.");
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
    widthRing = makeRing (mixKnob->knob(), ids::widthId, "Set the stereo width of the echoes. At 0% they meet in the centre.");
    lowCutRing = makeRing (toneKnob->knob(), ids::lowCutId, "Remove bass from each repeat. Turn fully left for Off.", Fill::band);
    // Low Cut and Tone on one scale, so the lit band is the echoes you hear, from Low Cut up to Tone. Off at either end
    // (Low Cut at 20 Hz, Tone at 20 kHz) leaves that end open.
    lowCutRing->setBandScale (juce::NormalisableRange<double> { 20.0, 20000.0,
                                                                [] (double s, double e, double p) { return s * std::pow (e / s, p); },
                                                                [] (double s, double e, double v) { return std::log (v / s) / std::log (e / s); } });
    mixKnob->setLook (staple::Knob::Look::refined, staple::Icon::mix);
    for (auto* ring : { widthRing.get(), lowCutRing.get() })
        ring->setStyle (staple::ParameterRing::Style::hairline);
    toneKnob->setLook (staple::Knob::Look::refined, staple::Icon::tone);
    driveKnob->setLook (staple::Knob::Look::refined, staple::Icon::clip);
    wowKnob->setLook (staple::Knob::Look::refined, staple::Icon::character);
    diffuseKnob->setLook (staple::Knob::Look::refined, staple::Icon::shimmer);
    feelKnob->setLook (staple::Knob::Look::refined, staple::Icon::lookahead);
    for (auto* dial : { pitchKnob, resonanceKnob })
    {
        dial->setLook (staple::Knob::Look::refined);
        dial->knob().setNumericFace ([dial] (double) { return dial->valueText(); });
    }
    channels.setRefined (true);
    addAndMakeVisible (*widthRing);
    addAndMakeVisible (*lowCutRing);
    staple::useUnitEntry (feedbackControl(), "%");
    staple::useUnitEntry (mixKnob->knob(), "%");

    namespace action = plugkit::ui::timeEffect;
    syncAttachment = action::bindSync (sync, parameter (ids::syncId), action::Target::delay);
    action::bindFreeze (freeze, "Holds the echoes playing now.", processor.freezeOn(), [this] (bool on) { processor.setFreeze (on); });
    tapsButton.setClickingTogglesState (true);
    tapsButton.setTitle ("Taps");
    tapsButton.setIconSize (15.0f);
    tapsButton.setLitColour (staple::tokens::colour::anSc);
    staple::setHelp (tapsButton, "Adds taps between the echoes, for a rhythm. On Trail, drag a tap for its time and level, "
                                 "double-click to add or remove one, right-click for patterns.", "Taps");
    tapsAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::tapsId), tapsButton);

    duckGateRow.isOn = [this] {
        const auto settings = processor.heldSettings();
        return settings.duck > 0.0 || settings.gateOn;
    };
    duckGateRow.setOpener ([this] (bool open) { processor.setDuckGateOpen (open); });
    for (auto* button : { &duckGateRow.face(), static_cast<juce::Button*> (duckGateRow.openButton()) })
        staple::setHelp (*button, "Opens Duck and the Gate: they turn the echoes down while you play, or stop them when the key stops.", "Duck & Gate");
    addChildComponent (duckGate);
    duckGateRow.setCard (duckGate, duckGateRow, [this] { return cardArea(); });
    using Binding = plugkit::ui::WetGateBinding;
    wetGate = std::make_unique<Binding> (duckGate, gateOn,
                                         Binding::Parameters { parameter (ids::gateId), parameter (ids::gateThresholdId),
                                                               parameter (ids::gateReleaseId), &parameter (ids::duckId) },
                                         processor.session().editHistory());
    Binding::configureKey (duckGate, keyChip, [this] { return keyDb; });
    tap.setTitle ("Tap");
    staple::setHelp (tap, "Tap the beat: the time between your taps sets Time.", "Tap");
    tap.onClick = [this] { processor.tap (juce::Time::getMillisecondCounterHiRes() / 1000.0); };
    staple::setHelp (channels, "Which channel's Time the knob sets, in Dual.", "Time Channel");

    // Follow the face order, including the two pitch actions.
    int order = 0;
    for (auto* c : std::initializer_list<juce::Component*> { &picture, &freeze, &tapsButton, &pitchMirror, &pitchLoop, pitchKnob,
                                                             wowKnob, diffuseKnob, feelKnob, &channels, &wheel, toneKnob, lowCutRing.get(),
                                                             resonanceKnob, driveKnob, &duckGateRow, mixKnob, widthRing.get(), &duckGate })
        c->setExplicitFocusOrder (++order);

    picture.onViewPicked = [this] (int choice) { setView (static_cast<PluginProcessor::View> (juce::jlimit (0, 2, choice))); };
    setView (processor.view());
    tick (0.0);
}

Body::~Body()
{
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
    if (parameterId == ids::spreadId)
        return *spreadRing;
    if (parameterId == ids::widthId)
        return *widthRing;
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
    const bool right = settings.delayMode == DelayMode::dual && timeChannel == 1;
    const juce::String id = settings.sync ? (right ? ids::noteRightId : ids::noteLeftId) : (right ? ids::timeRightId : ids::timeLeftId);
    if (timeAttachedTo.isEmpty() || settings.delayMode != shown.delayMode)
        controls::selectRing (wheel, *spreadRing, *crossRing, settings.delayMode == DelayMode::single, settings.delayMode == DelayMode::pingPong);
    if (id == timeAttachedTo)
        return;
    controls::attachTime (wheel, parameter (id), settings.sync);
    heldAtLimit = false;
    timeAttachedTo = id;
}

PluginProcessor::View Body::view() const { return processor.view(); }

void Body::setView (PluginProcessor::View v)
{
    processor.setView (v);
    picture.setView (v);
}

void Body::tick (double seconds)
{
    if (picture.viewSwitch().chosen() != static_cast<int> (processor.view()))
        setView (processor.view());

    const auto levels = processor.readLevels();
    picture.update (levels, seconds);
    keyDb = levels.keyDb;

    const auto settings = processor.heldSettings();
    plugkit::ui::timeEffect::showFreeze (freeze, settings.freeze);
    attachTime (settings);
    const bool dual = settings.delayMode == DelayMode::dual;
    if (channels.isVisible() != dual)
    {
        channels.setVisible (dual);
        resized();
    }

    // The tempo can change without a parameter edit.
    const auto note = dual && timeChannel == 1 ? settings.noteRight : settings.noteLeft;
    const bool held = settings.sync && plugkit::noteSeconds (note, processor.tempo()) > longestDelaySeconds;
    if (held != heldAtLimit)
    {
        heldAtLimit = held;
        const auto hint = held ? "Held at " + plugkit::ui::valueText::time (longestDelaySeconds * 1000.0) + ", the longest the line holds. " + timeHelp
                               : juce::String (timeHelp);
        staple::setHelp (wheel.knob(), hint, wheel.knob().getName());
    }
    if (! (settings == shown))
    {
        for (auto& k : knobs)
            k->repaint();
        duckGateRow.repaint();
        shown = settings;
    }
}

juce::Rectangle<int> Body::cardArea() const
{
    return juce::Rectangle<int>::leftTopRightBottom (picture.getX() + layout::gap, freeze.getBottom() + layout::gap,
                                                     picture.getRight() - layout::gap, strip.getY() + juce::roundToInt (strip.bulgeHeight()));
}

void Body::resized()
{
    auto area = getLocalBounds();
    if (area.isEmpty())
        return;
    const auto display = controls::layOut (area, strip, wheel,
                                           { pitchKnob, wowKnob, diffuseKnob, feelKnob, toneKnob, resonanceKnob, driveKnob, mixKnob },
                                           *lowCutRing, *widthRing, channels, pitchMirror, pitchLoop, duckGateRow);
    outputLabel.place (output, area.removeFromRight (layout::meterWidth).withBottom (strip.getY()));
    picture.setCoveredBottom (staple::ControlStrip::coveredDisplay (wheel.knob().getDiameter()));
    picture.setBounds (display);

    using View = plugkit::ui::TimeEffectView;
    freeze.setBounds (View::freezeBounds (picture.viewSwitch().getBounds() + picture.getPosition()));
    tapsButton.setBounds (freeze.getBounds().translated (freeze.getWidth() + View::lightGap / 2, 0));

    if (! cardRestored)
    {
        cardRestored = true;
        if (processor.duckGateOpen())
            duckGateRow.setOpen (true);
    }
    else if (duckGate.isCard())
        duckGate.showAsCard (duckGateRow, cardArea(), &duckGateRow);
}

} // namespace delay1
