#pragma once

// The editor's readouts and colours. Its controls are the suite's, from plugkit's Staple (LabelledKnob, HeroControl,
// PillButton, SegmentedSwitch and ControlSlab), as gate1's are.

#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/ControlSlab.h"
#include "plugkit/ui/staple/controls/HeroControl.h"
#include "plugkit/ui/staple/controls/LabelledKnob.h"
#include "plugkit/ui/staple/controls/PillButton.h"
#include "plugkit/ui/staple/controls/SegmentedSwitch.h"

#include <juce_audio_processors/juce_audio_processors.h>


namespace delay1
{

// delay1's own colours, beside Staple's tokens: Freeze's ice, which tints the visualizer and lights the Freeze button.
namespace palette
{
inline const juce::Colour ice = staple::tokens::colour::freeze;
inline const juce::Colour amber = staple::tokens::colour::curveMain;
// Duck and the Gate: Staple's Dynamic Range red, as comp1's Range and gate1's Gate Threshold readouts.
inline const juce::Colour duckRed = staple::tokens::colour::dynRange;
} // namespace palette

// A parameter's value as the controls read it: "35%", "4 kHz", "Off" (Low Cut at its bottom, Tone at its top),
// "−30 dB", "150 ms", "+5.0 ms" (Feel), "1/8 dotted" (a Note Value). Uses the host parameter's ID.
juce::String readoutText (const juce::String& parameterId, double plain);
// A time in ms as the readouts write it: "375 ms", "12.5 ms", "1.20 s" from a second on.
juce::String msText (double ms);

// The suite's control row, as every plugin draws it (plugkit's staple/controls): a small knob with its hint line,
// reading its value with readoutText, the main row's large controls, the pill buttons, the switches (on a choice
// parameter or on plain choices) and the slab, here with no bell.
using staple::ControlSlab;
using staple::HeroControl;
using staple::LabelledKnob;
using staple::PillButton;
using staple::SegmentedSwitch;

// delay1's layout: a hero control's column in the main row, and the room inside the slab around its controls.
constexpr int heroWidth = 144;
constexpr int slabPaddingTop = 14, slabPaddingSide = 18, slabPaddingBottom = 12;

} // namespace delay1
