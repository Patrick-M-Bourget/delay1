#pragma once

// delay1's host parameters: their IDs, which are permanent once released (hosts save sessions and automation by
// them), their layout, and the Engine's Settings read from them on the audio thread.

#include "delay1/Settings.h"

#include "plugkit/ui/OutputParameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace delay1::parameters
{

inline constexpr const char* styleId = "style";
inline constexpr const char* delayModeId = "delay_mode";
inline constexpr const char* syncId = "sync";
inline constexpr const char* noteLeftId = "note_left";
inline constexpr const char* noteRightId = "note_right";
inline constexpr const char* timeLeftId = "time_left";
inline constexpr const char* timeRightId = "time_right";
inline constexpr const char* feedbackId = "feedback";
inline constexpr const char* mixId = "mix";
inline constexpr const char* driveId = "drive";
inline constexpr const char* wowId = "wow";
inline constexpr const char* diffuseId = "diffuse";
inline constexpr const char* resonanceId = "resonance";
inline constexpr const char* lowCutId = "low_cut";
inline constexpr const char* toneId = "tone";
inline constexpr const char* duckId = "duck";
inline constexpr const char* gateId = "gate";
inline constexpr const char* gateThresholdId = "gate_threshold";
inline constexpr const char* gateReleaseId = "gate_release";
inline constexpr const char* gateHoldId = "gate_hold";
inline constexpr const char* gateAutoId = "gate_auto";
inline constexpr const char* gateHoldSyncId = "gate_hold_sync";
inline constexpr const char* gateHoldNoteId = "gate_hold_note";
inline constexpr const char* keySourceId = "key_source";
inline constexpr const char* widthId = "width";
inline constexpr const char* crossId = "cross";
inline constexpr const char* startSideId = "start_side";
inline constexpr const char* feelId = "feel";
inline constexpr const char* spreadId = "spread";
inline constexpr const char* timeChangeId = "time_change";
inline constexpr const char* pitchId = "pitch";
inline constexpr const char* pitchInLoopId = "pitch_in_loop";
inline constexpr const char* pitchMirrorId = "pitch_mirror";
// Taps: on or off, how many play (0 to plugkit::maxTaps), and each tap's Time (its fraction of Time, 0 to 1), Level
// (a gain, 0 to 1) and Pan (-1 to 1), as plugkit's TapLane edits them: "tap1_time" to "tap8_pan".
inline constexpr const char* tapsId = "taps";
inline constexpr const char* tapCountId = "tap_count";
juce::String tapTimeId (int index);
juce::String tapLevelId (int index);
juce::String tapPanId (int index);
inline constexpr const char* inputGainId = "input_gain";
inline constexpr const char* inputPanId = "input_pan";
// The Output section's, plugkit's and eq1's (plugkit/ui/OutputParameters.h): Auto Gain, Output Gain, Output Pan, Pan
// Mode and Phase Invert. Output Gain keeps the ID it shipped with, now -inf to +36 dB.
inline constexpr const char* autoGainId = "auto_gain";
inline constexpr const char* outputGainId = "output_gain";
inline constexpr const char* outputPanId = "output_pan";
inline constexpr const char* panModeId = "pan_mode";
inline constexpr const char* phaseInvertId = "phase_invert";
// plugkit's: in no Preset or A/B side, and toggled by Cmd-B (plugkit/ui/PresetSettings.h).
inline constexpr const char* globalBypassId = "global_bypass";
// Freeze's ID while it was a host parameter, which a session or a Preset saved then still holds. Freeze is no longer one:
// it plays now and is never saved (SettingsReader::setFreeze), so clap-validator's reload checks hold.
inline constexpr const char* formerFreezeId = "freeze";

// Feedback, Mix, Wow, Diffuse, Duck, Width and Cross read in percent: the host parameter holds the percent, Settings the
// share.
inline constexpr double percent = 100.0;

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// The Note Value choices in their order, each as plugkit's valueText::noteValue writes it: "1/8 dotted".
juce::StringArray noteValueNames();

// Reads the Engine's Settings from the host parameters: lock-free, so the audio thread reads it once per block.
class SettingsReader
{
public:
    explicit SettingsReader (juce::AudioProcessorValueTreeState& parameters);
    Settings read() const;

    // Freeze, which no host parameter holds: the Freeze button sets it, and loading a Preset or restoring a session turns
    // it off, so it is never saved and never comes back on. Any thread.
    void setFreeze (bool on) { freeze.store (on); }
    bool freezeOn() const { return freeze.load(); }

private:
    std::atomic<float>* style;
    std::atomic<float>* delayMode;
    std::atomic<float>* sync;
    std::atomic<float>* noteLeft;
    std::atomic<float>* noteRight;
    std::atomic<float>* timeLeft;
    std::atomic<float>* timeRight;
    std::atomic<float>* feedback;
    std::atomic<float>* mix;
    std::atomic<float>* drive;
    std::atomic<float>* wow;
    std::atomic<float>* diffuse;
    std::atomic<float>* resonance;
    std::atomic<float>* lowCut;
    std::atomic<float>* tone;
    std::atomic<float>* duck;
    std::atomic<float>* gate;
    std::atomic<float>* gateThreshold;
    std::atomic<float>* gateRelease;
    std::atomic<float>* gateHold;
    std::atomic<float>* gateAuto;
    std::atomic<float>* gateHoldSync;
    std::atomic<float>* gateHoldNote;
    std::atomic<float>* keySource;
    std::atomic<float>* width;
    std::atomic<float>* cross;
    std::atomic<float>* startSide;
    std::atomic<float>* feel;
    std::atomic<float>* spread;
    std::atomic<float>* timeChange;
    std::atomic<float>* pitch;
    std::atomic<float>* pitchInLoop;
    std::atomic<float>* pitchMirror;
    std::atomic<float>* taps;
    std::atomic<float>* tapCount;
    std::array<std::atomic<float>*, plugkit::maxTaps> tapTime {}, tapLevel {}, tapPan {};
    std::atomic<float>* inputGain;
    std::atomic<float>* inputPan;
    plugkit::ui::OutputParameterReader output;
    std::atomic<float>* globalBypass;
    std::atomic<bool> freeze { false };
};

} // namespace delay1::parameters
