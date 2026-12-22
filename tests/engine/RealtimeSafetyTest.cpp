#include "delay1/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <plugkit/test/AllocationGuard.h>

#include <vector>

TEST_CASE ("Engine does not allocate while processing or taking new settings and transports")
{
    constexpr int blockSize = 512;
    delay1::Engine engine;
    engine.prepare (48000.0, blockSize, 2);
    std::vector<float> left (blockSize, 0.5f), right (blockSize, -0.5f);
    float* channels[] = { left.data(), right.data() };

    plugkit::test::AllocationGuard guard;
    for (int block = 0; block < 64; ++block)
    {
        // Every setting moving every block, and blocks of every length.
        delay1::Settings settings;
        settings.style = delay1::styles[static_cast<std::size_t> (block % 4)];
        settings.delayMode = delay1::delayModes[static_cast<std::size_t> (block % 3)];
        settings.sync = block % 2 == 0;
        settings.noteLeft = plugkit::noteValueAt (block % delay1::noteValueCount, delay1::noteValueCount);
        settings.timeLeftMs = 1.0 + 97.0 * block;
        settings.timeRightMs = 4000.0 - 31.0 * block;
        settings.feedback = 0.03 * block;
        settings.mix = (block % 11) / 10.0;
        settings.driveDb = block % 25;
        settings.wow = (block % 7) / 6.0;
        settings.lowCutHz = block % 3 == 0 ? 0.0 : 20.0 * block;
        settings.toneHz = block % 4 == 0 ? 0.0 : 1000.0 + 250.0 * block;
        settings.width = (block % 5) / 4.0;
        settings.freeze = block % 9 > 5;
        settings.feelMs = block % 41 - 20.0;
        settings.spreadMs = block % 26;
        settings.timeChange = delay1::timeChanges[static_cast<std::size_t> (block % 3)];
        settings.output = { .gainDb = 3.0 * (block % 17) - 24.0, .pan = (block % 3) - 1.0, .phaseInvert = block % 7 == 1 };
        settings.autoGain = block % 4 == 1;
        settings.globalBypass = block % 5 == 4;
        settings.gateOn = block % 2 == 0;
        settings.gateHoldSync = block % 3 == 0;
        settings.gateAuto = block % 4 == 0;
        settings.gateHoldMs = 10.0 + 15.0 * block;
        engine.setKeyListen (block % 5 == 1);
        engine.setSettings (settings);
        plugkit::Transport transport;
        transport.bpm = 60.0 + block;
        transport.playing = true;
        transport.ppqPosition = 0.25 * block;
        engine.setTransport (transport);
        engine.process (channels, 2, block % 3 == 0 ? blockSize : 1 + (block * 37) % blockSize);
    }

    REQUIRE (guard.allocations() == 0);
}
