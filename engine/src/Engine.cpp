#include "delay1/Engine.h"

#include "plugkit/NonFinite.h"
#include "plugkit/OnePole.h"
#include "plugkit/RunGrid.h"
#include "plugkit/Units.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <numbers>

namespace delay1
{

namespace
{

constexpr auto interpolation = plugkit::Interpolation::hermite;
// The shortest delay a Hermite read before writing takes, in samples.
constexpr double shortestDelaySamples = plugkit::shortestDelay (interpolation) + 1.0;
// The line holds the longest time plus Feel's and Spread's most and Wow's depth, so none is ever held short.
constexpr double lineSeconds = longestDelaySeconds + (20.0 + 25.0 + wowDepthMs) / 1000.0;
// The seed of the Wow LFO's random shapes: fixed, so a render is the same every time.
constexpr std::uint64_t wowSeed = 0x64656c6179317775ull;

double octavesOf (double hz) { return std::log2 (hz); }

// How long an insert (the loop chain, or Pitch on the echoes heard) keeps running once nothing wants it, in seconds:
// its fade out (plugkit's Smoother at its glide time constant, to a millionth) is over well within it, so skipping it
// then changes nothing.
constexpr double insertRunoutSeconds = 0.5;
// The Diffuser's coefficient while Diffuse is 0 but the loop chain runs (for Pitch, or fading out): so small its stages
// are plain delays. It never goes to 0, so the Diffuser's own crossfade to its input stays settled on the chain.
constexpr double leastDiffusion = 1.0e-3;

// How long the Diffuser rings at Diffuse diffuse, in seconds, as Diffuser::tailSeconds gives it for its default
// stages at Size 1: each stage's longer length, plus the time its echoes take to fall 60 dB.
double diffuserTailSeconds (double diffuse)
{
    const double g = plugkit::maxDiffusionCoefficient * std::clamp (diffuse, 0.0, 1.0);
    if (g <= 0.0)
        return 0.0;
    double seconds = 0.0;
    for (std::size_t s = 0; s < static_cast<std::size_t> (plugkit::defaultDiffuserStages); ++s)
        seconds += std::max (plugkit::defaultDiffuserLeftMs[s], plugkit::defaultDiffuserRightMs[s]) / 1000.0
                   * (1.0 + 3.0 / -std::log10 (g));
    return seconds;
}

} // namespace

void Engine::prepare (double newSampleRate, int, int numChannels)
{
    assert (newSampleRate > 0.0 && numChannels >= 1 && numChannels <= maxChannels);
    sampleRate = newSampleRate;
    channels = std::clamp (numChannels, 1, maxChannels);
    inputStage.prepare (sampleRate, channels);
    inputAnalysis.prepare (sampleRate);
    wetAnalysis.prepare (sampleRate);
    line.prepare (channels, lineSeconds, sampleRate);
    echoPeak.store (0.0f, std::memory_order_relaxed);
    for (auto& stage : stages)
        stage.prepare (sampleRate);
    wowLfo.prepare (sampleRate, maxChannels);

    // Every glide at plugkit's time constant, settled once within a millionth.
    const double timeConstant = plugkit::glideTimeConstantSeconds * sampleRate;
    for (auto* smoother : { &wowOffset[0], &wowOffset[1], &wowDepth, &feedback, &width, &crossAmount, &startRight,
                            &lowCutOctaves, &toneOctaves, &toneResonance, &driveDb })
        smoother->configure (timeConstant, 1.0e-6);
    for (auto& offset : wowOffset)
        offset.reset (0.0);
    diffuser.prepare (sampleRate, channels);
    // Each channel's Diffuser delays by the sum of its stages' lengths (as the Diffuser holds each, at least 2 samples).
    for (std::size_t ch = 0; ch < maxChannels; ++ch)
    {
        double sum = 0.0;
        for (std::size_t s = 0; s < static_cast<std::size_t> (plugkit::defaultDiffuserStages); ++s)
            sum += std::max ((ch == 0 ? plugkit::defaultDiffuserLeftMs[s] : plugkit::defaultDiffuserRightMs[s]) * sampleRate / 1000.0, 2.0);
        diffuserDelay[ch] = sum;
    }
    // The shifter's heads read 1 sample to a window behind, half a window on average.
    for (auto* shifters : { &loopPitch, &heardPitch })
        for (auto& shifter : *shifters)
            shifter.prepare (sampleRate, 1);
    pitchDelay = 1.0 + 0.5 * plugkit::PitchShifter::defaultWindowSeconds * sampleRate;
    loopPitchShare.configure (timeConstant, 1.0e-6);
    for (auto* fade : { &loopFade, &heardFade })
    {
        fade->share.configure (timeConstant, 1.0e-6);
        fade->share.reset (0.0);
        fade->wanted = false;
        fade->runout = fade->warmup = 0;
    }
    stopLoopChain();
    for (auto& shifter : heardPitch)
        shifter.reset();
    tapSet.prepare (sampleRate);
    tapsRunout = 0;
    freeze.prepare (sampleRate);
    // Pieces of at most a run, so the Dry path never holds more.
    dryWet.prepare (sampleRate, channels, plugkit::runSamples, 0);
    ducker.prepare (sampleRate);
    wetGate.prepare (sampleRate, channels);
    monitor.prepare (sampleRate);
    output.prepare (sampleRate, channels);
    autoGain.prepare (sampleRate, channels, channels);
    autoGainNow.store (0.0, std::memory_order_relaxed);
    for (std::size_t ch = 0; ch < times.size(); ++ch)
        times[ch].prepare (sampleRate, targetSamples (static_cast<int> (ch)));
    runPosition = 0;
    apply (true);
}

void Engine::setSettings (const Settings& settings)
{
    current = settings;
    apply (false);
}

void Engine::setTransport (const plugkit::Transport& newTransport)
{
    const bool retimeGate = current.gateHoldSync && transport.tempo() != newTransport.tempo();
    transport = newTransport;
    if (retimeGate)
        updateGate (false);
    for (std::size_t ch = 0; ch < times.size(); ++ch)
        times[ch].setTarget (targetSamples (static_cast<int> (ch)));
    wowLfo.beginBlock (transport);
}

namespace
{
// The most a resonant Tone lifts any frequency by on a pass: a 2-pole low-pass's peak, Q / sqrt (1 - 1 / (4 Q^2)) for Q
// over 1 / sqrt 2, else none (1). 1 while Tone is Off or Resonance is 0.
double resonancePeak (const Settings& settings)
{
    if (settings.toneHz <= 0.0 || settings.toneResonance <= 0.0)
        return 1.0;
    const double q = plugkit::LoopStage::resonanceQ (settings.toneResonance);
    return q * q > 0.5 ? q / std::sqrt (1.0 - 1.0 / (4.0 * q * q)) : 1.0;
}
} // namespace

double Engine::tailSecondsFor (const Settings& settings, double bpm)
{
    // A resonant Tone lifts its corner by its peak, so each pass there keeps Feedback times that.
    const double feedbackAtPeak = settings.feedback * resonancePeak (settings);
    if (settings.freeze || feedbackAtPeak >= 1.0)
        return longestTailSeconds;
    double longest = 0.0;
    for (int ch = 0; ch < maxChannels; ++ch)
        longest = std::max (longest, baseDelaySeconds (settings, ch, bpm));
    longest += (std::max (settings.feelMs, 0.0) + settings.spreadMs + wowDepthMs * settings.wow) / 1000.0
               + diffuserTailSeconds (settings.diffuse);
    if (settings.feedback <= 0.0)
        return std::min (longest, longestTailSeconds);
    return std::min (longest * (1.0 + 3.0 / std::log10 (1.0 / feedbackAtPeak)), longestTailSeconds);
}

int Engine::latencySamplesFor (const Settings&, double) { return 0; }

double Engine::loopFilterGain (const Settings& settings, double hz, double rate)
{
    const double gain = plugkit::LoopStage::lowCutMagnitude (hz, settings.lowCutHz, plugkit::DcBlocker::defaultCorner, rate);
    // Tone, with its Resonance: plugkit's LoopStage says what its high cut does.
    return gain * plugkit::LoopStage::highCutMagnitude (hz, settings.toneHz, settings.toneResonance, rate);
}

plugkit::FeedbackRouting Engine::routing() const
{
    return current.delayMode == DelayMode::pingPong && channels == 2 ? plugkit::FeedbackRouting::pingPong
                                                                      : plugkit::FeedbackRouting::straight;
}

plugkit::FeedbackMatrix Engine::matrix (plugkit::FeedbackRouting route, double level, double crossing)
{
    // Cross 100% is plugkit's Ping-Pong matrix as it is; less keeps part of each echo on its own side.
    if (route != plugkit::FeedbackRouting::pingPong || crossing >= 1.0)
        return plugkit::feedbackMatrix (route, level);
    const double share = std::max (crossing, 0.0);
    return { .same = level * (1.0 - share), .other = level * share };
}

double Engine::targetSamples (int channel) const
{
    double seconds = baseDelaySeconds (current, channel, transport.tempo()) + current.feelMs / 1000.0;
    if (current.delayMode == DelayMode::single && channels == 2)
        seconds += (channel == 0 ? 1.0 : -1.0) * current.spreadMs / 1000.0;
    // Wow moves the read either way, so the time leaves room for it at both ends of the line.
    // Wow swings below the shortest delay only at the shortest times, where readEcho holds it at the shortest.
    const double wowRoom = wowDepthMs / 1000.0 * sampleRate;
    return std::clamp (seconds * sampleRate, shortestDelaySamples, static_cast<double> (line.getLength()) - wowRoom);
}

void Engine::apply (bool snap)
{
    const auto style = voicing (current.style);

    for (std::size_t ch = 0; ch < times.size(); ++ch)
    {
        auto& time = times[ch];
        time.setMode (timeChangeGlides (current) ? plugkit::DelayTimeMode::glide : plugkit::DelayTimeMode::crossfade);
        if (snap)
            time.jumpTo (targetSamples (static_cast<int> (ch)));
        else
            time.setTarget (targetSamples (static_cast<int> (ch)));
    }

    plugkit::LfoSettings wow;
    wow.shape = style.wowShape;
    wow.rateHz = style.wowRateHz;
    wow.spreadCycles = style.wowSpreadCycles;
    wow.retrigger = false;
    wow.seed = wowSeed;
    if (! (wow == wowLfo.settings()))
        wowLfo.setSettings (wow);

    const auto glideTo = [snap] (plugkit::Smoother& smoother, double value)
    {
        if (snap)
            smoother.reset (value);
        else
            smoother.setTarget (value);
    };
    glideTo (wowDepth, current.wow * wowDepthMs / 1000.0 * sampleRate);
    glideTo (feedback, current.feedback);
    freeze.setFrozen (current.freeze);
    freeze.setBypassed (current.globalBypass);
    if (snap)
        freeze.snap();
    glideTo (width, current.width);
    glideTo (crossAmount, std::clamp (current.cross, 0.0, 1.0));
    glideTo (startRight, current.startSide == StartSide::right ? 1.0 : 0.0);
    inputStage.setSettings (current.globalBypass ? plugkit::InputSettings {} : plugkit::InputSettings { current.inputGainDb, current.inputPan }, snap);
    applyOutput (snap);

    // The loop chain runs while Diffuse or Pitch in the loop wants it, its Diffuser gliding between nearly plain delays
    // (leastDiffusion) and Diffuse, its Pitch fading in and out within it; Pitch out of the loop runs on its own.
    const int window = static_cast<int> (std::ceil (plugkit::PitchShifter::defaultWindowSeconds * sampleRate));
    const int runoutSamples = static_cast<int> (std::ceil (insertRunoutSeconds * sampleRate));
    diffuser.setDiffusion (std::max (current.diffuse, leastDiffusion));
    if (current.pitchSemitones != 0.0)
        for (auto* shifters : { &loopPitch, &heardPitch })
            for (int ch = 0; ch < maxChannels; ++ch)
                (*shifters)[static_cast<std::size_t> (ch)].setSemitones (pitchSemitonesFor (ch));
    glideTo (loopPitchShare, pitchInLoopWanted() ? 1.0 : 0.0);
    loopFade.want (loopChainWanted(), static_cast<int> (std::ceil (std::max (diffuserDelay[0], diffuserDelay[1]))) + window + 2,
                   runoutSamples, snap);
    heardFade.want (pitchHeardWanted(), window + 2, runoutSamples, snap);
    if (snap)
    {
        diffuser.snap();
        for (auto* shifters : { &loopPitch, &heardPitch })
            for (auto& shifter : *shifters)
                shifter.snap();
        if (! loopFade.running())
            stopLoopChain();
        if (! heardFade.running())
            for (auto& shifter : heardPitch)
                shifter.reset();
    }

    // Taps: set each block, their glides taking them there; turned off, they fade out (TapSet's level glide) over the
    // run-out and stop, so the Engine is bit for bit as without them.
    const bool tapsWanted = current.taps && current.tapCount > 0;
    for (int i = 0; i < plugkit::maxTaps; ++i)
        tapSet.setTap (i, current.tapList[static_cast<std::size_t> (i)]);
    tapSet.setCount (tapsWanted ? current.tapCount : 0);
    if (tapsWanted)
        tapsRunout = runoutSamples;
    if (snap)
    {
        tapSet.reset();
        if (! tapsWanted)
            tapsRunout = 0;
    }

    // A cut switched on or off jumps; one that moves while on glides, in octaves.
    const bool lowCutWasOn = lowCutOn, toneWasOn = toneOn;
    lowCutOn = current.lowCutHz > 0.0;
    toneOn = current.toneHz > 0.0;
    if (lowCutOn)
        glideTo (lowCutOctaves, octavesOf (current.lowCutHz));
    if (lowCutOn && (snap || ! lowCutWasOn))
        lowCutOctaves.reset (octavesOf (current.lowCutHz));
    if (toneOn)
        glideTo (toneOctaves, octavesOf (current.toneHz));
    if (toneOn && (snap || ! toneWasOn))
        toneOctaves.reset (octavesOf (current.toneHz));
    glideTo (toneResonance, std::clamp (current.toneResonance, 0.0, 1.0));
    saturationOn = style.saturatesAtZeroDrive || current.driveDb > 0.0;
    glideTo (driveDb, current.driveDb + style.driveOffsetDb);

    // Mix: dry 1 - mix and wet mix. Under Global Bypass the dry signal plays whole and the repeats ring out at the
    // level they had.
    const double dry = current.globalBypass ? 1.0 : 1.0 - current.mix;
    const auto toDb = [] (double share)
    { return share <= 0.0 ? -std::numeric_limits<double>::infinity() : plugkit::gainToDecibels (share); };
    dryWet.setLevels (toDb (dry), toDb (current.mix), snap);

    plugkit::dynamics::DuckerSettings duck;
    duck.depthDb = current.duck * fullDuckDb;
    ducker.setSettings (duck, snap);
    updateGate (snap);

    if (snap)
    {
        for (auto& stage : stages)
            stage.reset();
        ducker.reset();
    }
}

void Engine::updateGate (bool snap)
{
    const auto& range = parameterRanges::gateHoldMs;
    const double ms = current.gateHoldSync ? 1000.0 * plugkit::noteSeconds (current.gateHoldNote, transport.tempo()) : current.gateHoldMs;
    wetGate.setSettings (plugkit::dynamics::wetGateSettings (current.gateOn, current.gateThresholdDb, current.gateReleaseMs,
                                                             std::clamp (ms, range.low, range.high), current.gateAuto),
                         plugkit::dynamics::DetectionSource::External, {}, snap);
}

void Engine::InsertFade::want (bool on, int fill, int runoutSamples, bool snap)
{
    wanted = on;
    if (on)
    {
        if (runout == 0)
            warmup = fill;
        runout = runoutSamples;
        if (warmup == 0)
            share.setTarget (1.0);
    }
    else
        share.setTarget (0.0);
    if (snap)
    {
        warmup = 0;
        if (! on)
            runout = 0;
        share.reset (on ? 1.0 : 0.0);
    }
}

double Engine::InsertFade::next (bool& stopped)
{
    if (warmup > 0 && --warmup == 0 && wanted)
        share.setTarget (1.0);
    const double now = share.next();
    stopped = ! wanted && --runout == 0;
    if (stopped)
        share.reset (0.0);
    return now;
}

void Engine::stopLoopChain()
{
    diffuser.setDiffusion (std::max (current.diffuse, leastDiffusion));
    diffuser.snap();
    diffuser.reset();
    for (auto& shifter : loopPitch)
    {
        shifter.snap();
        shifter.reset();
    }
    loopPitchShare.reset (pitchInLoopWanted() ? 1.0 : 0.0);
}

void Engine::loopChain (std::array<double, maxChannels>& toStage, const std::array<double, maxChannels>& wowSamples)
{
    // Pitch: a read as early as the Diffuser and the shifter are late, shifted, against one as early as the Diffuser
    // alone, by its share.
    std::array<float, maxChannels> shifted {}, chain {};
    for (int ch = 0; ch < channels; ++ch)
        shifted[static_cast<std::size_t> (ch)] = readEcho (ch, wowSamples[static_cast<std::size_t> (ch)] - diffuserDelay[static_cast<std::size_t> (ch)] - pitchDelay);
    const double pitchShare = loopPitchShare.next();
    for (int ch = 0; ch < channels; ++ch)
    {
        const auto c = static_cast<std::size_t> (ch);
        // Diffuse alone keeps Pitch warm for a later glide without reading its inaudible heads.
        if (pitchShare == 0.0)
            loopPitch[c].pushFrame (&shifted[c]);
        else
            loopPitch[c].processFrame (&shifted[c]);
    }
    for (int ch = 0; ch < channels; ++ch)
    {
        const auto c = static_cast<std::size_t> (ch);
        const double plain = readEcho (ch, wowSamples[c] - diffuserDelay[c]);
        chain[c] = static_cast<float> (plain + pitchShare * (static_cast<double> (shifted[c]) - plain));
    }
    // Then the Diffuser, which lands it in time.
    diffuser.processFrame (chain.data(), channels);
    bool stopped = false;
    const double share = loopFade.next (stopped);
    for (int ch = 0; ch < channels; ++ch)
    {
        const auto c = static_cast<std::size_t> (ch);
        toStage[c] += share * (static_cast<double> (chain[c]) - toStage[c]);
    }
    if (stopped)
        stopLoopChain();
}

void Engine::pitchHeard (std::array<float, maxChannels>& echoes, const std::array<double, maxChannels>& wowSamples)
{
    std::array<float, maxChannels> shifted {};
    for (int ch = 0; ch < channels; ++ch)
        shifted[static_cast<std::size_t> (ch)] = readEcho (ch, wowSamples[static_cast<std::size_t> (ch)] - pitchDelay);
    for (int ch = 0; ch < channels; ++ch)
        heardPitch[static_cast<std::size_t> (ch)].processFrame (&shifted[static_cast<std::size_t> (ch)]);
    bool stopped = false;
    const double share = heardFade.next (stopped);
    for (int ch = 0; ch < channels; ++ch)
    {
        const auto c = static_cast<std::size_t> (ch);
        echoes[c] = static_cast<float> (static_cast<double> (echoes[c]) + share * (static_cast<double> (shifted[c]) - static_cast<double> (echoes[c])));
    }
    if (stopped)
        for (auto& shifter : heardPitch)
            shifter.reset();
}

void Engine::readTaps (std::array<float, maxChannels>& tapped)
{
    float left = 0.0f, right = 0.0f;
    tapSet.addTo (line, times[0].delay(), left, right);
    if (channels == 1)
        tapped[0] = static_cast<float> (std::numbers::sqrt2 / 2.0) * (left + right);
    else
        tapped = { left, right };
    if (! current.taps || current.tapCount == 0)
        if (--tapsRunout == 0)
            tapSet.reset();
}

float Engine::readEcho (int channel, double wowSamples) const
{
    const auto& time = times[static_cast<std::size_t> (channel)];
    const double longest = static_cast<double> (line.getLength());
    const float newRead = line.read (channel, std::clamp (time.delay() + wowSamples, shortestDelaySamples, longest), interpolation);
    if (! time.isCrossfading())
        return newRead;
    const float oldRead = line.read (channel, std::clamp (time.fadingFrom() + wowSamples, shortestDelaySamples, longest), interpolation);
    const double share = time.newShare();
    return static_cast<float> ((1.0 - share) * static_cast<double> (oldRead) + share * static_cast<double> (newRead));
}

void Engine::applyOutput (bool snap)
{
    if (current.globalBypass)
        output.setSettings ({}, 0.0, snap);
    else
        output.setSettings (current.output, current.autoGain ? autoGain.correctionDb() : 0.0, snap);
}

void Engine::process (AudioBlock main, const ConstAudioBlock* sidechain)
{
    assert (main.numChannels == channels);
    // A NaN or infinite input sample plays as silence, before anything reads it: once inside the loop, one would make
    // every sample after it NaN.
    plugkit::silenceNonFinite (main);
    blockInputPeak = inputStage.processAndMeasurePeak (main);
    // Auto Gain measures the input here and what Mix gives at the end, while Global Bypass is off, so the repeats
    // ringing out over the dry signal under it never move the correction.
    const bool measuring = ! current.globalBypass && ! listening && ! monitor.active();
    if (measuring)
        autoGain.measureInput (ConstAudioBlock { main.channels, main.numChannels, main.numSamples });
    for (int start = 0; start < main.numSamples;)
    {
        const int length = std::min (main.numSamples - start, plugkit::runSamples - runPosition);
        std::array<float*, maxChannels> pointers {};
        for (int ch = 0; ch < main.numChannels; ++ch)
            pointers[static_cast<std::size_t> (ch)] = main.channels[ch] + start;
        std::array<const float*, 2> keyPointers {};
        ConstAudioBlock keyPiece {};
        if (sidechain != nullptr)
        {
            const int keyChannels = std::min (sidechain->numChannels, 2);
            for (int ch = 0; ch < keyChannels; ++ch)
                keyPointers[static_cast<std::size_t> (ch)] = sidechain->channels[ch] + start;
            keyPiece = { keyPointers.data(), keyChannels, length };
        }
        // Specialize once per piece so the channel loops have fixed bounds.
        const AudioBlock piece { pointers.data(), main.numChannels, length };
        const auto* key = keyPiece.numChannels > 0 ? &keyPiece : nullptr;
        if (channels == 2)
            processPiece<2> (piece, key);
        else
            processPiece<1> (piece, key);
        start += length;
    }
    if (measuring)
    {
        autoGain.measureOutput (ConstAudioBlock { main.channels, main.numChannels, main.numSamples });
        autoGainNow.store (autoGain.correctionDb(), std::memory_order_relaxed);
    }
    applyOutput (false);
    output.process (main);
}

template <int channelCount>
void Engine::processPiece (AudioBlock main, const ConstAudioBlock* sidechain)
{
    // At each run's start, the loop stages take the cuts and the drive as they glide.
    if (runPosition == 0)
    {
        ducker.startRun();
        wetGate.startRun();
        lowCutOctaves.skip (plugkit::runSamples);
        toneOctaves.skip (plugkit::runSamples);
        toneResonance.skip (plugkit::runSamples);
        driveDb.skip (plugkit::runSamples);
        const double lowCut = lowCutOn ? std::exp2 (lowCutOctaves.value()) : 0.0;
        const double tone = toneOn ? std::exp2 (toneOctaves.value()) : 0.0;
        const double drive = saturationOn ? plugkit::decibelsToGain (driveDb.value()) : 0.0;
        for (auto& stage : stages)
        {
            if (stage.getLowCut() != lowCut)
                stage.setLowCut (lowCut);
            if (stage.getHighCut() != tone)
                stage.setHighCut (tone);
            if (stage.getHighCutResonance() != toneResonance.value())
                stage.setHighCutResonance (toneResonance.value());
            stage.setDrive (drive);
        }
    }
    runPosition = (runPosition + main.numSamples) % plugkit::runSamples;

    dryWet.split ({ main.channels, main.numChannels, main.numSamples }, false);
    // The dry input, kept as the Input key: main becomes the wet signal below.
    std::array<const float*, maxChannels> keyPointers {};
    for (int ch = 0; ch < main.numChannels; ++ch)
    {
        auto& copy = keyCopy[static_cast<std::size_t> (ch)];
        std::copy (main.channels[ch], main.channels[ch] + main.numSamples, copy.begin());
        keyPointers[static_cast<std::size_t> (ch)] = copy.data();
    }
    const ConstAudioBlock input { keyPointers.data(), main.numChannels, main.numSamples };
    inputAnalysis.push (input);
    const auto source = current.keySource == KeySource::sidechain ? plugkit::dynamics::KeySource::Sidechain
                                                                   : plugkit::dynamics::KeySource::Input;
    const ConstAudioBlock* key = plugkit::dynamics::keyBlock (source, input, sidechain);

    const auto route = routing();
    // Cross and Start are usually at rest, even while Feedback or Wow is being automated.
    // Targets do not change within the piece. A settled smoother returns its current value exactly.
    const bool routingSettled = crossAmount.isSettled() && startRight.isSettled();
    const bool loopSettled = feedback.isSettled() && freeze.isSettled() && wowDepth.isSettled() && width.isSettled();
    // The offsets keep gliding after Wow reaches zero. Skip them only when all are at rest there.
    const auto atZero = [] (const plugkit::Smoother& glide) { return glide.isSettled() && glide.value() == 0.0; };
    const bool wowSilent = atZero (wowDepth) && atZero (wowOffset[0]) && atZero (wowOffset[1]);
    // A stationary base time stays put even under Wow. A direct tap also
    // requires no residual Wow and a whole-sample delay on each channel.
    const bool fixed = times[0].isSettled() && (channelCount == 1 || times[1].isSettled());
    const auto whole = [] (double delay) { return std::floor (delay) == delay; };
    const bool direct = fixed && wowSilent && whole (times[0].delay()) && (channelCount == 1 || whole (times[1].delay()));
    float piecePeak = 0.0f;
    for (int i = 0; i < main.numSamples; ++i)
    {
        const double fb = loopSettled ? feedback.value() : feedback.next();
        const auto share = loopSettled ? freeze.shares() : freeze.next();
        const double depth = loopSettled ? wowDepth.value() : wowDepth.next();
        const double wide = loopSettled ? width.value() : width.next();
        const double crossing = routingSettled ? crossAmount.value() : crossAmount.next();
        const double toRight = routingSettled ? startRight.value() : startRight.next();

        std::array<float, maxChannels> echoes {};
        std::array<double, maxChannels> staged {}, wows {};
        // Tape and Lo-Fi have one Wow waveform for both channels. Keep the
        // smoothers separate for style changes, and the LFO running at zero depth.
        double offset = 0.0;
        for (int ch = 0; ch < channelCount; ++ch)
        {
            const auto c = static_cast<std::size_t> (ch);
            if (! fixed)
                times[c].next();
            if (! wowSilent)
            {
                if (depth != 0.0 && (ch == 0 || wowLfo.settings().spreadCycles != 0.0))
                    offset = depth * wowLfo.value (ch);
                wowOffset[c].setTarget (offset);
                wows[c] = wowOffset[c].next();
            }
            echoes[c] = direct ? line.readWhole (ch, static_cast<int> (times[c].delay())) : readEcho (ch, wows[c]);
            staged[c] = static_cast<double> (echoes[c]);
        }
        wowLfo.advance();
        // The taps, read before this sample's write as the echoes are; heard with them below, never fed back.
        std::array<float, maxChannels> tapped {};
        const bool tapping = tapsRunout > 0;
        if (tapping)
            readTaps (tapped);
        // Diffuse before the Loop Stage, so its soft limit still holds what goes back, however the allpass stages peak.
        if (loopFade.running())
            loopChain (staged, wows);
        for (int ch = 0; ch < channelCount; ++ch)
        {
            const auto c = static_cast<std::size_t> (ch);
            staged[c] = static_cast<double> (stages[c].process (static_cast<float> (staged[c])));
        }
        for (int ch = 0; ch < channelCount; ++ch)
            piecePeak = std::max (piecePeak, std::abs (echoes[static_cast<std::size_t> (ch)]));

        // What goes back: the staged echo at Feedback, or, while Freeze holds, the echo as it is at 100%; between the
        // two while Freeze fades in or out.
        std::array<double, maxChannels> back {};
        const auto feedBack = [&] (const std::array<double, maxChannels>& echo, double level, std::array<double, maxChannels>& to)
        {
            if (channelCount == 1)
                to[0] = level * echo[0];
            else
                matrix (route, level, crossing).apply (echo[0], echo[1], to[0], to[1]);
        };
        if (share.hold == 0.0)
            feedBack (staged, fb, back);
        else
        {
            const std::array<double, maxChannels> raw { static_cast<double> (echoes[0]), static_cast<double> (echoes[1]) };
            std::array<double, maxChannels> held {};
            feedBack (raw, 1.0, held);
            if (share.hold == 1.0)
                back = held;
            else
            {
                feedBack (staged, fb, back);
                for (std::size_t c = 0; c < back.size(); ++c)
                    back[c] = (1.0 - share.hold) * back[c] + share.hold * held[c];
            }
        }

        // Into the loop: Left and Right as they are, or summed to mono into Left in Ping-Pong.
        std::array<double, maxChannels> into {};
        for (int ch = 0; ch < channelCount; ++ch)
            into[static_cast<std::size_t> (ch)] = static_cast<double> (main.channels[ch][i]);
        if (route == plugkit::FeedbackRouting::pingPong)
        {
            // Into Start's side, gliding across when Start changes.
            const double mono = 0.5 * (into[0] + into[1]);
            into = { (1.0 - toRight) * mono, toRight * mono };
        }
        for (int ch = 0; ch < channelCount; ++ch)
        {
            const auto c = static_cast<std::size_t> (ch);
            line.write (ch, static_cast<float> ((share.input == 0.0 ? 0.0 : share.input * into[c]) + back[c]));
        }
        line.advance();

        // Pitch out of the loop shifts the echoes heard, not what went back.
        if (heardFade.running())
            pitchHeard (echoes, wows);
        if (tapping)
            for (int ch = 0; ch < channelCount; ++ch)
                echoes[static_cast<std::size_t> (ch)] += tapped[static_cast<std::size_t> (ch)];

        // The wet signal: the echoes, at Width.
        if (channelCount == 2 && wide != 1.0)
        {
            const double mid = 0.5 * (static_cast<double> (echoes[0]) + static_cast<double> (echoes[1]));
            const double side = 0.5 * wide * (static_cast<double> (echoes[0]) - static_cast<double> (echoes[1]));
            echoes = { static_cast<float> (mid + side), static_cast<float> (mid - side) };
        }
        for (int ch = 0; ch < channelCount; ++ch)
            main.channels[ch][i] = echoes[static_cast<std::size_t> (ch)];
    }

    // Duck and the Gate on the wet signal, one gain on both channels, so their place beside Width makes no difference.
    wetGate.process (main, key);
    ducker.process (main, key);

    wetAnalysis.push (ConstAudioBlock { main.channels, main.numChannels, main.numSamples });
    dryWet.sum (main);
    monitor.process (main.channels, main.numChannels, main.numSamples, input.channels, input.numChannels,
                     sidechain ? sidechain->channels : nullptr, sidechain ? sidechain->numChannels : 0,
                     current.keySource == KeySource::sidechain, listening && ! current.globalBypass);

    // The echo tap: raised to this piece's peak, unless a reader has yet to take a higher one.
    float held = echoPeak.load (std::memory_order_relaxed);
    while (piecePeak > held && ! echoPeak.compare_exchange_weak (held, piecePeak, std::memory_order_relaxed))
    {
    }
}

} // namespace delay1
