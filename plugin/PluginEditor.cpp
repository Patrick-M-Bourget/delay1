#include "PluginEditor.h"

#include "Parameters.h"

#include <algorithm>
#include <array>
#include <functional>

namespace delay1
{

namespace
{
// A chip reading "<prefix>: <choice>"; a pick writes the choice as one undo step, unless choose says otherwise.
staple::ChoiceChip::Config chipConfig (const juce::String& prefix, juce::StringArray names, std::function<void (int)> choose = {})
{
    staple::ChoiceChip::Config config;
    config.text = [prefix, names] (int choice) { return prefix + ": " + names[choice]; };
    if (choose != nullptr)
    {
        config.choose = std::move (choose);
        // Each step would write a Style's Low Cut and Tone, so up and down don't step it.
        config.steps = false;
    }
    return config;
}

template <typename Choice, std::size_t count>
juce::StringArray namesOf (const std::array<Choice, count>& choices, const char* (*nameOf) (Choice))
{
    juce::StringArray names;
    for (const auto choice : choices)
        names.add (nameOf (choice));
    return names;
}
} // namespace

Footer::Footer (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      style (*p.parameterState().getParameter (parameters::styleId), p.session().editHistory(),
             chipConfig ("Style", namesOf (styles, styleName), [&p] (int choice) { p.chooseStyle (styles[static_cast<std::size_t> (choice)]); })),
      stereo (*p.parameterState().getParameter (parameters::delayModeId), p.session().editHistory(), chipConfig ("Stereo", namesOf (delayModes, delayModeName))),
      key (*p.parameterState().getParameter (parameters::keySourceId), p.session().editHistory(), chipConfig ("Key", namesOf (keySources, keySourceName))),
      uiScale (p.session())
{
    setName ("Footer");
    output.makeDraggable();
    outputGainAttachment = std::make_unique<juce::SliderParameterAttachment> (
        *p.parameterState().getParameter (parameters::outputGainId), output.outputGain());
    output.outputGain().onValueChange = [this] { tick (0.0); };
    int order = 0;
    for (juce::Component* child : { static_cast<juce::Component*> (&style), static_cast<juce::Component*> (&stereo),
                                    static_cast<juce::Component*> (&key), static_cast<juce::Component*> (&output),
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
    const auto text = plugkit::ui::outputReadoutText (settings.outputGainDb);
    if (output.getButtonText() != text)
    {
        output.setButtonText (text);
        resized();
    }
    output.setNotApplied (settings.globalBypass);
}

void Footer::resized()
{
    auto row = getLocalBounds().reduced (inset, 0);
    row = row.withSizeKeepingCentre (row.getWidth(), buttonSize);
    uiScale.setBounds (row.removeFromRight (buttonSize));
    row.removeFromRight (gap);
    output.setBounds (row.removeFromRight (std::max (outputWidth, output.getIdealWidth())));
    row.removeFromLeft (gap);
    for (auto* chip : { &style, &stereo, &key })
    {
        chip->setBounds (row.removeFromLeft (std::min (row.getWidth(), chip->widestIdealWidth())));
        row.removeFromLeft (chipGap);
    }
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
