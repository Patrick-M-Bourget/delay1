#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <cmath>

namespace delay1
{

namespace colour = staple::tokens::colour;
namespace size = staple::tokens::size;
namespace ids = parameters;

namespace
{
constexpr float smallKnob = 44.0f;
juce::Font captionFont() { return staple::font (size::fs2, staple::Weight::bold).withExtraKerningFactor (size::capsTracking); }

const char* timeHint = "Echo spacing";
const char* keyNote = "Duck and Gate listen to the Key you pick at the bottom: your input, or a sidechain from your DAW.";
} // namespace

Body::Body (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      picture (p),
      key (p, parameter (ids::gateThresholdId)),
      output (p),
      views ("View", { "Trail", "Field" }, [this] (int choice) { setView (choice == 1 ? PluginProcessor::View::field : PluginProcessor::View::trail); }),
      timeHero ("Time", timeHint, staple::tokens::knob::gain),
      feedbackHero ("Feedback", "How many repeats", staple::tokens::knob::gain),
      mixHero ("Mix", "How loud the echoes are", staple::tokens::knob::gain),
      feedbackAttachment (parameter (ids::feedbackId), feedbackHero.knob()),
      mixAttachment (parameter (ids::mixId), mixHero.knob()),
      channels ("Time Channel", { "Left", "Right" }, [this] (int choice) {
          timeChannel = choice;
          attachTime (processor.heldSettings());
      }),
      timeChange (parameter (ids::timeChangeId))
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&key),
                                static_cast<juce::Component*> (&keyLabel), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&slab),
                                static_cast<juce::Component*> (&views), static_cast<juce::Component*> (&timeHero),
                                static_cast<juce::Component*> (&feedbackHero), static_cast<juce::Component*> (&mixHero),
                                static_cast<juce::Component*> (&sync), static_cast<juce::Component*> (&tap),
                                static_cast<juce::Component*> (&freeze), static_cast<juce::Component*> (&expand),
                                static_cast<juce::Component*> (&gateOn), static_cast<juce::Component*> (&timeChange) })
        addAndMakeVisible (*c);
    addChildComponent (channels);

    // The heroes' knobs carry their parameters' names, as the small knobs do, so a screen reader and a test find them
    // by it; the Time knob's follows the parameter it sets (attachTime).
    for (auto [hero, id] : { std::pair { &feedbackHero, ids::feedbackId }, std::pair { &mixHero, ids::mixId } })
    {
        const auto name = parameter (id).getName (64);
        hero->knob().setName (name);
        hero->knob().setTitle (name);
        hero->knob().setTooltip (hero->hintText());
    }

    toneKnob = &addKnob (ids::toneId, "Tone", "Dark to bright");
    driveKnob = &addKnob (ids::driveId, "Drive", "Grit");
    wowKnob = &addKnob (ids::wowId, "Wow", "Wobble");
    duckKnob = &addKnob (ids::duckId, "Duck", "Dip while you play");
    gateKnob = &addKnob (ids::gateThresholdId, "Gate", "Stop with the key");
    lowCutKnob = &addKnob (ids::lowCutId, "Low Cut", "Thin the echoes");
    feelKnob = &addKnob (ids::feelId, "Feel", "Push or drag");
    spreadKnob = &addKnob (ids::spreadId, "Spread", "L and R apart");
    widthKnob = &addKnob (ids::widthId, "Width", "Stereo size");
    releaseKnob = &addKnob (ids::gateReleaseId, "Release", "How fast it closes");
    duckKnob->setAccent (palette::duckRed);
    gateKnob->setAccent (palette::duckRed);
    releaseKnob->setAccent (palette::duckRed);
    gateKnob->off = [this] { return ! processor.heldSettings().gateOn; };
    spreadKnob->off = [this] { return processor.heldSettings().delayMode != DelayMode::single; };
    feelKnob->knob().setBipolar (true);

    sync.setClickingTogglesState (true);
    sync.setTooltip ("Sync: Time in Note Values at the host's tempo");
    syncAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::syncId), sync);
    freeze.setClickingTogglesState (true);
    freeze.setTooltip ("Freeze: hold what plays");
    freezeAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::freezeId), freeze);
    gateOn.setClickingTogglesState (true);
    gateOn.setTitle ("Gate");
    gateOn.setTooltip ("Gate on or off");
    gateOn.setLitColour (palette::duckRed);
    gateAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::gateId), gateOn);
    tap.setTooltip ("Tap the beat: the time between taps sets Time");
    tap.onClick = [this] { processor.tap (juce::Time::getMillisecondCounterHiRes() / 1000.0); };
    expand.setClickingTogglesState (true);
    expand.onClick = [this] { setExpanded (expand.getToggleState()); };
    for (int i = 0; i < static_cast<int> (timeChanges.size()); ++i)
        timeChange.segment (i).setTooltip ("Time Change: " + timeChange.segment (i).getTitle());

    // Tab goes as the eye does: the view, the main row left to right, Show advanced, then the advanced row.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&views), static_cast<juce::Component*> (&sync),
                                static_cast<juce::Component*> (&timeHero.knob()), static_cast<juce::Component*> (&channels),
                                static_cast<juce::Component*> (&feedbackHero.knob()), static_cast<juce::Component*> (&mixHero.knob()),
                                static_cast<juce::Component*> (&toneKnob->knob()), static_cast<juce::Component*> (&driveKnob->knob()),
                                static_cast<juce::Component*> (&wowKnob->knob()), static_cast<juce::Component*> (&duckKnob->knob()),
                                static_cast<juce::Component*> (&gateOn), static_cast<juce::Component*> (&gateKnob->knob()),
                                static_cast<juce::Component*> (&tap), static_cast<juce::Component*> (&freeze),
                                static_cast<juce::Component*> (&expand), static_cast<juce::Component*> (&lowCutKnob->knob()),
                                static_cast<juce::Component*> (&feelKnob->knob()), static_cast<juce::Component*> (&spreadKnob->knob()),
                                static_cast<juce::Component*> (&widthKnob->knob()), static_cast<juce::Component*> (&timeChange),
                                static_cast<juce::Component*> (&releaseKnob->knob()) })
        c->setExplicitFocusOrder (++order);

    attachTime (processor.heldSettings());
    setView (processor.view());
    setExpanded (processor.expandedView());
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
    dial.setName (p.getName (64));
    dial.setTitle (p.getName (64));
    dial.setTooltip (p.getName (64));
    timeAttachment = std::make_unique<juce::SliderParameterAttachment> (p, dial);
    timeAttachedTo = id;
}

bool Body::isExpanded() const { return processor.expandedView(); }

void Body::setExpanded (bool expanded)
{
    processor.setExpandedView (expanded);
    expand.setToggleState (expanded, juce::dontSendNotification);
    expand.setButtonText (expanded ? "Hide advanced" : "Show advanced");
    expand.setTooltip (expanded ? "Hide the fine-tuning controls" : "Show every control: Low Cut, Feel, Spread, Width, Time Change and the Gate's release");
    for (auto* k : { lowCutKnob, feelKnob, spreadKnob, widthKnob, releaseKnob })
        k->setVisible (expanded);
    timeChange.setVisible (expanded);
    resized();
    repaint();
}

PluginProcessor::View Body::view() const { return processor.view(); }

void Body::setView (PluginProcessor::View v)
{
    processor.setView (v);
    views.setChosen (v == PluginProcessor::View::field ? 1 : 0);
    picture.repaint();
}

void Body::tick (double seconds)
{
    // A restored session can change the view and open or close the advanced row.
    if (expand.getToggleState() != processor.expandedView())
        setExpanded (processor.expandedView());
    if (views.chosen() != (processor.view() == PluginProcessor::View::field ? 1 : 0))
        setView (processor.view());

    const auto levels = processor.readLevels();
    picture.update (levels, seconds);
    key.update (levels.keyDb, seconds);

    const auto settings = processor.heldSettings();
    attachTime (settings);
    const bool dual = settings.delayMode == DelayMode::dual;
    if (channels.isVisible() != dual)
        channels.setVisible (dual);

    // The main row's readings: the Time knob's channel, as its Note Value or in ms, marked where a long note is held at
    // the longest the line holds.
    const int channel = dual ? timeChannel : 0;
    const auto bpm = processor.tempo();
    const auto note = channel == 1 ? settings.noteRight : settings.noteLeft;
    timeHero.setValueText (settings.sync ? parameters::noteValueText (note)
                                         : msText (channel == 1 ? settings.timeRightMs : settings.timeLeftMs));
    const bool held = settings.sync && plugkit::noteSeconds (note, bpm) > longestDelaySeconds;
    timeHero.setHint (dual ? juce::String() : held ? juce::String ("Held at 8 s, the longest") : juce::String (timeHint));
    feedbackHero.setValueText (readoutText (ids::feedbackId, settings.feedback * parameters::percent));
    mixHero.setValueText (readoutText (ids::mixId, settings.mix * parameters::percent));

    // What does nothing now is greyed: Spread outside Single, the Gate's knob and release while it is off.
    const bool single = settings.delayMode == DelayMode::single;
    if (spreadKnob->knob().isEnabled() != single)
        spreadKnob->knob().setEnabled (single);
    spreadKnob->setHint (single ? "L and R apart" : "Single only");
    for (auto* k : { gateKnob, releaseKnob })
        k->setAccent (settings.gateOn ? palette::duckRed : colour::text3.withMultipliedAlpha (0.6f));
    if (! (settings == shown))
    {
        for (auto& k : knobs)
            k->repaint();
        shown = settings;
    }

    const juce::String now = settings.freeze ? "Frozen" : "Echoing";
    if (now != state)
    {
        state = now;
        repaint (stateArea().toNearestInt().expanded (4));
    }
}

juce::Rectangle<float> Body::stateArea() const
{
    // Right of the view switch, in the visualizer's top-left corner.
    return { static_cast<float> (views.getRight()) + 16.0f, static_cast<float> (views.getY()), 120.0f, static_cast<float> (SegmentedSwitch::height) };
}

void Body::paintOverChildren (juce::Graphics& g)
{
    // The state light: amber while it echoes, ice while Freeze holds.
    const auto area = stateArea();
    const bool frozen = state == "Frozen";
    g.setColour (frozen ? palette::ice : palette::amber);
    g.fillEllipse (juce::Rectangle<float> (area.getX(), area.getCentreY() - 3.5f, 7.0f, 7.0f));
    g.setColour (colour::text2);
    g.setFont (staple::capsLabelFont());
    g.drawText (state.toUpperCase(), area.withTrimmedLeft (15.0f), juce::Justification::centredLeft, false);

    for (const auto& w : words)
    {
        if (w.kind == Words::Kind::caption)
        {
            g.setFont (captionFont());
            g.setColour (palette::amber.withAlpha (0.85f));
            g.drawText (w.text.toUpperCase(), w.area, juce::Justification::centredLeft, false);
        }
        else if (w.kind == Words::Kind::label)
        {
            g.setFont (staple::readoutLabelFont());
            g.setColour (staple::tokens::readout::label);
            g.drawText (w.text, w.area, juce::Justification::centred, false);
        }
        else
        {
            g.setFont (staple::readoutLabelFont());
            g.setColour (staple::tokens::readout::hint);
            g.drawFittedText (w.text, w.area, juce::Justification::centred, 3, 1.0f);
        }
    }
}

void Body::resized()
{
    auto area = getLocalBounds();
    const bool expanded = isExpanded();
    const int heroRow = timeHero.idealHeight();
    const int smallRow = toneKnob->idealHeight();
    const int mainRow = std::max (heroRow, captionHeight + smallRow);
    const int advancedRow = expanded ? captionHeight + smallRow + advancedGap : 0;
    const int slabHeight = slabPaddingTop + advancedRow + mainRow + slabPaddingBottom;
    const auto slabBounds = area.removeFromBottom (slabHeight);
    slab.setBounds (slabBounds);
    area.removeFromBottom (gap);

    // The visualizer, and the Key and Output meters at its right.
    auto meters = area.removeFromRight (keyMeterWidth + gap + outputMeterWidth);
    area.removeFromRight (gap);
    const auto placeMeter = [&meters] (juce::Component& meter, juce::Component& label, int width) {
        auto strip = meters.removeFromLeft (width);
        label.setBounds (strip.removeFromBottom (plugkit::ui::MeterLabel::lineHeight));
        meter.setBounds (strip);
    };
    placeMeter (key, keyLabel, keyMeterWidth);
    meters.removeFromLeft (gap);
    placeMeter (output, outputLabel, outputMeterWidth);
    picture.setBounds (area);
    views.setBounds (area.getX() + 12, area.getY() + 10, views.idealWidth(), SegmentedSwitch::height);

    auto content = slabBounds.withTrimmedTop (slabPaddingTop).withTrimmedBottom (slabPaddingBottom).reduced (slabPaddingSide, 0);
    std::vector<juce::Rectangle<int>> dividers;
    const auto toSlab = [&slabBounds] (juce::Rectangle<int> r) { return r - slabBounds.getPosition(); };
    words.clear();

    // The widths shrink together where the window is narrower than they need (never the knobs).
    const int naturalMain = 3 * heroWidth + 3 * column + 2 * gateColumn + sideColumn + 3 * groupGap;
    const int naturalAdvanced = 5 * advancedColumn + timeChangeWidth + noteWidth + 3 * groupGap;
    const double fit = std::min (1.0, static_cast<double> (content.getWidth()) / std::max (naturalMain, expanded ? naturalAdvanced : 0));
    const auto w = [fit] (int natural) { return static_cast<int> (std::floor (natural * fit)); };

    if (expanded)
    {
        auto row = content.removeFromTop (advancedRow).withTrimmedBottom (advancedGap);
        const int y = row.getY();
        const auto caption = [&] (const juce::String& name) { words.push_back ({ name, { row.getX(), y, 160, captionHeight }, Words::Kind::caption }); };
        const auto place = [&] (LabelledKnob* k) { k->setBounds (row.removeFromLeft (w (advancedColumn)).withTop (y + captionHeight).withHeight (smallRow)); };
        const auto divide = [&] {
            dividers.push_back (toSlab ({ row.getX() + w (groupGap) / 2, y + 4, 1, row.getHeight() - 8 }));
            row.removeFromLeft (w (groupGap));
        };
        caption ("Tone");
        place (lowCutKnob);
        divide();
        caption ("Motion");
        place (feelKnob);
        place (spreadKnob);
        place (widthKnob);
        {
            // Time Change: its name over it, the switch level with the knobs' faces, and its hint under it.
            const auto slot = row.removeFromLeft (w (timeChangeWidth)).withTop (y + captionHeight).withHeight (smallRow);
            const int face = slot.getY() + LabelledKnob::labelHeight + LabelledKnob::gap + lowCutKnob->knob().getIdealSize() / 2;
            const int switchWidth = std::min (slot.getWidth() - 8, timeChange.idealWidth());
            timeChange.setBounds (juce::Rectangle<int> (switchWidth, SegmentedSwitch::height).withCentre ({ slot.getCentreX(), face }));
            words.push_back ({ "Time Change", slot.withHeight (LabelledKnob::labelHeight), Words::Kind::label });
            words.push_back ({ "How Time moves when you turn it", slot.withTop (slot.getBottom() - LabelledKnob::hintHeight - LabelledKnob::valueHeight)
                                                                       .withHeight (LabelledKnob::valueHeight + LabelledKnob::hintHeight), Words::Kind::hint });
        }
        divide();
        caption ("Gate");
        place (releaseKnob);
        divide();
        words.push_back ({ keyNote, row.withTrimmedTop (captionHeight).withHeight (smallRow).reduced (8, 0), Words::Kind::hint });
        // A hairline between the advanced row and the main row.
        dividers.push_back (toSlab ({ content.getX(), content.getY() - advancedGap / 2, content.getWidth(), 1 }));
    }

    auto row = content.withHeight (mainRow);
    const int y = row.getY();
    // Time, Feedback and Mix, their knobs level with each other.
    for (auto* hero : { &timeHero, &feedbackHero, &mixHero })
        hero->setBounds (row.removeFromLeft (w (heroWidth)).withHeight (heroRow).withY (y + (mainRow - heroRow) / 2));
    {
        const auto title = timeHero.getBounds();
        sync.setBounds (title.getCentreX() + 32, title.getY() - 2, 52, 22);
        channels.setBounds (juce::Rectangle<int> (std::min (title.getWidth() - 8, channels.idealWidth()), 22)
                                .withCentre ({ title.getCentreX(), title.getY() + timeHero.valueTop() + HeroControl::valueHeight + 12 }));
    }
    const auto divide = [&] {
        dividers.push_back (toSlab ({ row.getX() + w (groupGap) / 2, y + 6, 1, mainRow - 12 }));
        row.removeFromLeft (w (groupGap));
    };
    const auto caption = [&] (const juce::String& name) { words.push_back ({ name, { row.getX() + 6, y, 200, captionHeight }, Words::Kind::caption }); };
    const int knobTop = y + (mainRow - smallRow);
    divide();
    caption ("Color");
    for (auto* k : { toneKnob, driveKnob, wowKnob })
        k->setBounds (row.removeFromLeft (w (column)).withTop (knobTop).withHeight (smallRow));
    divide();
    caption ("Duck & Gate");
    for (auto* k : { duckKnob, gateKnob })
        k->setBounds (row.removeFromLeft (w (gateColumn)).withTop (knobTop).withHeight (smallRow));
    // The Gate's on switch beside its name.
    gateOn.setBounds (juce::Rectangle<int> (22, 22).withCentre ({ gateKnob->getBounds().getCentreX() + 32, knobTop + LabelledKnob::labelHeight / 2 }));
    divide();

    // Tap and Freeze side by side, each with its hint, and Show advanced under them.
    auto side = row.removeFromLeft (std::min (row.getWidth(), w (sideColumn)));
    const int half = (side.getWidth() - 8) / 2;
    const int buttonsTop = knobTop + 4;
    tap.setBounds (side.getX(), buttonsTop, half, PillButton::height);
    freeze.setBounds (side.getRight() - half, buttonsTop, half, PillButton::height);
    words.push_back ({ "Tap the beat", tap.getBounds().translated (0, PillButton::height + 2).withHeight (16), Words::Kind::hint });
    words.push_back ({ "Hold what plays", freeze.getBounds().translated (0, PillButton::height + 2).withHeight (16), Words::Kind::hint });
    expand.setBounds (side.getX(), knobTop + smallRow - PillButton::height - 6, side.getWidth(), PillButton::height);

    slab.setDividers (std::move (dividers));
}

} // namespace delay1
