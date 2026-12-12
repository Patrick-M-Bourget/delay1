#pragma once

// The editor's small controls, copied from gate1's plugin/Body.h (LabelledKnob, HeroControl, PillButton,
// SegmentedSwitch and ControlSlab) into delay1, in the same look: dark, raised, amber. delay1 adds a hint line under a
// LabelledKnob, an accent colour (Duck and the Gate's red), a PillButton lit in a colour of its own (Freeze's ice), a
// SegmentedSwitch on plain choices (the visualizer's Trail and Field, Dual's Left and Right) beside the one on a choice
// parameter, and a slab with no bell.

#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/Knob.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <vector>

namespace delay1
{

// delay1's own colours, beside Staple's tokens: Freeze's ice, which tints the visualizer and lights the Freeze button.
namespace palette
{
inline const juce::Colour ice { 0xFF9CD9FF };
inline const juce::Colour amber = staple::tokens::colour::curveMain;
// Duck and the Gate: Staple's Dynamic Range red, as comp1's Range and gate1's Gate Threshold readouts.
inline const juce::Colour duckRed = staple::tokens::colour::dynRange;
} // namespace palette

// A parameter's value as the controls read it: "35%", "4 kHz", "Off" (Low Cut at its bottom, Tone at its top),
// "−30 dB", "150 ms", "+5.0 ms" (Feel), "1/8 dotted" (a Note Value). Uses the host parameter's ID.
juce::String readoutText (const juce::String& parameterId, double plain);
// A time in ms as the readouts write it: "375 ms", "12.5 ms", "1.20 s" from a second on.
juce::String msText (double ms);

// A small knob on one host parameter: its name above, the knob, its value under it (in its accent colour, amber
// unless set) and a line saying what it does, or "Off" while off() says so (the Gate switched off), the knob dimmed.
// The knob is named, titled and tooltipped with the parameter's name, as a screen reader and a test find it.
class LabelledKnob final : public juce::Component
{
public:
    LabelledKnob (juce::RangedAudioParameter& parameter, const juce::String& label, const juce::String& hint, float diameter);

    staple::Knob& knob() { return dial; }
    juce::String valueText() const;
    juce::String hintText() const { return hint; }
    void setHint (const juce::String& text);
    void setAccent (juce::Colour colour);
    // While it says so, the value reads "Off", in grey.
    std::function<bool()> off;
    // In place of the parameter's own reading, where set.
    std::function<juce::String()> text;

    void resized() override;
    void paint (juce::Graphics& g) override;

    static constexpr int labelHeight = 16, valueHeight = 18, hintHeight = 14, gap = 4;
    int idealHeight() const { return labelHeight + gap + dial.getIdealSize() + gap + valueHeight + hintHeight; }

private:
    juce::RangedAudioParameter& parameter;
    staple::Knob dial;
    juce::SliderParameterAttachment attachment;
    juce::String label, hint;
    juce::Colour accent = palette::amber;
};

// One of the main row's three large controls: its title above, a large knob, its value under it in amber, and a line
// saying what it does. The owner attaches the knob and sets the value's text.
class HeroControl final : public juce::Component
{
public:
    HeroControl (const juce::String& title, const juce::String& hint, float diameter);

    staple::Knob& knob() { return dial; }
    void setValueText (const juce::String& text);
    void setHint (const juce::String& text);
    juce::String valueText() const { return value; }
    juce::String hintText() const { return hint; }

    void resized() override;
    void paint (juce::Graphics& g) override;

    static constexpr int width = 144, titleHeight = 18, valueHeight = 22, hintHeight = 16, gap = 4;
    int idealHeight() const { return titleHeight + gap + dial.getIdealSize() + gap + valueHeight + hintHeight; }
    // Where the value's line starts, from the top.
    int valueTop() const { return titleHeight + gap + dial.getIdealSize() + gap; }

private:
    staple::Knob dial;
    juce::String title, value, hint;
};

// A rounded text button, lit in its colour while on: "Show advanced", "Sync", "Freeze".
class PillButton final : public juce::Button
{
public:
    explicit PillButton (const juce::String& name, juce::Colour lit = palette::amber);
    void paintButton (juce::Graphics& g, bool highlighted, bool down) override;
    int idealWidth() const;
    static constexpr int height = 30;

private:
    juce::Colour litColour;
};

// A switch between a few choices, all in view at once, one click to pick: a rounded track with a raised segment under
// the chosen one. Each segment is a button titled with its choice, so a screen reader reads "Field, selected". On a
// choice parameter, a pick moves it as one gesture, one undo step, and the switch follows the host; on plain choices
// (editor state), a pick calls picked and the owner sets what it shows with setChosen.
class SegmentedSwitch final : public juce::Component
{
public:
    explicit SegmentedSwitch (juce::RangedAudioParameter& parameter);
    SegmentedSwitch (const juce::String& name, const juce::StringArray& choices, std::function<void (int)> picked);
    ~SegmentedSwitch() override;

    int chosen() const { return choice; }
    void setChosen (int index);
    // The segment for a choice, by index.
    juce::Button& segment (int index);
    int idealWidth() const;

    void resized() override;
    void paint (juce::Graphics& g) override;

    static constexpr int height = 26;

private:
    class Segment;
    void addSegments (const juce::String& name, const juce::StringArray& choices);
    void pick (int index);

    std::vector<std::unique_ptr<Segment>> segments;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    std::function<void (int)> picked;
    int choice = 0;
};

// The floating slab the controls sit on (gate1's, with no bell): raised, with an amber wash from the top centre and an
// amber hairline along the top, and hairlines between the groups. It only paints, and lets every click through to the
// controls on it.
class ControlSlab final : public juce::Component
{
public:
    ControlSlab();

    void setDividers (std::vector<juce::Rectangle<int>> lines);
    void paint (juce::Graphics& g) override;

    static constexpr int paddingTop = 14, paddingSide = 18, paddingBottom = 12;

private:
    std::vector<juce::Rectangle<int>> dividers;
};

} // namespace delay1
