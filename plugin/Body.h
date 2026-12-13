#pragma once

// delay1's editor body, laid out as every plugin's is (plugkit's design-system README, "The window, in every plugin"):
// the visualizer (Visualizer.h) fills the top, with plugkit's Key meter and Output Meter at its right, and the controls
// sit on one bell slab floating centred on the bottom (eq1's floating shape), the visualizer running on behind its bell.
//
// The main row, in three groups centred on the slab with the spare width shared equally between and around them
// (staple::spreadEvenly), each group's knobs kept close: Time, Feedback and Mix as large knobs; Color, with Tone (the
// High Cut), Drive and Wow; and Duck & Gate, with Duck and the Gate's knob, Gate Threshold, with its on switch on the
// caption line. eq1's one label system (Pat, 2026-12-13): each control's name under it, its value in its Knob Readout
// while the pointer is over it or it is dragged, and what it does in plugkit's help strip under the footer
// (staple::setHelp). Time's helpers sit on the caption line over it: Tap at its left, Sync at its right. The Time knob
// sets the Note Value while Sync is on, else the time in ms; in Dual a Left and Right switch between Tap and Sync picks
// which channel's it sets, Left's by default (the switch is editor state, not saved). Freeze is a compact pill on the
// visualizer's top bar, right after its Trail and Field switch; there is no State Light.
//
// The footer's Advanced toggle (PluginEditor.h) opens the advanced row above the main row: Low Cut; Feel, Spread
// (greyed outside Single), Width and Time Change; and the Gate's release. What Duck and the Gate listen to is in
// their help, and in the footer's Key selector's. Whether it is open, and which view the visualizer shows, the processor holds and saves with
// the session, in no Preset or A/B side and no undo step.

#include "Controls.h"
#include "PluginProcessor.h"
#include "Visualizer.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/KeyMeter.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/Knob.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace delay1
{

class Body final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    explicit Body (PluginProcessor& processor);
    ~Body() override;

    void resized() override;
    void paintOverChildren (juce::Graphics& g) override;

    // Whether the advanced row shows, and which view the visualizer shows: the processor's (PluginProcessor.h).
    bool isExpanded() const;
    void setExpanded (bool expanded);
    // After the advanced row opens or closes, by setExpanded or a restored session: the footer's Advanced shows it.
    std::function<void (bool expanded)> onExpandedChange;
    PluginProcessor::View view() const;
    void setView (PluginProcessor::View view);

    Visualizer& visualizer() { return picture; }
    plugkit::ui::KeyMeter& keyMeter() { return key; }
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    ControlSlab& controlSlab() { return slab; }
    SegmentedSwitch& viewSwitch() { return picture.viewSwitch(); }
    SegmentedSwitch& channelSwitch() { return channels; }
    SegmentedSwitch& timeChangeSwitch() { return timeChange; }
    HeroControl& timeControl() { return timeHero; }
    HeroControl& feedbackControl() { return feedbackHero; }
    HeroControl& mixControl() { return mixHero; }
    // The small knob on the host parameter with this ID (Tone, Drive, Wow, Duck, Gate Threshold, Low Cut, Feel, Spread,
    // Width, Gate Release).
    LabelledKnob& labelledKnob (const juce::String& parameterId);
    // The ID of the host parameter the Time knob sets now: Note Value Left or Right while Sync is on, else Time Left or
    // Right.
    juce::String timeParameterId() const { return timeAttachedTo; }
    PillButton& syncButton() { return sync; }
    PillButton& tapButton() { return tap; }
    PillButton& freezeButton() { return freeze; }
    staple::IconButton& gateButton() { return gateOn; }

    // delay1's own columns, beside Staple's layout tokens (tokens::layout's controlColumn, groupGap, advancedGap and
    // captionHeight): a hero control's, a Duck & Gate knob's (room for the Gate's on switch over it at its right), an
    // advanced knob's and Time Change's; the size of Tap and Sync on the caption line over Time and how far each sits
    // from its centre; and the size of the Gate's on switch, an icon button in a panel (plugkit's Buttons README), as
    // gate1's.
    static constexpr int heroWidth = 144, gateColumn = 104, advancedColumn = 100, timeChangeWidth = 210;
    static constexpr int helperWidth = 52, helperHeight = 22, helperOffset = 32, gateButtonSize = 24;

private:
    // Follows the processor: the level feed into the visualizer and the Key meter, the Time knob's parameter, the
    // readings and what is greyed, and the view and the advanced row a restored session sets.
    void tick (double seconds) override;
    bool isActive() const override { return picture.isMoving() || key.isMoving(); }
    LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& hint);
    juce::RangedAudioParameter& parameter (const juce::String& id);
    // Attaches the Time knob to the parameter it sets now, if that changed.
    void attachTime (const Settings& settings);

    PluginProcessor& processor;
    Visualizer picture;
    plugkit::ui::KeyMeter key;
    plugkit::ui::MeterLabel keyLabel { "Key" };
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    ControlSlab slab { ControlSlab::Shape::bell };

    HeroControl timeHero, feedbackHero, mixHero;
    std::unique_ptr<juce::SliderParameterAttachment> timeAttachment;
    juce::String timeAttachedTo;
    juce::SliderParameterAttachment feedbackAttachment, mixAttachment;
    PillButton sync { "Sync" };
    SegmentedSwitch channels;
    int timeChannel = 0;
    PillButton tap { "Tap" };
    PillButton freeze { "Freeze", staple::tokens::colour::freeze };
    staple::IconButton gateOn { "Gate", staple::Icon::power };
    std::unique_ptr<juce::ButtonParameterAttachment> syncAttachment, gateAttachment;
    SegmentedSwitch timeChange;
    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    LabelledKnob *toneKnob = nullptr, *driveKnob = nullptr, *wowKnob = nullptr, *duckKnob = nullptr, *gateKnob = nullptr;
    LabelledKnob *lowCutKnob = nullptr, *feelKnob = nullptr, *spreadKnob = nullptr, *widthKnob = nullptr, *releaseKnob = nullptr;

    // The words the body draws over the slab, each in its area: a group caption (Staple's caption font in curveMain),
    // or a control's name (as a knob's, paintKnobName).
    struct Words
    {
        enum class Kind
        {
            caption,
            label
        };
        juce::String text;
        juce::Rectangle<int> area;
        Kind kind;
    };
    std::vector<Words> words;
    Settings shown;
    bool shownExpanded = false;
};

} // namespace delay1
