#pragma once

// delay1's editor body, laid out as every plugin's is (plugkit's design-system README, "The window, in every plugin"):
// the visualizer (Visualizer.h) fills the top, with plugkit's Key meter and Output Meter at its right, and the controls
// sit on one bell slab floating centred on the bottom (eq1's floating shape), the visualizer running on behind its bell.
//
// The main row, in two groups centred on the slab with the spare width shared equally between and around them
// (staple::spreadEvenly), each group's knobs kept close: Time, Feedback and Mix as large knobs in plugkit's HeroRow;
// and Color, with Tone (the High Cut), Drive, Wow and Diffuse. Duck & Gate is eq1's slide-out panel on Mix (plugkit's
// SlideOutPanel), opened by the » beside Mix's name, which lights while Duck is up or the Gate is on: the Gate's
// threshold fader over the key's level, the Gate's on switch at the top, the Key choice under it, and Duck and the
// Gate's release as its two small knobs. Closed by default; the processor remembers whether it is open while the
// editor closes and opens again (Pat, 2026-12-13: Duck & Gate is always a slide-out, in every view). eq1's one label system (Pat, 2026-12-13): each control's name under it, its value in its Knob Readout
// while the pointer is over it or it is dragged, and what it does in plugkit's help strip under the footer
// (staple::setHelp). Time's helpers are icons above its knob, Tap and Sync (Pat, 2026-12-14: toggles are icons, above the
// knobs). The Time knob sets the Note Value while Sync is on, else the time in ms; in Dual a Left and Right switch on the
// caption line over Time picks which channel's it sets, Left's by default (the switch is editor state, not saved).
//
// Three knobs are multi-function knobs (Pat, 2026-12-14, as eq1's band Gain with its range ring): a second parameter on
// the knob's ring (plugkit's ParameterRing). Spread on Time's ring (greyed outside Single), Width on Mix's, and Low Cut
// on Tone's, so Tone's knob sets both ends of the echoes' band. Freeze is an icon on the
// visualizer's top bar, right after its Trail and Field switch; there is no State Light.
//
// The footer's Advanced toggle (PluginEditor.h) opens the advanced row above the main row: Feel and Time Change. What Duck and the Gate listen to is the Key choice in their panel. Whether it is open, and which view the visualizer shows, the processor holds and saves with
// the session, in no Preset or A/B side and no undo step.

#include "Controls.h"
#include "PluginProcessor.h"
#include "Visualizer.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/ChoiceChip.h"
#include "plugkit/ui/staple/controls/HeroRow.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"
#include "plugkit/ui/staple/controls/SlideOutPanel.h"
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
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    ControlSlab& controlSlab() { return slab; }
    SegmentedSwitch& viewSwitch() { return picture.viewSwitch(); }
    SegmentedSwitch& channelSwitch() { return channels; }
    SegmentedSwitch& timeChangeSwitch() { return timeChange; }
    HeroControl& timeControl() { return timeHero; }
    HeroControl& feedbackControl() { return feedbackHero; }
    HeroControl& mixControl() { return mixHero; }
    // Time, Feedback and Mix, with the Duck & Gate panel on Mix.
    staple::HeroRow& mainRow() { return heroRow; }
    staple::SlideOutPanel& duckGatePanel() { return duckGate; }
    staple::ChoiceChip& keyChoice() { return keyChip; }
    // The small knob on the host parameter with this ID (Tone, Drive, Wow, Diffuse, Feel).
    LabelledKnob& labelledKnob (const juce::String& parameterId);
    // The ring on a knob that sets the host parameter with this ID (Spread on Time, Cross on Feedback, Width on Mix, Low
    // Cut on Tone).
    staple::ParameterRing& ring (const juce::String& parameterId);
    // The group captions the body draws, as laid out (the advanced row's only: the main row has none).
    juce::StringArray captions() const
    {
        juce::StringArray names;
        for (const auto& w : words)
            if (w.kind == Words::Kind::caption)
                names.add (w.text);
        return names;
    }
    // The ID of the host parameter the Time knob sets now: Note Value Left or Right while Sync is on, else Time Left or
    // Right.
    juce::String timeParameterId() const { return timeAttachedTo; }
    staple::IconButton& syncButton() { return sync; }
    staple::IconButton& tapButton() { return tap; }
    staple::IconButton& freezeButton() { return freeze; }
    staple::IconButton& tapsToggle() { return tapsButton; }
    staple::IconButton& gateButton() { return gateOn; }
    staple::IconButton& pitchLoopButton() { return pitchLoop; }
    staple::IconButton& pitchMirrorButton() { return pitchMirror; }
    SegmentedSwitch& startSideSwitch() { return startSide; }

    // delay1's own columns, beside Staple's layout tokens (tokens::layout's controlColumn, groupGap, advancedGap and
    // captionHeight): an advanced knob's and Time Change's; the height of the channel switch on the caption line over
    // Time.
    static constexpr int advancedColumn = 100, timeChangeWidth = 210, startSideWidth = 150;
    static constexpr int helperHeight = 22;

private:
    // Follows the processor: the level feed into the visualizer and the Gate's fader, the Time knob's parameter, the
    // readings and what is greyed, and the view and the advanced row a restored session sets.
    void tick (double seconds) override;
    bool isActive() const override { return picture.isMoving(); }
    LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& hint);
    juce::RangedAudioParameter& parameter (const juce::String& id);
    // Attaches the Time knob to the parameter it sets now, if that changed.
    void attachTime (const Settings& settings);

    PluginProcessor& processor;
    Visualizer picture;
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    ControlSlab slab { ControlSlab::Shape::bell };

    HeroControl timeHero, feedbackHero, mixHero;
    std::unique_ptr<juce::SliderParameterAttachment> timeAttachment;
    juce::String timeAttachedTo;
    juce::SliderParameterAttachment feedbackAttachment, mixAttachment;
    staple::IconButton sync { "Sync", staple::Icon::note };
    SegmentedSwitch channels;
    int timeChannel = 0;
    staple::IconButton tap { "Tap", staple::Icon::tap };
    staple::IconButton freeze { "Freeze", staple::Icon::freeze };
    // Taps, compact beside Freeze: turns on the extra taps between the echoes, drawn on Trail (Tap Lane).
    staple::IconButton tapsButton { "Taps", staple::Icon::predelay };
    std::unique_ptr<juce::ButtonParameterAttachment> tapsAttachment;
    staple::IconButton gateOn { "Gate", staple::Icon::power };
    // Pitch In Loop, an icon above the Pitch knob: lit, each pass shifts again; off, only the echoes heard.
    staple::IconButton pitchLoop { "Pitch In Loop", staple::Icon::restart };
    // Pitch Mirror, an icon left of In Loop: lit, Right shifts the other way.
    staple::IconButton pitchMirror { "Pitch Mirror", staple::Icon::mirror };
    std::unique_ptr<juce::ButtonParameterAttachment> syncAttachment, gateAttachment, pitchLoopAttachment, pitchMirrorAttachment;
    staple::HeroRow heroRow;
    staple::SlideOutPanel duckGate;
    staple::ChoiceChip keyChip;
    std::unique_ptr<staple::ThresholdAttachment> gateThresholdAttachment;
    std::unique_ptr<juce::SliderParameterAttachment> duckAttachment, releaseAttachment;
    // The key's level as last read, for the Gate's fader.
    double keyDb = plugkit::levelFloorDb;
    SegmentedSwitch timeChange;
    // Ping-Pong's Start Side, Left or Right, beside Time Change in the advanced row.
    SegmentedSwitch startSide;
    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    LabelledKnob *toneKnob = nullptr, *driveKnob = nullptr, *wowKnob = nullptr, *diffuseKnob = nullptr;
    LabelledKnob *feelKnob = nullptr, *pitchKnob = nullptr, *resonanceKnob = nullptr;
    std::unique_ptr<staple::ParameterRing> spreadRing, widthRing, lowCutRing, crossRing;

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
