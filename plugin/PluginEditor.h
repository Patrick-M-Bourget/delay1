#pragma once

#include "Body.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/FooterAdvanced.h"
#include "plugkit/ui/FooterBypass.h"
#include "plugkit/ui/FooterSelector.h"
#include "plugkit/ui/OutputPopover.h"
#include "plugkit/ui/OutputReadout.h"
#include "plugkit/ui/UiScaleMenu.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace delay1
{

// The footer along the editor's bottom, laid out as every plugin's is (plugkit's design-system Footer): at its far
// left Global Bypass (plugkit-ui's FooterBypass), then the selectors in eq1's look: Style, a pick choosing the Style
// with its Low Cut and Tone as one undo step (PluginProcessor::chooseStyle), Stereo (Delay Mode) and Key (Key Source).
// At its right Advanced (plugkit-ui's FooterAdvanced), which opens and closes the body's advanced row, the Output
// readout, draggable as Output Gain, which opens eq1's output popover (plugkit-ui's OutputPopover: Output Gain, Pan
// Mode, Output Pan, Phase Invert and Auto Gain), and the UI Scale menu. It reads the processor on the editor's tick.
class Footer final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    explicit Footer (PluginProcessor& processor);

    void resized() override;

    plugkit::ui::FooterBypass& globalBypass() { return bypass; }
    plugkit::ui::FooterSelector& styleSelector() { return style; }
    plugkit::ui::FooterSelector& stereoSelector() { return stereo; }
    plugkit::ui::FooterSelector& keySelector() { return key; }
    plugkit::ui::FooterAdvanced& advancedToggle() { return advanced; }
    plugkit::ui::OutputReadout& outputReadout() { return output; }
    plugkit::ui::OutputPopover& outputPopover() { return popover; }
    plugkit::ui::UiScaleMenu& uiScaleMenu() { return uiScale; }

private:
    void tick (double seconds) override;

    PluginProcessor& processor;
    plugkit::ui::FooterBypass bypass;
    plugkit::ui::FooterSelector style, stereo, key;
    plugkit::ui::FooterAdvanced advanced;
    plugkit::ui::OutputReadout output;
    std::unique_ptr<juce::SliderParameterAttachment> outputGainAttachment;
    plugkit::ui::OutputPopover popover;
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
