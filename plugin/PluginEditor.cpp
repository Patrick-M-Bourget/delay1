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
} // namespace

Footer::Footer (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      bypass (p.parameterState(), parameters::globalBypassId),
      style (*p.parameterState().getParameter (parameters::styleId), p.session().editHistory(), "Style",
             selectorConfig ([&p] (int choice) { p.chooseStyle (styles[static_cast<std::size_t> (choice)]); })),
      stereo (*p.parameterState().getParameter (parameters::delayModeId), p.session().editHistory(), "Stereo"),
      key (*p.parameterState().getParameter (parameters::keySourceId), p.session().editHistory(), "Key"),
      popover (p, p.parameterState(), outputPopoverOptions()),
      uiScale (p.session())
{
    setName ("Footer");
    bypass.onChange = [this] (bool) {
        tick (0.0);
        resized();
    };
    output.makeDraggable();
    outputGainAttachment = std::make_unique<juce::SliderParameterAttachment> (
        *p.parameterState().getParameter (parameters::outputGainId), output.outputGain());
    output.outputGain().onValueChange = [this] { tick (0.0); };
    popover.attachTo (output, *this);
    // What Duck and the Gate listen to, in the help strip (it was a note in the advanced row).
    staple::setHelp (key, "What Duck and the Gate listen to: your input, or a sidechain from your DAW.", "Key");
    int order = 0;
    for (juce::Component* child : { static_cast<juce::Component*> (&bypass), static_cast<juce::Component*> (&style),
                                    static_cast<juce::Component*> (&stereo), static_cast<juce::Component*> (&key),
                                    static_cast<juce::Component*> (&advanced), static_cast<juce::Component*> (&output),
                                    static_cast<juce::Component*> (&uiScale) })
    {
        addAndMakeVisible (*child);
        child->setExplicitFocusOrder (++order);
    }
    tick (0.0);
}

void Footer::tick (double)
{
    const auto settings = processor.heldSettings();
    // Output Gain, plus Auto Gain's correction while it is on, as eq1's readout shows its estimate.
    const auto text = plugkit::ui::outputReadoutText (settings.output.gainDb + (settings.autoGain ? processor.autoGainDb() : 0.0),
                                                      plugkit::ui::outputGainSilentDb);
    if (output.getButtonText() != text)
    {
        output.setButtonText (text);
        resized();
    }
    output.setNotApplied (settings.globalBypass);
}

void Footer::resized()
{
    namespace footer = staple::tokens::footer;
    auto row = getLocalBounds().reduced (footer::inset, 0);
    row = row.withSizeKeepingCentre (row.getWidth(), footer::itemHeight);
    // Left: Global Bypass, then the selectors.
    bypass.setBounds (row.removeFromLeft (bypass.getIdealWidth()));
    row.removeFromLeft (footer::gap);
    // Right: the UI Scale menu, the Output readout, and Advanced before them.
    uiScale.setBounds (row.removeFromRight (footer::itemHeight));
    row.removeFromRight (footer::gap);
    output.setBounds (row.removeFromRight (std::max (footer::outputWidth, output.getIdealWidth())));
    row.removeFromRight (footer::gap);
    advanced.setBounds (row.removeFromRight (advanced.getIdealWidth()));
    row.removeFromRight (footer::gap);
    for (auto* selector : { &style, &stereo, &key })
    {
        selector->setBounds (row.removeFromLeft (std::min (row.getWidth(), selector->getIdealWidth())));
        row.removeFromLeft (footer::gap);
    }
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "delay1", parameters::globalBypassId }), bodyComponent (p), footerComponent (p)
{
    content().addAndMakeVisible (bodyComponent);
    bodyComponent.setExplicitFocusOrder (firstFocusOrder);
    footerComponent.uiScaleMenu().onPicked = [this] (int) { applyUiScale(); };
    // The footer's Advanced opens and closes the body's advanced row, and shows it open or closed as the body does,
    // a restored session included.
    footerComponent.advancedToggle().onToggle = [this] (bool open) { bodyComponent.setExpanded (open); };
    bodyComponent.onExpandedChange = [this] (bool expanded) { footerComponent.advancedToggle().setOpen (expanded); };
    footerComponent.advancedToggle().setOpen (bodyComponent.isExpanded());
    open (footerComponent);
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    bodyComponent.setBounds (area);
}

} // namespace delay1
