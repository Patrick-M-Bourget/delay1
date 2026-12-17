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
      timeChange (parameter (ids::timeChangeId)),
      startSide (parameter (ids::startSideId)),
      duckGate (parameterRanges::gateThresholdDb.low, parameterRanges::gateThresholdDb.high, "Duck", "Duck", "Gate Release", "Release"),
      keyChip (parameter (ids::keySourceId), p.session().editHistory(), {})
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&slab),
                                static_cast<juce::Component*> (&heroRow),
                                static_cast<juce::Component*> (&freeze), static_cast<juce::Component*> (&tapsButton),
                                static_cast<juce::Component*> (&timeChange), static_cast<juce::Component*> (&startSide) })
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
    addChildComponent (pitchLoop);
    pitchLoop.setClickingTogglesState (true);
    pitchLoop.setTitle ("Pitch In Loop");
    staple::setHelp (pitchLoop, "In the loop, each repeat shifts again, for a shimmer; off, every echo is shifted once.", "Pitch In Loop");
    pitchLoopAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::pitchInLoopId), pitchLoop);
    addChildComponent (pitchMirror);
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
                           "Spread, on Time's ring: moves the left and right echoes apart in time. Works when Stereo is Single.");
    crossRing = makeRing (feedbackHero.knob(), ids::crossId,
                          "Cross, on Feedback's ring: how much of each echo bounces to the other side. Works when Stereo is Ping-Pong.");
    widthRing = makeRing (mixHero.knob(), ids::widthId, "Width, on Mix's ring: how wide the echoes sit. 0% folds them to the middle.");
    lowCutRing = makeRing (toneKnob->knob(), ids::lowCutId, "Low Cut, on Tone's ring: thins the low end of the echoes.", Fill::band);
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
    pitchKnob->setLook (staple::Knob::Look::refined, staple::Icon::shimmer);
    resonanceKnob->setLook (staple::Knob::Look::refined, staple::Icon::tone);
    duckGate.firstKnob().setLook (staple::Knob::Look::refined);
    duckGate.firstKnob().setGlyph (staple::Icon::duck);
    duckGate.secondKnob().setLook (staple::Knob::Look::refined);
    duckGate.secondKnob().setGlyph (staple::Icon::release);
    channels.setRefined (true);
    timeChange.setRefined (true);
    startSide.setRefined (true);
    timeHero.addRing (*spreadRing);
    feedbackHero.addRing (*crossRing);
    mixHero.addRing (*widthRing);
    addAndMakeVisible (*lowCutRing);
    timeHero.setTopIcons ({ &tap, &sync });

    sync.setClickingTogglesState (true);
    sync.setTitle ("Sync");
    staple::setHelp (sync, "Locks Time to the beat, in Note Values at your DAW's tempo.", "Sync");
    syncAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::syncId), sync);
    freeze.setClickingTogglesState (true);
    freeze.setTitle ("Freeze");
    freeze.setIconSize (15.0f);
    freeze.setLitColour (staple::tokens::colour::freeze);
    staple::setHelp (freeze, "Holds the echoes playing now and lets them repeat until you let go.", "Freeze");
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
    staple::setHelp (timeChange, "How Time moves when you turn it: it glides to the new time, or jumps there.", "Time Change");
    staple::setHelp (startSide, "Which side Ping-Pong's first echo plays on. Works when Stereo is Ping-Pong.", "Start Side");
    staple::setHelp (channels, "Which channel's Time the knob sets, in Dual.", "Time Channel");

    // Tab goes as the eye does: the view and Freeze on its top bar, the main row left to right (the HeroRow orders its
    // knobs, Time's and Feedback's icons and rings, Mix's ring, » and the open panel inside it), then the advanced row.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&freeze),
                                static_cast<juce::Component*> (&tapsButton),
                                static_cast<juce::Component*> (&channels), static_cast<juce::Component*> (&heroRow),
                                static_cast<juce::Component*> (toneKnob), static_cast<juce::Component*> (lowCutRing.get()),
                                static_cast<juce::Component*> (driveKnob), static_cast<juce::Component*> (wowKnob),
                                static_cast<juce::Component*> (diffuseKnob),
                                static_cast<juce::Component*> (feelKnob), static_cast<juce::Component*> (&timeChange),
                                static_cast<juce::Component*> (&startSide), static_cast<juce::Component*> (&pitchMirror),
                                static_cast<juce::Component*> (&pitchLoop),
                                static_cast<juce::Component*> (pitchKnob), static_cast<juce::Component*> (resonanceKnob) })
        c->setExplicitFocusOrder (++order);

    picture.onViewPicked = [this] (int choice) { setView (static_cast<PluginProcessor::View> (juce::jlimit (0, 2, choice))); };
    attachTime (processor.heldSettings());
    setView (processor.view());
    setExpanded (processor.expandedView());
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
    // Typed text, read as plugkit's ParseValue reads it: while Sync is on, a note ("1/8", "1/4d", "1/8t", "2 bars", or a
    // bare "d" or "t" for the current note dotted or as a triplet), held to delay1's Note Values; while off, a time in
    // ms, or in s with an "s" ("1.5 s"). Anything else as the parameter's own text.
    if (settings.sync)
        dial.valueFromTextFunction = [&p, &dial] (const juce::String& text) {
            const auto current = plugkit::noteValueAt (juce::roundToInt (dial.getValue()), noteValueCount);
            if (const auto typed = staple::parseNoteValue (text, current))
                return static_cast<double> (plugkit::noteValueIndex (*typed, noteValueCount));
            return static_cast<double> (p.convertFrom0to1 (p.getValueForText (text)));
        };
    else
        dial.valueFromTextFunction = [&p] (const juce::String& text) {
            return staple::parseValue (text, "ms").value_or (static_cast<double> (p.convertFrom0to1 (p.getValueForText (text))));
        };
    timeAttachedTo = id;
}

bool Body::isExpanded() const { return processor.expandedView(); }

void Body::setExpanded (bool expanded)
{
    processor.setExpandedView (expanded);
    shownExpanded = expanded;
    feelKnob->setVisible (expanded);
    resonanceKnob->setVisible (expanded);
    pitchKnob->setVisible (expanded);
    pitchLoop.setVisible (expanded);
    pitchMirror.setVisible (expanded);
    timeChange.setVisible (expanded);
    startSide.setVisible (expanded);
    resized();
    repaint();
    if (onExpandedChange)
        onExpandedChange (expanded);
}

PluginProcessor::View Body::view() const { return processor.view(); }

void Body::setView (PluginProcessor::View v)
{
    processor.setView (v);
    picture.setView (v);
}

void Body::tick (double seconds)
{
    // A restored session can change the view and open or close the advanced row.
    if (shownExpanded != processor.expandedView())
        setExpanded (processor.expandedView());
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

    // What does nothing now is greyed: Spread outside Single, Cross and Start Side outside Ping-Pong, and the Gate's
    // fader and release while it is off.
    const bool single = settings.delayMode == DelayMode::single;
    if (spreadRing->isEnabled() != single)
        spreadRing->setEnabled (single);
    // Cross and Start Side: Ping-Pong's, greyed in Single and Dual.
    const bool pingPong = settings.delayMode == DelayMode::pingPong;
    for (juce::Component* c : { static_cast<juce::Component*> (crossRing.get()), static_cast<juce::Component*> (&startSide) })
        if (c->isEnabled() != pingPong)
            c->setEnabled (pingPong);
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

void Body::paintOverChildren (juce::Graphics& g)
{
    for (const auto& w : words)
    {
        if (w.kind == Words::Kind::caption)
        {
            g.setFont (staple::captionFont());
            g.setColour (staple::LookAndFeel::accent (*this, colour::curveMain));
            g.drawText (w.text.toUpperCase(), w.area, juce::Justification::centredLeft, false);
        }
        else
        {
            // A control's name under it, as a knob's (paintKnobName).
            staple::paintKnobName (g, { w.text }, w.area);
        }
    }
}

void Body::resized()
{
    auto area = getLocalBounds();
    const bool expanded = isExpanded();
    const int heroHeight = heroRow.idealHeight();
    const int smallRow = toneKnob->idealHeight(), advancedKnobRow = feelKnob->idealHeight();
    // Every name sits under its control, on one line along the bottom; on the line above (no group captions on the main
    // row), Tap and Sync over Time's knob (inside the HeroRow, which keeps the knobs' faces under them) and, in Dual, the
    // channel switch right of Sync.
    const int iconRow = timeHero.knobTop();
    const int captionRow = std::max ({ layout::captionHeight, helperHeight, iconRow });
    const int mainRow = captionRow + std::max (heroHeight - iconRow, smallRow);
    const int advancedRow = expanded ? layout::captionHeight + advancedKnobRow + layout::advancedGap : 0;
    // The rows' groups at their natural widths. The heroes' group follows the HeroRow's width, which grows as the Duck &
    // Gate panel slides open beside Mix.
    const std::vector<int> mainGroups { heroRow.idealWidth(), 4 * layout::controlColumn };
    const std::vector<int> advancedGroups { advancedColumn + timeChangeWidth + startSideWidth, advancedColumn, advancedColumn };
    const auto needed = [] (const std::vector<int>& natural) {
        return std::accumulate (natural.begin(), natural.end(), 0) + static_cast<int> (natural.size() - 1) * layout::groupGap;
    };
    // eq1's floating shape (plugkit's standard): the bell slab floats centred on the body's bottom, as wide as its main
    // row and never the window's width; open, it grows up over the visualizer and only as much wider as the advanced
    // row needs.
    const int contentWidth = expanded ? std::max (needed (mainGroups), needed (advancedGroups)) : needed (mainGroups);
    const auto slabBounds = ControlSlab::floatingBounds (area, contentWidth, advancedRow + mainRow);
    slab.setBounds (slabBounds);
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
        const int x = picture.getX() + plugkit::ui::TimeEffectView::afterSwitch (views.getRight());
        constexpr int button = 26;
        freeze.setBounds (x, picture.getY() + views.getBounds().getCentreY() - button / 2, button, button);
        tapsButton.setBounds (freeze.getRight() + plugkit::ui::TimeEffectView::lightGap / 2, freeze.getY(), button, button);
    }

    auto content = ControlSlab::contentArea (slabBounds);
    std::vector<juce::Rectangle<int>> dividers;
    const auto toSlab = [&slabBounds] (juce::Rectangle<int> r) { return r - slabBounds.getPosition(); };
    words.clear();

    // A row's groups keep their natural widths (shrunk together only where the window is narrower than they need, never
    // the knobs), centred with the spare width shared equally between and around them; a hairline halfway between
    // each two.
    const auto spread = [&content, &dividers, &toSlab] (const std::vector<int>& natural, int y, int height) {
        const int needed = std::accumulate (natural.begin(), natural.end(), 0) + static_cast<int> (natural.size() - 1) * layout::groupGap;
        const double fit = std::min (1.0, static_cast<double> (content.getWidth()) / needed);
        std::vector<int> widths;
        for (const int n : natural)
            widths.push_back (static_cast<int> (std::floor (n * fit)));
        const int minGap = static_cast<int> (std::floor (layout::groupGap * fit));
        const auto lefts = staple::spreadEvenly (content.getWidth(), widths, minGap);
        std::vector<juce::Rectangle<int>> groups;
        for (std::size_t i = 0; i < widths.size(); ++i)
            groups.push_back ({ content.getX() + lefts[i], y, widths[i], height });
        for (std::size_t i = 1; i < groups.size(); ++i)
        {
            const int x = (groups[i - 1].getRight() + groups[i].getX()) / 2;
            dividers.push_back (toSlab ({ x, y + 6, 1, height - 12 }));
        }
        return std::pair { groups, fit };
    };
    const auto caption = [this] (juce::Rectangle<int> group, const juce::String& name) {
        words.push_back ({ name, group.withHeight (layout::captionHeight).withTrimmedLeft (6), Words::Kind::caption });
    };

    if (expanded)
    {
        const auto row = content.removeFromTop (advancedRow).withTrimmedBottom (layout::advancedGap);
        const int y = row.getY();
        auto [groups, fit] = spread (advancedGroups, y, row.getHeight());
        const auto w = [fit] (int natural) { return static_cast<int> (std::floor (natural * fit)); };
        caption (groups[0], "Motion");
        feelKnob->setBounds (groups[0].removeFromLeft (w (advancedColumn)).withTop (y + layout::captionHeight).withHeight (advancedKnobRow));
        // Time Change and Start Side: each switch level with Feel's face, its name on the knobs' name line under it.
        const auto placeSwitch = [&] (SegmentedSwitch& choice, int natural, const juce::String& name)
        {
            const auto slot = groups[0].removeFromLeft (w (natural)).withTop (y + layout::captionHeight).withHeight (advancedKnobRow);
            const int face = slot.getY() + feelKnob->knob().getIdealSize() / 2;
            const int switchWidth = std::min (slot.getWidth() - 8, choice.idealWidth());
            choice.setBounds (juce::Rectangle<int> (switchWidth, SegmentedSwitch::height).withCentre ({ slot.getCentreX(), face }));
            words.push_back ({ name, slot.withTop (slot.getY() + feelKnob->labelTop()).withHeight (LabelledKnob::labelHeight),
                               Words::Kind::label });
        };
        placeSwitch (timeChange, timeChangeWidth, "Time Change");
        placeSwitch (startSide, startSideWidth, "Start");
        // Keep the two actions clear of the caption, including on the narrowest slab.
        caption (groups[1], "Pitch");
        pitchKnob->setBounds (groups[1].withTop (y + layout::captionHeight).withHeight (advancedKnobRow));
        {
            const int icon = layout::captionHeight;
            const int right = groups[1].getRight();
            pitchLoop.setBounds (right - icon, y, icon, icon);
            pitchMirror.setBounds (right - 2 * icon - 4, y, icon, icon);
        }
        // Tone's Resonance (on Tone's ring once the strip has no Advanced row, delay1#45).
        caption (groups[2], "Tone");
        resonanceKnob->setBounds (groups[2].withTop (y + layout::captionHeight).withHeight (advancedKnobRow));
        // A hairline between the advanced row and the main row.
        dividers.push_back (toSlab ({ content.getX(), content.getY() - layout::advancedGap / 2, content.getWidth(), 1 }));
    }

    const auto row = content.withHeight (mainRow);
    const int y = row.getY();
    auto [groups, fit] = spread (mainGroups, y, mainRow);
    const auto w = [fit] (int natural) { return static_cast<int> (std::floor (natural * fit)); };

    // Time, Feedback and Mix in the HeroRow, their names on the row's name line.
    heroRow.setBounds (groups[0].withHeight (heroHeight).withY (y + mainRow - heroHeight));
    {
        // In Dual, the channel switch on the caption line right of Sync, level with it.
        const auto syncArea = getLocalArea (&sync, sync.getLocalBounds());
        channels.setBounds (syncArea.getRight() + 6, syncArea.getCentreY() - helperHeight / 2, channels.idealWidth(), helperHeight);
    }
    const int knobTop = y + (mainRow - smallRow);
    // No caption over Tone, Drive, Wow and Diffuse: the hairline between them and the heroes groups them, as eq1's
    // panel does with no headers.
    for (auto* k : { toneKnob, driveKnob, wowKnob, diffuseKnob })
        k->setBounds (groups[1].removeFromLeft (w (layout::controlColumn)).withTop (knobTop).withHeight (smallRow));
    // Low Cut's ring over Tone's knob.
    lowCutRing->setBounds (getLocalArea (&toneKnob->knob(), toneKnob->knob().getLocalBounds()));

    slab.setDividers (std::move (dividers));
}

} // namespace delay1
