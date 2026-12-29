// The delay itself, from its settings to what it plays: echoes land where Time, Sync, Feel and Spread put them at
// every sample rate, Ping-Pong bounces, Diffuse smears them, Freeze holds the repeats, the loop stays bounded at any Feedback and Drive, and
// changing any setting while it plays makes no click. Duck and the Gate are DuckGateTest.cpp's.

#include "delay1/Engine.h"
#include "delay1/Tap.h"
#include "plugkit/Svf.h"

#include <plugkit/test/Measure.h>
#include <plugkit/test/Signals.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace
{

using plugkit::test::Channels;

// A delay that plays its echo as it went in: Clean, no Wow, no Drive, both cuts off, Sync off, all wet.
delay1::Settings plain (double timeMs, double feedback = 0.0)
{
    return { .style = delay1::Style::clean,
             .sync = false,
             .timeLeftMs = timeMs,
             .timeRightMs = timeMs,
             .feedback = feedback,
             .mix = 1.0,
             .wow = 0.0,
             .lowCutHz = 0.0,
             .toneHz = 0.0 };
}

void play (delay1::Engine& engine, Channels& audio, const std::vector<int>& blocks = { 512 })
{
    plugkit::test::processInBlocks ([&engine] (float* const* channels, int numChannels, int numSamples)
                                    { engine.process (channels, numChannels, numSamples); },
                                    audio,
                                    blocks);
}

std::size_t loudestAt (const std::vector<float>& samples, std::size_t from = 0, std::size_t to = 0)
{
    if (to == 0 || to > samples.size())
        to = samples.size();
    std::size_t at = from;
    for (auto i = from; i < to; ++i)
        if (std::abs (samples[i]) > std::abs (samples[at]))
            at = i;
    return at;
}

plugkit::Transport at (double bpm)
{
    plugkit::Transport transport;
    transport.bpm = bpm;
    return transport;
}

} // namespace

TEST_CASE ("Mix at 0% plays the input bit for bit, whatever the repeats are doing")
{
    const auto style = GENERATE (delay1::Style::clean, delay1::Style::tape, delay1::Style::analog, delay1::Style::loFi);
    delay1::Settings settings { .style = style, .feedback = 0.9, .mix = 0.0, .driveDb = 12.0, .wow = 1.0, .width = 0.3 };
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);
    const auto input = plugkit::test::noise (2, 48000, 7);
    auto audio = input;
    for (const auto& blocks : plugkit::test::blockCuts())
    {
        audio = input;
        play (engine, audio, blocks);
        REQUIRE (audio == input);
    }
}

TEST_CASE ("The echo lands Time after the input, at every sample rate")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0);
    const double timeMs = GENERATE (1.0, 100.0, 4000.0);
    INFO ("at " << sampleRate << " Hz, " << timeMs << " ms");
    delay1::Engine engine;
    engine.setSettings (plain (timeMs));
    engine.prepare (sampleRate, 512, 2);

    const double exact = timeMs / 1000.0 * sampleRate;
    const auto delay = static_cast<std::size_t> (std::lround (exact));
    const auto length = static_cast<int> (delay + 1000);
    Channels audio { plugkit::test::impulse (length, 10), plugkit::test::impulse (length, 10) };
    play (engine, audio);
    for (const auto& channel : audio)
    {
        CHECK (loudestAt (channel) == 10 + delay);
        // A whole number of samples plays the impulse as it was; a fraction spreads it over the samples around.
        if (exact == std::round (exact))
            CHECK (std::abs (channel[10 + delay] - 1.0f) < 0.02f);
        else
            CHECK (std::abs (channel[10 + delay]) > 0.5f);
        CHECK (channel[10] == 0.0f);
    }
}

TEST_CASE ("A fixed whole Left tap in Dual keeps the fractional Right tap and its time changes")
{
    const auto change = GENERATE (delay1::TimeChange::glide, delay1::TimeChange::jump);
    auto settings = plain (10.0);
    settings.delayMode = delay1::DelayMode::dual;
    settings.timeChange = change;
    settings.timeRightMs = 12.125;
    auto reference = settings;
    reference.timeLeftMs = settings.timeRightMs;
    delay1::Engine stereo, mono;
    stereo.setSettings (settings);
    mono.setSettings (reference);
    stereo.prepare (44100.0, 512, 2);
    mono.prepare (44100.0, 512, 1);
    for (const double ms : { 12.125, 20.0, 13.75 })
    {
        settings.timeRightMs = reference.timeLeftMs = ms;
        stereo.setSettings (settings);
        mono.setSettings (reference);
        auto input = plugkit::test::noise (2, 125000, 31);
        Channels right { input[1] };
        play (stereo, input, { 37, 512 });
        play (mono, right, { 128 });
        REQUIRE (input[1] == right[0]);
    }
}

TEST_CASE ("Sync sets Time from the Note Value and the host's tempo, 120 BPM when the host gives none")
{
    delay1::Settings settings = plain (100.0);
    settings.sync = true;
    settings.noteLeft = { plugkit::NoteLength::eighth, plugkit::NoteFeel::dotted };
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);
    // A dotted 1/8 at 120 BPM is 375 ms.
    CHECK (std::abs (engine.targetDelaySamples (0) - 18000.0) < 1.0e-6);

    engine.setTransport (at (90.0));
    CHECK (std::abs (engine.targetDelaySamples (0) - 24000.0) < 1.0e-6);
    CHECK (std::abs (engine.targetDelaySamples (1) - 24000.0) < 1.0e-6);

    settings.noteLeft = { plugkit::NoteLength::quarter, plugkit::NoteFeel::triplet };
    engine.setSettings (settings);
    CHECK (std::abs (engine.targetDelaySamples (0) - 48000.0 * (2.0 / 3.0) * (60.0 / 90.0)) < 1.0e-6);
}

TEST_CASE ("Dual sets each side's time on its own; Single uses the left time on both")
{
    delay1::Settings settings = plain (100.0);
    settings.timeRightMs = 250.0;
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);
    CHECK (std::abs (engine.targetDelaySamples (0) - (4800.0)) < 1.0e-9);
    CHECK (std::abs (engine.targetDelaySamples (1) - (4800.0)) < 1.0e-9);

    settings.delayMode = delay1::DelayMode::dual;
    engine.setSettings (settings);
    CHECK (std::abs (engine.targetDelaySamples (0) - (4800.0)) < 1.0e-9);
    CHECK (std::abs (engine.targetDelaySamples (1) - (12000.0)) < 1.0e-9);
}

TEST_CASE ("Feel moves both sides later or earlier; Spread pulls them apart in Single")
{
    delay1::Settings settings = plain (100.0);
    settings.feelMs = 5.0;
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);
    CHECK (std::abs (engine.targetDelaySamples (0) - (4800.0 + 240.0)) < 1.0e-9);
    CHECK (std::abs (engine.targetDelaySamples (1) - (4800.0 + 240.0)) < 1.0e-9);

    settings.feelMs = -20.0;
    settings.spreadMs = 10.0;
    engine.setSettings (settings);
    CHECK (std::abs (engine.targetDelaySamples (0) - (4800.0 - 960.0 + 480.0)) < 1.0e-9);
    CHECK (std::abs (engine.targetDelaySamples (1) - (4800.0 - 960.0 - 480.0)) < 1.0e-9);

    // At the shortest time, Feel cannot pull the echo before the input.
    settings = plain (1.0);
    settings.feelMs = -20.0;
    engine.setSettings (settings);
    CHECK (engine.targetDelaySamples (0) >= 2.0);
}

TEST_CASE ("Ping-Pong sends the input to the left first, then bounces each repeat to the other side")
{
    delay1::Settings settings = plain (100.0, 0.5);
    settings.delayMode = delay1::DelayMode::pingPong;
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);

    constexpr std::size_t delay = 4800;
    Channels audio { plugkit::test::impulse (16000, 0), plugkit::test::impulse (16000, 0) };
    play (engine, audio);
    auto& left = audio[0];
    auto& right = audio[1];
    CHECK (loudestAt (left, 0, delay + delay / 2) == delay);
    CHECK (std::abs (left[delay] - 1.0f) < 0.02f);
    CHECK (std::abs (right[delay]) < 1.0e-6f);
    CHECK (loudestAt (right, delay + delay / 2, 2 * delay + delay / 2) == 2 * delay);
    CHECK (std::abs (right[2 * delay] - 0.5f) < 0.02f);
    CHECK (loudestAt (left, 2 * delay + delay / 2, 3 * delay + delay / 2) == 3 * delay);
}

TEST_CASE ("Start Side puts Ping-Pong's first echo on the right, and the bounce goes on from there")
{
    delay1::Settings settings = plain (100.0, 0.5);
    settings.delayMode = delay1::DelayMode::pingPong;
    settings.startSide = delay1::StartSide::right;
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);

    constexpr std::size_t delay = 4800;
    Channels audio { plugkit::test::impulse (16000, 0), plugkit::test::impulse (16000, 0) };
    play (engine, audio);
    CHECK (std::abs (audio[1][delay] - 1.0f) < 0.02f);
    CHECK (std::abs (audio[0][delay]) < 1.0e-6f);
    CHECK (std::abs (audio[0][2 * delay] - 0.5f) < 0.02f);
    CHECK (std::abs (audio[1][2 * delay]) < 1.0e-6f);
    CHECK (std::abs (audio[1][3 * delay] - 0.25f) < 0.02f);
}

TEST_CASE ("Cross sets how much of each Ping-Pong echo bounces: all of it at 100%, half at 50%, none at 0%")
{
    const double cross = GENERATE (0.0, 0.5, 1.0);
    delay1::Settings settings = plain (100.0, 0.5);
    settings.delayMode = delay1::DelayMode::pingPong;
    settings.cross = cross;
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);

    constexpr std::size_t delay = 4800;
    Channels audio { plugkit::test::impulse (16000, 0), plugkit::test::impulse (16000, 0) };
    play (engine, audio);
    CAPTURE (cross);
    // The first echo on the left; the second, Feedback of it, split between the sides by Cross.
    CHECK (std::abs (audio[0][delay] - 1.0f) < 0.02f);
    CHECK (std::abs (audio[1][2 * delay] - static_cast<float> (0.5 * cross)) < 0.02f);
    CHECK (std::abs (audio[0][2 * delay] - static_cast<float> (0.5 * (1.0 - cross))) < 0.02f);
    // Single and Dual never cross, whatever Cross is.
    for (const auto mode : { delay1::DelayMode::single, delay1::DelayMode::dual })
    {
        settings.delayMode = mode;
        delay1::Engine straight;
        straight.setSettings (settings);
        straight.prepare (48000.0, 512, 2);
        Channels left { plugkit::test::impulse (16000, 0), std::vector<float> (16000) };
        play (straight, left);
        CHECK (std::abs (left[1][2 * delay]) < 1.0e-6f);
    }
}

TEST_CASE ("Feedback sets how much of each repeat comes back")
{
    const double feedback = GENERATE (0.25, 0.5, 0.9);
    delay1::Engine engine;
    engine.setSettings (plain (50.0, feedback));
    engine.prepare (48000.0, 512, 2);
    constexpr std::size_t delay = 2400;
    Channels audio { plugkit::test::impulse (6 * delay, 0), plugkit::test::impulse (6 * delay, 0) };
    play (engine, audio);
    for (std::size_t repeat = 1; repeat < 5; ++repeat)
        CHECK (std::abs (audio[0][repeat * delay + delay] / audio[0][repeat * delay] - static_cast<float> (feedback)) < 0.01f);
}

TEST_CASE ("At any Feedback and Drive, every Style's repeats stay finite and bounded")
{
    const auto style = GENERATE (delay1::Style::clean, delay1::Style::tape, delay1::Style::analog, delay1::Style::loFi);
    const auto mode = GENERATE (delay1::DelayMode::single, delay1::DelayMode::dual, delay1::DelayMode::pingPong);
    const double diffuse = GENERATE (0.0, 1.0);
    const double pitch = GENERATE (0.0, 12.0);
    delay1::Engine engine;
    engine.setSettings ({ .style = style, .delayMode = mode, .sync = false, .timeLeftMs = 30.0, .timeRightMs = 45.0,
                          .feedback = 2.0, .mix = 1.0, .driveDb = 24.0, .wow = 1.0, .diffuse = diffuse, .pitchSemitones = pitch,
                          .lowCutHz = 0.0, .toneHz = 0.0 });
    engine.prepare (48000.0, 512, 2);
    auto audio = plugkit::test::noise (2, 4 * 48000, 3);
    play (engine, audio);
    double peak = 0.0;
    for (const auto& channel : audio)
        for (const float sample : channel)
        {
            REQUIRE (std::isfinite (sample));
            peak = std::max (peak, static_cast<double> (std::abs (sample)));
        }
    // The loop's soft limit holds each repeat to 2, Feedback brings back at most twice that and the input adds 1; the
    // read between two samples can overshoot by a quarter at most (Hermite).
    INFO (delay1::styleName (style) << ", mode " << static_cast<int> (mode) << ", Diffuse " << diffuse << ", Pitch " << pitch << ", peak " << peak);
    CHECK (peak <= 1.25 * (2.0 * 2.0 + 1.0));
}

TEST_CASE ("Diffuse smears each repeat after the first into a wash, and leaves its level")
{
    constexpr std::size_t delay = 2400; // 50 ms at 48 kHz
    const auto render = [] (double diffuse)
    {
        auto settings = plain (50.0, 0.5);
        settings.diffuse = diffuse;
        delay1::Engine engine;
        engine.setSettings (settings);
        engine.prepare (48000.0, 512, 2);
        Channels audio { plugkit::test::impulse (4 * delay, 0), plugkit::test::impulse (4 * delay, 0) };
        play (engine, audio);
        return audio;
    };
    const auto crisp = render (0.0);
    const auto washed = render (1.0);
    const auto energy = [] (const std::vector<float>& samples, std::size_t from, std::size_t to)
    {
        double sum = 0.0;
        for (auto i = from; i < to; ++i)
            sum += static_cast<double> (samples[i]) * static_cast<double> (samples[i]);
        return sum;
    };
    for (std::size_t ch = 0; ch < 2; ++ch)
    {
        CAPTURE (ch);
        // The first repeat has not been round the loop yet: as crisp as ever.
        CHECK (washed[ch][delay] == crisp[ch][delay]);
        // The second comes back spread over many samples around its time (the Diffuser's stages delay by about 30 ms
        // in all, and it reads that much early), its peak well down, with about the energy it had (its allpass stages
        // pass every frequency at its level).
        const auto from = 2 * delay - 1600, to = 3 * delay - 1600;
        CHECK (std::abs (crisp[ch][2 * delay]) > 0.45f);
        CHECK (std::abs (washed[ch][loudestAt (washed[ch], from, to)]) < 0.5f * std::abs (crisp[ch][2 * delay]));
        const double ratio = energy (washed[ch], from, to) / energy (crisp[ch], from, to);
        CHECK (ratio > 0.5);
        CHECK (ratio < 1.5);
    }
    // Each side washes its own way, so the repeats come back decorrelated.
    CHECK (washed[0] != washed[1]);
    // A touch of Diffuse keeps each repeat on its time: the chain's delay is read early to make up for it.
    const auto touched = render (0.05);
    for (std::size_t ch = 0; ch < 2; ++ch)
        for (std::size_t repeat = 2; repeat <= 3; ++repeat)
        {
            CAPTURE (ch, repeat);
            const auto peak = loudestAt (touched[ch], repeat * delay - 1600, repeat * delay + 800);
            CHECK (std::max (peak, repeat * delay) - std::min (peak, repeat * delay) <= 2);
        }
}

TEST_CASE ("Diffuse at 0% is skipped once it has faded out: the loop plays bit for bit as without it")
{
    auto settings = plain (30.0, 0.7);
    settings.style = delay1::Style::tape;
    settings.wow = 0.0;
    delay1::Engine fresh, turned;
    fresh.setSettings (settings);
    fresh.prepare (48000.0, 512, 2);
    turned.setSettings (settings);
    turned.prepare (48000.0, 512, 2);
    // Diffuse up and back down while nothing plays, then a second of silence for it to fade out and stop.
    settings.diffuse = 0.8;
    turned.setSettings (settings);
    Channels silence { std::vector<float> (24000), std::vector<float> (24000) };
    play (turned, silence);
    settings.diffuse = 0.0;
    turned.setSettings (settings);
    silence = { std::vector<float> (48000), std::vector<float> (48000) };
    play (turned, silence);

    const auto input = plugkit::test::noise (2, 48000, 11);
    auto expected = input, played = input;
    play (fresh, expected);
    play (turned, played);
    CHECK (played == expected);
}

namespace
{
// A burst's pitch, in Hz, from its zero crossings between from and to (in samples), and its energy's centre in time.
double pitchOf (const std::vector<float>& samples, std::size_t from, std::size_t to, double sampleRate)
{
    double first = -1.0, last = -1.0;
    int crossings = 0;
    for (auto i = from + 1; i < to; ++i)
        if ((samples[i - 1] < 0.0f) != (samples[i] < 0.0f) && std::abs (samples[i]) + std::abs (samples[i - 1]) > 1.0e-4f)
        {
            const double at = static_cast<double> (i - 1) + samples[i - 1] / (samples[i - 1] - samples[i]);
            if (first < 0.0)
                first = at;
            last = at;
            ++crossings;
        }
    return crossings < 3 ? 0.0 : 0.5 * (crossings - 1) * sampleRate / (last - first);
}

double energyCentre (const std::vector<float>& samples, std::size_t from, std::size_t to)
{
    double sum = 0.0, weighted = 0.0;
    for (auto i = from; i < to; ++i)
    {
        const double e = static_cast<double> (samples[i]) * static_cast<double> (samples[i]);
        sum += e;
        weighted += e * static_cast<double> (i);
    }
    return sum > 0.0 ? weighted / sum : 0.0;
}

// A 440 Hz burst, 80 ms long, at 48 kHz, through plain (300 ms, 50%) with Pitch at semitones, in the loop or out, and
// with Pitch Mirror on or off.
Channels pitched (double semitones, bool inLoop, bool mirror = false)
{
    auto settings = plain (300.0, 0.5);
    settings.pitchSemitones = semitones;
    settings.pitchInLoop = inLoop;
    settings.pitchMirror = mirror;
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);
    auto burst = plugkit::test::sine (440.0, -6.0, 48000.0, 3840);
    burst.resize (48000);
    Channels audio { burst, burst };
    play (engine, audio);
    return audio;
}
} // namespace

TEST_CASE ("Pitch in the loop shifts each repeat again; out of it, every echo heard once, each on its time")
{
    constexpr std::size_t delay = 14400; // 300 ms
    const auto windowOf = [] (std::size_t repeat) { return std::pair { repeat * delay + 960, repeat * delay + 2880 }; };
    const auto plainAudio = pitched (0.0, true);
    const auto inLoop = pitched (12.0, true);
    const auto outOfLoop = pitched (12.0, false);
    const auto down = pitched (-12.0, true);
    for (std::size_t repeat = 1; repeat <= 2; ++repeat)
    {
        CAPTURE (repeat);
        const auto [from, to] = windowOf (repeat);
        CHECK (std::abs (pitchOf (plainAudio[0], from, to, 48000.0) - 440.0) < 5.0);
        // In the loop: the first echo as it went in, the second an octave up (shifted once on its way round).
        CHECK (std::abs (pitchOf (inLoop[0], from, to, 48000.0) - (repeat == 1 ? 440.0 : 880.0)) < 10.0);
        CHECK (std::abs (pitchOf (down[0], from, to, 48000.0) - (repeat == 1 ? 440.0 : 220.0)) < 5.0);
        // Out of it: each echo heard an octave up, once.
        CHECK (std::abs (pitchOf (outOfLoop[0], from, to, 48000.0) - 880.0) < 10.0);
        // Each lands within 5 ms of where the plain echo does: the shifter's lag is read early.
        const auto [a, b] = std::pair { repeat * delay - 2400, repeat * delay + 6240 };
        const double centre = energyCentre (plainAudio[0], a, b);
        CHECK (std::abs (energyCentre (outOfLoop[0], a, b) - centre) < 240.0);
        CHECK (std::abs (energyCentre (inLoop[0], a, b) - centre) < 240.0);
    }
}

TEST_CASE ("Pitch Mirror shifts Right the other way, in the loop and out; off, both sides shift alike")
{
    constexpr std::size_t delay = 14400; // 300 ms
    const auto windowOf = [] (std::size_t repeat) { return std::pair { repeat * delay + 960, repeat * delay + 2880 }; };
    const auto alike = pitched (12.0, true);
    const auto inLoop = pitched (12.0, true, true);
    const auto outOfLoop = pitched (12.0, false, true);
    for (std::size_t repeat = 1; repeat <= 2; ++repeat)
    {
        CAPTURE (repeat);
        const auto [from, to] = windowOf (repeat);
        // Off: Right as Left.
        CHECK (std::abs (pitchOf (alike[1], from, to, 48000.0) - (repeat == 1 ? 440.0 : 880.0)) < 10.0);
        // In the loop: Left climbs an octave a pass, Right falls one.
        CHECK (std::abs (pitchOf (inLoop[0], from, to, 48000.0) - (repeat == 1 ? 440.0 : 880.0)) < 10.0);
        CHECK (std::abs (pitchOf (inLoop[1], from, to, 48000.0) - (repeat == 1 ? 440.0 : 220.0)) < 5.0);
        // Out of it: every echo heard on Left an octave up, on Right an octave down (read through the heads' crossfade,
        // which pulls this short window's estimate a few Hz off, well short of the 13 Hz to the next semitone).
        CHECK (std::abs (pitchOf (outOfLoop[0], from, to, 48000.0) - 880.0) < 10.0);
        CHECK (std::abs (pitchOf (outOfLoop[1], from, to, 48000.0) - 220.0) < 8.0);
    }
    // Left is the same with Mirror on or off.
    CHECK (inLoop[0] == alike[0]);
}

TEST_CASE ("Pitch at 0 semitones is skipped once it has faded out: the loop plays bit for bit as without it")
{
    const bool inLoop = GENERATE (true, false);
    auto settings = plain (30.0, 0.7);
    settings.style = delay1::Style::tape;
    settings.pitchInLoop = inLoop;
    delay1::Engine fresh, turned;
    fresh.setSettings (settings);
    fresh.prepare (48000.0, 512, 2);
    turned.setSettings (settings);
    turned.prepare (48000.0, 512, 2);
    settings.pitchSemitones = 7.0;
    turned.setSettings (settings);
    Channels silence { std::vector<float> (24000), std::vector<float> (24000) };
    play (turned, silence);
    settings.pitchSemitones = 0.0;
    turned.setSettings (settings);
    silence = { std::vector<float> (48000), std::vector<float> (48000) };
    play (turned, silence);

    const auto input = plugkit::test::noise (2, 48000, 13);
    auto expected = input, played = input;
    play (fresh, expected);
    play (turned, played);
    CHECK (played == expected);
}

TEST_CASE ("Taps play between the echoes at their fraction of Time, level and pan, and never feed back")
{
    // One tap at 25% of 100 ms, at half level, all the way left; no Feedback, so one echo and one tap.
    auto settings = plain (100.0, 0.0);
    settings.taps = true;
    settings.tapCount = 1;
    settings.tapList[0] = { 0.25, 0.5, -1.0 };
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);
    Channels audio { std::vector<float> (24000), std::vector<float> (24000) };
    audio[0][100] = audio[1][100] = 1.0f;
    play (engine, audio);
    // The tap 25 ms after the input, on the left only; the echo 100 ms after it on both.
    const auto tap = loudestAt (audio[0], 0, 100 + 2400);
    CHECK (tap == 100 + 1200);
    CHECK_THAT (audio[0][tap], Catch::Matchers::WithinAbs (0.5, 0.02));
    CHECK (std::abs (audio[1][tap]) < 1.0e-6f);
    CHECK (loudestAt (audio[1]) == 100 + 4800);
    // Nothing after the echo: the tap went nowhere back into the loop.
    float after = 0.0f;
    for (std::size_t i = 100 + 4800 + 100; i < audio[0].size(); ++i)
        after = std::max ({ after, std::abs (audio[0][i]), std::abs (audio[1][i]) });
    CHECK (after < 1.0e-6f);
}

TEST_CASE ("With Feedback the taps' pattern plays again between each pair of echoes, as the loop rings out")
{
    auto settings = plain (100.0, 0.5);
    settings.taps = true;
    settings.tapCount = 1;
    settings.tapList[0] = { 0.5, 1.0, 0.0 };
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);
    Channels audio { std::vector<float> (24000), std::vector<float> (24000) };
    audio[0][100] = audio[1][100] = 1.0f;
    play (engine, audio);
    // Halfway to the first echo, then halfway between the first and the second, at the first echo's level.
    CHECK (loudestAt (audio[0], 0, 100 + 4000) == 100 + 2400);
    const auto second = loudestAt (audio[0], 100 + 4800 + 1200, 100 + 4800 + 3600);
    CHECK (second == 100 + 4800 + 2400);
    CHECK_THAT (audio[0][second], Catch::Matchers::WithinAbs (0.5, 0.02));
}

TEST_CASE ("Taps off are skipped once faded out: the delay plays bit for bit as without them")
{
    auto settings = plain (30.0, 0.7);
    settings.style = delay1::Style::tape;
    delay1::Engine fresh, turned;
    fresh.setSettings (settings);
    fresh.prepare (48000.0, 512, 2);
    turned.setSettings (settings);
    turned.prepare (48000.0, 512, 2);
    // On, with a pattern, while nothing plays; then off, and a second for them to fade out and stop.
    settings.taps = true;
    settings.tapList = plugkit::tapPattern (plugkit::TapPattern::random, 6, 3);
    settings.tapCount = 6;
    turned.setSettings (settings);
    Channels silence { std::vector<float> (24000), std::vector<float> (24000) };
    play (turned, silence);
    settings.taps = false;
    turned.setSettings (settings);
    silence = { std::vector<float> (48000), std::vector<float> (48000) };
    play (turned, silence);

    const auto input = plugkit::test::noise (2, 48000, 12);
    auto expected = input, played = input;
    play (fresh, expected);
    play (turned, played);
    CHECK (played == expected);

    // On with Count 0 is the same as off.
    settings.taps = true;
    settings.tapCount = 0;
    delay1::Engine none;
    none.setSettings (settings);
    none.prepare (48000.0, 512, 2);
    delay1::Engine plainAgain;
    settings.taps = false;
    plainAgain.setSettings (settings);
    plainAgain.prepare (48000.0, 512, 2);
    auto again = input;
    expected = input;
    play (plainAgain, expected);
    play (none, again);
    CHECK (again == expected);
}

TEST_CASE ("Freeze repeats what is in the loop bit for bit, and lets no new input in")
{
    delay1::Settings settings = plain (100.0, 0.3);
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);
    auto audio = plugkit::test::noise (2, 48000, 11);
    play (engine, audio);

    settings.freeze = true;
    engine.setSettings (settings);
    audio = plugkit::test::noise (2, 3 * 48000, 12);
    play (engine, audio);
    constexpr std::size_t delay = 4800;
    // Once the fade into Freeze has settled, each repeat is the one before it.
    for (const auto& channel : audio)
    {
        CHECK (plugkit::test::samplePeak ({ channel }) > 0.1);
        for (std::size_t i = 48000; i < channel.size(); ++i)
            REQUIRE (channel[i] == channel[i - delay]);
    }
}

TEST_CASE ("Freeze and Global Bypass let the repeats ring on while the dry signal plays")
{
    delay1::Settings settings = plain (100.0, 0.5);
    settings.mix = 0.5;
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);
    constexpr std::size_t delay = 4800;
    Channels audio { plugkit::test::impulse (delay / 2, 0), plugkit::test::impulse (delay / 2, 0) };
    play (engine, audio);

    settings.globalBypass = true;
    engine.setSettings (settings);
    Channels rest { std::vector<float> (3 * delay), std::vector<float> (3 * delay) };
    play (engine, rest);
    // The first repeat, still at Mix's level, though Global Bypass came on before it.
    CHECK (std::abs (rest[0][delay / 2] - 0.5f) < 0.02f);
    CHECK (std::abs (rest[0][delay / 2 + delay]) > 0.2f);
}

TEST_CASE ("Width 0% plays the repeats in mono; 100% plays them as they are")
{
    delay1::Settings settings = plain (40.0, 0.4);
    settings.delayMode = delay1::DelayMode::dual;
    settings.timeRightMs = 55.0;
    settings.width = 0.0;
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);
    auto audio = plugkit::test::noise (2, 48000, 5);
    play (engine, audio);
    for (std::size_t i = 0; i < audio[0].size(); ++i)
        REQUIRE (std::abs (audio[0][i] - audio[1][i]) < 1.0e-6f);

    settings.width = 1.0;
    delay1::Engine wide;
    wide.setSettings (settings);
    wide.prepare (48000.0, 512, 2);
    Channels impulses { plugkit::test::impulse (4000, 0), plugkit::test::impulse (4000, 0) };
    wide.process (std::vector<float*> { impulses[0].data(), impulses[1].data() }.data(), 2, 4000);
    CHECK (loudestAt (impulses[0]) == 1920);
    CHECK (loudestAt (impulses[1]) == 2640);
}

TEST_CASE ("Changing Time jumps with a crossfade in Jump, and glides through the times between in Glide")
{
    delay1::Settings settings = plain (100.0, 0.4);
    settings.mix = 0.5;
    settings.timeChange = delay1::TimeChange::glide;
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, 64, 2);
    Channels audio { std::vector<float> (64), std::vector<float> (64) };
    play (engine, audio);
    settings.timeLeftMs = settings.timeRightMs = 300.0;
    engine.setSettings (settings);
    play (engine, audio);
    CHECK (engine.delaySamples (0) > 4800.0);
    CHECK (engine.delaySamples (0) < 14400.0);
    for (int i = 0; i < 2000; ++i)
        play (engine, audio);
    CHECK (std::abs (engine.delaySamples (0) - 14400.0) < 1.0);

    // Jump: a tone through the repeats, with Time changing under it, makes no click.
    const double sampleRate = 48000.0;
    settings = plain (100.0, 0.4);
    settings.mix = 0.5;
    settings.timeChange = delay1::TimeChange::jump;
    delay1::Engine jumping;
    jumping.setSettings (settings);
    jumping.prepare (sampleRate, 512, 2);
    const auto tone = plugkit::test::sine (220.0, -12.0, sampleRate, 512 * 280);
    Channels played { tone, tone };
    std::vector<float*> pointers (2);
    for (std::size_t start = 0, block = 0; start + 512 <= tone.size(); start += 512, ++block)
    {
        if (block % 40 == 39)
        {
            settings.timeLeftMs = settings.timeRightMs = block % 80 == 79 ? 100.0 : 173.0;
            jumping.setSettings (settings);
        }
        pointers[0] = played[0].data() + start;
        pointers[1] = played[1].data() + start;
        jumping.process (pointers.data(), 2, 512);
    }
    // From after the first echo has arrived and the repeats have built up.
    CHECK (plugkit::test::discontinuity (played, 220.0, sampleRate, static_cast<std::size_t> (sampleRate / 2.0))
           < plugkit::test::clickLimit);
}

TEST_CASE ("Moving any setting while a tone plays makes no click")
{
    const double sampleRate = GENERATE (44100.0, 96000.0);
    delay1::Settings settings = plain (80.0, 0.3);
    settings.style = delay1::Style::tape;
    settings.mix = 0.3;
    settings.lowCutHz = 80.0;
    settings.toneHz = 6000.0;
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (sampleRate, 256, 2);

    // Whole blocks, so every sample measured went through the Engine.
    const auto tone = plugkit::test::sine (330.0, -24.0, sampleRate, 256 * static_cast<int> (6 * sampleRate / 256));
    Channels played { tone, tone };
    std::vector<float*> pointers (2);
    for (std::size_t start = 0, block = 0; start + 256 <= tone.size(); start += 256, ++block)
    {
        const double step = static_cast<double> (block % 50) / 49.0;
        switch (block / 50 % 9)
        {
            case 0: settings.feedback = 0.9 * step; break;
            case 1: settings.mix = step; break;
            case 2: settings.driveDb = 6.0 * step; break;
            case 3: settings.toneHz = 20000.0 - 18000.0 * step; break;
            case 4: settings.lowCutHz = 20.0 + 400.0 * step; break;
            case 5: settings.width = 1.0 - step; break;
            case 6: settings.output.gainDb = -12.0 * step; break;
            case 7: settings.diffuse = step; break;
            default: settings.style = block % 2 == 0 ? delay1::Style::analog : delay1::Style::tape; break;
        }
        engine.setSettings (settings);
        pointers[0] = played[0].data() + start;
        pointers[1] = played[1].data() + start;
        engine.process (pointers.data(), 2, 256);
    }
    CHECK (plugkit::test::discontinuity (played, 330.0, sampleRate, static_cast<std::size_t> (sampleRate / 4.0))
           < plugkit::test::clickLimit);
}

TEST_CASE ("Resonance makes Tone ring at its corner on each pass; at 0 the loop plays bit for bit as without it")
{
    // Back to 0 after a while above it (with nothing playing, so the line holds the same): the same as never moved.
    {
        auto settings = plain (30.0, 0.7);
        settings.toneHz = 3000.0;
        delay1::Engine fresh, turned;
        fresh.setSettings (settings);
        fresh.prepare (48000.0, 512, 2);
        turned.setSettings (settings);
        turned.prepare (48000.0, 512, 2);
        settings.toneResonance = 0.8;
        turned.setSettings (settings);
        Channels quiet { std::vector<float> (24000), std::vector<float> (24000) }, alsoQuiet = quiet;
        play (turned, quiet);
        play (fresh, alsoQuiet);
        settings.toneResonance = 0.0;
        turned.setSettings (settings);
        Channels silence { std::vector<float> (96000), std::vector<float> (96000) }, alsoSilence = silence;
        play (turned, silence);
        play (fresh, alsoSilence);
        const auto input = plugkit::test::noise (2, 48000, 13);
        auto expected = input, played = input;
        play (fresh, expected);
        play (turned, played);
        CHECK (played == expected);
    }
    // Its picture: the corner lifted by Resonance's Q, and the low end as it was.
    delay1::Settings flat { .lowCutHz = 0.0, .toneHz = 2000.0 }, resonant = flat;
    resonant.toneResonance = 1.0;
    const double atCorner = delay1::Engine::loopFilterGain (resonant, 2000.0, 48000.0) / delay1::Engine::loopFilterGain (flat, 2000.0, 48000.0);
    CHECK (std::abs (atCorner - plugkit::LoopStage::highestResonanceQ * std::sqrt (2.0)) < 0.01);
    CHECK (std::abs (delay1::Engine::loopFilterGain (resonant, 100.0, 48000.0) / delay1::Engine::loopFilterGain (flat, 100.0, 48000.0) - 1.0) < 0.01);
    // Heard: a burst of noise through a loop at 40%, the second repeat's level near the corner against the plain loop's.
    const auto bandLevel = [] (double resonance)
    {
        auto settings = plain (100.0, 0.4);
        settings.lowCutHz = 0.0;
        settings.toneHz = 2000.0;
        settings.toneResonance = resonance;
        delay1::Engine engine;
        engine.setSettings (settings);
        engine.prepare (48000.0, 512, 2);
        auto burst = plugkit::test::noise (2, 2400, 21);
        for (auto& channel : burst)
            channel.resize (48000);
        play (engine, burst);
        // The second repeat (200 ms on), through a 2 kHz band-pass.
        plugkit::SvfState state;
        const auto band = plugkit::svf (plugkit::SvfShape::bandPass, 2000.0, 8.0, 0.0, 48000.0);
        double power = 0.0;
        for (std::size_t i = 0; i < 14400; ++i)
        {
            const double y = state.process (band, static_cast<double> (burst[0][i]));
            if (i >= 9600)
                power += y * y;
        }
        return power;
    };
    CHECK (bandLevel (1.0) > 4.0 * bandLevel (0.0));
}

TEST_CASE ("Moving Resonance while a tone plays makes no click")
{
    // At Feedback 20%, under the 25% where the top of Resonance sings at its corner by itself, so all that changes is
    // the echoes' colour.
    const double sampleRate = GENERATE (44100.0, 96000.0);
    delay1::Settings settings = plain (80.0, 0.2);
    settings.style = delay1::Style::tape;
    settings.toneHz = 1500.0;
    delay1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (sampleRate, 256, 2);
    const auto tone = plugkit::test::sine (330.0, -24.0, sampleRate, 256 * static_cast<int> (4 * sampleRate / 256));
    Channels played { tone, tone };
    std::vector<float*> pointers (2);
    for (std::size_t start = 0, block = 0; start + 256 <= tone.size(); start += 256, ++block)
    {
        // Up and down, and through 0 (where the high cut changes filter) every 100 blocks.
        settings.toneResonance = std::abs (static_cast<double> (block % 100) / 49.5 - 1.0);
        engine.setSettings (settings);
        pointers[0] = played[0].data() + start;
        pointers[1] = played[1].data() + start;
        engine.process (pointers.data(), 2, 256);
    }
    CHECK (plugkit::test::discontinuity (played, 330.0, sampleRate, static_cast<std::size_t> (sampleRate / 4.0))
           < plugkit::test::clickLimit);
}

TEST_CASE ("Tap averages the last taps, and starts over after a pause")
{
    delay1::TapTempo tap;
    CHECK_FALSE (tap.tap (10.0).has_value());
    CHECK (std::abs (*tap.tap (10.5) - 0.5) < 1.0e-12);
    CHECK (std::abs (*tap.tap (11.1) - 0.55) < 1.0e-12);
    // A pause longer than two seconds starts a new count.
    CHECK_FALSE (tap.tap (14.0).has_value());
    CHECK (std::abs (*tap.tap (14.25) - 0.25) < 1.0e-12);

    // At 120 BPM, half a second is a quarter note and 0.375 s a dotted eighth.
    CHECK (delay1::nearestNoteValue (0.5, 120.0) == plugkit::NoteValue { plugkit::NoteLength::quarter, plugkit::NoteFeel::straight });
    CHECK (delay1::nearestNoteValue (0.37, 120.0) == plugkit::NoteValue { plugkit::NoteLength::eighth, plugkit::NoteFeel::dotted });
}

TEST_CASE ("Every Note Value has an index, and the index gives it back")
{
    for (int index = 0; index < delay1::noteValueCount; ++index)
        CHECK (plugkit::noteValueIndex (plugkit::noteValueAt (index, delay1::noteValueCount), delay1::noteValueCount) == index);
}

TEST_CASE ("The echo tap reads the echoes' peak before Mix, and a read resets it")
{
    delay1::Engine engine;
    auto settings = plain (10.0);
    settings.mix = 0.0; // the echoes go unheard, and the tap still reads them
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);
    CHECK (engine.readEchoPeak() == 0.0f);
    const int length = 4800;
    Channels audio { plugkit::test::impulse (length, 10), plugkit::test::impulse (length, 10) };
    play (engine, audio);
    // The impulse's one echo, at full level, 10 ms on: nothing of it reaches the output at Mix 0, which plays only the
    // impulse itself.
    CHECK (std::abs (engine.readEchoPeak() - 1.0f) < 1.0e-3f);
    for (const auto& channel : audio)
        CHECK (std::all_of (channel.begin() + 11, channel.end(), [] (float s) { return std::abs (s) < 1.0e-6f; }));
    CHECK (engine.readEchoPeak() == 0.0f);
}

TEST_CASE ("Wow keeps phase at zero depth and follows each style's stereo spread when raised")
{
    const auto style = GENERATE (delay1::Style::clean, delay1::Style::tape, delay1::Style::analog, delay1::Style::loFi);
    const auto echo = [style] (double initialDepth)
    {
        auto settings = plain (20.0);
        settings.style = style;
        settings.wow = initialDepth;
        delay1::Engine engine;
        engine.setSettings (settings);
        engine.prepare (48000.0, 512, 2);
        Channels silence (2, std::vector<float> (16000));
        play (engine, silence);
        // Let both offsets settle fully to zero before raising Wow.
        settings.wow = 0.0;
        engine.setSettings (settings);
        play (engine, silence);
        settings.wow = 1.0;
        engine.setSettings (settings);
        Channels audio (2, plugkit::test::noise (1, 8192, 17)[0]);
        play (engine, audio);
        return audio;
    };
    const auto raised = echo (0.0);
    CHECK (raised == echo (1.0));
    CHECK ((raised[0] == raised[1]) == (delay1::voicing (style).wowSpreadCycles == 0.0));
}

TEST_CASE ("Settled loop controls play the same echoes as glides stepped every sample")
{
    const auto render = [] (bool keepMoving)
    {
        auto settings = plain (8.25, 0.65);
        delay1::Engine engine;
        engine.setSettings (settings);
        engine.prepare (48000.0, 512, 1);
        std::vector<float> rendered;
        for (int block = 0; block < 72; ++block)
        {
            // In mono, Width has no effect on the sound. Toggling it keeps the loop glides running.
            settings.width = keepMoving && block % 2 == 0 ? 0.0 : 1.0;
            settings.freeze = block >= 16 && block < 32;
            settings.wow = block >= 18 && block < 36 ? 0.7 : 0.0;
            settings.feedback = block < 56 ? 0.65 : 0.3;
            engine.setSettings (settings);
            auto audio = plugkit::test::noise (1, 509, 17);
            play (engine, audio);
            rendered.insert (rendered.end(), audio[0].begin(), audio[0].end());
        }
        return rendered;
    };
    CHECK (render (false) == render (true));
}
