#pragma once

#include "Body.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/OutputReadout.h"
#include "plugkit/ui/UiScaleMenu.h"
#include "plugkit/ui/staple/controls/ChoiceChip.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace delay1
{

// The footer along the editor's bottom: at its left the dropdown chips, as gate1's, comp1's and eq1's: "Style: Tape",
// a pick choosing the Style with its Low Cut and Tone as one undo step (PluginProcessor::chooseStyle), "Stereo:
// Ping-Pong" (Delay Mode) and "Key: Input" (Key Source); at its right the Output readout, draggable as Output Gain,
// and the UI Scale menu. It reads the processor on the editor's tick.
class Footer final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    explicit Footer (PluginProcessor& processor);

    void resized() override;

    plugkit::ui::OutputReadout& outputReadout() { return output; }
    plugkit::ui::UiScaleMenu& uiScaleMenu() { return uiScale; }
    staple::ChoiceChip& styleChip() { return style; }
    staple::ChoiceChip& stereoChip() { return stereo; }
    staple::ChoiceChip& keyChip() { return key; }

    static constexpr int buttonSize = 28, inset = 6, gap = 8, chipGap = 20, outputWidth = 70;

private:
    void tick (double seconds) override;

    PluginProcessor& processor;
    staple::ChoiceChip style, stereo, key;
    plugkit::ui::OutputReadout output;
    std::unique_ptr<juce::SliderParameterAttachment> outputGainAttachment;
    plugkit::ui::UiScaleMenu uiScale;
};

// delay1's editor: plugkit's Editor Shell (the header, the Preset browser, A/B Compare, undo and redo, the UI Scale
// and the editor-wide keys) with the plugin's own body (Body.h): its visualizer, meters and controls, and its footer.
class PluginEditor final : public plugkit::ui::EditorShell
{
public:
    explicit PluginEditor (PluginProcessor& processor);

    // The body's area: what the plugin's own controls fill.
    Body& body() { return bodyComponent; }
    Footer& footer() { return footerComponent; }

protected:
    void layOutBody (juce::Rectangle<int> area) override;

private:
    Body bodyComponent;
    Footer footerComponent;
};

} // namespace delay1
