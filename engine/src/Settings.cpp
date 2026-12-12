#include "delay1/Settings.h"

#include <algorithm>

namespace delay1
{

const char* styleName (Style style)
{
    switch (style)
    {
        case Style::clean: return "Clean";
        case Style::tape: return "Tape";
        case Style::analog: return "Analog";
        case Style::loFi: return "Lo-Fi";
    }
    return "";
}

const char* delayModeName (DelayMode mode)
{
    switch (mode)
    {
        case DelayMode::single: return "Single";
        case DelayMode::dual: return "Dual";
        case DelayMode::pingPong: return "Ping-Pong";
    }
    return "";
}

const char* timeChangeName (TimeChange change)
{
    switch (change)
    {
        case TimeChange::byStyle: return "By Style";
        case TimeChange::glide: return "Glide";
        case TimeChange::jump: return "Jump";
    }
    return "";
}

const char* keySourceName (KeySource source)
{
    switch (source)
    {
        case KeySource::input: return "Input";
        case KeySource::sidechain: return "Sidechain";
    }
    return "";
}

plugkit::NoteValue noteValueAt (int index)
{
    index = std::clamp (index, 0, noteValueCount - 1);
    return { plugkit::noteLengths[static_cast<std::size_t> (index / 3)], plugkit::noteFeels[static_cast<std::size_t> (index % 3)] };
}

int noteValueIndex (plugkit::NoteValue value)
{
    return std::clamp (3 * static_cast<int> (value.length) + static_cast<int> (value.feel), 0, noteValueCount - 1);
}

StyleVoicing voicing (Style style)
{
    using plugkit::LfoShape;
    switch (style)
    {
        case Style::clean: return { 0.0, 0.0, 0.0, false, LfoShape::sine, 0.5, 0.25, false };
        case Style::tape: return { 80.0, 6000.0, 3.0, true, LfoShape::smoothRandom, 0.8, 0.0, true };
        case Style::analog: return { 120.0, 3500.0, 1.5, true, LfoShape::triangle, 0.4, 0.25, true };
        case Style::loFi: return { 300.0, 3000.0, 6.0, true, LfoShape::smoothRandom, 3.0, 0.0, false };
    }
    return voicing (Style::clean);
}

bool timeChangeGlides (const Settings& settings)
{
    switch (settings.timeChange)
    {
        case TimeChange::byStyle: return voicing (settings.style).glides;
        case TimeChange::glide: return true;
        case TimeChange::jump: return false;
    }
    return true;
}

double baseDelaySeconds (const Settings& settings, int channel, double bpm)
{
    const bool right = channel == 1 && settings.delayMode == DelayMode::dual;
    const double seconds = settings.sync ? plugkit::noteSeconds (right ? settings.noteRight : settings.noteLeft, bpm)
                                         : (right ? settings.timeRightMs : settings.timeLeftMs) / 1000.0;
    return std::min (seconds, longestDelaySeconds);
}

} // namespace delay1
