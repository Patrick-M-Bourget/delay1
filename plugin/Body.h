#pragma once

// delay1's editor body, laid out as gate1's is: the visualizer (Visualizer.h) fills the top, with plugkit's Key meter and
// Output Meter at its right, and the controls sit on one slab along the bottom (the spec's Layout and visualizer).
//
// Up front, in three groups: Time (with its Sync button), Feedback and Mix as large knobs; Color, with Tone (the High
// Cut), Drive and Wow; and Duck & Gate, with Duck and the Gate's knob, Gate Threshold, with its on switch. Tap, Freeze
// and Show advanced sit at the right. Every knob has a short plain hint under it. The Time knob sets the Note Value
// while Sync is on, else the time in ms; in Dual a Left and Right switch under it picks which channel's it sets, Left's
// by default (the switch is editor state, not saved). Style, Stereo (Delay Mode) and Key (Key Source) are the footer's
// chips.
//
// "Show advanced" opens the advanced row above the main row: Low Cut; Feel, Spread (greyed and marked Single only
// outside Single), Width and Time Change; the Gate's release; and a note on what Duck and the Gate listen to. Whether
// it is open, and which view the visualizer shows (the Trail and Field switch in its top-left corner, which the
// visualizer's frame draws with the state light: Echoing or Frozen), the processor holds and saves with the session,
// in no Preset or A/B side and no undo step.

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
    PillButton& expandButton() { return expand; }
    staple::IconButton& gateButton() { return gateOn; }

    static constexpr int gap = 12, groupGap = 30, column = 80, advancedColumn = 100, gateColumn = 92, sideColumn = 168, captionHeight = 18,
                         advancedGap = 18, keyMeterWidth = 54, outputMeterWidth = 30, noteWidth = 250, timeChangeWidth = 210;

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
    PillButton freeze { "Freeze", palette::ice };
    PillButton expand { "Show advanced" };
    staple::IconButton gateOn { "Gate", staple::Icon::power };
    std::unique_ptr<juce::ButtonParameterAttachment> syncAttachment, freezeAttachment, gateAttachment;
    SegmentedSwitch timeChange;
    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    LabelledKnob *toneKnob = nullptr, *driveKnob = nullptr, *wowKnob = nullptr, *duckKnob = nullptr, *gateKnob = nullptr;
    LabelledKnob *lowCutKnob = nullptr, *feelKnob = nullptr, *spreadKnob = nullptr, *widthKnob = nullptr, *releaseKnob = nullptr;

    // The captions and words the body draws over the slab, each in its area: an amber group caption, a control's
    // label (as a knob's) or a grey hint.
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
};

} // namespace delay1
