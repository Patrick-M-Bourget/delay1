// The tail and the latency the Engine reports, held against what it plays: Global Bypass passes the input delayed by
// exactly the latency (none), and the repeats fall below -60 dB of the input within the tail once the input stops,
// with Global Bypass on or off (a tail rings out under Global Bypass: plugkit's docs/adr/0005). The last cases pin the
// tail's formula: the longest delay, plus the time Feedback takes to fall 60 dB, capped at 30 s, and 30 s while the
// repeats never fall (Feedback at 100% or more, or Freeze).

#include "delay1/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace
{

constexpr int blockSize = 512;

// Plays input through engine in blocks of blockSize, both channels the same, and returns the left channel.
std::vector<float> play (delay1::Engine& engine, const std::vector<float>& input)
{
    std::vector<float> output (input.size());
    std::vector<float> left (blockSize), right (blockSize);
    for (std::size_t start = 0; start < input.size(); start += blockSize)
    {
        const auto length = std::min<std::size_t> (blockSize, input.size() - start);
        for (std::size_t i = 0; i < length; ++i)
            left[i] = right[i] = input[start + i];
        float* channels[] = { left.data(), right.data() };
        engine.process (channels, 2, static_cast<int> (length));
        for (std::size_t i = 0; i < length; ++i)
            output[start + i] = left[i];
    }
    return output;
}

// A deterministic noise-like signal in [-0.5, 0.5].
std::vector<float> signal (std::size_t length)
{
    std::vector<float> samples (length);
    unsigned state = 12345u;
    for (auto& sample : samples)
    {
        state = state * 1664525u + 1013904223u;
        sample = static_cast<float> (state >> 8) / static_cast<float> (1u << 24) - 0.5f;
    }
    return samples;
}

} // namespace

TEST_CASE ("Global Bypass passes the input delayed by exactly the Engine's latency")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 96000.0, 192000.0);
    const delay1::Settings settings { .feedback = 0.9, .mix = 0.5, .output = { .gainDb = -12.0 }, .globalBypass = true };
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (sampleRate, blockSize, 2);

    const auto latency = static_cast<std::size_t> (delay1::Engine::latencySamplesFor (settings, sampleRate));
    const auto input = signal (static_cast<std::size_t> (sampleRate / 2.0) + latency);
    const auto output = play (engine, input);
    for (std::size_t i = latency; i < input.size(); ++i)
        REQUIRE (output[i] == input[i - latency]);
}

TEST_CASE ("The repeats fall below -60 dB within the Engine's tail once the input stops, with Global Bypass on or off")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 96000.0, 192000.0);
    const bool bypassed = GENERATE (false, true);
    const auto style = GENERATE (delay1::Style::clean, delay1::Style::tape, delay1::Style::analog, delay1::Style::loFi);
    const double diffuse = GENERATE (0.0, 1.0);
    const double pitch = GENERATE (0.0, 12.0);
    const delay1::Settings settings { .style = style, .sync = false, .timeLeftMs = 120.0, .feedback = 0.6, .mix = 1.0,
                                      .wow = 1.0, .diffuse = diffuse, .pitchSemitones = pitch, .output = { .gainDb = 6.0 }, .globalBypass = bypassed };
    // Into the repeats first, then Global Bypass halfway through the input: what is already in them rings out.
    auto playing = settings;
    playing.globalBypass = false;
    delay1::Engine engine;
    engine.setSettings (playing);
    engine.prepare (sampleRate, blockSize, 2);

    const auto stopsAt = static_cast<std::size_t> (sampleRate / 4.0);
    auto input = signal (stopsAt);
    const auto silentFrom = stopsAt + static_cast<std::size_t> (std::ceil (delay1::Engine::tailSecondsFor (settings) * sampleRate));
    input.resize (silentFrom + static_cast<std::size_t> (sampleRate / 2.0));

    std::vector<float> output (input.size());
    std::vector<float> left (blockSize), right (blockSize);
    for (std::size_t start = 0; start < input.size(); start += blockSize)
    {
        if (bypassed && start >= stopsAt / 2)
            engine.setSettings (settings);
        const auto length = std::min<std::size_t> (blockSize, input.size() - start);
        for (std::size_t i = 0; i < length; ++i)
            left[i] = right[i] = input[start + i];
        float* channels[] = { left.data(), right.data() };
        engine.process (channels, 2, static_cast<int> (length));
        for (std::size_t i = 0; i < length; ++i)
            output[start + i] = left[i];
    }

    // -60 dB of the loudest the input reaches (0.5), at the Output Gain the repeats play at (Global Bypass plays at unity).
    const float floor = 0.5f * 1.0e-3f * (bypassed ? 1.0f : 2.0f);
    float after = 0.0f;
    for (std::size_t i = silentFrom; i < output.size(); ++i)
        after = std::max (after, std::abs (output[i]));
    CHECK (after < floor);
}

TEST_CASE ("The tail is the longest delay plus the time the repeats take to fall 60 dB, at most 30 seconds")
{
    using delay1::Engine;
    // No Feedback: one echo, so the tail is the delay alone.
    CHECK (Engine::tailSecondsFor ({ .sync = false, .timeLeftMs = 500.0, .feedback = 0.0 }) == 0.5);
    // Feedback 50%: each repeat 6 dB down, so 60 dB takes 10 repeats more than the first.
    CHECK (std::abs (Engine::tailSecondsFor ({ .sync = false, .timeLeftMs = 500.0, .feedback = 0.5 })
                     - 0.5 * (1.0 + 3.0 / std::log10 (2.0))) < 1.0e-9);
    // Synced at 120 BPM, dotted 1/8 is 375 ms.
    CHECK (std::abs (Engine::tailSecondsFor ({ .sync = true, .feedback = 0.0 }, 120.0) - 0.375) < 1.0e-9);
    // Dual takes the longer of the two times.
    CHECK (Engine::tailSecondsFor ({ .delayMode = delay1::DelayMode::dual, .sync = false, .timeLeftMs = 200.0,
                                     .timeRightMs = 900.0, .feedback = 0.0 })
           == 0.9);
    // Repeats that never fall ring for the 30-second ceiling.
    CHECK (Engine::tailSecondsFor ({ .feedback = 1.0 }) == delay1::longestTailSeconds);
    CHECK (Engine::tailSecondsFor ({ .feedback = 2.0 }) == delay1::longestTailSeconds);
    CHECK (Engine::tailSecondsFor ({ .feedback = 0.1, .freeze = true }) == delay1::longestTailSeconds);
    CHECK (Engine::tailSecondsFor ({ .sync = false, .timeLeftMs = 4000.0, .feedback = 0.99 }) == delay1::longestTailSeconds);
    // Diffuse adds the Diffuser's own ring to each pass: more the further it is up, nothing at 0.
    const auto withDiffuse = [] (double diffuse)
    { return Engine::tailSecondsFor ({ .sync = false, .timeLeftMs = 500.0, .feedback = 0.5, .diffuse = diffuse }); };
    CHECK (withDiffuse (0.0) == Engine::tailSecondsFor ({ .sync = false, .timeLeftMs = 500.0, .feedback = 0.5 }));
    CHECK (withDiffuse (0.3) > withDiffuse (0.0));
    CHECK (withDiffuse (1.0) > withDiffuse (0.3));
    // A resonant Tone lifts its corner by its peak (about Q 4 at the top), so a loop at 30% rings on there for good,
    // and one at 20% takes longer to fall than without it. Tone Off leaves Resonance nothing to lift.
    const auto withResonance = [] (double feedback, double resonance, double toneHz)
    { return Engine::tailSecondsFor ({ .sync = false, .timeLeftMs = 500.0, .feedback = feedback, .toneHz = toneHz, .toneResonance = resonance }); };
    CHECK (withResonance (0.3, 1.0, 3000.0) == delay1::longestTailSeconds);
    CHECK (withResonance (0.2, 1.0, 3000.0) > withResonance (0.2, 0.0, 3000.0));
    CHECK (withResonance (0.3, 1.0, 0.0) == withResonance (0.3, 0.0, 0.0));
}

TEST_CASE ("The Engine has no latency at any setting or sample rate")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0);
    for (const bool bypassed : { false, true })
        for (const auto style : delay1::styles)
            for (const double pitch : { 0.0, -12.0, 7.0 })
                for (const bool inLoop : { true, false })
                    CHECK (delay1::Engine::latencySamplesFor ({ .style = style, .pitchSemitones = pitch, .pitchInLoop = inLoop,
                                                                .globalBypass = bypassed },
                                                              sampleRate)
                           == 0);
}

TEST_CASE ("The reported tail includes the first echo before feedback starts to decay")
{
    const double feedback = GENERATE (0.0001, 0.35, 0.5);
    const delay1::Settings settings { .style = delay1::Style::clean, .sync = false, .timeLeftMs = 500.0,
                                      .feedback = feedback, .mix = 1.0, .lowCutHz = 0.0, .toneHz = 0.0 };
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, blockSize, 2);
    std::vector<float> input (6 * 48000);
    input.front() = 0.25f;
    const auto output = play (engine, input);
    REQUIRE (output[24000] > 0.24f);
    const auto end = static_cast<std::size_t> (std::ceil (48000.0 * delay1::Engine::tailSecondsFor (settings)));
    REQUIRE (end < output.size());
    float peak = 0.0f;
    for (auto i = end; i < output.size(); ++i)
        peak = std::max (peak, std::abs (output[i]));
    CAPTURE (feedback, end);
    CHECK (peak < input.front() * 1.0e-3f);
}
