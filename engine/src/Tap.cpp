#include "delay1/Tap.h"

#include "delay1/Settings.h"

#include <cmath>
#include <limits>

namespace delay1
{

std::optional<double> TapTempo::tap (double nowSeconds)
{
    if (last && (nowSeconds - *last > pauseSeconds || nowSeconds < *last))
        reset();
    const auto previous = last;
    last = nowSeconds;
    if (! previous)
        return std::nullopt;
    intervals[static_cast<std::size_t> (next)] = nowSeconds - *previous;
    next = (next + 1) % averaged;
    count = std::min (count + 1, averaged);
    double sum = 0.0;
    for (int i = 0; i < count; ++i)
        sum += intervals[static_cast<std::size_t> (i)];
    return sum / count;
}

void TapTempo::reset()
{
    last.reset();
    count = next = 0;
}

plugkit::NoteValue nearestNoteValue (double seconds, double bpm)
{
    plugkit::NoteValue nearest = plugkit::noteValueAt (0, noteValueCount);
    double nearestDistance = std::numeric_limits<double>::infinity();
    for (int i = 0; i < noteValueCount; ++i)
    {
        const auto value = plugkit::noteValueAt (i, noteValueCount);
        const double distance = std::abs (std::log (plugkit::noteSeconds (value, bpm) / seconds));
        if (distance < nearestDistance)
        {
            nearest = value;
            nearestDistance = distance;
        }
    }
    return nearest;
}

} // namespace delay1
