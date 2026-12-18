#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <functional>

namespace delay1
{

namespace
{
// A selector's choices as their names; a pick writes the choice as one undo step, unless choose says otherwise.
staple::ChoiceChip::Config selectorConfig (std::function<void (int)> choose = {})
{
    staple::ChoiceChip::Config config;
    if (choose != nullptr)
    {
        config.choose = std::move (choose);
        // Each step would write a Style's Low Cut and Tone, so up and down don't step it.
        config.steps = false;
    }
    return config;
}

// eq1's output popover, with no Output Meter toggle (delay1's meters always show), and Auto Gain's tooltip for a delay.
plugkit::ui::OutputPopover::Options outputPopoverOptions()
{
    plugkit::ui::OutputPopover::Options options;
    options.autoGainTooltip = "Auto Gain: brings the output back to the input's loudness, so you hear the echoes without a level change";
    return options;
}

plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& p)
{
    plugkit::ui::PluginFooter::Config config;
    config.outputGainId = parameters::outputGainId;
    config.read = [&p] {
        const auto settings = p.heldSettings();
        return plugkit::ui::PluginFooter::Reading { settings.output.gainDb + (settings.autoGain ? p.autoGainDb() : 0.0), settings.globalBypass };
    };
    config.popover = outputPopoverOptions();
    return config;
}
} // namespace

Footer::Footer (PluginProcessor& p)
    : PluginFooter (p, p.parameterState(), p.session(), footerConfig (p)),
      style (*p.parameterState().getParameter (parameters::styleId), p.session().editHistory(), "Style",
             selectorConfig ([&p] (int choice) { p.chooseStyle (styles[static_cast<std::size_t> (choice)]); })),
      stereo (*p.parameterState().getParameter (parameters::delayModeId), p.session().editHistory(), "Stereo"),
      timeChange (*p.parameterState().getParameter (parameters::timeChangeId), p.session().editHistory(), "Time Change"),
      start (*p.parameterState().getParameter (parameters::startSideId), p.session().editHistory(), "Start"),
      mode (*p.parameterState().getParameter (parameters::delayModeId), [this] (float value) {
          start.setVisible (juce::roundToInt (value) == static_cast<int> (DelayMode::pingPong));
      })
{
    addLeft (style);
    addLeft (stereo);
    addLeft (timeChange);
    addLeft (start);
    mode.sendInitialUpdate();
    staple::setHelp (timeChange, "Glide to a new time, jump immediately or follow the selected style.", "Time Change");
    staple::setHelp (start, "Choose which side plays the first Ping-Pong repeat.", "Start Side");
    staple::setHelp (style, "The echoes' character: Clean, Tape, Analog or Lo-Fi. Picking one also sets Low Cut and Tone to suit it.", "Style");
    staple::setHelp (stereo, "Single: one delay. Dual: a Time per side. Ping-Pong: echoes bounce left and right.", "Delay Mode");
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "delay1", parameters::globalBypassId }), bodyComponent (p), footerComponent (p)
{
    content().addAndMakeVisible (bodyComponent);
    bodyComponent.setExplicitFocusOrder (firstFocusOrder);
    footerComponent.uiScaleMenu().onPicked = [this] (int) { applyUiScale(); };
    open (footerComponent);
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    bodyComponent.setBounds (area);
}

} // namespace delay1
