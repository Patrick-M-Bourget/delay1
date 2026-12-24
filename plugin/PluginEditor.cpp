#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/DelayControls.h"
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
      owner (p), stereo (*p.parameterState().getParameter (parameters::delayModeId), p.session().editHistory(), "Mode"),
      timeChange (*p.parameterState().getParameter (parameters::timeChangeId), p.session().editHistory(), "Time Change",
                  plugkit::ui::delay::timeChangeLabels()),
      start (*p.parameterState().getParameter (parameters::startSideId), p.session().editHistory(), "Start"),
      key (*p.parameterState().getParameter (parameters::keySourceId), p.session().editHistory(), "Key", plugkit::ui::FooterSelector::sidechainKey (p)),
      mode (*p.parameterState().getParameter (parameters::delayModeId), [this] (float value) {
          const bool pingPong = juce::roundToInt (value) == static_cast<int> (DelayMode::pingPong);
          plugkit::ui::delay::showStartSide (stereo, start, stereo.isVisible() && pingPong);
      })
{
    addLeft (key);
    plugkit::ui::delay::mountRouting (*this, timeChange, stereo, start);
    plugkit::ui::WetGateBinding::helpKey (key.chip());
    stereo.setVisible (owner.getMainBusNumOutputChannels() == 2);
    mode.sendInitialUpdate();
}

bool Footer::tickItems (const Reading&)
{
    const bool twoChannels = owner.getMainBusNumOutputChannels() == 2;
    if (stereo.isVisible() == twoChannels) return false;
    if (! twoChannels && (stereo.hasKeyboardFocus (true) || start.hasKeyboardFocus (true)))
        timeChange.chip().grabKeyboardFocus();
    stereo.setVisible (twoChannels);
    mode.sendInitialUpdate();
    return true;
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "delay1", parameters::globalBypassId }), bodyComponent (p), footerComponent (p)
{
    open (bodyComponent, footerComponent);
}

} // namespace delay1
