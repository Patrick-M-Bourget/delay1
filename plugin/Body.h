#pragma once

// delay1's editor body, laid out as every plugin's is (plugkit's design-system README, "The window, in every plugin"):
// the visualizer (Visualizer.h) fills the top, with plugkit's Output Meter at its right, and the controls sit on one
// thin bell slab floating centred on the bottom (eq1's floating shape), the visualizer running on behind its bell.
//
// One strip, as reverb1's (Pat, 2026-12-14: more compact, after FabFilter Timeless 3; delay1#45), with no advanced
// row: four small knobs, the Time wheel, four small knobs.
//   Feedback (Cross on its ring; Start Side an icon above it in Ping-Pong), Tone (Resonance on its ring), Low Cut,
//   Drive (Wow on its ring) | Time, plugkit's Wheel: its time or Note Value in its face, Tap and Sync as icons round
//   its upper left, Feel as the small knob on its rim, Spread on its ring; in Dual a Left and Right switch over it picks
//   which channel's Time it sets (editor state, not saved) | Diffuse, Pitch (Pitch Mirror and Pitch In Loop as icons
//   above it), Width, Mix (Duck on its ring).
// Duck & Gate (delay1#46): X, power and » over Mix while Duck is up or the Gate is on (plugkit's SectionIcons); »
// opens a card over the display with the Gate's threshold fader over the key's level, its on switch, the Key choice,
// and Gate Release with Gate Hold on its ring. The processor remembers whether the card is open while the editor closes
// and opens again. Style, Stereo and Time Change are footer selectors (PluginEditor.h). Freeze and Taps are compact
// pills on the visualizer's top bar, after its view switch.
//
// eq1's one label system (Pat, 2026-12-13): each control's name under it, its value in its Knob Readout while the
// pointer is over it or it is dragged (the Time wheel shows its value always), and what it does in plugkit's help strip
// under the footer (staple::setHelp). Toggles are icons above their knobs (Pat, 2026-12-14).

#include "Controls.h"
#include "PluginProcessor.h"
#include "Visualizer.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/ChoiceChip.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"
#include "plugkit/ui/staple/controls/SectionIcons.h"
#include "plugkit/ui/staple/controls/SlideOutPanel.h"
#include "plugkit/ui/staple/controls/Wheel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace delay1
{

class Body final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    explicit Body (PluginProcessor& processor);
    ~Body() override;

    void resized() override;

    // Which view the visualizer shows: the processor's (PluginProcessor.h).
    PluginProcessor::View view() const;
    void setView (PluginProcessor::View view);

    Visualizer& visualizer() { return picture; }
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    ControlSlab& controlSlab() { return slab; }
    SegmentedSwitch& viewSwitch() { return picture.viewSwitch(); }
    SegmentedSwitch& channelSwitch() { return channels; }
    staple::Wheel& timeWheel() { return wheel; }
    // The small knob on the host parameter with this ID (Feedback, Tone, Low Cut, Drive, Diffuse, Pitch, Width, Mix).
    LabelledKnob& labelledKnob (const juce::String& parameterId);
    // The strip's knobs, left to right, the wheel's place between the fourth and the fifth.
    std::vector<LabelledKnob*> stripKnobs() const;
    // The ring on a knob that sets the host parameter with this ID: Spread on Time, Cross on Feedback, Resonance on
    // Tone, Wow on Drive, Duck on Mix, Gate Hold on Gate Release.
    staple::ParameterRing& ring (const juce::String& parameterId);
    // The ID of the host parameter the Time wheel sets now: Note Value Left or Right while Sync is on, else Time Left
    // or Right.
    juce::String timeParameterId() const { return timeAttachedTo; }
    staple::IconButton& syncButton() { return sync; }
    staple::IconButton& tapButton() { return tap; }
    PillButton& freezeButton() { return freeze; }
    PillButton& tapsPill() { return tapsButton; }
    staple::IconButton& gateButton() { return gateOn; }
    staple::IconButton& pitchLoopButton() { return pitchLoop; }
    staple::IconButton& pitchMirrorButton() { return pitchMirror; }
    // Start Side, an icon over Feedback shown in Ping-Pong: lit, the first echo plays on the right.
    staple::IconButton& startSideButton() { return startSide; }
    // X, power and » over Mix, and the Duck & Gate card » opens.
    staple::SectionIcons& duckGateIcons() { return duckGateRow; }
    staple::SlideOutPanel& duckGatePanel() { return duckGate; }
    staple::ChoiceChip& keyChoice() { return keyChip; }
    // Where the card opens: over the display, under its top bar, down to the strip's icons.
    juce::Rectangle<int> cardArea() const;

    // The strip's knobs (Pro-R 2's calm proportions, as reverb1's) and the gap between a knob's face and an icon over it.
    static constexpr float smallKnob = 38.0f;
    static constexpr int iconGap = 2;
    static constexpr int helperHeight = 22;

private:
    // Follows the processor: the level feed into the visualizer and the Gate's fader, the Time wheel's parameter, the
    // readings and what is greyed or shown, and the view a restored session sets.
    void tick (double seconds) override;
    bool isActive() const override { return picture.isMoving(); }
    LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& hint);
    juce::RangedAudioParameter& parameter (const juce::String& id);
    // Puts the Time wheel on the parameter it sets now, if that changed.
    void attachTime (const Settings& settings);

    PluginProcessor& processor;
    Visualizer picture;
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    ControlSlab slab { ControlSlab::Shape::bell };

    staple::Wheel wheel;
    juce::String timeAttachedTo;
    staple::IconButton sync { "Sync", staple::Icon::sync };
    staple::IconButton tap { "Tap", staple::Icon::tap };
    SegmentedSwitch channels;
    int timeChannel = 0;
    PillButton freeze { "Freeze", staple::tokens::colour::freeze };
    // Taps, compact beside Freeze: turns on the extra taps between the echoes, drawn on Trail (Tap Lane).
    PillButton tapsButton { "Taps", staple::tokens::colour::anSc };
    std::unique_ptr<juce::ButtonParameterAttachment> tapsAttachment;
    staple::IconButton gateOn { "Gate", staple::Icon::power };
    staple::IconButton pitchLoop { "Pitch In Loop", staple::Icon::restart };
    staple::IconButton pitchMirror { "Pitch Mirror", staple::Icon::mirror };
    staple::IconButton startSide { "Start Side", staple::Icon::next };
    std::unique_ptr<juce::ButtonParameterAttachment> syncAttachment, gateAttachment, pitchLoopAttachment, pitchMirrorAttachment,
        startSideAttachment;

    staple::SectionIcons duckGateRow { "Duck & Gate" };
    staple::SlideOutPanel duckGate;
    staple::ChoiceChip keyChip;
    std::unique_ptr<staple::ThresholdAttachment> gateThresholdAttachment;
    std::unique_ptr<juce::SliderParameterAttachment> releaseAttachment;
    // The key's level as last read, for the Gate's fader.
    double keyDb = plugkit::levelFloorDb;

    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    LabelledKnob *feedbackKnob = nullptr, *toneKnob = nullptr, *lowCutKnob = nullptr, *driveKnob = nullptr;
    LabelledKnob *diffuseKnob = nullptr, *pitchKnob = nullptr, *widthKnob = nullptr, *mixKnob = nullptr;
    std::unique_ptr<staple::ParameterRing> spreadRing, crossRing, resonanceRing, wowRing, duckRing, holdRing;
    Settings shown;
    bool cardRestored = false;
};

} // namespace delay1
