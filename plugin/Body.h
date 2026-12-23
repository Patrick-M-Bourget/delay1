#pragma once

#include "plugkit/ui/WetGateBinding.h"

// The same curved strip as Reverb1. Time and its Feedback satellite sit between
// the character and filtering controls. Gate opens over the display.

#include "Controls.h"
#include "PluginProcessor.h"
#include "Visualizer.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/ChoiceChip.h"
#include "plugkit/ui/staple/controls/ControlStrip.h"
#include "plugkit/ui/staple/controls/SectionTab.h"
#include "plugkit/ui/staple/controls/Wheel.h"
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
    void visibilityChanged() override;

    PluginProcessor::View view() const;
    void setView (PluginProcessor::View view);

    Visualizer& visualizer() { return picture; }
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    staple::ControlStrip& controlStrip() { return strip; }
    SegmentedSwitch& viewSwitch() { return picture.viewSwitch(); }
    SegmentedSwitch& channelSwitch() { return channels; }
    staple::Wheel& timeControl() { return wheel; }
    staple::Knob& feedbackControl() { return *wheel.satellite(); }
    staple::SectionTab& duckGateTab() { return duckGateRow; }
    staple::SlideOutPanel& duckGatePanel() { return duckGate; }
    // The small knob on the host parameter with this ID (Tone, Drive, Width, Diffuse, Feel, Pitch).
    LabelledKnob& labelledKnob (const juce::String& parameterId);
    // Spread and Cross share Time's outer lane. Width carries Duck, Drive carries Wow, Tone carries Low Cut and Release carries Hold.
    staple::ParameterRing& ring (const juce::String& parameterId);
    // The ID of the host parameter the Time knob sets now: Note Value Left or Right while Sync is on, else Time Left or
    // Right.
    juce::String timeParameterId() const { return timeAttachedTo; }
    staple::IconButton& syncButton() { return sync; }
    staple::IconButton& tapButton() { return tap; }
    staple::IconButton& freezeButton() { return freeze; }
    staple::IconButton& tapsToggle() { return tapsButton; }
    staple::IconButton& holdSyncButton() { return holdSync; }
    staple::IconButton& keyListenButton() { return keyListen; }
    staple::IconButton& gateButton() { return gateOn; }
    staple::IconButton& pitchLoopButton() { return pitchLoop; }
    staple::IconButton& pitchMirrorButton() { return pitchMirror; }

    static constexpr int helperHeight = 22;

private:
    // Follows the processor: the level feed into the visualizer and the Gate's fader, the Time knob's parameter, the
    // readings and what is greyed, and the view a restored session sets.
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
    staple::ControlStrip strip;
    staple::IconButton sync { "Sync", staple::Icon::note };
    SegmentedSwitch channels;
    int timeChannel = 0;
    staple::IconButton tap { "Tap", staple::Icon::tap };
    staple::IconButton keyListen { "Key Listen", staple::Icon::headphones };
    staple::IconButton freeze { "Freeze", staple::Icon::freeze };
    // Taps, compact beside Freeze: turns on the extra taps between the echoes, drawn on Trail (Tap Lane).
    staple::IconButton tapsButton { "Taps", staple::Icon::predelay };
    std::unique_ptr<juce::ButtonParameterAttachment> tapsAttachment;
    staple::IconButton gateOn { "Gate", staple::Icon::power };
    // Pitch In Loop, an icon above the Pitch knob: lit, each pass shifts again; off, only the echoes heard.
    staple::IconButton pitchLoop { "Pitch In Loop", staple::Icon::restart };
    // Pitch Mirror, an icon left of In Loop: lit, Right shifts the other way.
    staple::IconButton pitchMirror { "Pitch Mirror", staple::Icon::mirror };
    std::unique_ptr<juce::ButtonParameterAttachment> syncAttachment, pitchLoopAttachment, pitchMirrorAttachment;
    staple::Wheel wheel;
    juce::String timeAttachedTo;
    double lastNoteSeconds = 0.0;
    bool cardRestored = false, mono = false;
    staple::SlideOutPanel duckGate;
    staple::SectionTab duckGateRow { "Gate" };
    staple::IconButton holdSync { "Gate Hold Sync", staple::Icon::note };
    std::unique_ptr<staple::ParameterRing> holdRing, holdNoteRing;
    std::unique_ptr<plugkit::ui::WetGateBinding> wetGate;
    // The key's level as last read, for the Gate's fader.
    double keyDb = plugkit::levelFloorDb;
    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    LabelledKnob *toneKnob = nullptr, *driveKnob = nullptr, *diffuseKnob = nullptr;
    LabelledKnob *feelKnob = nullptr, *pitchKnob = nullptr, *widthKnob = nullptr, *monoDuck = nullptr;
    std::unique_ptr<staple::ParameterRing> spreadRing, wowRing, duckRing, lowCutRing, crossRing;

    Settings shown;
};

} // namespace delay1
