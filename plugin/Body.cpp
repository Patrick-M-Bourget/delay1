#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Layout.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace delay1
{

namespace colour = staple::tokens::colour;
namespace ids = parameters;

namespace layout = staple::tokens::layout;

namespace
{
constexpr float smallKnob = 44.0f;

const char* timeHint = "Echo spacing";
const char* keyNote = "Duck and Gate listen to the Key you pick at the bottom: your input, or a sidechain from your DAW.";
} // namespace

Body::Body (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      picture (p),
      key (parameter (ids::gateThresholdId), [&p] { return p.heldSettings().gateOn; },
           [&p] { return p.heldSettings().keySource == KeySource::sidechain; }),
      output (p),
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
                                static_cast<juce::Component*> (&timeHero),
                                static_cast<juce::Component*> (&feedbackHero), static_cast<juce::Component*> (&mixHero),
                                static_cast<juce::Component*> (&sync), static_cast<juce::Component*> (&tap),
                                static_cast<juce::Component*> (&freeze), static_cast<juce::Component*> (&gateOn),
                                static_cast<juce::Component*> (&timeChange) })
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
    freeze.setCompact (staple::Icon::freeze);
    freeze.setTooltip ("Freeze: hold what plays");
    // Freeze is no host parameter (PluginProcessor::setFreeze): the button sets it, and tick shows it turned off by a
    // load.
    freeze.setToggleState (processor.freezeOn(), juce::dontSendNotification);
    freeze.onClick = [this] { processor.setFreeze (freeze.getToggleState()); };
    gateOn.setClickingTogglesState (true);
    gateOn.setTitle ("Gate");
    gateOn.setTooltip ("Gate on or off");
    gateOn.setLitColour (palette::duckRed);
    gateAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::gateId), gateOn);
    tap.setTooltip ("Tap the beat: the time between taps sets Time");
    tap.onClick = [this] { processor.tap (juce::Time::getMillisecondCounterHiRes() / 1000.0); };
    for (int i = 0; i < static_cast<int> (timeChanges.size()); ++i)
        timeChange.segment (i).setTooltip ("Time Change: " + timeChange.segment (i).getTitle());

    // Tab goes as the eye does: the view and Freeze on its top bar, the main row left to right, then the advanced row.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&freeze),
                                static_cast<juce::Component*> (&tap), static_cast<juce::Component*> (&sync),
                                static_cast<juce::Component*> (&timeHero.knob()), static_cast<juce::Component*> (&channels),
                                static_cast<juce::Component*> (&feedbackHero.knob()), static_cast<juce::Component*> (&mixHero.knob()),
                                static_cast<juce::Component*> (&toneKnob->knob()), static_cast<juce::Component*> (&driveKnob->knob()),
                                static_cast<juce::Component*> (&wowKnob->knob()), static_cast<juce::Component*> (&duckKnob->knob()),
                                static_cast<juce::Component*> (&gateOn), static_cast<juce::Component*> (&gateKnob->knob()),
                                static_cast<juce::Component*> (&lowCutKnob->knob()),
                                static_cast<juce::Component*> (&feelKnob->knob()), static_cast<juce::Component*> (&spreadKnob->knob()),
                                static_cast<juce::Component*> (&widthKnob->knob()), static_cast<juce::Component*> (&timeChange),
                                static_cast<juce::Component*> (&releaseKnob->knob()) })
        c->setExplicitFocusOrder (++order);

    picture.onViewPicked = [this] (int choice) { setView (choice == 1 ? PluginProcessor::View::field : PluginProcessor::View::trail); };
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
    shownExpanded = expanded;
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
    picture.setView (v);
}

void Body::tick (double seconds)
{
    // A restored session can change the view and open or close the advanced row.
    if (shownExpanded != processor.expandedView())
        setExpanded (processor.expandedView());
    if (picture.viewSwitch().chosen() != (processor.view() == PluginProcessor::View::field ? 1 : 0))
        setView (processor.view());

    const auto levels = processor.readLevels();
    picture.update (levels, seconds);
    key.update (levels.keyDb, seconds);

    const auto settings = processor.heldSettings();
    if (freeze.getToggleState() != settings.freeze)
        freeze.setToggleState (settings.freeze, juce::dontSendNotification);
    attachTime (settings);
    const bool dual = settings.delayMode == DelayMode::dual;
    if (channels.isVisible() != dual)
        channels.setVisible (dual);

    // The main row's readings: the Time knob's channel, as its Note Value or in ms, marked where a long note is held at
    // the longest the line holds.
    const int channel = dual ? timeChannel : 0;
    const auto bpm = processor.tempo();
    const auto note = channel == 1 ? settings.noteRight : settings.noteLeft;
    timeHero.setValueText (settings.sync ? plugkit::ui::valueText::noteValue (note)
                                         : plugkit::ui::valueText::time (channel == 1 ? settings.timeRightMs : settings.timeLeftMs));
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
}

void Body::paintOverChildren (juce::Graphics& g)
{
    for (const auto& w : words)
    {
        if (w.kind == Words::Kind::caption)
        {
            g.setFont (staple::captionFont());
            g.setColour (colour::curveMain);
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
    constexpr int padTop = ControlSlab::paddingTop, padSide = ControlSlab::paddingSide, padBottom = ControlSlab::paddingBottom;
    auto area = getLocalBounds();
    const bool expanded = isExpanded();
    const int heroRow = timeHero.idealHeight();
    const int smallRow = toneKnob->idealHeight();
    const int mainRow = std::max (heroRow, layout::captionHeight + smallRow);
    const int advancedRow = expanded ? layout::captionHeight + smallRow + layout::advancedGap : 0;
    const int slabHeight = padTop + advancedRow + mainRow + padBottom;
    const auto slabBounds = area.removeFromBottom (slabHeight);
    slab.setBounds (slabBounds);
    area.removeFromBottom (layout::gap);

    // The visualizer, and the Key and Output meters at its right.
    auto meters = area.removeFromRight (2 * layout::meterWidth + layout::gap);
    area.removeFromRight (layout::gap);
    const auto placeMeter = [&meters] (juce::Component& meter, juce::Component& label) {
        auto strip = meters.removeFromLeft (layout::meterWidth);
        label.setBounds (strip.removeFromBottom (plugkit::ui::MeterLabel::lineHeight));
        meter.setBounds (strip);
    };
    placeMeter (key, keyLabel);
    meters.removeFromLeft (layout::gap);
    placeMeter (output, outputLabel);
    picture.setBounds (area);

    // Freeze, compact, on the visualizer's top bar: after the View Switch and the State Light, the light's gap after
    // the longer of its two words (its dot and word start 15 px apart, staple::paintStateLight), so Freeze stays put
    // as the word changes from Echoing to Frozen. reverb1 places its Freeze the same way.
    {
        using plugkit::ui::TimeEffectView;
        constexpr int stateLightWordInset = 15;
        const auto& views = picture.viewSwitch();
        const int words = std::max (staple::textWidth (staple::capsLabelFont(), "ECHOING"), staple::textWidth (staple::capsLabelFont(), "FROZEN"));
        const int x = picture.getX() + views.getRight() + TimeEffectView::lightGap
                      + std::min (stateLightWordInset + words, TimeEffectView::lightWidth) + TimeEffectView::lightGap;
        freeze.setBounds (x, picture.getY() + views.getY() + (views.getHeight() - PillButton::compactHeight) / 2, freeze.idealWidth(),
                          PillButton::compactHeight);
    }

    auto content = slabBounds.withTrimmedTop (padTop).withTrimmedBottom (padBottom).reduced (padSide, 0);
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
        auto [groups, fit] = spread ({ advancedColumn, 3 * advancedColumn + timeChangeWidth, advancedColumn, noteWidth }, y, row.getHeight());
        const auto w = [fit] (int natural) { return static_cast<int> (std::floor (natural * fit)); };
        const auto place = [&] (juce::Rectangle<int>& group, LabelledKnob* k) {
            k->setBounds (group.removeFromLeft (w (advancedColumn)).withTop (y + layout::captionHeight).withHeight (smallRow));
        };
        caption (groups[0], "Tone");
        place (groups[0], lowCutKnob);
        caption (groups[1], "Motion");
        for (auto* k : { feelKnob, spreadKnob, widthKnob })
            place (groups[1], k);
        {
            // Time Change: its name over it, the switch level with the knobs' faces, and its hint under it.
            const auto slot = groups[1].withTop (y + layout::captionHeight).withHeight (smallRow);
            const int face = slot.getY() + LabelledKnob::labelHeight + LabelledKnob::gap + lowCutKnob->knob().getIdealSize() / 2;
            const int switchWidth = std::min (slot.getWidth() - 8, timeChange.idealWidth());
            timeChange.setBounds (juce::Rectangle<int> (switchWidth, SegmentedSwitch::height).withCentre ({ slot.getCentreX(), face }));
            words.push_back ({ "Time Change", slot.withHeight (LabelledKnob::labelHeight), Words::Kind::label });
            words.push_back ({ "How Time moves when you turn it", slot.withTop (slot.getBottom() - LabelledKnob::hintHeight - LabelledKnob::valueHeight)
                                                                       .withHeight (LabelledKnob::valueHeight + LabelledKnob::hintHeight), Words::Kind::hint });
        }
        caption (groups[2], "Gate");
        place (groups[2], releaseKnob);
        words.push_back ({ keyNote, groups[3].withTrimmedTop (layout::captionHeight).withHeight (smallRow), Words::Kind::hint });
        // A hairline between the advanced row and the main row.
        dividers.push_back (toSlab ({ content.getX(), content.getY() - layout::advancedGap / 2, content.getWidth(), 1 }));
    }

    const auto row = content.withHeight (mainRow);
    const int y = row.getY();
    // Tap reaches out left of the Time column, so the heroes' group starts that much in.
    const int tapReach = std::max (0, helperOffset + helperWidth - heroWidth / 2);
    auto [groups, fit] = spread ({ tapReach + 3 * heroWidth, 3 * layout::controlColumn, 2 * gateColumn }, y, mainRow);
    const auto w = [fit] (int natural) { return static_cast<int> (std::floor (natural * fit)); };

    // Time, Feedback and Mix, their knobs level with each other.
    auto heroes = groups[0].withTrimmedLeft (w (tapReach));
    for (auto* hero : { &timeHero, &feedbackHero, &mixHero })
        hero->setBounds (heroes.removeFromLeft (w (heroWidth)).withHeight (heroRow).withY (y + (mainRow - heroRow) / 2));
    {
        // Tap and Sync on Time's caption line, either side of its name; Dual's channel switch under its value.
        const auto title = timeHero.getBounds();
        const int top = title.getY() + (HeroControl::titleHeight - helperHeight) / 2;
        tap.setBounds (title.getCentreX() - helperOffset - helperWidth, top, helperWidth, helperHeight);
        sync.setBounds (title.getCentreX() + helperOffset, top, helperWidth, helperHeight);
        channels.setBounds (juce::Rectangle<int> (std::min (title.getWidth() - 8, channels.idealWidth()), helperHeight)
                                .withCentre ({ title.getCentreX(), title.getY() + timeHero.valueTop() + HeroControl::valueHeight + 12 }));
    }
    const int knobTop = y + (mainRow - smallRow);
    caption (groups[1], "Color");
    for (auto* k : { toneKnob, driveKnob, wowKnob })
        k->setBounds (groups[1].removeFromLeft (w (layout::controlColumn)).withTop (knobTop).withHeight (smallRow));
    caption (groups[2], "Duck & Gate");
    for (auto* k : { duckKnob, gateKnob })
        k->setBounds (groups[2].removeFromLeft (w (gateColumn)).withTop (knobTop).withHeight (smallRow));
    // The Gate's on switch beside its name.
    gateOn.setBounds (juce::Rectangle<int> (helperHeight, helperHeight)
                          .withCentre ({ gateKnob->getBounds().getCentreX() + helperOffset, knobTop + LabelledKnob::labelHeight / 2 }));

    slab.setDividers (std::move (dividers));
}

} // namespace delay1
