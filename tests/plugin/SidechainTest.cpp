// The Plugin Shell's optional Sidechain bus, which keys Duck and Gate: the layouts a host can offer, and playing with
// any of them. Adapted from gate1's tests/plugin/SidechainTest.cpp.

#include "Parameters.h"
#include "TemporaryProcessor.h"

#include "plugkit/test/OfflineAudition.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace
{

juce::AudioProcessor::BusesLayout layoutOf (const juce::AudioChannelSet& main, const juce::AudioChannelSet& sidechain)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (main);
    layout.inputBuses.add (sidechain);
    layout.outputBuses.add (main);
    return layout;
}

} // namespace

TEST_CASE ("Mono and stereo tracks take a stereo, mono or no Sidechain")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo(), none = juce::AudioChannelSet::disabled();
    for (const auto& main : { mono, stereo })
        for (const auto& sidechain : { mono, stereo, none })
        {
            CAPTURE (main.getDescription(), sidechain.getDescription());
            CHECK (processor.checkBusesLayoutSupported (layoutOf (main, sidechain)));
        }
    juce::AudioProcessor::BusesLayout monoToStereo;
    monoToStereo.inputBuses.add (mono);
    monoToStereo.inputBuses.add (none);
    monoToStereo.outputBuses.add (stereo);
    CHECK_FALSE (processor.checkBusesLayoutSupported (monoToStereo));
    CHECK_FALSE (processor.checkBusesLayoutSupported (layoutOf (stereo, juce::AudioChannelSet::create5point1())));
}

TEST_CASE ("The Sidechain is never heard: a loud one leaves the output as it is")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    for (const auto& main : { mono, stereo })
        for (const auto& sidechain : { mono, stereo, juce::AudioChannelSet::disabled() })
        {
            CAPTURE (main.getDescription(), sidechain.getDescription());
            host::TemporaryProcessor processor;
            REQUIRE (processor.setBusesLayout (layoutOf (main, sidechain)));
            processor.prepareToPlay (48000.0, 256);
            const int mainChannels = processor.getMainBusNumInputChannels();
            const int keyChannels = processor.getChannelCountOfBus (true, 1);
            juce::AudioBuffer<float> buffer (std::max (processor.getTotalNumInputChannels(), processor.getTotalNumOutputChannels()), 256);
            juce::MidiBuffer midi;
            for (int block = 0; block < 100; ++block)
            {
                buffer.clear();
                for (int ch = 0; ch < keyChannels; ++ch)
                    for (int i = 0; i < 256; ++i)
                        buffer.setSample (mainChannels + ch, i, static_cast<float> (std::sin (0.1 * (block * 256 + i))));
                processor.processBlock (buffer, midi);
                for (int ch = 0; ch < mainChannels; ++ch)
                    REQUIRE (buffer.getMagnitude (ch, 0, 256) == 0.0f);
            }
            processor.releaseResources();
        }
}

TEST_CASE ("Key Listen releases on the audio block when External is unavailable or bypassed, without an editor")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto stereo = juce::AudioChannelSet::stereo();
    for (const auto& bus : { juce::AudioChannelSet::disabled(), stereo })
    {
        CAPTURE (bus.getDescription());
        host::TemporaryProcessor processor;
        REQUIRE (processor.setBusesLayout (layoutOf (stereo, bus)));
        processor.prepareToPlay (48000.0, 64);
        juce::AudioBuffer<float> audio (2 + bus.size(), 64);
        audio.clear();
        juce::MidiBuffer midi;
        processor.setKeyListen (true);
        processor.processBlock (audio, midi);
        CHECK (processor.keyListen());

        auto& state = processor.parameterState();
        state.getParameter (delay1::parameters::keySourceId)->setValueNotifyingHost (1.0f);
        processor.processBlock (audio, midi);
        CHECK (processor.keyListen() == (bus == stereo));
        state.getParameter (delay1::parameters::keySourceId)->setValueNotifyingHost (0.0f);
        processor.processBlock (audio, midi);
        CHECK (processor.keyListen() == (bus == stereo));

        processor.setKeyListen (true);
        processor.processBlockBypassed (audio, midi);
        CHECK_FALSE (processor.keyListen());
        processor.setKeyListen (true);
        state.getParameter (delay1::parameters::globalBypassId)->setValueNotifyingHost (1.0f);
        processor.processBlock (audio, midi);
        CHECK_FALSE (processor.keyListen());
        processor.releaseResources();
    }
}

TEST_CASE ("Offline audio excludes a held detector audition from the first sample and resumes it live")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    const auto stereo = juce::AudioChannelSet::stereo();
    REQUIRE (processor.setBusesLayout (layoutOf (stereo, stereo)));
    processor.parameterState().getParameter (delay1::parameters::keySourceId)->setValueNotifyingHost (1.0f);
    processor.setKeyListen (true);
    plugkit::test::checkOfflineAudition (processor);
}
