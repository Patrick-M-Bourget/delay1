// What the Engine does with a NaN or infinite input sample, which a host can send: it plays as silence, and the
// samples after it play as they would have, so one bad sample is never heard as more than a moment of silence, and
// never gets into the feedback loop, where it would make every echo after it NaN.

#include "delay1/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <limits>
#include <vector>

TEST_CASE ("A NaN or infinite input sample plays as silence, and the samples after it play as before")
{
    constexpr int blockSize = 64;
    delay1::Engine engine;
    // Mix at 0%, so the output is the dry input alone.
    engine.setSettings ({ .mix = 0.0, .outputGainDb = 0.0 });
    engine.prepare (48000.0, blockSize, 2);

    std::vector<float> left (blockSize, 0.5f), right (blockSize, -0.5f);
    left[3] = std::numeric_limits<float>::quiet_NaN();
    right[5] = std::numeric_limits<float>::infinity();
    right[6] = -std::numeric_limits<float>::infinity();
    float* channels[] = { left.data(), right.data() };
    engine.process (channels, 2, blockSize);

    CHECK (left[3] == 0.0f);
    CHECK (right[5] == 0.0f);
    CHECK (right[6] == 0.0f);
    // At Mix 0% and 0 dB, so every other sample comes out as it went in.
    for (int i = 0; i < blockSize; ++i)
    {
        INFO ("sample " << i);
        CHECK (std::isfinite (left[static_cast<std::size_t> (i)]));
        CHECK (std::isfinite (right[static_cast<std::size_t> (i)]));
        if (i != 3)
            CHECK (left[static_cast<std::size_t> (i)] == 0.5f);
        if (i != 5 && i != 6)
            CHECK (right[static_cast<std::size_t> (i)] == -0.5f);
    }
}

TEST_CASE ("A NaN or infinite input sample never reaches the repeats, even with Feedback at 100% or more")
{
    const double feedback = GENERATE (1.0, 2.0);
    constexpr int blockSize = 64;
    delay1::Engine engine;
    engine.setSettings ({ .sync = false, .timeLeftMs = 10.0, .feedback = feedback, .mix = 1.0 });
    engine.prepare (48000.0, blockSize, 2);

    std::vector<float> left (blockSize), right (blockSize);
    float* channels[] = { left.data(), right.data() };
    for (int block = 0; block < 48000 / blockSize; ++block)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            left[static_cast<std::size_t> (i)] = 0.25f * static_cast<float> (std::sin (0.05 * (block * blockSize + i)));
            right[static_cast<std::size_t> (i)] = left[static_cast<std::size_t> (i)];
        }
        if (block == 3)
        {
            left[7] = std::numeric_limits<float>::quiet_NaN();
            right[9] = -std::numeric_limits<float>::infinity();
        }
        engine.process (channels, 2, blockSize);
        for (int i = 0; i < blockSize; ++i)
        {
            REQUIRE (std::isfinite (left[static_cast<std::size_t> (i)]));
            REQUIRE (std::isfinite (right[static_cast<std::size_t> (i)]));
        }
    }
}

TEST_CASE ("A NaN or infinite Sidechain sample is heard as silence by Duck and the Gate, and the output stays as it would be")
{
    // Duck at 100% and the Gate on, both keyed from the Sidechain, over 10 ms echoes. One engine's Sidechain has a NaN and
    // an infinity in its fourth block; the other's has silence there. Both must play the same, finite throughout. A third,
    // with a silent Sidechain, shows the key is heard at all: its output differs.
    constexpr int blockSize = 64;
    const delay1::Settings settings { .sync = false, .timeLeftMs = 10.0, .feedback = 0.5, .mix = 1.0, .duck = 1.0, .gateOn = true,
                                      .gateThresholdDb = -30.0, .keySource = delay1::KeySource::sidechain };
    delay1::Engine bad, clean, unkeyed;
    for (auto* engine : { &bad, &clean, &unkeyed })
    {
        engine->setSettings (settings);
        engine->prepare (48000.0, blockSize, 2);
    }

    std::vector<float> badLeft (blockSize), badRight (blockSize), cleanLeft (blockSize), cleanRight (blockSize);
    std::vector<float> badKey (blockSize), cleanKey (blockSize), silentKey (blockSize, 0.0f);
    std::vector<float> unkeyedLeft (blockSize), unkeyedRight (blockSize);
    bool keyHeard = false;
    for (int block = 0; block < 24000 / blockSize; ++block)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            const auto n = static_cast<double> (block * blockSize + i);
            const auto s = static_cast<std::size_t> (i);
            badLeft[s] = badRight[s] = cleanLeft[s] = cleanRight[s] = unkeyedLeft[s] = unkeyedRight[s] = 0.25f * static_cast<float> (std::sin (0.05 * n));
            // A key that plays loud for the first quarter of each 0.1 s, so Duck and the Gate both move.
            badKey[s] = cleanKey[s] = std::fmod (n, 4800.0) < 1200.0 ? 0.5f * static_cast<float> (std::sin (0.01 * n)) : 0.0f;
        }
        if (block == 3)
        {
            badKey[7] = std::numeric_limits<float>::quiet_NaN();
            badKey[9] = std::numeric_limits<float>::infinity();
            cleanKey[7] = cleanKey[9] = 0.0f;
        }
        float* badMain[] = { badLeft.data(), badRight.data() };
        float* cleanMain[] = { cleanLeft.data(), cleanRight.data() };
        const float* badKeyChannels[] = { badKey.data() };
        const float* cleanKeyChannels[] = { cleanKey.data() };
        const delay1::ConstAudioBlock badSidechain { badKeyChannels, 1, blockSize };
        const delay1::ConstAudioBlock cleanSidechain { cleanKeyChannels, 1, blockSize };
        float* unkeyedMain[] = { unkeyedLeft.data(), unkeyedRight.data() };
        const float* silentKeyChannels[] = { silentKey.data() };
        const delay1::ConstAudioBlock silentSidechain { silentKeyChannels, 1, blockSize };
        bad.process ({ badMain, 2, blockSize }, &badSidechain);
        clean.process ({ cleanMain, 2, blockSize }, &cleanSidechain);
        unkeyed.process ({ unkeyedMain, 2, blockSize }, &silentSidechain);
        for (int i = 0; i < blockSize; ++i)
        {
            const auto s = static_cast<std::size_t> (i);
            INFO ("block " << block << ", sample " << i);
            REQUIRE (std::isfinite (badLeft[s]));
            REQUIRE (std::isfinite (badRight[s]));
            REQUIRE (badLeft[s] == cleanLeft[s]);
            REQUIRE (badRight[s] == cleanRight[s]);
            keyHeard = keyHeard || cleanLeft[s] != unkeyedLeft[s];
        }
    }
    CHECK (keyHeard);
}
