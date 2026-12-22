#include "Controls.h"

#include "Parameters.h"

namespace delay1
{

namespace ids = parameters;

// ---- Readouts -------------------------------------------------------------------------------------------------

juce::String readoutText (const juce::String& id, double plain)
{
    namespace ranges = parameterRanges;
    namespace text = plugkit::ui::valueText;
    if (id == ids::feedbackId || id == ids::mixId || id == ids::wowId || id == ids::diffuseId || id == ids::resonanceId || id == ids::duckId || id == ids::widthId
        || id == ids::crossId)
        return text::percent (plain);
    if (id == ids::toneId)
        return plain >= ranges::toneHz.high ? juce::String ("Off") : text::frequency (plain);
    if (id == ids::lowCutId)
        return plain <= ranges::lowCutHz.low ? juce::String ("Off") : text::frequency (plain);
    if (id == ids::driveId)
        return text::signedDb (plain, { .plus = false });
    if (id == ids::gateThresholdId)
        return text::signedDb (plain);
    if (id == ids::pitchId)
        return text::semitones (juce::roundToInt (plain));
    if (id == ids::feelId)
        return text::signedTime (plain);
    if (id == ids::noteLeftId || id == ids::noteRightId)
        return text::noteValue (plugkit::noteValueAt (juce::roundToInt (plain), noteValueCount));
    if (id == ids::timeLeftId || id == ids::timeRightId || id == ids::gateHoldId || id == ids::gateReleaseId || id == ids::spreadId)
        return text::time (plain);
    return text::number (plain);
}

} // namespace delay1
