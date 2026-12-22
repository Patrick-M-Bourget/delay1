// Duck and the Gate (the spec's Tests): Duck 0 and Gate Off leave the wet bit for bit; a loud key lowers the wet by up
// to 24 dB; with the Gate on, the repeats close once the key drops under Gate Threshold, without clicks, and play while
// it is over; Key Source Sidechain listens to the Sidechain only, and with none connected Duck doesn't duck and the Gate
// stays open. Neither touches what is fed back.

#include "delay1/Engine.h"

#include <plugkit/test/Measure.h>
#include <plugkit/test/Signals.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

namespace
{

using plugkit::test::Channels;

constexpr double sampleRate = 48000.0;

// A clean, all-wet echo at 100 ms: no Wow, no Drive, both cuts off, Sync off.
delay1::Settings echo (double feedback = 0.0)
{
    return { .style = delay1::Style::clean,
             .sync = false,
             .timeLeftMs = 100.0,
             .timeRightMs = 100.0,
             .feedback = feedback,
             .mix = 1.0,
             .wow = 0.0,
             .lowCutHz = 0.0,
             .toneHz = 0.0 };
}

Channels tone (int samples, float level, double hz = 220.0)
{
    Channels audio (2, std::vector<float> (static_cast<std::size_t> (samples)));
    for (auto& channel : audio)
        for (int i = 0; i < samples; ++i)
            channel[static_cast<std::size_t> (i)] = level * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * i / sampleRate));
    return audio;
}

// Plays audio through engine in blocks of 512, the Sidechain's matching samples beside it (or none).
void play (delay1::Engine& engine, Channels& audio, const Channels* sidechain = nullptr)
{
    const int length = static_cast<int> (audio[0].size());
    for (int start = 0; start < length; start += 512)
    {
        const int n = std::min (512, length - start);
        std::vector<float*> main { audio[0].data() + start, audio[1].data() + start };
        std::vector<const float*> key;
        if (sidechain != nullptr)
            for (const auto& channel : *sidechain)
                key.push_back (channel.data() + start);
        const plugkit::ConstAudioBlock keyBlock { key.data(), static_cast<int> (key.size()), n };
        engine.process ({ main.data(), 2, n }, sidechain != nullptr ? &keyBlock : nullptr);
    }
}

std::unique_ptr<delay1::Engine> prepared (const delay1::Settings& settings)
{
    auto engine = std::make_unique<delay1::Engine>();
    engine->setSettings (settings);
    engine->prepare (sampleRate, 512, 2);
    return engine;
}

float peak (const std::vector<float>& samples, std::size_t from, std::size_t to)
{
    float most = 0.0f;
    for (auto i = from; i < std::min (to, samples.size()); ++i)
        most = std::max (most, std::abs (samples[i]));
    return most;
}

double rms (const std::vector<float>& samples, std::size_t from, std::size_t to)
{
    double sum = 0.0;
    for (auto i = from; i < to; ++i)
        sum += static_cast<double> (samples[i]) * samples[i];
    return std::sqrt (sum / static_cast<double> (to - from));
}

} // namespace

TEST_CASE ("Duck 0 and Gate Off leave the wet bit for bit, whatever the key does")
{
    auto settings = echo (0.6);
    settings.mix = 0.5;
    auto keyed = settings;
    keyed.keySource = delay1::KeySource::sidechain;
    auto plainEngine = prepared (settings), keyedEngine = prepared (keyed);
    auto a = plugkit::test::noise (2, 48000, 9);
    auto b = a;
    const auto loud = tone (48000, 0.9f);
    play (*plainEngine, a);
    play (*keyedEngine, b, &loud);
    CHECK (a == b);
}

TEST_CASE ("A loud key lowers the wet by Duck's share of 24 dB, and a quiet one not at all")
{
    for (const double duck : { 0.25, 0.5, 1.0 })
    {
        CAPTURE (duck);
        auto settings = echo();
        auto ducked = settings;
        ducked.duck = duck;
        auto plainEngine = prepared (settings), duckedEngine = prepared (ducked);
        // A steady key at −6 dBFS, over Duck Full: the whole of Duck's depth once it settles.
        auto a = tone (48000, 0.5f), b = a;
        play (*plainEngine, a);
        play (*duckedEngine, b);
        const double loweredDb = 20.0 * std::log10 (rms (b[0], 24000, 48000) / rms (a[0], 24000, 48000));
        CHECK (std::abs (loweredDb + duck * delay1::Engine::fullDuckDb) < 0.5);

        // A key at −60 dBFS, under Duck Floor: nothing.
        auto quietA = tone (48000, 0.001f), quietB = quietA;
        auto quietPlain = prepared (settings), quietDucked = prepared (ducked);
        play (*quietPlain, quietA);
        play (*quietDucked, quietB);
        CHECK (std::abs (20.0 * std::log10 (rms (quietB[0], 24000, 48000) / rms (quietA[0], 24000, 48000))) < 0.01);
    }
}

TEST_CASE ("Duck lets the repeats back up once the key stops, and never ducks what is fed back")
{
    auto settings = echo (0.7);
    settings.duck = 1.0;
    auto engine = prepared (settings);
    auto plainEngine = prepared (echo (0.7));
    // A tone for half a second, then two seconds of silence: the repeats in the silence come back to their level.
    auto audio = tone (120000, 0.5f);
    std::fill (audio[0].begin() + 24000, audio[0].end(), 0.0f);
    std::fill (audio[1].begin() + 24000, audio[1].end(), 0.0f);
    auto reference = audio;
    play (*engine, audio);
    play (*plainEngine, reference);
    // Well after Duck's release (250 ms), the repeats match the unducked ones: the loop held them at full level.
    const double laterDb = 20.0 * std::log10 (rms (audio[0], 108000, 120000) / rms (reference[0], 108000, 120000));
    CHECK (std::abs (laterDb) < 0.1);
}

TEST_CASE ("With the Gate on, the repeats play while the key is over Gate Threshold and close once it drops under")
{
    auto settings = echo (0.8);
    settings.gateOn = true;
    settings.gateThresholdDb = -30.0;
    settings.gateReleaseMs = 100.0;
    auto gated = prepared (settings);
    auto open = prepared (echo (0.8));
    // A tone for half a second, faded out over 20 ms so its repeats end without a click of their own, then silence.
    auto audio = tone (96000, 0.5f, 1000.0);
    for (auto& channel : audio)
        for (std::size_t i = 23040; i < channel.size(); ++i)
            channel[i] *= i < 24000 ? static_cast<float> (24000 - i) / 960.0f : 0.0f;
    auto reference = audio;
    play (*gated, audio);
    play (*open, reference);
    // While the key plays, the repeats come through as they would ungated.
    CHECK (std::abs (20.0 * std::log10 (rms (audio[0], 12000, 24000) / rms (reference[0], 12000, 24000))) < 0.1);
    // Once it stops, the ungated repeats ring on and the gated ones fall silent after Gate Hold and Gate Release.
    CHECK (peak (reference[0], 48000, 96000) > 0.05f);
    CHECK (peak (audio[0], 48000, 96000) < 1.0e-6f);
    // And they close without a click, by the measure plugkit's own wet Gate test uses (a 1 kHz tone).
    CHECK (plugkit::test::discontinuity (audio, 1000.0, sampleRate, 24000) < plugkit::test::clickLimit);
}

TEST_CASE ("Key Source Sidechain: the Sidechain keys Duck and the Gate, stereo or mono, and with none connected Duck doesn't duck and the Gate stays open")
{
    auto settings = echo (0.5);
    settings.keySource = delay1::KeySource::sidechain;
    settings.duck = 1.0;
    settings.gateOn = true;
    settings.gateThresholdDb = -30.0;

    // No Sidechain: the same as Duck 0 and Gate Off, bit for bit.
    auto none = prepared (settings);
    auto off = prepared (echo (0.5));
    auto a = tone (48000, 0.5f), b = a;
    play (*none, a);
    play (*off, b);
    CHECK (a == b);

    // A silent Sidechain closes the Gate: the input alone, however loud, doesn't open it.
    const Channels silent (2, std::vector<float> (48000));
    auto closed = prepared (settings);
    auto c = tone (48000, 0.5f);
    play (*closed, c, &silent);
    CHECK (peak (c[0], 24000, 48000) < 1.0e-6f);

    // A loud Sidechain, stereo or mono, opens the Gate and ducks the repeats by 24 dB.
    for (const int keyChannels : { 2, 1 })
    {
        CAPTURE (keyChannels);
        const auto key = tone (48000, 0.5f, 90.0);
        Channels loud;
        for (int ch = 0; ch < keyChannels; ++ch)
            loud.push_back (key[0]);
        auto keyed = prepared (settings);
        auto d = tone (48000, 0.5f), e = d;
        play (*keyed, d, &loud);
        auto reference = prepared (echo (0.5));
        play (*reference, e);
        CHECK (std::abs (20.0 * std::log10 (rms (d[0], 24000, 48000) / rms (e[0], 24000, 48000)) + 24.0) < 0.5);
    }
}

TEST_CASE ("Gate Hold follows transport independently of Time Sync, with the manual duration preserved")
{
    auto levelAfterKey = [] (bool sync, double bpm, double holdMs) {
        auto settings = echo (0.8);
        settings.gateOn = true;
        settings.gateReleaseMs = 10.0;
        settings.gateHoldSync = sync;
        settings.gateHoldMs = holdMs;
        auto engine = prepared (settings);
        plugkit::Transport transport;
        transport.bpm = bpm;
        engine->setTransport (transport);
        auto audio = tone (48000, 0.5f);
        for (auto& channel : audio)
            std::fill (channel.begin() + 24000, channel.end(), 0.0f);
        play (*engine, audio);
        return peak (audio[0], 42240, 43200); // 380–400 ms into the tail.
    };
    CHECK (levelAfterKey (false, 60, 10) < 1.0e-5f);
    CHECK (levelAfterKey (false, 120, 500) > 0.05f);
    CHECK (levelAfterKey (true, 60, 10) > 0.05f); // Eighth note, 500 ms.
    CHECK (levelAfterKey (true, 120, 500) < 1.0e-5f);
}

TEST_CASE ("Key Listen follows trimmed Input and External, leaves echoes running and yields to bypass")
{
    auto settings = echo (0.5);
    settings.inputGainDb = -6.020599913;
    auto engine = prepared (settings);
    auto reference = prepared (settings);
    engine->setKeyListen (true);
    const auto external = tone (24000, 0.75f, 440.0);
    auto render = [&] (bool connected = true) {
        auto audio = tone (24000, 0.5f);
        engine->setSettings (settings);
        play (*engine, audio, connected ? &external : nullptr);
        return audio;
    };
    auto input = render();
    CHECK (std::abs (peak (input[0], 18000, 24000) - 0.25f) < 1.0e-4f);
    settings.keySource = delay1::KeySource::sidechain;
    auto side = render();
    CHECK (std::equal (side[0].begin() + 18000, side[0].end(), external[0].begin() + 18000));
    CHECK (peak (render (false)[0], 18000, 24000) == 0.0f);
    engine->setKeyListen (false);
    auto released = render();
    for (int block = 0; block < 4; ++block)
    {
        auto audio = tone (24000, 0.5f);
        play (*reference, audio);
        if (block == 3)
            CHECK (std::equal (released[0].begin() + 18000, released[0].end(), audio[0].begin() + 18000));
    }
    engine->setKeyListen (true);
    settings.globalBypass = true;
    settings.mix = 0.0;
    auto bypassed = render();
    CHECK (std::abs (peak (bypassed[0], 18000, 24000) - 0.5f) < 1.0e-4f);
}
