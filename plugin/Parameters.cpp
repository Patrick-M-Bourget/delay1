#include "Parameters.h"

#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/ParameterTable.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace delay1::parameters
{

namespace table = plugkit::ui::parameterTable;
using table::isOn;
using table::indexOf;
using table::choiceOf;

namespace
{
juce::NormalisableRange<float> percentRange (ParameterRange range)
{
    return table::linear (range.low * percent, range.high * percent);
}
} // namespace

juce::StringArray noteValueNames()
{
    return plugkit::ui::valueText::noteValueNames (noteValueCount);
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
    table::addTo (layout, {
                table::Choice { styleId, "Style", table::choiceNames (styles, styleName), static_cast<int> (defaults.style) },
                table::Choice { delayModeId, "Delay Mode", table::choiceNames (delayModes, delayModeName), static_cast<int> (defaults.delayMode) },
                table::Bool { syncId, "Sync", defaults.sync },
                table::Choice { noteLeftId, "Note Value Left", noteValueNames(), defaultNote },
                table::Choice { noteRightId, "Note Value Right", noteValueNames(), defaultNote },
                table::Float { timeLeftId, "Time Left", table::logarithmic (ranges::timeMs), defaults.timeLeftMs, table::fixedText (1, "ms") },
                table::Float { timeRightId, "Time Right", table::logarithmic (ranges::timeMs), defaults.timeRightMs, table::fixedText (1, "ms") },
                table::Float { feedbackId, "Feedback", percentRange (ranges::feedback), defaults.feedback * percent, table::fixedText (1, "%") },
                table::Float { mixId, "Mix", percentRange (ranges::share), defaults.mix * percent, table::fixedText (1, "%") },
                table::Float { driveId, "Drive", table::linear (ranges::driveDb), defaults.driveDb, table::fixedText (1, "dB") },
                table::Float { wowId, "Wow", percentRange (ranges::share), defaults.wow * percent, table::fixedText (1, "%") },
                table::Float { diffuseId, "Diffuse", percentRange (ranges::share), defaults.diffuse * percent, table::fixedText (1, "%") },
                table::Float { resonanceId, "Resonance", percentRange (ranges::share), defaults.toneResonance * percent, table::fixedText (1, "%") },
                table::Float { lowCutId, "Low Cut", table::logarithmic (ranges::lowCutHz), defaults.lowCutHz, table::hertzOrOffText (static_cast<float> (ranges::lowCutHz.low)) },
                table::Float { toneId, "Tone", table::logarithmic (ranges::toneHz), defaults.toneHz, table::hertzOrOffText (static_cast<float> (ranges::toneHz.high)) },
                table::Float { duckId, "Duck", percentRange (ranges::share), defaults.duck * percent, table::fixedText (1, "%") },
                table::Bool { gateId, "Gate", defaults.gateOn },
                table::Float { gateThresholdId, "Gate Threshold", table::linear (ranges::gateThresholdDb), defaults.gateThresholdDb, table::fixedText (1, "dB") },
                table::Float { gateReleaseId, "Gate Release", table::logarithmic (ranges::gateReleaseMs), defaults.gateReleaseMs, table::fixedText (0, "ms") },
                table::Choice { keySourceId, "Key Source", table::choiceNames (keySources, keySourceName), static_cast<int> (defaults.keySource) },
                table::Float { widthId, "Width", percentRange (ranges::share), defaults.width * percent, table::fixedText (1, "%") },
                table::Float { crossId, "Cross", percentRange (ranges::share), defaults.cross * percent, table::fixedText (1, "%") },
                table::Choice { startSideId, "Start Side", table::choiceNames (startSides, startSideName), static_cast<int> (defaults.startSide) },
                table::Float { feelId, "Feel", table::linear (ranges::feelMs), defaults.feelMs, table::fixedText (1, "ms") },
                table::Float { spreadId, "Spread", table::linear (ranges::spreadMs), defaults.spreadMs, table::fixedText (1, "ms") },
                table::Choice { timeChangeId, "Time Change", table::choiceNames (timeChanges, timeChangeName), static_cast<int> (defaults.timeChange) },
                // Pitch, in whole semitones.
                table::Float { pitchId, "Pitch", table::stepped (ranges::pitchSemitones, 1.0),
                                defaults.pitchSemitones, table::fixedText (0, "st") },
                table::Bool { pitchInLoopId, "Pitch In Loop", defaults.pitchInLoop },
                table::Bool { pitchMirrorId, "Pitch Mirror", defaults.pitchMirror } });
    // Taps: as plugkit's TapLane reads them, Time in percent of Time, Level in dB, Pan as L, C or R.
    layout.add (table::make (table::Bool { tapsId, "Taps", defaults.taps }),
                std::make_unique<juce::AudioParameterInt> (juce::ParameterID { tapCountId, 1 }, "Tap Count", 0, plugkit::maxTaps, defaults.tapCount));
    for (int i = 0; i < plugkit::maxTaps; ++i)
    {
        const juce::String n (i + 1);
        const auto& tap = defaults.tapList[static_cast<std::size_t> (i)];
        table::addTo (layout, {
                    table::Float { tapTimeId (i), "Tap " + n + " Time", juce::NormalisableRange<float> (0.0f, 1.0f), tap.fraction,
                                    juce::AudioParameterFloatAttributes()
                                        .withStringFromValueFunction ([] (float v, int) { return plugkit::ui::valueText::percent (v * 100.0); })
                                        .withValueFromStringFunction ([] (const juce::String& text) { return text.getFloatValue() / 100.0f; }) },
                    table::Float { tapLevelId (i), "Tap " + n + " Level", juce::NormalisableRange<float> (0.0f, 1.0f), tap.level,
                                    juce::AudioParameterFloatAttributes()
                                        .withStringFromValueFunction ([] (float v, int) {
                                            return plugkit::ui::valueText::signedDb (v > 0.0f ? 20.0 * std::log10 (static_cast<double> (v))
                                                                                             : -std::numeric_limits<double>::infinity());
                                        })
                                        .withValueFromStringFunction ([] (const juce::String& text) {
                                            // The text as written: a true minus (U+2212) is a minus, and "-inf" silence.
                                            const auto t = text.replaceCharacter (juce::juce_wchar (0x2212), '-').trim();
                                            return t.containsIgnoreCase ("inf") ? 0.0f : juce::Decibels::decibelsToGain (t.getFloatValue(), -100.0f);
                                        }) },
                    table::Float { tapPanId (i), "Tap " + n + " Pan", juce::NormalisableRange<float> (-1.0f, 1.0f), tap.pan,
                                    juce::AudioParameterFloatAttributes()
                                        .withStringFromValueFunction ([] (float v, int) {
                                            const int p = juce::roundToInt (v * 100.0f);
                                            return p == 0 ? juce::String ("C") : (p < 0 ? "L" : "R") + juce::String (std::abs (p));
                                        })
                                        .withValueFromStringFunction ([] (const juce::String& text) {
                                            const auto t = text.trim().toUpperCase();
                                            const float amount = t.substring (1).getFloatValue() / 100.0f;
                                            return t.startsWith ("L") ? -amount : (t.startsWith ("R") ? amount : 0.0f);
                                        }) } });
    }
    plugkit::ui::addOutputParameters (layout);
    layout.add (table::make (table::Bool { globalBypassId, "Global Bypass", false }));
    // Append new host parameters to keep all existing automation indices stable.
    plugkit::ui::addInputParameters (layout);
    table::addTo (layout, {
        table::Float { gateHoldId, "Gate Hold", table::logarithmic (ranges::gateHoldMs), defaults.gateHoldMs, table::fixedText (0, "ms") },
        table::Bool { gateAutoId, "Gate Auto", defaults.gateAuto },
        table::Bool { gateHoldSyncId, "Gate Hold Sync", defaults.gateHoldSync },
        table::Choice { gateHoldNoteId, "Gate Hold Note Value", plugkit::ui::valueText::noteValueNames (gateHoldNoteCount),
                        plugkit::noteValueIndex (defaults.gateHoldNote, gateHoldNoteCount) } });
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
      gateHold (parameters.getRawParameterValue (gateHoldId)),
      gateAuto (parameters.getRawParameterValue (gateAutoId)),
      gateHoldSync (parameters.getRawParameterValue (gateHoldSyncId)),
      gateHoldNote (parameters.getRawParameterValue (gateHoldNoteId)),
      keySource (parameters.getRawParameterValue (keySourceId)),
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
      inputGain (parameters.getRawParameterValue (inputGainId)),
      inputPan (parameters.getRawParameterValue (inputPanId)),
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
             .feedback = table::shareOfPercent (feedback),
             .mix = table::shareOfPercent (mix),
             .driveDb = static_cast<double> (drive->load()),
             .wow = table::shareOfPercent (wow),
             .diffuse = table::shareOfPercent (diffuse),
             .pitchSemitones = static_cast<double> (pitch->load()),
             .pitchInLoop = isOn (pitchInLoop),
             .pitchMirror = isOn (pitchMirror),
             .taps = isOn (taps),
             .tapCount = std::clamp (indexOf (tapCount), 0, plugkit::maxTaps),
             .tapList = tapList,
             // Off at the bottom of Low Cut's range and the top of Tone's.
             .lowCutHz = lowCutHz <= ranges::lowCutHz.low ? 0.0 : lowCutHz,
             .toneHz = toneHz >= ranges::toneHz.high ? 0.0 : toneHz,
             .toneResonance = table::shareOfPercent (resonance),
             .duck = table::shareOfPercent (duck),
             .gateOn = isOn (gate),
             .gateThresholdDb = static_cast<double> (gateThreshold->load()),
             .gateReleaseMs = static_cast<double> (gateRelease->load()),
             .gateHoldMs = static_cast<double> (gateHold->load()),
             .gateAuto = isOn (gateAuto),
             .gateHoldSync = isOn (gateHoldSync),
             .gateHoldNote = plugkit::noteValueAt (indexOf (gateHoldNote), gateHoldNoteCount),
             .keySource = choiceOf (keySource, keySources),
             .width = table::shareOfPercent (width),
             .cross = table::shareOfPercent (cross),
             .startSide = choiceOf (startSide, startSides),
             .freeze = freeze.load(),
             .feelMs = static_cast<double> (feel->load()),
             .spreadMs = static_cast<double> (spread->load()),
             .timeChange = choiceOf (timeChange, timeChanges),
             .inputGainDb = table::plainOf (inputGain),
             .inputPan = table::plainOf (inputPan) / percent,
             .output = output.read(),
             .autoGain = output.autoGain(),
             .globalBypass = isOn (globalBypass) };
}

} // namespace delay1::parameters
