#pragma once

// delay1's editor body, laid out as every plugin's is (plugkit's design-system README, "The window, in every plugin"):
// the visualizer (Visualizer.h) fills the top, with plugkit's Key meter and Output Meter at its right, and the controls
// sit on one slab along the bottom.
//
// The main row, in three groups centred on the slab with the spare width shared equally between and around them
// (staple::spreadEvenly), each group's knobs kept close: Time, Feedback and Mix as large knobs; Color, with Tone (the
// High Cut), Drive and Wow; and Duck & Gate, with Duck and the Gate's knob, Gate Threshold, with its on switch. Every
// knob has a short plain hint under it. Time's helpers sit on its caption line either side of its name: Tap at its
// left, Sync at its right. The Time knob sets the Note Value while Sync is on, else the time in ms; in Dual a Left and
// Right switch under it picks which channel's it sets, Left's by default (the switch is editor state, not saved).
// Freeze is a compact pill on the visualizer's top bar, after its Trail and Field switch and its state light (Echoing
// or Frozen), at the light's far end so it stays put as the word changes.
//
// The footer's Advanced toggle (PluginEditor.h) opens the advanced row above the main row: Low Cut; Feel, Spread
// (greyed and marked Single only outside Single), Width and Time Change; the Gate's release; and a note on what Duck
// and the Gate listen to. Whether it is open, and which view the visualizer shows, the processor holds and saves with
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

    // The state light's word: "Echoing", or "Frozen" while Freeze holds.
    juce::String stateText() const { return picture.stateText(); }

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
    // captionHeight): a hero control's, a Duck & Gate knob's (room for the Gate's on switch beside its name), an
    // advanced knob's, Time Change's and the advanced row's note's; the size of Tap and Sync on Time's caption line and
    // how far each sits from its centre; and the size of the Gate's on switch, an icon button in a panel (plugkit's
    // Buttons README), as gate1's.
    static constexpr int heroWidth = 144, gateColumn = 104, advancedColumn = 100, timeChangeWidth = 210, noteWidth = 250;
    static constexpr int helperWidth = 52, helperHeight = 22, helperOffset = 32, gateButtonSize = 24;

private:
    // Follows the processor: the level feed into the visualizer and the Key meter, the Time knob's parameter, the
    // readings and what is greyed, the view and the advanced row a restored session sets, and the state light.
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
    ControlSlab slab { ControlSlab::Shape::flat };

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

    // The captions and words the body draws over the slab, each in its area: a group caption (Staple's caption font in
    // curveMain), a control's label (as a knob's) or a grey hint.
    struct Words
    {
        enum class Kind
        {
            caption,
            label,
            hint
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
