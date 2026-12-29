#pragma once

#include "plugkit/TapRing.h"

// delay1's DSP Engine: plain C++, with no JUCE (tests/engine/NoJuce.cmake checks it). The Plugin Shell (plugin/) owns
// one, and feeds it its Settings, the host's Transport and its audio on the audio thread, and tells the host its tail
// and its latency.
//
// A stereo echo built from plugkit's feedback pieces (the spec's Signal flow):
// - Into the loop: the input on Left and Right as it is (Single, Dual), or summed to mono into Left (Ping-Pong).
//   Freeze and Global Bypass fade it out (plugkit's Freeze, which also holds the echo while Freeze is on).
// - Read: each channel is read before it is written (plugkit's DelayLine, a cubic Hermite read) at its delay time:
//   Time, or its Note Value at the host's tempo, plus Feel, plus or minus Spread in Single, moved by the Wow LFO
//   (plugkit's Lfo, shaped by the Style). plugkit's DelayTime glides each new time, or jumps to it with a crossfade.
// - Loop stage: each echo goes through plugkit's LoopStage (Low Cut, Tone as the High Cut, saturation at Drive plus
//   the Style's offset, the DC blocker and the soft limit) and back through the feedback matrix at Feedback, into its
//   own channel or, in Ping-Pong, the other (Cross of it; the rest stays on its own side), the first echo on Start's
//   side. While Freeze holds, the echo goes back as it is, at 100%.
// - Pitch: plugkit's PitchShifter, in the loop chain before the Diffuser (each pass shifts again, a shimmer) or on
//   the echoes heard (shifted once), on a read as early as its heads are late, so the repeats keep their time. At 0
//   semitones it is skipped, once faded out.
// - Taps: plugkit's TapSet reads the line at fractions of Left's delay time and adds what it reads to the echoes heard,
//   never to what goes back, so its pattern plays between each pair of echoes as the loop rings out. Off, it is skipped
//   once faded out.
// - Diffuse: between the read and the Loop Stage, plugkit's Diffuser (four allpass stages a channel) smears what goes
//   back, never the echo heard as it is read, so each repeat is more of a wash than the one before; the Loop Stage's
//   soft limit still holds what it gives. Its stages delay by about 30 ms in all, so it reads that much earlier and
//   the repeats keep their time (down to times that short). At Diffuse 0 it is skipped, once it has faded out, and
//   the loop is bit for bit what it was without it.
// - Out: Width on the wet signal, then Mix (plugkit's DryWet), then the Output section (plugkit's OutputStage): Output
//   Gain plus Auto Gain, Output Pan in its Pan Mode and Phase Invert. Auto Gain is plugkit's MeasuredAutoGain, the
//   input's loudness against what Mix gives, measured while Global Bypass is off.
//
// - Duck and the Gate: on the wet signal only, after the loop and before Width, never on what is fed back. Each listens
//   to the key Key Source picks: the dry input, or the Sidechain (with none connected, Duck doesn't duck and the Gate
//   stays open). The Gate (plugkit's GateStage, as wetGateSettings plays it) closes the repeats to silence while the
//   key is under Gate Threshold; plugkit's Ducker lowers them by up to 24 dB (Duck 100%) while the key is loud. At Duck 0
//   and Gate Off the wet passes bit for bit.
//
// The echo tap: readEchoPeak() takes the echoes' peak since the last read, for the editor's visualizer.
//
// The loop reads before it writes and the saturation runs at 1x, so the Engine adds no latency. Under Global Bypass
// the input into the loop fades out and the repeats ring out over the dry signal (plugkit's docs/adr/0005).

#include "delay1/Settings.h"

#include "plugkit/AudioBlock.h"
#include "plugkit/DelayLine.h"
#include "plugkit/DelayTime.h"
#include "plugkit/Diffuser.h"
#include "plugkit/DryWet.h"
#include "plugkit/Ducker.h"
#include "plugkit/FeedbackLoop.h"
#include "plugkit/Freeze.h"
#include "plugkit/Lfo.h"
#include "plugkit/PitchShifter.h"
#include "plugkit/MeasuredAutoGain.h"
#include "plugkit/InputStage.h"
#include "plugkit/OutputStage.h"
#include "plugkit/Smoother.h"
#include "plugkit/TapSet.h"
#include "plugkit/Transport.h"
#include "plugkit/KeySource.h"
#include "plugkit/KeyListen.h"
#include "plugkit/WetGate.h"

#include <array>
#include <atomic>

namespace delay1
{

using plugkit::AudioBlock;
using plugkit::ConstAudioBlock;

class Engine
{
public:
    static constexpr int maxChannels = 2;

    // Before the first block, and whenever the sample rate, the most samples a block holds, or the main channels (1 or
    // 2) change. Allocates the delay line (longestDelaySeconds) and whatever process() needs, and clears it. Everything
    // jumps to the current settings.
    void prepare (double sampleRate, int maximumBlockSize, int numChannels);

    // The settings for the next block onward. Audio thread; allocates nothing.
    void setSettings (const Settings& settings);
    void clearAuditionFade() noexcept { monitor.reset(); }
    const Settings& settings() const { return current; }

    // The host's tempo and play head for the next block, at its first sample. A synced time follows the tempo by the
    // Time Change mode. Audio thread; allocates nothing.
    void setTransport (const plugkit::Transport& transport);
    // Momentary audition, set on the audio thread. Never feeds back into the loop.
    void setKeyListen (bool held) { listening = held; }

    // How long the output rings on after the input stops, in seconds, with these settings at bpm (the host's tempo, for
    // a synced time): the time the repeats take to fall 60 dB, the delay times (plus the Diffuser's own ring at
    // Diffuse) 3 / log10 (1 / Feedback), at most
    // longestTailSeconds, and longestTailSeconds with Feedback at 100% or more or Freeze on. Any thread.
    static double tailSecondsFor (const Settings& settings, double bpm = plugkit::fallbackBpm);

    // The Loop Stage's filters' gain for one pass at hz, as they run at sampleRate with these settings: Low Cut and Tone
    // (each a one-pole, off at 0) and the DC blocker, for the Tone view's curves. Any thread.
    static double loopFilterGain (const Settings& settings, double hz, double sampleRate);

    // How many samples the output lags the input by: none, with any settings. Any thread.
    static int latencySamplesFor (const Settings& settings, double sampleRate);

    // Plays main in place, a NaN or infinite input sample as silence, listening to the Sidechain's block (or none),
    // which holds as many samples. Audio thread; allocates nothing.
    void process (AudioBlock main, const ConstAudioBlock* sidechain = nullptr);
    // As above, for a plain array of channels.
    void process (float* const* audio, int numChannels, int numSamples) { process ({ audio, numChannels, numSamples }); }

    // Channel channel's delay time now, in samples, before Wow: where its read is, or moves to while it crossfades.
    double delaySamples (int channel) const { return times[static_cast<std::size_t> (channel)].delay(); }
    // The time a channel's delay is moving to, in samples, before Wow.
    double targetDelaySamples (int channel) const { return times[static_cast<std::size_t> (channel)].getTarget(); }

    // How far Duck lowers the wet signal at Duck 100%, in dB.
    static constexpr double fullDuckDb = 24.0;

    // Audio thread only, after process(). The editor receives a separate atomic snapshot.
    double lastDuckReductionDb() const { return ducker.lastGainReductionDb(); }

    // The echoes' peak since the last read, over every channel, as read from the line before Width and Mix, so it
    // shows the repeats at any Mix; this read resets it. The audio thread raises it once a piece; one reader thread
    // (the editor's) takes it. Lock-free, allocating nothing.
    // Single-reader taps for the Frequency display, before processing and before the dry/wet mix.
    plugkit::MeanTap& analysis (bool wet) { return wet ? wetAnalysis : inputAnalysis; }

    float readEchoPeak() { return echoPeak.exchange (0.0f, std::memory_order_relaxed); }

    // Auto Gain's correction now, in dB: what the Output stage adds to Output Gain while Auto Gain is on (and Global
    // Bypass off). Any thread.
    double autoGainDb() const { return autoGainNow.load (std::memory_order_relaxed); }

    // Audio thread only, after process(). Includes input gain and balance.
    float lastInputPeak() const { return blockInputPeak; }

private:
    plugkit::MeanTap inputAnalysis, wetAnalysis;
    // Hands the current settings and transport to every stage, at once with snap.
    void apply (bool snap);
    void updateGate (bool snap);
    // Hands the Output stage its settings and Auto Gain's correction: where it changes nothing under Global Bypass.
    void applyOutput (bool snap);
    // A piece of at most a run, from the run grid's runPosition.
    template <int channelCount>
    void processPiece (AudioBlock main, const ConstAudioBlock* sidechain);
    // The settings' delay time for a channel, in samples, before Wow: base, Feel and Spread, held within the line.
    double targetSamples (int channel) const;
    // The loop's routing for the settings and the channels prepared.
    plugkit::FeedbackRouting routing() const;
    // The feedback matrix at level for route: Ping-Pong's crosses by crossing (Cross, as it glides).
    static plugkit::FeedbackMatrix matrix (plugkit::FeedbackRouting route, double level, double crossing);
    // An insert that runs only while it is wanted, and for a run-out after: it fades in once its own delay has filled
    // (its warm-up) and out to nothing, then stops, so a stopped insert leaves the Engine bit for bit as without it.
    struct InsertFade
    {
        plugkit::Smoother share; // how much of the insert is heard, 0 to 1
        bool wanted = false;
        int runout = 0, warmup = 0;

        bool running() const { return runout > 0; }
        // Wanted or not with the settings now; fill is its warm-up, in samples; snap puts it there at once.
        void want (bool on, int fill, int runoutSamples, bool snap);
        // A sample on: the share now. stopped turns true on the sample it stops.
        double next (bool& stopped);
    };
    // The loop chain, between the read and the Loop Stage: Pitch in the loop, then the Diffuser, on a read earlier by
    // the chain's delay, so what it gives lands in time. Moves each channel's echo on its way to the Loop Stage toward
    // it by the chain's share.
    void loopChain (std::array<double, maxChannels>& toStage, const std::array<double, maxChannels>& wowSamples);
    // Stops the loop chain: clears it and puts its Diffuser and Pitch where they start next time.
    void stopLoopChain();
    // Each channel's shift in semitones: Pitch, and on Right its opposite while Pitch Mirror is on.
    double pitchSemitonesFor (int channel) const { return current.pitchMirror && channel == 1 ? -current.pitchSemitones : current.pitchSemitones; }
    // Pitch out of the loop: the echoes heard moved toward a shifted read, as early as the shifter is late.
    void pitchHeard (std::array<float, maxChannels>& echoes, const std::array<double, maxChannels>& wowSamples);
    // Whether the settings want the loop chain, and Pitch in it or on the echoes heard.
    bool pitchInLoopWanted() const { return current.pitchSemitones != 0.0 && current.pitchInLoop; }
    bool pitchHeardWanted() const { return current.pitchSemitones != 0.0 && ! current.pitchInLoop; }
    bool loopChainWanted() const { return current.diffuse > 0.0 || pitchInLoopWanted(); }
    // The read of channel channel this sample, offset by wowSamples.
    // The taps' sound for this sample (Taps, above), read before the write; counts down their run-out once turned off.
    void readTaps (std::array<float, maxChannels>& tapped);
    float readEcho (int channel, double wowSamples) const;

    Settings current;
    plugkit::Transport transport;
    double sampleRate = 48000.0;
    int channels = 2;
    int runPosition = 0;

    plugkit::DelayLine line;
    std::array<plugkit::LoopStage, maxChannels> stages;
    std::array<plugkit::DelayTime, maxChannels> times;
    plugkit::Lfo wowLfo;
    std::array<plugkit::Smoother, maxChannels> wowOffset; // each channel's Wow offset, in samples
    plugkit::Smoother wowDepth;                             // Wow's depth, in samples
    plugkit::Smoother feedback;                             // as a gain
    plugkit::Freeze freeze;                                 // the input's share of the loop and the held echo's
    plugkit::Smoother width;
    plugkit::Smoother crossAmount;                          // Cross, as a share
    plugkit::Smoother startRight;                           // Ping-Pong's input share into Right: 0 on Left, 1 on Right
    plugkit::Smoother lowCutOctaves, toneOctaves;           // Low Cut and Tone, in octaves above 1 Hz, while on
    plugkit::Smoother toneResonance;                        // Resonance, 0 to 1
    plugkit::Smoother driveDb;                              // Drive plus the Style's offset
    bool lowCutOn = false, toneOn = false, saturationOn = false;
    plugkit::Diffuser diffuser;                             // Diffuse, in the loop chain
    std::array<double, maxChannels> diffuserDelay {};       // each channel's Diffuser delay, in samples
    // Pitch, in the loop chain or on the echoes heard: a shifter a channel, so Pitch Mirror can turn Right's the other way.
    std::array<plugkit::PitchShifter, maxChannels> loopPitch, heardPitch;
    plugkit::Smoother loopPitchShare;                       // Pitch's share in the loop chain
    double pitchDelay = 0.0;                                // the shifter's delay, its heads' average, in samples
    plugkit::TapSet tapSet;
    int tapsRunout = 0; // samples the taps play on for, fading out once turned off
    InsertFade loopFade, heardFade;                         // the loop chain's, and Pitch on the echoes heard
    plugkit::DryWet dryWet;
    plugkit::InputStage inputStage;
    float blockInputPeak = 0.0f;
    plugkit::OutputStage output;
    plugkit::MeasuredAutoGain autoGain;
    std::atomic<double> autoGainNow { 0.0 };
    plugkit::dynamics::Ducker ducker;
    plugkit::dynamics::GateStage wetGate;
    plugkit::KeyListen monitor;
    bool listening = false;
    std::array<std::array<float, plugkit::runSamples>, maxChannels> keyCopy {}; // a piece's dry input, the Input key
    std::atomic<float> echoPeak { 0.0f };
    static_assert (std::atomic<float>::is_always_lock_free);
};

} // namespace delay1
