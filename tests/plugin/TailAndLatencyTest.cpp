// What the host hears of the Engine's tail and latency: the tail for the settings the host parameters hold, the latency
// at prepareToPlay(), and the latency again after a block plays with a setting changed, once the message thread reports
// it (as LatencyReporter's timer does).

#include "Parameters.h"
#include "TemporaryProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>

namespace
{

void set (juce::AudioProcessor& processor, const juce::String& id, float plain)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            ranged->setValueNotifyingHost (ranged->convertTo0to1 (plain));
}

void playBlock (juce::AudioProcessor& processor, int blockSize)
{
    juce::AudioBuffer<float> buffer (std::max (processor.getTotalNumInputChannels(), processor.getTotalNumOutputChannels()), blockSize);
    buffer.clear();
    juce::MidiBuffer midi;
    processor.processBlock (buffer, midi);
}

} // namespace

TEST_CASE ("The host is told the Engine's tail for the settings the host parameters hold")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    CHECK (processor.getTailLengthSeconds() == delay1::Engine::tailSecondsFor (processor.heldSettings()));

    set (processor, delay1::parameters::outputGainId, -9.0f);
    CHECK (processor.getTailLengthSeconds() == delay1::Engine::tailSecondsFor (processor.heldSettings()));
    set (processor, delay1::parameters::globalBypassId, 1.0f);
    CHECK (processor.getTailLengthSeconds() == delay1::Engine::tailSecondsFor (processor.heldSettings()));
}

TEST_CASE ("The host is told the Engine's latency at prepareToPlay, and again after a setting changes it")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    for (const double sampleRate : { 44100.0, 48000.0, 96000.0 })
    {
        host::TemporaryProcessor processor;
        processor.setRateAndBufferSizeDetails (sampleRate, 512);
        processor.prepareToPlay (sampleRate, 512);
        CHECK (processor.getLatencySamples() == delay1::Engine::latencySamplesFor (processor.heldSettings(), sampleRate));

        set (processor, delay1::parameters::outputGainId, 6.0f);
        playBlock (processor, 512);
        processor.reportLatency();
        CHECK (processor.getLatencySamples() == delay1::Engine::latencySamplesFor (processor.heldSettings(), sampleRate));

        set (processor, delay1::parameters::globalBypassId, 1.0f);
        playBlock (processor, 512);
        processor.reportLatency();
        CHECK (processor.getLatencySamples() == delay1::Engine::latencySamplesFor (processor.heldSettings(), sampleRate));
        processor.releaseResources();
    }
}

namespace
{

// A play head at a steady tempo, as a host's is while it plays.
struct SteadyPlayHead : juce::AudioPlayHead
{
    double bpm = 120.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo position;
        position.setBpm (bpm);
        position.setIsPlaying (true);
        return position;
    }
};

} // namespace

TEST_CASE ("The tail follows the host's tempo, once a block has played at it")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    SteadyPlayHead playHead;
    playHead.bpm = 60.0;
    processor.setPlayHead (&playHead);
    processor.prepareToPlay (48000.0, 512);
    // Synced at a dotted 1/8 with Feedback 40%: half the tail at 120 BPM is the delay, so it doubles at 60 BPM.
    const double at120 = processor.getTailLengthSeconds();
    playBlock (processor, 512);
    CHECK (std::abs (processor.getTailLengthSeconds() - delay1::Engine::tailSecondsFor (processor.heldSettings(), 60.0)) < 1.0e-12);
    CHECK (processor.getTailLengthSeconds() > 1.9 * at120);
    processor.setPlayHead (nullptr);
}
