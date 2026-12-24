#include "Parameters.h"
#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/HeaderBar.h"
#include "plugkit/ui/staple/Help.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using Editor = harness::OpenEditor<host::TemporaryProcessor>;

TEST_CASE ("The editor opens with the product's header, on stereo and on mono")
{
    Editor host;
    const auto channels = GENERATE (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono());
    CAPTURE (channels.getDescription());
    host.editor.reset();
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (channels);
    layout.inputBuses.add (juce::AudioChannelSet::disabled());
    layout.outputBuses.add (channels);
    REQUIRE (host.processor.setBusesLayout (layout));
    host.processor.prepareToPlay (48000.0, 512);
    host.editor.reset (host.processor.createEditor());
    host.editor->addToDesktop (0);
    host.editor->setVisible (true);

    REQUIRE (dynamic_cast<delay1::PluginEditor*> (host.editor.get()) != nullptr);
    auto* header = harness::findChild<plugkit::ui::HeaderBar> (*host.editor);
    REQUIRE (header != nullptr);
    CHECK (header->wordmark() == "delay1");
    for (const auto* title : { "Presets", "A/B Compare", "Undo", "Redo" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }
}

TEST_CASE ("The Output readout reads Output Gain, and greys out under Global Bypass")
{
    Editor host;
    auto& editor = dynamic_cast<delay1::PluginEditor&> (*host.editor);
    auto& output = editor.footer().outputReadout();
    CHECK (output.getButtonText() == plugkit::ui::outputReadoutText (0.0));

    host.set (delay1::parameters::outputGainId, -6.0f);
    host.settleUntil ([&] { return output.getButtonText() == plugkit::ui::outputReadoutText (-6.0); });
    CHECK (output.getButtonText() == plugkit::ui::outputReadoutText (-6.0));
    CHECK_FALSE (output.isNotApplied());

    host.set (delay1::parameters::globalBypassId, 1.0f);
    host.settleUntil ([&] { return output.isNotApplied(); });
    CHECK (output.isNotApplied());
}

TEST_CASE ("Input and Output leave room for Key and Ping-Pong Start at minimum width")
{
    Editor host;
    auto& footer = dynamic_cast<delay1::PluginEditor&> (*host.editor).footer();
    const auto size = delay1::PluginProcessor::window.minimum;
    host.editor->setSize (size.x, size.y);
    host.settle();
    const auto before = footer.stereoSelector().getBounds();
    host.set (delay1::parameters::delayModeId, static_cast<float> (delay1::DelayMode::pingPong));
    host.settle();
    CHECK (footer.getWidth() <= 960);
    CHECK (footer.stereoSelector().getBounds() == before);
    REQUIRE (footer.keySelector().isShowing());
    CHECK (footer.keySelector().getWidth() >= footer.keySelector().getIdealWidth());
    CHECK (footer.inputReadout().getRight() < footer.keySelector().getX());
    CHECK (footer.keySelector().getRight() < footer.startSelector().getX());
    CHECK (footer.startSelector().getWidth() >= footer.startSelector().getIdealWidth());
    CHECK (footer.startSelector().getRight() < footer.stereoSelector().getX());
    CHECK (footer.stereoSelector().getWidth() >= footer.stereoSelector().getIdealWidth());
    REQUIRE (footer.startSelector().isShowing());
    CHECK (footer.stereoSelector().getRight() < footer.timeChangeSelector().getX());
    CHECK (footer.keySelector().getExplicitFocusOrder() < footer.startSelector().getExplicitFocusOrder());
    CHECK (footer.startSelector().getExplicitFocusOrder() < footer.stereoSelector().getExplicitFocusOrder());
    CHECK (footer.stereoSelector().getExplicitFocusOrder() < footer.timeChangeSelector().getExplicitFocusOrder());
    CHECK (footer.timeChangeSelector().getWidth() >= footer.timeChangeSelector().getIdealWidth());
    CHECK (footer.timeChangeSelector().getRight() < footer.outputReadout().getX());
    footer.inputReadout().onClick();
    REQUIRE (footer.inputPopover().isOpen());
    footer.outputReadout().onClick();
    CHECK_FALSE (footer.inputPopover().isOpen());
    CHECK (footer.outputPopover().isOpen());
    auto* mix = footer.outputPopover().mixKnob();
    REQUIRE (mix != nullptr);
    mix->setValue (37.0, juce::sendNotificationSync);
    CHECK (std::abs (host.value (delay1::parameters::mixId) - 37.0f) < 0.001f);
    host.set (delay1::parameters::mixId, 62.0f);
    CHECK (std::abs (mix->getValue() - 62.0) < 0.001);
}

TEST_CASE ("Cmd-B toggles Global Bypass, as one undo step")
{
    Editor host;
    auto& editor = dynamic_cast<delay1::PluginEditor&> (*host.editor);
    const int steps = host.processor.session().editHistory().undoSteps();
    CHECK (editor.keyPressed (juce::KeyPress ('b', juce::ModifierKeys::commandModifier, 0)));
    CHECK (host.value (delay1::parameters::globalBypassId) == 1.0f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    CHECK (editor.keyPressed (juce::KeyPress ('b', juce::ModifierKeys::commandModifier, 0)));
    CHECK (host.value (delay1::parameters::globalBypassId) == 0.0f);
}

TEST_CASE ("Every control says what it does in the help strip, hidden panels' too")
{
    Editor host;
    INFO (staple::describeControlsWithoutHelp (*host.editor, true));
    CHECK (staple::controlsWithoutHelp (*host.editor, true).empty());
}
