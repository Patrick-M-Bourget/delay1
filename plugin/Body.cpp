#include "plugkit/ui/DelayControls.h"
#include "plugkit/ui/TimeEffectView.h"
#include "plugkit/ui/staple/LookAndFeel.h"
#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Layout.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/ParseValue.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <tuple>

namespace delay1
{

namespace colour = staple::tokens::colour;
namespace ids = parameters;

namespace layout = staple::tokens::layout;

namespace
{
constexpr float smallKnob = 44.0f;

// What each control does, in the help strip under the footer (staple::setHelp), from the plan Pat picked on 2026-12-13.
const char* timeHelp = "How far apart the echoes are. Tap sets it from your taps, Sync locks it to the beat.";
} // namespace

Body::Body (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      picture (p),
      output (p),
      timeHero ("Time", timeHelp, staple::tokens::knob::gain),
      feedbackHero ("Feedback", "How many times the echoes repeat.", staple::tokens::knob::gain),
      mixHero ("Mix", "How loud the echoes are against your dry sound.", staple::tokens::knob::gain),
      feedbackAttachment (parameter (ids::feedbackId), feedbackHero.knob()),
      mixAttachment (parameter (ids::mixId), mixHero.knob()),
      channels ("Time Channel", { "Left", "Right" }, [this] (int choice) {
          timeChannel = choice;
          attachTime (processor.heldSettings());
      }),
      duckGate (parameterRanges::gateThresholdDb.low, parameterRanges::gateThresholdDb.high, "Duck", "Duck", "Gate Release", "Release"),
      keyChip (parameter (ids::keySourceId), p.session().editHistory(), {})
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&slab),
                                static_cast<juce::Component*> (&heroRow),
                                static_cast<juce::Component*> (&freeze), static_cast<juce::Component*> (&tapsButton) })
        addAndMakeVisible (*c);
    addChildComponent (channels);

    // The heroes' knobs carry their parameters' names, as the small knobs do, so a screen reader and a test find them
    // by it; the Time knob's follows the parameter it sets (attachTime).
    for (auto [hero, id] : { std::pair { &feedbackHero, ids::feedbackId }, std::pair { &mixHero, ids::mixId } })
    {
        const auto name = parameter (id).getName (64);
        hero->knob().setName (name);
        hero->knob().setTitle (name);
    }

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

    // The multi-function knobs: Spread on Time's ring, Cross on Feedback's, Width on Mix's, Low Cut on Tone's, each read
    // as its readout says.
    using Fill = staple::ParameterRing::Fill;
    const auto makeRing = [this] (staple::Knob& dial, const char* id, const juce::String& help, Fill fill = Fill::fromStart) {
        auto made = std::make_unique<staple::ParameterRing> (dial, parameter (id), fill);
        const juce::String parameterId (id);
        made->textFromValueFunction = [parameterId] (double plain) { return readoutText (parameterId, plain); };
        made->spokenValue = made->textFromValueFunction;
        staple::setHelp (*made, help, parameter (id).getName (64));
        return made;
    };
    spreadRing = makeRing (timeHero.knob(), ids::spreadId,
                           "Offset the left and right echoes in Single mode.");
    crossRing = makeRing (feedbackHero.knob(), ids::crossId,
                          "Set how much of each repeat crosses to the other side in Ping-pong mode.");
    widthRing = makeRing (mixHero.knob(), ids::widthId, "Set the stereo width of the echoes. At 0% they meet in the centre.");
    lowCutRing = makeRing (toneKnob->knob(), ids::lowCutId, "Remove bass from each repeat. Turn fully left for Off.", Fill::band);
    // Low Cut and Tone on one scale, so the lit band is the echoes you hear, from Low Cut up to Tone. Off at either end
    // (Low Cut at 20 Hz, Tone at 20 kHz) leaves that end open.
    lowCutRing->setBandScale (juce::NormalisableRange<double> { 20.0, 20000.0,
                                                                [] (double s, double e, double p) { return s * std::pow (e / s, p); },
                                                                [] (double s, double e, double v) { return std::log (v / s) / std::log (e / s); } });
    for (auto* hero : { &timeHero, &feedbackHero, &mixHero })
        hero->knob().setLook (staple::Knob::Look::refined);
    feedbackHero.knob().setGlyph (staple::Icon::restart);
    mixHero.knob().setGlyph (staple::Icon::mix);
    for (auto* ring : { spreadRing.get(), crossRing.get(), widthRing.get(), lowCutRing.get() })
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
    duckGate.firstKnob().setLook (staple::Knob::Look::refined);
    duckGate.firstKnob().setGlyph (staple::Icon::duck);
    duckGate.secondKnob().setLook (staple::Knob::Look::refined);
    duckGate.secondKnob().setGlyph (staple::Icon::release);
    channels.setRefined (true);
    timeHero.addRing (*spreadRing);
    feedbackHero.addRing (*crossRing);
    mixHero.addRing (*widthRing);
    addAndMakeVisible (*lowCutRing);
    timeHero.setTopIcons ({ &tap, &sync });
    staple::useUnitEntry (feedbackHero.knob(), "%");
    staple::useUnitEntry (mixHero.knob(), "%");
    staple::useUnitEntry (duckGate.secondKnob(), "ms");

    sync.setClickingTogglesState (true);
    sync.setTitle ("Sync");
    staple::setHelp (sync, "Locks Time to the beat, in Note Values at your DAW's tempo.", "Sync");
    syncAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::syncId), sync);
    plugkit::ui::TimeEffectView::configureFreeze (freeze, "Holds the echoes playing now.");
    // Freeze is no host parameter (PluginProcessor::setFreeze): the button sets it, and tick shows it turned off by a
    // load.
    freeze.setToggleState (processor.freezeOn(), juce::dontSendNotification);
    freeze.onClick = [this] { processor.setFreeze (freeze.getToggleState()); };
    tapsButton.setClickingTogglesState (true);
    tapsButton.setTitle ("Taps");
    tapsButton.setIconSize (15.0f);
    tapsButton.setLitColour (staple::tokens::colour::anSc);
    staple::setHelp (tapsButton, "Adds taps between the echoes, for a rhythm. On Trail, drag a tap for its time and level, "
                                 "double-click to add or remove one, right-click for patterns.", "Taps");
    tapsAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::tapsId), tapsButton);
    gateOn.setClickingTogglesState (true);
    gateOn.setTitle ("Gate");
    staple::setHelp (gateOn, "Turns the Gate on or off.", "Gate");
    gateOn.setLitColour (colour::dynRange);
    gateAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::gateId), gateOn);

    // Time, Feedback and Mix in plugkit's HeroRow, with Duck & Gate as eq1's slide-out panel on Mix: the Gate's
    // threshold fader over the key's level, its on switch at the top, the Key choice under it, and Duck and the Gate's
    // release as the panel's knobs. Its » lights while Duck is up or the Gate is on, closed or open.
    for (auto* hero : { &timeHero, &feedbackHero })
        heroRow.add (*hero);
    heroRow.add (mixHero, &duckGate, "Duck & Gate", "Opens Duck and the Gate: they turn the echoes down while you play, or stop them when the key stops.");
    heroRow.setSectionOn (
        mixHero, [this] {
            const auto settings = processor.heldSettings();
            return settings.duck > 0.0 || settings.gateOn;
        },
        colour::dynRange);
    heroRow.onWidthChange = [this] { resized(); };
    heroRow.onPanelShown = [this] (HeroControl&, bool open) { processor.setDuckGateOpen (open); };
    auto& fader = duckGate.threshold();
    gateThresholdAttachment = std::make_unique<staple::ThresholdAttachment> (fader, parameter (ids::gateThresholdId), nullptr,
                                                                            &processor.session().editHistory());
    fader.readLevel = [this] { return keyDb; };
    fader.setName (parameter (ids::gateThresholdId).getName (64));
    fader.setTitle (parameter (ids::gateThresholdId).getName (64));
    staple::setHelp (fader, "Stops the echoes when the key falls under this. The bar is the key's level.", "Gate Threshold");
    duckGate.setIcons (nullptr, &gateOn);
    duckGate.setMiddle (&keyChip);
    staple::setHelp (keyChip, "What Duck and the Gate listen to: your input, or a sidechain from your DAW.", "Key");
    duckGate.setAccentColour (colour::dynRange);
    const std::tuple<staple::Knob*, const char*, const char*> panelKnobs[] = {
        { &duckGate.firstKnob(), ids::duckId, "Turns the echoes down while you play, and back up in the gaps. Listens to the Key." },
        { &duckGate.secondKnob(), ids::gateReleaseId, "How fast the gate closes once the key stops." },
    };
    for (const auto& [dial, id, help] : panelKnobs)
    {
        dial->setBipolar (false);
        const juce::String parameterId (id);
        dial->setName (parameter (parameterId).getName (64));
        dial->setTitle (parameter (parameterId).getName (64));
        staple::setHelp (*dial, help, parameter (parameterId).getName (64));
    }
    duckAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter (ids::duckId), duckGate.firstKnob());
    releaseAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter (ids::gateReleaseId), duckGate.secondKnob());
    for (const auto& [dial, id, help] : panelKnobs)
    {
        const juce::String parameterId (id);
        dial->textFromValueFunction = [parameterId] (double plain) { return readoutText (parameterId, plain); };
    }
    tap.setTitle ("Tap");
    staple::setHelp (tap, "Tap the beat: the time between your taps sets Time.", "Tap");
    tap.onClick = [this] { processor.tap (juce::Time::getMillisecondCounterHiRes() / 1000.0); };
    staple::setHelp (channels, "Which channel's Time the knob sets, in Dual.", "Time Channel");

    // Follow the face order, including the two pitch actions.
    int order = 0;
    for (auto* c : std::initializer_list<juce::Component*> { &picture, &freeze, &tapsButton, feelKnob, &channels, &heroRow,
                                                             toneKnob, lowCutRing.get(), resonanceKnob, driveKnob, wowKnob,
                                                             diffuseKnob, &pitchMirror, &pitchLoop, pitchKnob })
        c->setExplicitFocusOrder (++order);

    picture.onViewPicked = [this] (int choice) { setView (static_cast<PluginProcessor::View> (juce::jlimit (0, 2, choice))); };
    attachTime (processor.heldSettings());
    setView (processor.view());
    if (processor.duckGateOpen())
        heroRow.showPanel (mixHero, true, false);
    tick (0.0);
}

Body::~Body() = default;

juce::RangedAudioParameter& Body::parameter (const juce::String& id)
{
    auto* found = processor.parameterState().getParameter (id);
    jassert (found != nullptr);
    return *found;
}

LabelledKnob& Body::addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& hint)
{
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (parameterId), label, smallKnob,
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
    if (id == timeAttachedTo)
        return;
    timeAttachment.reset();
    auto& p = parameter (id);
    auto& dial = timeHero.knob();
    dial.setNumericFace ([synced = settings.sync] (double value) {
        return synced ? plugkit::ui::valueText::noteValue (plugkit::noteValueAt (juce::roundToInt (value), noteValueCount))
                      : plugkit::ui::valueText::time (value);
    });
    dial.setName (p.getName (64));
    dial.setTitle (p.getName (64));
    timeAttachment = std::make_unique<juce::SliderParameterAttachment> (p, dial);
    if (settings.sync)
        staple::useNoteEntry (dial, noteValueCount);
    else
        staple::useUnitEntry (dial, "ms");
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
    if (freeze.getToggleState() != settings.freeze)
        freeze.setToggleState (settings.freeze, juce::dontSendNotification);
    attachTime (settings);
    const bool dual = settings.delayMode == DelayMode::dual;
    if (channels.isVisible() != dual)
    {
        channels.setVisible (dual);
        resized();
    }

    // The main row's readings: the Time knob's channel, as its Note Value or in ms, marked where a long note is held at
    // the longest the line holds.
    const int channel = dual ? timeChannel : 0;
    const auto bpm = processor.tempo();
    const auto note = channel == 1 ? settings.noteRight : settings.noteLeft;
    timeHero.setValueText (settings.sync ? plugkit::ui::valueText::noteValue (note)
                                         : plugkit::ui::valueText::time (channel == 1 ? settings.timeRightMs : settings.timeLeftMs));
    const bool held = settings.sync && plugkit::noteSeconds (note, bpm) > longestDelaySeconds;
    timeHero.setHint (held ? "Held at " + plugkit::ui::valueText::time (longestDelaySeconds * 1000.0) + ", the longest the line holds. " + timeHelp
                           : juce::String (timeHelp));
    feedbackHero.setValueText (readoutText (ids::feedbackId, settings.feedback * parameters::percent));
    mixHero.setValueText (readoutText (ids::mixId, settings.mix * parameters::percent));

    // What does nothing now is greyed: Spread outside Single, Cross outside Ping-Pong, and the Gate's
    // fader and release while it is off.
    const bool single = settings.delayMode == DelayMode::single;
    if (spreadRing->isEnabled() != single)
        spreadRing->setEnabled (single);
    crossRing->setEnabled (settings.delayMode == DelayMode::pingPong);
    for (juce::Component* c : { static_cast<juce::Component*> (&duckGate.threshold()), static_cast<juce::Component*> (&duckGate.secondKnob()) })
        if (c->isEnabled() != settings.gateOn)
            c->setEnabled (settings.gateOn);
    if (! (settings == shown))
    {
        for (auto& k : knobs)
            k->repaint();
        shown = settings;
    }
}

void Body::resized()
{
    auto area = getLocalBounds();
    plugkit::ui::delay::layOut (area, slab, heroRow, { feelKnob, toneKnob, resonanceKnob, driveKnob, wowKnob, diffuseKnob, pitchKnob },
                                 *lowCutRing, sync, channels, pitchMirror, pitchLoop);
    const auto slabBounds = slab.getBounds();
    // The visualizer runs on behind the bell, its lower edge dissolving under it.
    area = area.withBottom (ControlSlab::displayBottom (slabBounds));

    // The visualizer, and the Output meter at its right, which stops above the slab's bell. The key's level shows in the
    // Gate's fader in the Duck & Gate panel.
    auto meters = area.removeFromRight (layout::meterWidth).withTrimmedBottom (ControlSlab::bell + ControlSlab::underBell);
    area.removeFromRight (layout::gap);
    const auto placeMeter = [&meters] (juce::Component& meter, juce::Component& label) {
        auto strip = meters.removeFromLeft (layout::meterWidth);
        label.setBounds (strip.removeFromBottom (plugkit::ui::MeterLabel::lineHeight));
        meter.setBounds (strip);
    };
    placeMeter (output, outputLabel);
    // It knows how much of it the slab covers, and keeps its labels and Field's floor above that.
    picture.setCoveredBottom (ControlSlab::coveredDisplay);
    picture.setBounds (area);

    // Freeze, compact, on the visualizer's top bar right after the View Switch (TimeEffectView::afterSwitch): there is
    // no State Light, the button lit while Freeze holds says which it is (Pat, 2026-12-13). reverb1 places its Freeze
    // the same way.
    {
        const auto& views = picture.viewSwitch();
        freeze.setBounds (plugkit::ui::TimeEffectView::freezeBounds (views.getBounds() + picture.getPosition()));
        tapsButton.setBounds (freeze.getBounds().translated (freeze.getWidth() + plugkit::ui::TimeEffectView::lightGap / 2, 0));
    }
}

} // namespace delay1
