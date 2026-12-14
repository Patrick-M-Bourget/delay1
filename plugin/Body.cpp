#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Layout.h"
#include "plugkit/ui/staple/Tokens.h"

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
      duckGate (parameterRanges::gateThresholdDb.low, parameterRanges::gateThresholdDb.high, "Duck", "Duck", "Gate Release", "Release"),
      keyChip (parameter (ids::keySourceId), p.session().editHistory(), {})
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&slab),
                                static_cast<juce::Component*> (&heroRow),
                                static_cast<juce::Component*> (&sync), static_cast<juce::Component*> (&tap),
                                static_cast<juce::Component*> (&freeze), static_cast<juce::Component*> (&timeChange) })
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
    lowCutKnob = &addKnob (ids::lowCutId, "Low Cut", "Thins the low end of the echoes.");
    feelKnob = &addKnob (ids::feelId, "Feel", "Pushes the echoes ahead of the beat or drags them behind.");
    spreadKnob = &addKnob (ids::spreadId, "Spread", "Moves the left and right echoes apart in time. Works when Stereo is Single.");
    widthKnob = &addKnob (ids::widthId, "Width", "How wide the echoes sit. 0% folds them to the middle.");
    spreadKnob->off = [this] { return processor.heldSettings().delayMode != DelayMode::single; };
    feelKnob->knob().setBipolar (true);

    sync.setClickingTogglesState (true);
    staple::setHelp (sync, "Locks Time to the beat, in Note Values at your DAW's tempo.", "Sync");
    syncAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::syncId), sync);
    freeze.setClickingTogglesState (true);
    freeze.setCompact (staple::Icon::freeze);
    staple::setHelp (freeze, "Holds the echoes playing now and lets them repeat until you let go.", "Freeze");
    // Freeze is no host parameter (PluginProcessor::setFreeze): the button sets it, and tick shows it turned off by a
    // load.
    freeze.setToggleState (processor.freezeOn(), juce::dontSendNotification);
    freeze.onClick = [this] { processor.setFreeze (freeze.getToggleState()); };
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
    staple::setHelp (tap, "Tap the beat: the time between your taps sets Time.", "Tap");
    tap.onClick = [this] { processor.tap (juce::Time::getMillisecondCounterHiRes() / 1000.0); };
    staple::setHelp (timeChange, "How Time moves when you turn it: it glides to the new time, or jumps there.", "Time Change");
    staple::setHelp (channels, "Which channel's Time the knob sets, in Dual.", "Time Channel");

    // Tab goes as the eye does: the view and Freeze on its top bar, the main row left to right (the HeroRow orders its
    // knobs, Mix's » and the open panel inside it), then the advanced row.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&freeze),
                                static_cast<juce::Component*> (&tap), static_cast<juce::Component*> (&sync),
                                static_cast<juce::Component*> (&channels), static_cast<juce::Component*> (&heroRow),
                                static_cast<juce::Component*> (&toneKnob->knob()), static_cast<juce::Component*> (&driveKnob->knob()),
                                static_cast<juce::Component*> (&wowKnob->knob()), static_cast<juce::Component*> (&lowCutKnob->knob()),
                                static_cast<juce::Component*> (&feelKnob->knob()), static_cast<juce::Component*> (&spreadKnob->knob()),
                                static_cast<juce::Component*> (&widthKnob->knob()), static_cast<juce::Component*> (&timeChange) })
        c->setExplicitFocusOrder (++order);

    picture.onViewPicked = [this] (int choice) { setView (choice == 1 ? PluginProcessor::View::field : PluginProcessor::View::trail); };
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
    timeAttachment = std::make_unique<juce::SliderParameterAttachment> (p, dial);
    timeAttachedTo = id;
}

bool Body::isExpanded() const { return processor.expandedView(); }

void Body::setExpanded (bool expanded)
{
    processor.setExpandedView (expanded);
    shownExpanded = expanded;
    for (auto* k : { lowCutKnob, feelKnob, spreadKnob, widthKnob })
        k->setVisible (expanded);
    timeChange.setVisible (expanded);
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
    if (picture.viewSwitch().chosen() != (processor.view() == PluginProcessor::View::field ? 1 : 0))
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

    // What does nothing now is greyed: Spread outside Single, and the Gate's fader and release while it is off.
    const bool single = settings.delayMode == DelayMode::single;
    if (spreadKnob->knob().isEnabled() != single)
        spreadKnob->knob().setEnabled (single);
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
            g.setColour (colour::curveMain);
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
    const int smallRow = toneKnob->idealHeight();
    // Every name sits under its control, on one line along the bottom; Tap and Sync, and the groups' captions, above.
    const int captionRow = std::max (layout::captionHeight, helperHeight);
    const int mainRow = captionRow + std::max (heroHeight, smallRow);
    const int advancedRow = expanded ? layout::captionHeight + smallRow + layout::advancedGap : 0;
    // The rows' groups at their natural widths. Tap reaches out left of the Time column, so the heroes' group starts
    // that much in.
    constexpr int heroColumn = staple::mainPanel::heroColumn;
    const int channelsHalf = channels.isVisible() ? std::min (heroColumn - 8, channels.idealWidth()) / 2 + 6 : 0;
    const int tapReach = std::max (0, std::max (helperOffset, channelsHalf) + helperWidth - heroColumn / 2);
    // The heroes' group follows the HeroRow's width, which grows as the Duck & Gate panel slides open beside Mix.
    const std::vector<int> mainGroups { tapReach + heroRow.idealWidth(), 3 * layout::controlColumn };
    const std::vector<int> advancedGroups { advancedColumn, 3 * advancedColumn + timeChangeWidth };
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
        freeze.setBounds (x, picture.getY() + views.getY() + (views.getHeight() - PillButton::compactHeight) / 2, freeze.idealWidth(),
                          PillButton::compactHeight);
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
        const auto place = [&] (juce::Rectangle<int>& group, LabelledKnob* k) {
            k->setBounds (group.removeFromLeft (w (advancedColumn)).withTop (y + layout::captionHeight).withHeight (smallRow));
        };
        caption (groups[0], "Tone");
        place (groups[0], lowCutKnob);
        caption (groups[1], "Motion");
        for (auto* k : { feelKnob, spreadKnob, widthKnob })
            place (groups[1], k);
        {
            // Time Change: the switch level with the knobs' faces, its name on the knobs' name line under it.
            const auto slot = groups[1].withTop (y + layout::captionHeight).withHeight (smallRow);
            const int face = slot.getY() + lowCutKnob->knob().getIdealSize() / 2;
            const int switchWidth = std::min (slot.getWidth() - 8, timeChange.idealWidth());
            timeChange.setBounds (juce::Rectangle<int> (switchWidth, SegmentedSwitch::height).withCentre ({ slot.getCentreX(), face }));
            words.push_back ({ "Time Change", slot.withTop (slot.getY() + lowCutKnob->labelTop()).withHeight (LabelledKnob::labelHeight),
                               Words::Kind::label });
        }
        // A hairline between the advanced row and the main row.
        dividers.push_back (toSlab ({ content.getX(), content.getY() - layout::advancedGap / 2, content.getWidth(), 1 }));
    }

    const auto row = content.withHeight (mainRow);
    const int y = row.getY();
    auto [groups, fit] = spread (mainGroups, y, mainRow);
    const auto w = [fit] (int natural) { return static_cast<int> (std::floor (natural * fit)); };

    // Time, Feedback and Mix in the HeroRow, their names on the row's name line.
    heroRow.setBounds (groups[0].withTrimmedLeft (w (tapReach)).withHeight (heroHeight).withY (y + mainRow - heroHeight));
    {
        // Tap and Sync on the caption line over Time, either side of its centre; in Dual the channel switch between
        // them, which moves them out to make room.
        const auto time = getLocalArea (&heroRow, timeHero.getBounds());
        const int top = y + (captionRow - helperHeight) / 2;
        const int channelsWidth = std::min (time.getWidth() - 8, channels.idealWidth());
        const int offset = channels.isVisible() ? std::max (helperOffset, channelsWidth / 2 + 6) : helperOffset;
        tap.setBounds (time.getCentreX() - offset - helperWidth, top, helperWidth, helperHeight);
        sync.setBounds (time.getCentreX() + offset, top, helperWidth, helperHeight);
        channels.setBounds (juce::Rectangle<int> (channelsWidth, helperHeight).withCentre ({ time.getCentreX(), top + helperHeight / 2 }));
    }
    const int knobTop = y + (mainRow - smallRow);
    caption (groups[1], "Color");
    for (auto* k : { toneKnob, driveKnob, wowKnob })
        k->setBounds (groups[1].removeFromLeft (w (layout::controlColumn)).withTop (knobTop).withHeight (smallRow));

    slab.setDividers (std::move (dividers));
}

} // namespace delay1
