#pragma once

// Tap: the Tap button's tempo, kept plain C++ so it can be tested without an editor. The time between the last taps,
// averaged over up to four, sets Time; a pause of more than two seconds starts a new count. With Sync on, the Plugin
// Shell picks the Note Value nearest that time at the host's tempo (nearestNoteValue), as H-Delay's Tap Pad does in
// Host mode.

#include "plugkit/NoteValue.h"

#include <array>
#include <optional>

namespace delay1
{

class TapTempo
{
public:
    // A pause longer than this, in seconds, starts a new count.
    static constexpr double pauseSeconds = 2.0;
    // How many of the last intervals are averaged.
    static constexpr int averaged = 4;

    // A tap at nowSeconds, on any clock that never goes back. From the second tap of a count on, returns the time
    // between taps, averaged over up to the last four, in seconds.
    std::optional<double> tap (double nowSeconds);

    // Forgets the count, as a pause would.
    void reset();

private:
    std::optional<double> last;
    std::array<double, averaged> intervals {};
    int count = 0, next = 0;
};

// The Note Value (of those a synced time can take) whose length at bpm is nearest seconds, by ratio: the one a tapped
// time picks with Sync on.
plugkit::NoteValue nearestNoteValue (double seconds, double bpm);

} // namespace delay1
