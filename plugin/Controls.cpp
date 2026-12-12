#include "Controls.h"

#include "Parameters.h"

#include <cmath>

namespace delay1
{

namespace ids = parameters;

// ---- Readouts -------------------------------------------------------------------------------------------------

namespace
{
const juce::String minus = juce::String::fromUTF8 ("\xe2\x88\x92");

// A number with as many decimals as its size needs: 0.25, 2.5, 25.
juce::String number (double value)
{
    const double magnitude = std::abs (value);
    const int decimals = magnitude < 1.0 ? 2 : magnitude < 10.0 ? 1 : 0;
    auto text = juce::String (magnitude, decimals);
    if (text.containsChar ('.'))
        text = text.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
    return (value < 0.0 && text != "0" ? minus : juce::String()) + text;
}

juce::String hzText (double hz)
{
    return hz >= 1000.0 ? number (hz / 1000.0) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz";
}

} // namespace

juce::String msText (double ms)
{
    if (ms >= 1000.0)
        return juce::String (ms / 1000.0, 2) + " s";
    return number (ms) + " ms";
}

juce::String readoutText (const juce::String& id, double plain)
{
    namespace ranges = parameterRanges;
    if (id == ids::feedbackId || id == ids::mixId || id == ids::wowId || id == ids::duckId || id == ids::widthId)
        return juce::String (juce::roundToInt (plain)) + "%";
    if (id == ids::toneId)
        return plain >= ranges::toneHz.high ? juce::String ("Off") : hzText (plain);
    if (id == ids::lowCutId)
        return plain <= ranges::lowCutHz.low ? juce::String ("Off") : hzText (plain);
    if (id == ids::driveId)
        return number (plain) + " dB";
    if (id == ids::gateThresholdId)
        return number (std::round (plain)) + " dB";
    if (id == ids::feelId)
        return (plain > 0.05 ? "+" : "") + number (std::round (plain * 10.0) / 10.0) + " ms";
    if (id == ids::noteLeftId || id == ids::noteRightId)
        return parameters::noteValueText (noteValueAt (std::clamp (juce::roundToInt (plain), 0, noteValueCount - 1)));
    if (id == ids::timeLeftId || id == ids::timeRightId || id == ids::gateReleaseId || id == ids::spreadId)
        return msText (plain);
    return number (plain);
}

} // namespace delay1
