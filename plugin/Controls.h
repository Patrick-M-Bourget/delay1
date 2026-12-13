#pragma once

// The editor's readouts and colours. Its controls are the suite's, from plugkit's Staple (LabelledKnob, HeroControl,
// PillButton, SegmentedSwitch and ControlSlab), as gate1's are.

#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/ControlSlab.h"
#include "plugkit/ui/staple/controls/HeroControl.h"
#include "plugkit/ui/staple/controls/LabelledKnob.h"
#include "plugkit/ui/staple/controls/PillButton.h"
#include "plugkit/ui/staple/controls/SegmentedSwitch.h"

#include <juce_audio_processors/juce_audio_processors.h>


namespace delay1
{

// delay1's own colours, beside Staple's tokens: Freeze's ice, which tints the visualizer and lights the Freeze button,
// and Duck and the Gate's red.
namespace palette
{
inline const juce::Colour ice = staple::tokens::colour::freeze;
// Duck and the Gate: Staple's Dynamic Range red, as comp1's Range and gate1's Gate Threshold readouts.
inline const juce::Colour duckRed = staple::tokens::colour::dynRange;
} // namespace palette

// A parameter's value as the controls read it, in eq1's style through plugkit's ValueText: "35%", "4.00 kHz", "Off"
// (Low Cut at its bottom, Tone at its top), "−30.0 dB", "2.0 dB" (Drive), "150 ms", "1.20 s", "+5.0 ms" (Feel),
// "1/8 dotted" (a Note Value). Uses the host parameter's ID.
juce::String readoutText (const juce::String& parameterId, double plain);

// The suite's control row, as every plugin draws it (plugkit's staple/controls): a small knob with its hint line,
// reading its value with readoutText, the main row's large controls, the pill buttons, the switches (on a choice
// parameter or on plain choices) and the slab, here with no bell.
using staple::ControlSlab;
using staple::HeroControl;
using staple::LabelledKnob;
using staple::PillButton;
using staple::SegmentedSwitch;

} // namespace delay1
