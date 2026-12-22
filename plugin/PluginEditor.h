#pragma once

#include "Body.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/PluginFooter.h"
#include "plugkit/ui/FooterSelector.h"
#include "plugkit/ui/OutputPopover.h"
#include "plugkit/ui/OutputReadout.h"
#include "plugkit/ui/UiScaleMenu.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace delay1
{

// Style, Stereo, Time Change, Key and Ping-Pong Start sit between PlugKit's Input and Output readouts.
class Footer final : public plugkit::ui::PluginFooter
{
public:
    explicit Footer (PluginProcessor& processor);

    plugkit::ui::FooterSelector& styleSelector() { return style; }
    plugkit::ui::FooterSelector& timeChangeSelector() { return timeChange; }
    plugkit::ui::FooterSelector& startSelector() { return start; }
    plugkit::ui::FooterSelector& keySelector() { return key; }
    plugkit::ui::FooterSelector& stereoSelector() { return stereo; }

private:
    plugkit::ui::FooterSelector style, stereo, timeChange, start, key;
    juce::ParameterAttachment mode;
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

private:
    Body bodyComponent;
    Footer footerComponent;
};

} // namespace delay1
