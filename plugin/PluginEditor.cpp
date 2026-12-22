#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace delay1
{

namespace
{
plugkit::ui::OutputPopover::Options outputPopoverOptions()
{
    plugkit::ui::OutputPopover::Options options;
    options.autoGainTooltip = "Auto Gain: brings the output back to the input's loudness, so you hear the echoes without a level change";
    return options;
}

plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& p)
{
    return plugkit::ui::PluginFooter::Config::standardOutput (p.parameterState(), parameters::globalBypassId, outputPopoverOptions(),
                                                               [&p] { return p.autoGainDb(); });
}
} // namespace

Footer::Footer (PluginProcessor& p)
    : PluginFooter (p, p.parameterState(), p.session(), footerConfig (p)),
      style (*p.parameterState().getParameter (parameters::styleId), p.session().editHistory(), "Style",
             plugkit::ui::FooterSelector::presetChoice ({ .choose = [&p] (int choice) { p.chooseStyle (styles[static_cast<std::size_t> (choice)]); } })),
      stereo (*p.parameterState().getParameter (parameters::delayModeId), p.session().editHistory(), "Stereo"),
      timeChange (*p.parameterState().getParameter (parameters::timeChangeId), p.session().editHistory(), "Time Change"),
      start (*p.parameterState().getParameter (parameters::startSideId), p.session().editHistory(), "Start"),
      key (*p.parameterState().getParameter (parameters::keySourceId), p.session().editHistory(), "Key", plugkit::ui::WetGateBinding::keyConfig()),
      mode (*p.parameterState().getParameter (parameters::delayModeId), [this] (float value) {
          start.setVisible (juce::roundToInt (value) == static_cast<int> (DelayMode::pingPong));
      })
{
    addLeft (style);
    addLeft (stereo);
    addLeft (timeChange);
    addLeft (key);
    addLeft (start);
    plugkit::ui::WetGateBinding::helpKey (key.chip());
    mode.sendInitialUpdate();
    staple::setHelp (timeChange, "Glide to a new time, jump immediately or follow the selected style.", "Time Change");
    staple::setHelp (start, "Choose which side plays the first Ping-Pong repeat.", "Start Side");
    staple::setHelp (style, "The echoes' character: Clean, Tape, Analog or Lo-Fi. Picking one also sets Low Cut and Tone to suit it.", "Style");
    staple::setHelp (stereo, "Single: one delay. Dual: a Time per side. Ping-Pong: echoes bounce left and right.", "Delay Mode");
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "delay1", parameters::globalBypassId }), bodyComponent (p), footerComponent (p)
{
    open (bodyComponent, footerComponent);
}

} // namespace delay1
