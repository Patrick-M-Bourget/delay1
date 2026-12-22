#pragma once

// What the Engine plays with: the settings the Plugin Shell reads from its host parameters once per block and hands to
// the audio thread. Plain C++, as the whole Engine is.

#include "plugkit/Lfo.h"
#include "plugkit/NoteValue.h"
#include "plugkit/TapSet.h"
#include "plugkit/OutputStage.h"

#include <array>

namespace delay1
{

// A parameter's range, in its own unit: the one place it is written, which the Plugin Shell's parameters and the
// Engine's tests read.
struct ParameterRange
{
    double low, high;
};

namespace parameterRanges
{
// Time, each channel's delay while Sync is off, in ms.
inline constexpr ParameterRange timeMs { 1.0, 4000.0 };
// Feedback, as a gain: 1 is 100%, each echo as loud as the last.
inline constexpr ParameterRange feedback { 0.0, 2.0 };
// Mix, Wow, Diffuse, Cross, Duck and Width, each a share from 0 to 1 (0 to 100%).
inline constexpr ParameterRange share { 0.0, 1.0 };
// Drive, in dB.
inline constexpr ParameterRange driveDb { 0.0, 24.0 };
// Low Cut, in Hz: its bottom end is Off.
inline constexpr ParameterRange lowCutHz { 20.0, 2000.0 };
// Tone, the High Cut, in Hz: its top end is Off.
inline constexpr ParameterRange toneHz { 1000.0, 20000.0 };
// Gate Threshold, in dBFS, and Gate Release, in ms.
inline constexpr ParameterRange gateThresholdDb { -60.0, 0.0 };
inline constexpr ParameterRange gateHoldMs { 10.0, 1000.0 };
inline constexpr ParameterRange gateReleaseMs { 10.0, 1000.0 };
// Feel, in ms, early (negative) or late.
inline constexpr ParameterRange feelMs { -20.0, 20.0 };
// Spread, in ms, added to Left and taken from Right in Single.
inline constexpr ParameterRange spreadMs { 0.0, 25.0 };
// Pitch, in semitones, either way.
inline constexpr ParameterRange pitchSemitones { -12.0, 12.0 };
} // namespace parameterRanges

// The longest delay the line holds, in seconds: a longer time (a long note at a slow tempo) is held at it.
inline constexpr double longestDelaySeconds = 8.0;
// How far Wow moves the read at 100%, either way, in ms.
inline constexpr double wowDepthMs = 2.0;
// The longest tail the Engine reports, in seconds: with Feedback at 100% or more, or Freeze on, the repeats never fall
// away by themselves.
inline constexpr double longestTailSeconds = 30.0;

// A Style: a set of settings for plugkit's pieces, not an engine of its own. In this order, which never changes, so a
// choice parameter can store the index.
enum class Style
{
    clean,
    tape,
    analog,
    loFi
};
inline constexpr std::array<Style, 4> styles { Style::clean, Style::tape, Style::analog, Style::loFi };
const char* styleName (Style style);

// How the two channels' echoes run. In this order, which never changes.
// - single: one time (Left's) on both channels, Spread apart, each fed back into itself.
// - dual: Left and Right each at their own time, each fed back into itself.
// - pingPong: the input summed to mono into Left, each echo fed back into the other side, so the echoes bounce.
enum class DelayMode
{
    single,
    dual,
    pingPong
};
inline constexpr std::array<DelayMode, 3> delayModes { DelayMode::single, DelayMode::dual, DelayMode::pingPong };
const char* delayModeName (DelayMode mode);

// Which side Ping-Pong's first echo plays on: the input goes into that side's line. In this order, which never
// changes.
enum class StartSide
{
    left,
    right
};
inline constexpr std::array<StartSide, 2> startSides { StartSide::left, StartSide::right };
const char* startSideName (StartSide side);

// What a time change does: the Style's way, a Glide that bends the pitch, or a Jump that crossfades with no bend. In
// this order, which never changes.
enum class TimeChange
{
    byStyle,
    glide,
    jump
};
inline constexpr std::array<TimeChange, 3> timeChanges { TimeChange::byStyle, TimeChange::glide, TimeChange::jump };
const char* timeChangeName (TimeChange change);

// What Duck and the Gate listen to: the main input, or the Sidechain. In this order, which never changes.
enum class KeySource
{
    input,
    sidechain
};
inline constexpr std::array<KeySource, 2> keySources { KeySource::input, KeySource::sidechain };
const char* keySourceName (KeySource source);

// The Note Values a synced time can take, 1/64 to 2 bars, each straight, dotted or triplet: length by length, the
// three feels of each in turn, so a choice parameter stores the index (plugkit's noteValueAt and noteValueIndex, with
// this count).
inline constexpr int noteValueCount = 8 * 3;
inline constexpr int gateHoldNoteCount = 6 * 3; // 1/64 through 1/2, as in reverb1.

struct Settings
{
    Style style = Style::tape;
    DelayMode delayMode = DelayMode::single;
    // Sync on: each channel's time is its Note Value's length at the host's tempo; off, its Time in ms.
    bool sync = true;
    plugkit::NoteValue noteLeft { plugkit::NoteLength::eighth, plugkit::NoteFeel::dotted };
    plugkit::NoteValue noteRight { plugkit::NoteLength::eighth, plugkit::NoteFeel::dotted };
    double timeLeftMs = 375.0;
    double timeRightMs = 375.0;
    // As a gain (parameterRanges::feedback).
    double feedback = 0.4;
    // The wet share of the output: dry 1 - mix, wet mix.
    double mix = 0.3;
    double driveDb = 0.0;
    double wow = 0.0;
    // Diffuse: how far each pass through the loop smears its echo, from crisp (0, the Diffuser skipped) to a wash
    // (plugkit's Diffuser before each channel's Loop Stage, inside the feedback).
    double diffuse = 0.0;
    // Pitch: the repeats shifted by this many semitones (plugkit's PitchShifter); 0 skips it. In the loop (the default)
    // each pass shifts again, so the repeats climb or fall (a shimmer); out of it only the echoes heard are shifted,
    // once.
    double pitchSemitones = 0.0;
    bool pitchInLoop = true;
    // Pitch Mirror: Right shifts the other way, by -pitchSemitones, so a small shift widens like a chorus and in the loop
    // the left repeats climb while the right ones fall. Off (the default) both sides shift alike. Mono has no Right.
    bool pitchMirror = false;
    // Taps: extra echoes between two main ones (plugkit's TapSet), each at its fraction of Left's delay time, with a
    // level and a pan; heard once a pass, never fed back, so they repeat with the echoes as the loop rings out. Off
    // (the default) or with no taps they are skipped. tapCount of tapList play; the rest wait for Count to grow.
    bool taps = false;
    int tapCount = 4;
    std::array<plugkit::Tap, plugkit::maxTaps> tapList = plugkit::tapPattern (plugkit::TapPattern::even, 4);
    // Low Cut and Tone (the High Cut) in the loop, in Hz; 0 is Off.
    double lowCutHz = 80.0;
    double toneHz = 6000.0;
    // Resonance: how far Tone rings at its corner, 0 (the default, Tone's one-pole) to 1 (a 2-pole low-pass at Q 4,
    // +12 dB at the corner; plugkit's LoopStage Resonance). Each pass rings a little more; with Feedback above about
    // 1 / Q the loop sings at the corner by itself, held by the Loop Stage's soft limit. Nothing while Tone is Off.
    double toneResonance = 0.0;
    // Duck and the Gate on the repeats, keyed from keySource: Duck lowers them by up to 24 dB while the key is loud, and
    // the Gate closes them while it is under gateThresholdDb (plugkit's Ducker and wet Gate).
    double duck = 0.0;
    bool gateOn = false;
    double gateThresholdDb = -40.0;
    double gateReleaseMs = 150.0;
    double gateHoldMs = 10.0; // Same hold as sessions recorded before Hold was adjustable.
    bool gateAuto = false;
    bool gateHoldSync = false;
    plugkit::NoteValue gateHoldNote { plugkit::NoteLength::eighth, plugkit::NoteFeel::straight };
    KeySource keySource = KeySource::input;
    // The wet signal's stereo width: 1 as it is, 0 mono.
    double width = 1.0;
    // In Ping-Pong, how much of each echo crosses to the other side: 1 (the default) bounces every echo, less keeps
    // 1 - cross of it on its own side, so the bounce softens toward two echoes on the sides they started on. Single and
    // Dual never cross.
    double cross = 1.0;
    StartSide startSide = StartSide::left;
    // Freeze: the input into the loop fades out and what is in the line repeats unchanged.
    bool freeze = false;
    double feelMs = 0.0;
    double spreadMs = 0.0;
    TimeChange timeChange = TimeChange::byStyle;
    // Trim and balance before dry/wet split and internal key detection.
    double inputGainDb = 0.0;
    double inputPan = 0.0;
    // The Output section, plugkit's and eq1's: Output Gain (-infinity to +36 dB), Output Pan, Pan Mode and Phase
    // Invert, last of all (plugkit's OutputStage).
    plugkit::OutputSettings output;
    // Auto Gain: the output brought back to the input's loudness, as plugkit's MeasuredAutoGain measures it, with
    // Output Gain a trim on top. Off by default.
    bool autoGain = false;
    // Global Bypass, or the host's bypass: the dry signal plays as it is, the Output section gliding back to where it
    // changes nothing (0 dB, centred, not inverted, no Auto Gain), and the
    // repeats ring out over it, the input into the loop faded out (plugkit's docs/adr/0005).
    bool globalBypass = false;

#if defined(__GNUC__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wfloat-equal" // exactly equal: settings that changed nothing are skipped
#endif
    bool operator== (const Settings&) const = default;
#if defined(__GNUC__)
    #pragma GCC diagnostic pop
#endif
};

// What a Style sets. Choosing one writes its Low Cut and Tone into those controls (the Plugin Shell does that); the
// rest it sets behind the panel, for as long as it is the Style.
struct StyleVoicing
{
    double lowCutHz, toneHz;   // written into Low Cut and Tone on choosing the Style; 0 is Off
    double driveOffsetDb;      // added to Drive in the loop's saturation
    bool saturatesAtZeroDrive; // whether the saturation runs at Drive 0 (Clean's doesn't)
    plugkit::LfoShape wowShape;
    double wowRateHz;
    double wowSpreadCycles;    // how far Right's wow leads Left's, in cycles
    bool glides;               // a time change glides, or jumps with a crossfade
};
StyleVoicing voicing (Style style);

// Whether a time change glides with these settings: Time Change's choice, or the Style's way when it is By Style.
bool timeChangeGlides (const Settings& settings);

// Channel channel's delay time in seconds before Feel, Spread and Wow, at bpm quarter notes a minute: its Note Value's
// length while synced, else its Time. Right's is Left's except in Dual. Held at longestDelaySeconds.
double baseDelaySeconds (const Settings& settings, int channel, double bpm);

} // namespace delay1
