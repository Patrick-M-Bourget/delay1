#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Layout.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/ParseValue.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace delay1
{

namespace colour = staple::tokens::colour;
namespace layout = staple::tokens::layout;
namespace ids = parameters;

namespace
{
// What each control does, in the help strip under the footer (staple::setHelp).
const char* timeHelp = "How far apart the echoes are. Tap sets it from your taps, Sync locks it to the beat.";

// The Time wheel's face: a time as every readout writes it, a Note Value short enough for the face ("1/8 D", "1/4 T";
// its Knob Readout and the help strip still say "dotted" and "triplet").
juce::String wheelReading (const juce::String& id, double plain)
{
    if (id != ids::noteLeftId && id != ids::noteRightId)
        return readoutText (id, plain);
    const auto note = plugkit::noteValueAt (juce::roundToInt (plain), noteValueCount);
    juce::String text (plugkit::noteLengthName (note.length));
    if (note.feel == plugkit::NoteFeel::dotted)
        text << " D";
    else if (note.feel == plugkit::NoteFeel::triplet)
        text << " T";
    return text;
}
} // namespace

Body::Body (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      picture (p),
      output (p),
      wheel (parameter (ids::timeLeftId), "Time", staple::tokens::knob::wheel,
             [] (double ms) { return readoutText (ids::timeLeftId, ms); }, timeHelp),
      channels ("Time Channel", { "Left", "Right" }, [this] (int choice) {
          timeChannel = choice;
          attachTime (processor.heldSettings());
      }),
      duckGate (parameterRanges::gateThresholdDb.low, parameterRanges::gateThresholdDb.high, "Gate Release", "Release", "Unused", ""),
      keyChip (parameter (ids::keySourceId), p.session().editHistory(), {})
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&slab),
                                static_cast<juce::Component*> (&wheel), static_cast<juce::Component*> (&sync),
                                static_cast<juce::Component*> (&tap), static_cast<juce::Component*> (&freeze),
                                static_cast<juce::Component*> (&tapsButton), static_cast<juce::Component*> (&pitchLoop),
                                static_cast<juce::Component*> (&pitchMirror) })
        addAndMakeVisible (*c);
    addChildComponent (channels);
    addChildComponent (startSide);

    // The strip, left to right, the Time wheel between the fourth and the fifth.
    feedbackKnob = &addKnob (ids::feedbackId, "Feedback", "How many times the echoes repeat.");
    toneKnob = &addKnob (ids::toneId, "Tone", "Darker to brighter echoes.");
    lowCutKnob = &addKnob (ids::lowCutId, "Low Cut", "Thins the low end of the echoes.");
    driveKnob = &addKnob (ids::driveId, "Drive", "Adds grit to the echoes.");
    diffuseKnob = &addKnob (ids::diffuseId, "Diffuse", "Smears each repeat a little more, from crisp echoes to a wash.");
    pitchKnob = &addKnob (ids::pitchId, "Pitch", "Shifts the repeats up or down, in semitones.");
    pitchKnob->knob().setBipolar (true);
    widthKnob = &addKnob (ids::widthId, "Width", "How wide the echoes sit. 0% folds them to the middle.");
    mixKnob = &addKnob (ids::mixId, "Mix", "How loud the echoes are against your dry sound.");

    // The Time wheel: Feel on its rim, Spread on its ring.
    wheel.setSatellite (parameter (ids::feelId), "Feel", [] (double ms) { return readoutText (ids::feelId, ms); },
                        "Pushes the echoes ahead of the beat or drags them behind.");
    wheel.satellite()->setBipolar (true);

    // The multi-function knobs (Pat, 2026-12-14, as eq1's band Gain with its range ring): a second parameter on a
    // knob's ring, each read as its readout says.
    using Fill = staple::ParameterRing::Fill;
    const auto makeRing = [this] (staple::Knob& dial, const char* id, const juce::String& help, Fill fill = Fill::fromStart) {
        auto made = std::make_unique<staple::ParameterRing> (dial, parameter (id), fill);
        const juce::String parameterId (id);
        made->textFromValueFunction = [parameterId] (double plain) { return readoutText (parameterId, plain); };
        made->spokenValue = made->textFromValueFunction;
        staple::setHelp (*made, help, parameter (id).getName (64));
        return made;
    };
    spreadRing = makeRing (wheel.knob(), ids::spreadId, "Spread, on Time's ring: moves the left and right echoes apart in time. Works when Stereo is Single.");
    wheel.addRing (*spreadRing);
    crossRing = makeRing (feedbackKnob->knob(), ids::crossId,
                          "Cross, on Feedback's ring: how much of each echo bounces to the other side. Works when Stereo is Ping-Pong.");
    resonanceRing = makeRing (toneKnob->knob(), ids::resonanceId, "Resonance, on Tone's ring: makes Tone ring at its frequency, a little more on each repeat.");
    wowRing = makeRing (driveKnob->knob(), ids::wowId, "Wow, on Drive's ring: adds tape wobble to the echoes.");
    duckRing = makeRing (mixKnob->knob(), ids::duckId, "Duck, on Mix's ring: turns the echoes down while you play, and back up in the gaps.");
    duckRing->setColour (colour::dynRange);
    for (auto* r : { crossRing.get(), resonanceRing.get(), wowRing.get(), duckRing.get() })
        addAndMakeVisible (*r);

    sync.setClickingTogglesState (true);
    sync.setTitle ("Sync");
    staple::setHelp (sync, "Locks Time to the beat, in Note Values at your DAW's tempo.", "Sync");
    syncAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::syncId), sync);
    tap.setTitle ("Tap");
    staple::setHelp (tap, "Tap the beat: the time between your taps sets Time.", "Tap");
    tap.onClick = [this] { processor.tap (juce::Time::getMillisecondCounterHiRes() / 1000.0); };
    staple::setHelp (channels, "Which channel's Time the wheel sets, in Dual.", "Time Channel");

    startSide.setClickingTogglesState (true);
    startSide.setTitle ("Start Side");
    staple::setHelp (startSide, "Which side Ping-Pong's first echo plays on: lit, the right.", "Start Side");
    startSideAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::startSideId), startSide);

    pitchLoop.setClickingTogglesState (true);
    pitchLoop.setTitle ("Pitch In Loop");
    staple::setHelp (pitchLoop, "In the loop, each repeat shifts again, for a shimmer; off, every echo is shifted once.", "Pitch In Loop");
    pitchLoopAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::pitchInLoopId), pitchLoop);
    pitchMirror.setClickingTogglesState (true);
    pitchMirror.setTitle ("Pitch Mirror");
    staple::setHelp (pitchMirror, "The right side shifts the other way: a small shift widens like a chorus, and in the loop the sides climb and fall apart.",
                     "Pitch Mirror");
    pitchMirrorAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::pitchMirrorId), pitchMirror);

    freeze.setClickingTogglesState (true);
    freeze.setCompact (staple::Icon::freeze);
    staple::setHelp (freeze, "Holds the echoes playing now and lets them repeat until you let go.", "Freeze");
    // Freeze is no host parameter (PluginProcessor::setFreeze): the button sets it, and tick shows it turned off by a
    // load.
    freeze.setToggleState (processor.freezeOn(), juce::dontSendNotification);
    freeze.onClick = [this] { processor.setFreeze (freeze.getToggleState()); };
    tapsButton.setClickingTogglesState (true);
    tapsButton.setCompact (std::nullopt);
    staple::setHelp (tapsButton, "Adds taps between the echoes, for a rhythm. On Trail, drag a tap for its time and level, "
                                 "double-click to add or remove one, right-click for patterns.", "Taps");
    tapsAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::tapsId), tapsButton);

    // Duck & Gate: X, power and » over Mix while Duck is up or the Gate is on; » opens the card over the display.
    addChildComponent (duckGateRow);
    duckGateRow.isOn = [this] {
        const auto settings = processor.heldSettings();
        return settings.duck > 0.0 || settings.gateOn;
    };
    duckGateRow.onClear = [this] {
        auto& duck = parameter (ids::duckId);
        auto& gate = parameter (ids::gateId);
        processor.session().editHistory().setAsOneEdit ({ { &duck, duck.convertTo0to1 (0.0f) }, { &gate, 0.0f } });
    };
    duckGateRow.attachBypass (parameter (ids::duckGateBypassId));
    staple::setHelp (duckGateRow.openButton(), "Opens Duck and the Gate: they turn the echoes down while you play, or stop them when the key stops.",
                     "Duck & Gate");
    duckGateRow.openButton().setLitColour (colour::dynRange);
    duckGateRow.onOpenChange = [this] (bool open) { processor.setDuckGateOpen (open); };
    addChildComponent (duckGate);
    duckGateRow.setCard (duckGate, duckGateRow, [this] { return cardArea(); });

    // The card: the Gate's threshold fader over the key's level, its on switch at the top, the Key choice under it, and
    // Gate Release with Gate Hold on its ring.
    gateOn.setClickingTogglesState (true);
    gateOn.setTitle ("Gate");
    staple::setHelp (gateOn, "Turns the Gate on or off.", "Gate");
    gateOn.setLitColour (colour::dynRange);
    gateAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::gateId), gateOn);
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
    duckGate.setKnobs (staple::SlideOutPanel::Knobs::oneWithRing);
    auto& release = duckGate.firstKnob();
    release.setBipolar (false);
    release.setName (parameter (ids::gateReleaseId).getName (64));
    release.setTitle (parameter (ids::gateReleaseId).getName (64));
    staple::setHelp (release, "How fast the Gate closes once the key stops.", parameter (ids::gateReleaseId).getName (64));
    releaseAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter (ids::gateReleaseId), release);
    release.textFromValueFunction = [] (double plain) { return readoutText (ids::gateReleaseId, plain); };
    holdRing = makeRing (release, ids::gateHoldId, "Gate Hold, on Release's ring: how long the Gate stays open after the key falls.");
    holdRing->setColour (colour::dynRange);
    duckGate.addRing (*holdRing);

    // Tab goes as the eye does: the view, Freeze and Taps on its top bar, then the strip left to right, each knob's
    // icons before it and its ring after it, the wheel (its icons, Time, Spread, Feel), and the card after Mix's ring.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&freeze),
                                static_cast<juce::Component*> (&tapsButton), static_cast<juce::Component*> (&startSide),
                                static_cast<juce::Component*> (feedbackKnob), static_cast<juce::Component*> (crossRing.get()),
                                static_cast<juce::Component*> (toneKnob), static_cast<juce::Component*> (resonanceRing.get()),
                                static_cast<juce::Component*> (lowCutKnob), static_cast<juce::Component*> (driveKnob),
                                static_cast<juce::Component*> (wowRing.get()), static_cast<juce::Component*> (&channels),
                                static_cast<juce::Component*> (&tap), static_cast<juce::Component*> (&sync),
                                static_cast<juce::Component*> (&wheel), static_cast<juce::Component*> (diffuseKnob),
                                static_cast<juce::Component*> (&pitchMirror), static_cast<juce::Component*> (&pitchLoop),
                                static_cast<juce::Component*> (pitchKnob), static_cast<juce::Component*> (widthKnob),
                                static_cast<juce::Component*> (&duckGateRow), static_cast<juce::Component*> (mixKnob),
                                static_cast<juce::Component*> (duckRing.get()), static_cast<juce::Component*> (&duckGate) })
        c->setExplicitFocusOrder (++order);

    picture.onViewPicked = [this] (int choice) { setView (static_cast<PluginProcessor::View> (juce::jlimit (0, 2, choice))); };
    attachTime (processor.heldSettings());
    setView (processor.view());
    tick (0.0);
}

Body::~Body()
{
    duckGateRow.onOpenChange = nullptr;
}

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

std::vector<LabelledKnob*> Body::stripKnobs() const
{
    return { feedbackKnob, toneKnob, lowCutKnob, driveKnob, diffuseKnob, pitchKnob, widthKnob, mixKnob };
}

staple::ParameterRing& Body::ring (const juce::String& parameterId)
{
    if (parameterId == ids::spreadId)
        return *spreadRing;
    if (parameterId == ids::crossId)
        return *crossRing;
    if (parameterId == ids::resonanceId)
        return *resonanceRing;
    if (parameterId == ids::wowId)
        return *wowRing;
    if (parameterId == ids::duckId)
        return *duckRing;
    jassert (parameterId == ids::gateHoldId);
    return *holdRing;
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
    auto& p = parameter (id);
    wheel.setParameter (p, [id] (double plain) { return wheelReading (id, plain); }, timeHelp);
    // Its Knob Readout and a screen reader say it in full ("1/8 dotted").
    wheel.knob().textFromValueFunction = [id] (double plain) { return readoutText (id, plain); };
    wheel.knob().spokenValue = wheel.knob().textFromValueFunction;
    auto& dial = wheel.knob();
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

PluginProcessor::View Body::view() const { return processor.view(); }

void Body::setView (PluginProcessor::View v)
{
    processor.setView (v);
    picture.setView (v);
}

juce::Rectangle<int> Body::cardArea() const
{
    // Over the display, under its top bar, down to the strip's icons.
    const auto display = picture.getBounds();
    const int top = display.getY() + 2 * layout::gap + PillButton::compactHeight;
    const int bottom = slab.getY() + ControlSlab::bell + ControlSlab::paddingTop;
    return juce::Rectangle<int>::leftTopRightBottom (display.getX() + layout::gap, top, display.getRight() - layout::gap, bottom);
}

void Body::tick (double seconds)
{
    // A restored session can change the view.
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

    // A synced Time longer than the line holds is held at the longest: its help says so.
    const int channel = dual ? timeChannel : 0;
    const auto note = channel == 1 ? settings.noteRight : settings.noteLeft;
    const bool held = settings.sync && plugkit::noteSeconds (note, processor.tempo()) > longestDelaySeconds;
    const juce::String help = held ? "Held at " + plugkit::ui::valueText::time (longestDelaySeconds * 1000.0) + ", the longest the line holds. " + timeHelp
                                   : juce::String (timeHelp);
    if (staple::helpAt (&wheel.knob()).text != help)
        staple::setHelp (wheel.knob(), help, wheel.knob().getTitle());

    // What does nothing now is greyed or hidden: Spread outside Single; Cross outside Ping-Pong, and Start Side shown
    // only there; the Gate's fader, Release and Hold while it is off.
    const bool single = settings.delayMode == DelayMode::single;
    if (spreadRing->isEnabled() != single)
        spreadRing->setEnabled (single);
    const bool pingPong = settings.delayMode == DelayMode::pingPong;
    if (crossRing->isEnabled() != pingPong)
        crossRing->setEnabled (pingPong);
    if (startSide.isVisible() != pingPong)
        startSide.setVisible (pingPong);
    // Start Side's arrow points to the side the first echo plays on.
    const float turn = settings.startSide == StartSide::right ? 0.0f : std::numbers::pi_v<float>;
    startSide.setIconRotation (turn);
    for (juce::Component* c : { static_cast<juce::Component*> (&duckGate.threshold()), static_cast<juce::Component*> (&duckGate.firstKnob()) })
        if (c->isEnabled() != settings.gateOn)
            c->setEnabled (settings.gateOn);
    if (! (settings == shown))
    {
        for (auto& k : knobs)
            k->repaint();
        wheel.repaint();
        shown = settings;
    }
}

void Body::resized()
{
    auto area = getLocalBounds();
    const int column = layout::controlColumn;
    const int icon = staple::tokens::sectionIcons::icon;
    const int iconRow = staple::SectionIcons::height + iconGap;
    // The strip's height: the icons over the knobs, and the tallest small knob with its name and ring.
    int knobHeight = 0;
    for (auto& k : knobs)
        knobHeight = std::max (knobHeight, k->idealHeight());
    const int rowHeight = iconRow + knobHeight;
    const int wheelColumn = wheel.idealWidth();
    const int sideWidth = 4 * column;
    const int contentWidth = 2 * sideWidth + wheelColumn + 2 * layout::groupGap;

    // eq1's floating shape: the bell slab centred on the bottom, as wide as the strip, the visualizer running on behind
    // its bell (ControlSlab::floatingBounds and displayBottom).
    const auto slabBounds = ControlSlab::floatingBounds (area, contentWidth, rowHeight);
    slab.setBounds (slabBounds);

    // The visualizer, down behind the bell, and the Output meter at its right, ending above the slab.
    auto top = area.withBottom (ControlSlab::displayBottom (slabBounds));
    auto meters = top.removeFromRight (layout::meterWidth).withBottom (slabBounds.getY());
    top.removeFromRight (layout::gap);
    outputLabel.setBounds (meters.removeFromBottom (plugkit::ui::MeterLabel::lineHeight));
    output.setBounds (meters);
    picture.setBounds (top);
    // The part of the visualizer the slab covers, which it keeps its picture above; the wheel rises over it.
    picture.setCoveredBottom (top.getBottom() - slabBounds.getY());

    // Freeze and Taps, compact, on the visualizer's top bar: a light gap after the View Switch
    // (TimeEffectView::afterSwitch), half that between them. There is no State Light: the lit button says which.
    {
        const auto views = picture.viewSwitch().getBounds() + picture.getPosition();
        const int x = plugkit::ui::TimeEffectView::afterSwitch (views.getRight());
        freeze.setBounds (juce::Rectangle<int> (freeze.idealWidth(), PillButton::compactHeight).withPosition (x, views.getCentreY() - PillButton::compactHeight / 2));
        tapsButton.setBounds (freeze.getRight() + plugkit::ui::TimeEffectView::lightGap / 2, freeze.getY(), tapsButton.idealWidth(), PillButton::compactHeight);
    }

    // Narrower than the strip needs, its columns shrink together (never the knobs).
    const auto content = ControlSlab::contentArea (slabBounds);
    const double fit = std::min (1.0, static_cast<double> (content.getWidth()) / contentWidth);
    const auto scaled = [fit] (int natural) { return static_cast<int> (std::floor (natural * fit)); };
    const int nameTop = content.getBottom() - LabelledKnob::labelHeight;
    int x = content.getX();

    const auto place = [&] (LabelledKnob& k) {
        k.setBounds (x, nameTop - k.labelTop(), scaled (column), k.idealHeight());
        x += scaled (column);
    };
    const auto faceOf = [this] (staple::Knob& k) { return getLocalArea (&k, k.getLocalBounds()).toFloat(); };
    // Icons in a row centred over a knob, clear of its ring.
    const auto iconsOver = [&] (staple::Knob& k, std::initializer_list<juce::Component*> row) {
        const auto face = faceOf (k).getCentre();
        const int ringTop = juce::roundToInt (face.y) - k.getIdealSize() / 2;
        const int width = static_cast<int> (row.size()) * icon + static_cast<int> (row.size() - 1) * iconGap;
        int left = juce::roundToInt (face.x) - width / 2;
        for (auto* c : row)
        {
            c->setBounds (left, ringTop + 4 - icon, icon, icon);
            left += icon + iconGap;
        }
    };

    for (auto* k : { feedbackKnob, toneKnob, lowCutKnob, driveKnob })
        place (*k);
    std::vector<juce::Rectangle<int>> dividers;
    const auto divider = [&] {
        const int middle = x + scaled (layout::groupGap) / 2;
        dividers.push_back (juce::Rectangle<int> (middle, content.getY() + 6, 1, content.getHeight() - 12) - slabBounds.getPosition());
        x += scaled (layout::groupGap);
    };
    divider();

    // The Time wheel, its name on the name line, rising over the slab's top into the display; Tap and Sync round its
    // upper left, mirroring Feel at its upper right; in Dual the channel switch over it.
    wheel.setBounds (x + (scaled (wheelColumn) - wheelColumn) / 2, nameTop - wheel.labelTop(), wheelColumn, wheel.idealHeight());
    {
        const auto centre = getLocalPoint (&wheel, wheel.faceCentre());
        const float distance = static_cast<float> (wheel.knob().getIdealSize()) / 2.0f + static_cast<float> (icon) / 2.0f + 2.0f;
        const float angle = staple::tokens::knob::wheelSatelliteAngle;
        sync.setBounds (juce::Rectangle<int> (icon, icon).withCentre (centre.getPointOnCircumference (distance, -angle).roundToInt()));
        tap.setBounds (juce::Rectangle<int> (icon, icon).withCentre (centre.getPointOnCircumference (distance, -angle - 0.55f).roundToInt()));
        const int switchTop = std::min (sync.getY(), wheel.getY()) - iconGap - helperHeight;
        channels.setBounds (juce::Rectangle<int> (channels.idealWidth(), helperHeight).withCentre ({ juce::roundToInt (centre.x), switchTop + helperHeight / 2 }));
    }
    x += scaled (wheelColumn);
    divider();

    for (auto* k : { diffuseKnob, pitchKnob, widthKnob, mixKnob })
        place (*k);
    for (auto [r, k] : { std::pair { crossRing.get(), feedbackKnob }, std::pair { resonanceRing.get(), toneKnob },
                         std::pair { wowRing.get(), driveKnob }, std::pair { duckRing.get(), mixKnob } })
        r->setBounds (getLocalArea (&k->knob(), k->knob().getLocalBounds()));

    iconsOver (feedbackKnob->knob(), { &startSide });
    iconsOver (pitchKnob->knob(), { &pitchMirror, &pitchLoop });
    // X, power and » over Mix, clear of Duck's ring.
    {
        const auto face = faceOf (mixKnob->knob()).getCentre();
        const int ringTop = juce::roundToInt (face.y) - mixKnob->knob().getIdealSize() / 2;
        duckGateRow.setBounds (juce::Rectangle<int> (staple::SectionIcons::idealWidth(), staple::SectionIcons::height)
                                   .withCentre ({ juce::roundToInt (face.x), ringTop + 4 - staple::SectionIcons::height / 2 }));
    }
    slab.setDividers (std::move (dividers));

    // The card the processor holds open comes back with the editor; an open card follows the layout.
    if (! getLocalBounds().isEmpty())
    {
        if (! cardRestored)
        {
            cardRestored = true;
            if (processor.duckGateOpen())
                duckGateRow.setOpen (true);
        }
        else if (duckGate.isCard())
            duckGate.showAsCard (duckGateRow, cardArea(), &duckGateRow);
    }
}

} // namespace delay1
