#include "Parameters.h"

#include "plugkit/ui/ValueText.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace delay1::parameters
{

namespace
{

// A range that moves evenly.
juce::NormalisableRange<float> linearRange (ParameterRange range)
{
    return { static_cast<float> (range.low), static_cast<float> (range.high) };
}

// A range in percent, of a share from low to high.
juce::NormalisableRange<float> percentRange (ParameterRange range)
{
    return { static_cast<float> (range.low * percent), static_cast<float> (range.high * percent) };
}

// A range that moves evenly in log space, as times and frequencies are heard: each doubling takes the same travel.
// The maths runs in double, so a value set by the host survives save and reload exactly. As comp1's and gate1's.
juce::NormalisableRange<float> logRange (ParameterRange range)
{
    return { static_cast<float> (range.low),
             static_cast<float> (range.high),
             [] (float start, float end, float normalised) {
                 return static_cast<float> (start * std::pow (double { end } / start, double { normalised }));
             },
             [] (float start, float end, float value) {
                 return static_cast<float> (std::log (double { value } / start) / std::log (double { end } / start));
             },
             [] (float, float, float value) { return value; } };
}

// Fixed-precision text, so value -> text -> value -> text round-trips.
juce::AudioParameterFloatAttributes withText (int decimals, const juce::String& label)
{
    return juce::AudioParameterFloatAttributes()
        .withLabel (label)
        .withStringFromValueFunction ([decimals] (float value, int) { return juce::String (value, decimals); })
        .withValueFromStringFunction ([] (const juce::String& text) { return text.getFloatValue(); });
}

// A frequency's text, in Hz with no decimals, or "Off" at the end of its range that switches the filter off.
juce::AudioParameterFloatAttributes cutText (float offAt)
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("Hz")
        .withStringFromValueFunction ([offAt] (float value, int) {
            return juce::exactlyEqual (value, offAt) ? juce::String ("Off") : juce::String (juce::roundToInt (value));
        })
        .withValueFromStringFunction ([offAt] (const juce::String& text) {
            return text.trim().equalsIgnoreCase ("off") ? offAt : text.getFloatValue();
        });
}

std::unique_ptr<juce::AudioParameterFloat> floatParameter (const juce::String& id,
                                                           const juce::String& name,
                                                           juce::NormalisableRange<float> range,
                                                           double defaultValue,
                                                           juce::AudioParameterFloatAttributes attributes)
{
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, std::move (range), static_cast<float> (defaultValue), std::move (attributes));
}

std::unique_ptr<juce::AudioParameterBool> onOff (const char* id, const juce::String& name, bool defaultValue)
{
    return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, defaultValue);
}

template <typename Choice, std::size_t count>
std::unique_ptr<juce::AudioParameterChoice> choiceParameter (const char* id,
                                                             const juce::String& name,
                                                             const std::array<Choice, count>& choices,
                                                             const char* (*nameOf) (Choice),
                                                             Choice defaultValue)
{
    juce::StringArray names;
    for (const auto choice : choices)
        names.add (nameOf (choice));
    return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, names, static_cast<int> (defaultValue));
}

bool isOn (const std::atomic<float>* value) { return value->load() >= 0.5f; }

int indexOf (const std::atomic<float>* value) { return juce::roundToInt (value->load()); }

template <typename Choice, std::size_t count>
Choice choiceOf (const std::atomic<float>* value, const std::array<Choice, count>& choices)
{
    return choices[static_cast<std::size_t> (std::clamp (indexOf (value), 0, static_cast<int> (count) - 1))];
}

double shareOf (const std::atomic<float>* value) { return static_cast<double> (value->load()) / percent; }

} // namespace

juce::StringArray noteValueNames()
{
    juce::StringArray names;
    for (int index = 0; index < noteValueCount; ++index)
        names.add (plugkit::ui::valueText::noteValue (plugkit::noteValueAt (index, noteValueCount)));
    return names;
}

juce::String tapTimeId (int index) { return "tap" + juce::String (index + 1) + "_time"; }
juce::String tapLevelId (int index) { return "tap" + juce::String (index + 1) + "_level"; }
juce::String tapPanId (int index) { return "tap" + juce::String (index + 1) + "_pan"; }

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    namespace ranges = parameterRanges;
    const Settings defaults;
    const auto defaultNote = plugkit::noteValueIndex (defaults.noteLeft, noteValueCount);
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    // The choices are each enum's and the Note Values', in their order, which sessions save by index: it never changes.
    layout.add (choiceParameter (styleId, "Style", styles, styleName, defaults.style),
                choiceParameter (delayModeId, "Delay Mode", delayModes, delayModeName, defaults.delayMode),
                onOff (syncId, "Sync", defaults.sync),
                std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { noteLeftId, 1 }, "Note Value Left", noteValueNames(), defaultNote),
                std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { noteRightId, 1 }, "Note Value Right", noteValueNames(), defaultNote),
                floatParameter (timeLeftId, "Time Left", logRange (ranges::timeMs), defaults.timeLeftMs, withText (1, "ms")),
                floatParameter (timeRightId, "Time Right", logRange (ranges::timeMs), defaults.timeRightMs, withText (1, "ms")),
                floatParameter (feedbackId, "Feedback", percentRange (ranges::feedback), defaults.feedback * percent, withText (1, "%")),
                floatParameter (mixId, "Mix", percentRange (ranges::share), defaults.mix * percent, withText (1, "%")),
                floatParameter (driveId, "Drive", linearRange (ranges::driveDb), defaults.driveDb, withText (1, "dB")),
                floatParameter (wowId, "Wow", percentRange (ranges::share), defaults.wow * percent, withText (1, "%")),
                floatParameter (diffuseId, "Diffuse", percentRange (ranges::share), defaults.diffuse * percent, withText (1, "%")),
                floatParameter (resonanceId, "Resonance", percentRange (ranges::share), defaults.toneResonance * percent, withText (1, "%")),
                floatParameter (lowCutId, "Low Cut", logRange (ranges::lowCutHz), defaults.lowCutHz, cutText (static_cast<float> (ranges::lowCutHz.low))),
                floatParameter (toneId, "Tone", logRange (ranges::toneHz), defaults.toneHz, cutText (static_cast<float> (ranges::toneHz.high))),
                floatParameter (duckId, "Duck", percentRange (ranges::share), defaults.duck * percent, withText (1, "%")),
                onOff (gateId, "Gate", defaults.gateOn),
                floatParameter (gateThresholdId, "Gate Threshold", linearRange (ranges::gateThresholdDb), defaults.gateThresholdDb, withText (1, "dB")),
                floatParameter (gateReleaseId, "Gate Release", logRange (ranges::gateReleaseMs), defaults.gateReleaseMs, withText (0, "ms")),
                choiceParameter (keySourceId, "Key Source", keySources, keySourceName, defaults.keySource),
                floatParameter (gateHoldId, "Gate Hold", logRange (ranges::gateHoldMs), defaults.gateHoldMs, withText (0, "ms")),
                onOff (duckGateBypassId, "Duck & Gate Bypass", defaults.duckGateBypass),
                floatParameter (widthId, "Width", percentRange (ranges::share), defaults.width * percent, withText (1, "%")),
                floatParameter (crossId, "Cross", percentRange (ranges::share), defaults.cross * percent, withText (1, "%")),
                choiceParameter (startSideId, "Start Side", startSides, startSideName, defaults.startSide),
                floatParameter (feelId, "Feel", linearRange (ranges::feelMs), defaults.feelMs, withText (1, "ms")),
                floatParameter (spreadId, "Spread", linearRange (ranges::spreadMs), defaults.spreadMs, withText (1, "ms")),
                choiceParameter (timeChangeId, "Time Change", timeChanges, timeChangeName, defaults.timeChange),
                // Pitch, in whole semitones.
                floatParameter (pitchId, "Pitch", juce::NormalisableRange<float> (static_cast<float> (ranges::pitchSemitones.low),
                                                                                 static_cast<float> (ranges::pitchSemitones.high), 1.0f),
                                defaults.pitchSemitones, withText (0, "st")),
                onOff (pitchInLoopId, "Pitch In Loop", defaults.pitchInLoop),
                onOff (pitchMirrorId, "Pitch Mirror", defaults.pitchMirror));
    // Taps: as plugkit's TapLane reads them, Time in percent of Time, Level in dB, Pan as L, C or R.
    layout.add (onOff (tapsId, "Taps", defaults.taps),
                std::make_unique<juce::AudioParameterInt> (juce::ParameterID { tapCountId, 1 }, "Tap Count", 0, plugkit::maxTaps, defaults.tapCount));
    for (int i = 0; i < plugkit::maxTaps; ++i)
    {
        const juce::String n (i + 1);
        const auto& tap = defaults.tapList[static_cast<std::size_t> (i)];
        layout.add (floatParameter (tapTimeId (i), "Tap " + n + " Time", juce::NormalisableRange<float> (0.0f, 1.0f), tap.fraction,
                                    juce::AudioParameterFloatAttributes()
                                        .withStringFromValueFunction ([] (float v, int) { return plugkit::ui::valueText::percent (v * 100.0); })
                                        .withValueFromStringFunction ([] (const juce::String& text) { return text.getFloatValue() / 100.0f; })),
                    floatParameter (tapLevelId (i), "Tap " + n + " Level", juce::NormalisableRange<float> (0.0f, 1.0f), tap.level,
                                    juce::AudioParameterFloatAttributes()
                                        .withStringFromValueFunction ([] (float v, int) {
                                            return plugkit::ui::valueText::signedDb (v > 0.0f ? 20.0 * std::log10 (static_cast<double> (v))
                                                                                             : -std::numeric_limits<double>::infinity());
                                        })
                                        .withValueFromStringFunction ([] (const juce::String& text) {
                                            // The text as written: a true minus (U+2212) is a minus, and "-inf" silence.
                                            const auto t = text.replaceCharacter (juce::juce_wchar (0x2212), '-').trim();
                                            return t.containsIgnoreCase ("inf") ? 0.0f : juce::Decibels::decibelsToGain (t.getFloatValue(), -100.0f);
                                        })),
                    floatParameter (tapPanId (i), "Tap " + n + " Pan", juce::NormalisableRange<float> (-1.0f, 1.0f), tap.pan,
                                    juce::AudioParameterFloatAttributes()
                                        .withStringFromValueFunction ([] (float v, int) {
                                            const int p = juce::roundToInt (v * 100.0f);
                                            return p == 0 ? juce::String ("C") : (p < 0 ? "L" : "R") + juce::String (std::abs (p));
                                        })
                                        .withValueFromStringFunction ([] (const juce::String& text) {
                                            const auto t = text.trim().toUpperCase();
                                            const float amount = t.substring (1).getFloatValue() / 100.0f;
                                            return t.startsWith ("L") ? -amount : (t.startsWith ("R") ? amount : 0.0f);
                                        })));
    }
    plugkit::ui::addOutputParameters (layout);
    layout.add (onOff (globalBypassId, "Global Bypass", false));
    return layout;
}

SettingsReader::SettingsReader (juce::AudioProcessorValueTreeState& parameters)
    : style (parameters.getRawParameterValue (styleId)),
      delayMode (parameters.getRawParameterValue (delayModeId)),
      sync (parameters.getRawParameterValue (syncId)),
      noteLeft (parameters.getRawParameterValue (noteLeftId)),
      noteRight (parameters.getRawParameterValue (noteRightId)),
      timeLeft (parameters.getRawParameterValue (timeLeftId)),
      timeRight (parameters.getRawParameterValue (timeRightId)),
      feedback (parameters.getRawParameterValue (feedbackId)),
      mix (parameters.getRawParameterValue (mixId)),
      drive (parameters.getRawParameterValue (driveId)),
      wow (parameters.getRawParameterValue (wowId)),
      diffuse (parameters.getRawParameterValue (diffuseId)),
      resonance (parameters.getRawParameterValue (resonanceId)),
      lowCut (parameters.getRawParameterValue (lowCutId)),
      tone (parameters.getRawParameterValue (toneId)),
      duck (parameters.getRawParameterValue (duckId)),
      gate (parameters.getRawParameterValue (gateId)),
      gateThreshold (parameters.getRawParameterValue (gateThresholdId)),
      gateRelease (parameters.getRawParameterValue (gateReleaseId)),
      keySource (parameters.getRawParameterValue (keySourceId)),
      gateHold (parameters.getRawParameterValue (gateHoldId)),
      duckGateBypass (parameters.getRawParameterValue (duckGateBypassId)),
      width (parameters.getRawParameterValue (widthId)),
      cross (parameters.getRawParameterValue (crossId)),
      startSide (parameters.getRawParameterValue (startSideId)),
      feel (parameters.getRawParameterValue (feelId)),
      spread (parameters.getRawParameterValue (spreadId)),
      timeChange (parameters.getRawParameterValue (timeChangeId)),
      pitch (parameters.getRawParameterValue (pitchId)),
      pitchInLoop (parameters.getRawParameterValue (pitchInLoopId)),
      pitchMirror (parameters.getRawParameterValue (pitchMirrorId)),
      taps (parameters.getRawParameterValue (tapsId)),
      tapCount (parameters.getRawParameterValue (tapCountId)),
      output (parameters),
      globalBypass (parameters.getRawParameterValue (globalBypassId))
{
    for (int i = 0; i < plugkit::maxTaps; ++i)
    {
        const auto at = static_cast<std::size_t> (i);
        tapTime[at] = parameters.getRawParameterValue (tapTimeId (i));
        tapLevel[at] = parameters.getRawParameterValue (tapLevelId (i));
        tapPan[at] = parameters.getRawParameterValue (tapPanId (i));
    }
}

Settings SettingsReader::read() const
{
    namespace ranges = parameterRanges;
    const auto noteAt = [] (const std::atomic<float>* value) {
        return plugkit::noteValueAt (indexOf (value), noteValueCount);
    };
    const double lowCutHz = static_cast<double> (lowCut->load());
    const double toneHz = static_cast<double> (tone->load());
    std::array<plugkit::Tap, plugkit::maxTaps> tapList {};
    for (std::size_t i = 0; i < tapList.size(); ++i)
        tapList[i] = { static_cast<double> (tapTime[i]->load()), static_cast<double> (tapLevel[i]->load()), static_cast<double> (tapPan[i]->load()) };
    return { .style = choiceOf (style, styles),
             .delayMode = choiceOf (delayMode, delayModes),
             .sync = isOn (sync),
             .noteLeft = noteAt (noteLeft),
             .noteRight = noteAt (noteRight),
             .timeLeftMs = static_cast<double> (timeLeft->load()),
             .timeRightMs = static_cast<double> (timeRight->load()),
             .feedback = shareOf (feedback),
             .mix = shareOf (mix),
             .driveDb = static_cast<double> (drive->load()),
             .wow = shareOf (wow),
             .diffuse = shareOf (diffuse),
             .pitchSemitones = static_cast<double> (pitch->load()),
             .pitchInLoop = isOn (pitchInLoop),
             .pitchMirror = isOn (pitchMirror),
             .taps = isOn (taps),
             .tapCount = std::clamp (indexOf (tapCount), 0, plugkit::maxTaps),
             .tapList = tapList,
             // Off at the bottom of Low Cut's range and the top of Tone's.
             .lowCutHz = lowCutHz <= ranges::lowCutHz.low ? 0.0 : lowCutHz,
             .toneHz = toneHz >= ranges::toneHz.high ? 0.0 : toneHz,
             .toneResonance = shareOf (resonance),
             .duck = shareOf (duck),
             .gateOn = isOn (gate),
             .gateThresholdDb = static_cast<double> (gateThreshold->load()),
             .gateReleaseMs = static_cast<double> (gateRelease->load()),
             .gateHoldMs = static_cast<double> (gateHold->load()),
             .keySource = choiceOf (keySource, keySources),
             .duckGateBypass = isOn (duckGateBypass),
             .width = shareOf (width),
             .cross = shareOf (cross),
             .startSide = choiceOf (startSide, startSides),
             .freeze = freeze.load(),
             .feelMs = static_cast<double> (feel->load()),
             .spreadMs = static_cast<double> (spread->load()),
             .timeChange = choiceOf (timeChange, timeChanges),
             .output = output.read(),
             .autoGain = output.autoGain(),
             .globalBypass = isOn (globalBypass) };
}

} // namespace delay1::parameters
