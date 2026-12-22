// The Output section (plugkit's OutputStage), after Mix, and Global Bypass: tested at Mix 0%, so what comes out is the
// dry signal through the Output section; and Auto Gain, at Mix 50%.

#include "delay1/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>
#include <random>
#include <utility>
#include <vector>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{

// Plays blocks of a constant 1.0 through engine and returns the last sample of the last block.
float playOnes (delay1::Engine& engine, int blocks, int blockSize = 512)
{
    std::vector<float> left, right;
    for (int block = 0; block < blocks; ++block)
    {
        left.assign (static_cast<size_t> (blockSize), 1.0f);
        right.assign (static_cast<size_t> (blockSize), 1.0f);
        float* channels[] = { left.data(), right.data() };
        engine.process (channels, 2, blockSize);
    }
    return left.back();
}

} // namespace

TEST_CASE ("Output Gain starts at its level and settles at each new level")
{
    delay1::Engine engine;
    engine.setSettings ({ .mix = 0.0, .output = { .gainDb = -6.0 } });
    engine.prepare (48000.0, 512, 2);
    CHECK_THAT (playOnes (engine, 1), WithinRel (std::pow (10.0f, -6.0f / 20.0f), 1.0e-5f));

    engine.setSettings ({ .mix = 0.0, .output = { .gainDb = 12.0 } });
    // plugkit's glide time constant is 7 ms: 100 blocks of 512 at 48 kHz is over a second.
    CHECK_THAT (playOnes (engine, 100), WithinRel (std::pow (10.0f, 12.0f / 20.0f), 1.0e-5f));
}

TEST_CASE ("Output Gain glides to a new level, with no jump")
{
    delay1::Engine engine;
    engine.setSettings ({ .mix = 0.0 });
    engine.prepare (48000.0, 512, 1);
    engine.setSettings ({ .mix = 0.0, .output = { .gainDb = 24.0 } });
    std::vector<float> samples (512, 1.0f);
    float* channels[] = { samples.data() };
    engine.process (channels, 1, 512);
    CHECK (samples.front() < 1.1f);
    for (size_t i = 1; i < samples.size(); ++i)
        CHECK (samples[i] >= samples[i - 1]);
}

TEST_CASE ("Input trim and balance affect the direct signal before Mix")
{
    delay1::Engine engine;
    engine.setSettings ({ .mix = 0.0, .inputGainDb = -6.0 });
    engine.prepare (48000.0, 512, 2);
    CHECK_THAT (playOnes (engine, 1), WithinAbs (std::pow (10.0, -6.0 / 20.0), 1.0e-6));
    engine.setSettings ({ .mix = 0.0, .inputPan = 1.0 });
    CHECK_THAT (playOnes (engine, 32), WithinAbs (0.0, 1.0e-6));
}

TEST_CASE ("Global Bypass plays the input at unity, whatever Input, Output Gain and Mix are")
{
    delay1::Engine engine;
    engine.setSettings ({ .inputGainDb = -12.0, .inputPan = 1.0, .output = { .gainDb = -24.0 }, .globalBypass = true });
    engine.prepare (48000.0, 512, 2);
    CHECK_THAT (playOnes (engine, 1), WithinAbs (1.0f, 1.0e-6f));
}

TEST_CASE ("Output Gain reaches +36 dB at its top, and its bottom is silence")
{
    delay1::Engine engine;
    engine.setSettings ({ .mix = 0.0, .output = { .gainDb = 36.0 } });
    engine.prepare (48000.0, 512, 2);
    CHECK_THAT (playOnes (engine, 1), WithinRel (std::pow (10.0f, 36.0f / 20.0f), 1.0e-5f));

    engine.setSettings ({ .mix = 0.0, .output = { .gainDb = -std::numeric_limits<double>::infinity() } });
    CHECK_THAT (playOnes (engine, 100), WithinAbs (0.0f, 1.0e-6f));
}

TEST_CASE ("Phase Invert flips the output, and Output Pan hard left silences the right")
{
    delay1::Engine engine;
    engine.setSettings ({ .mix = 0.0, .output = { .phaseInvert = true } });
    engine.prepare (48000.0, 512, 2);
    CHECK_THAT (playOnes (engine, 1), WithinAbs (-1.0f, 1.0e-6f));

    engine.setSettings ({ .mix = 0.0, .output = { .pan = -1.0 } });
    std::vector<float> left, right;
    for (int block = 0; block < 100; ++block)
    {
        left.assign (512, 1.0f);
        right.assign (512, 1.0f);
        float* channels[] = { left.data(), right.data() };
        engine.process (channels, 2, 512);
    }
    CHECK_THAT (left.back(), WithinAbs (1.0f, 1.0e-5f));
    CHECK_THAT (right.back(), WithinAbs (0.0f, 1.0e-5f));
}

namespace
{
// Plays seconds of steady white noise at 0.25 peak through engine; returns the output's and the input's mean square
// over the last second.
std::pair<double, double> playNoise (delay1::Engine& engine, double seconds)
{
    std::mt19937 random (7);
    std::uniform_real_distribution<float> noise (-0.25f, 0.25f);
    const int blocks = static_cast<int> (seconds * 48000.0 / 512.0);
    const int lastSecond = blocks - static_cast<int> (48000.0 / 512.0);
    double out = 0.0, in = 0.0;
    std::vector<float> left (512), right (512);
    for (int block = 0; block < blocks; ++block)
    {
        for (size_t i = 0; i < 512; ++i)
        {
            left[i] = noise (random);
            right[i] = noise (random);
            if (block >= lastSecond)
                in += 0.5 * (left[i] * left[i] + right[i] * right[i]);
        }
        float* channels[] = { left.data(), right.data() };
        engine.process (channels, 2, 512);
        if (block >= lastSecond)
            for (size_t i = 0; i < 512; ++i)
                out += 0.5 * (left[i] * left[i] + right[i] * right[i]);
    }
    return { out, in };
}
} // namespace

TEST_CASE ("Auto Gain is off by default, brings the output back to the input's loudness, and holds off under Global Bypass")
{
    CHECK_FALSE (delay1::Settings {}.autoGain);

    // At Mix 50% with no Feedback, the dry noise and its one echo, each at half, play about 3 dB under the input.
    delay1::Engine plain;
    plain.setSettings ({ .feedback = 0.0, .mix = 0.5 });
    plain.prepare (48000.0, 512, 2);
    const auto [plainOut, plainIn] = playNoise (plain, 4.0);
    const double plainDb = 10.0 * std::log10 (plainOut / plainIn);
    CHECK (plainDb < -2.0);

    // With Auto Gain on, within 1 dB.
    delay1::Engine engine;
    engine.setSettings ({ .feedback = 0.0, .mix = 0.5, .autoGain = true });
    engine.prepare (48000.0, 512, 2);
    const auto [out, in] = playNoise (engine, 12.0);
    CHECK (std::abs (10.0 * std::log10 (out / in)) < 1.0);
    CHECK (engine.autoGainDb() > 2.0);

    // Under Global Bypass the Output section changes nothing: the dry input at unity.
    delay1::Engine bypassed;
    bypassed.setSettings ({ .mix = 0.0, .autoGain = true, .globalBypass = true });
    bypassed.prepare (48000.0, 512, 2);
    CHECK_THAT (playOnes (bypassed, 20), WithinAbs (1.0f, 1.0e-6f));
    CHECK (bypassed.autoGainDb() == 0.0);
}
