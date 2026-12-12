#include "Controls.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Painting.h"

#include <algorithm>
#include <cmath>

namespace delay1
{

namespace colour = staple::tokens::colour;
namespace size = staple::tokens::size;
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

juce::Font capsFont() { return staple::labelFont().withExtraKerningFactor (size::capsTracking); }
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

// ---- LabelledKnob ----------------------------------------------------------------------------------------------

LabelledKnob::LabelledKnob (juce::RangedAudioParameter& p, const juce::String& labelText, const juce::String& hintText, float diameter)
    : parameter (p), dial (diameter, p.getName (64)), attachment (p, dial), label (labelText), hint (hintText)
{
    setName (p.getName (64));
    dial.setTitle (p.getName (64));
    dial.setTooltip (p.getName (64));
    dial.setArcColour (accent);
    dial.onValueChange = [this] { repaint(); };
    addAndMakeVisible (dial);
}

void LabelledKnob::setHint (const juce::String& newHint)
{
    if (newHint != hint)
    {
        hint = newHint;
        repaint();
    }
}

void LabelledKnob::setAccent (juce::Colour colour)
{
    if (colour == accent)
        return;
    accent = colour;
    dial.setArcColour (colour);
    repaint();
}

juce::String LabelledKnob::valueText() const
{
    if (off != nullptr && off())
        return "Off";
    if (text != nullptr)
        return text();
    return readoutText (parameter.getParameterID(), parameter.convertFrom0to1 (parameter.getValue()));
}

void LabelledKnob::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (labelHeight + gap);
    const int side = dial.getIdealSize();
    dial.setBounds (area.removeFromTop (side).withSizeKeepingCentre (side, side));
}

void LabelledKnob::paint (juce::Graphics& g)
{
    const bool live = isEnabled() && dial.isEnabled() && ! (off != nullptr && off());
    auto area = getLocalBounds();
    g.setFont (capsFont());
    g.setColour (live ? colour::text2 : colour::text3.withMultipliedAlpha (0.6f));
    g.drawText (label.toUpperCase(), area.removeFromTop (labelHeight), juce::Justification::centred, false);
    area.removeFromTop (gap + dial.getIdealSize() + gap);
    g.setFont (staple::font (size::fs5, staple::Weight::semiBold));
    g.setColour (live ? accent : colour::text3.withMultipliedAlpha (0.7f));
    g.drawText (valueText(), area.removeFromTop (valueHeight), juce::Justification::centred, false);
    g.setFont (staple::font (size::fs2));
    g.setColour (colour::text3);
    g.drawText (hint, area.removeFromTop (hintHeight), juce::Justification::centred, true);
}

// ---- HeroControl -----------------------------------------------------------------------------------------------

HeroControl::HeroControl (const juce::String& t, const juce::String& h, float knobDiameter)
    : dial (knobDiameter, t), title (t), hint (h)
{
    setName (t);
    dial.setTitle (t);
    dial.setArcColour (palette::amber);
    addAndMakeVisible (dial);
}

void HeroControl::setValueText (const juce::String& text)
{
    if (text != value)
    {
        value = text;
        repaint();
    }
}

void HeroControl::setHint (const juce::String& text)
{
    if (text != hint)
    {
        hint = text;
        repaint();
    }
}

void HeroControl::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (titleHeight + gap);
    const int side = dial.getIdealSize();
    dial.setBounds (area.removeFromTop (side).withSizeKeepingCentre (side, side));
}

void HeroControl::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    g.setFont (staple::sectionTitleFont().withExtraKerningFactor (size::capsTracking));
    g.setColour (colour::text1);
    g.drawText (title.toUpperCase(), area.removeFromTop (titleHeight), juce::Justification::centred, false);
    area.removeFromTop (gap + dial.getIdealSize() + gap);
    g.setFont (staple::font (20.0f, staple::Weight::semiBold));
    g.setColour (palette::amber);
    g.drawText (value, area.removeFromTop (valueHeight), juce::Justification::centred, false);
    g.setFont (staple::font (size::fs3));
    g.setColour (colour::text3);
    g.drawText (hint, area.removeFromTop (hintHeight), juce::Justification::centred, true);
}

// ---- PillButton ------------------------------------------------------------------------------------------------

namespace
{
juce::Font pillButtonFont() { return staple::font (size::fs4, staple::Weight::medium); }
} // namespace

PillButton::PillButton (const juce::String& name, juce::Colour lit) : juce::Button (name), litColour (lit)
{
    setTitle (name);
    setWantsKeyboardFocus (true);
}

int PillButton::idealWidth() const { return staple::textWidth (pillButtonFont(), getButtonText()) + 40; }

void PillButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();
    g.setColour (on ? litColour.withAlpha (0.16f) : (highlighted || down ? colour::fill2 : colour::fill1));
    g.fillRoundedRectangle (r, r.getHeight() / 2.0f);
    g.setColour (on ? litColour.withAlpha (0.7f) : (hasKeyboardFocus (false) ? colour::focus : colour::line3));
    g.drawRoundedRectangle (r, r.getHeight() / 2.0f, 1.0f);
    g.setFont (getHeight() < 26 ? staple::font (size::fs3, staple::Weight::medium) : pillButtonFont());
    g.setColour (on ? litColour : colour::text1);
    g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred, false);
}

// ---- SegmentedSwitch ------------------------------------------------------------------------------------------

namespace
{
juce::Font segmentFont() { return staple::font (size::fs3, staple::Weight::semiBold); }
constexpr int segmentPadding = 12;
} // namespace

class SegmentedSwitch::Segment final : public juce::Button
{
public:
    explicit Segment (const juce::String& choiceText) : juce::Button (choiceText)
    {
        setTitle (choiceText);
        setToggleable (true);
        setWantsKeyboardFocus (true);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const bool on = getToggleState();
        g.setColour (on ? colour::text1 : (highlighted ? colour::text2 : colour::text3));
        g.setFont (segmentFont());
        g.drawText (getName(), getLocalBounds(), juce::Justification::centred, false);
        if (hasKeyboardFocus (false))
        {
            g.setColour (palette::amber.withAlpha (0.6f));
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.5f), 5.0f, 1.0f);
        }
    }
};

SegmentedSwitch::SegmentedSwitch (juce::RangedAudioParameter& parameter)
{
    attachment = std::make_unique<juce::ParameterAttachment> (parameter, [this] (float value) { setChosen (juce::roundToInt (value)); });
    picked = [this] (int index) { attachment->setValueAsCompleteGesture (static_cast<float> (index)); };
    addSegments (parameter.getName (64), parameter.getAllValueStrings());
    attachment->sendInitialUpdate();
}

SegmentedSwitch::SegmentedSwitch (const juce::String& name, const juce::StringArray& choices, std::function<void (int)> onPick)
    : picked (std::move (onPick))
{
    addSegments (name, choices);
    setChosen (0);
}

SegmentedSwitch::~SegmentedSwitch() = default;

void SegmentedSwitch::addSegments (const juce::String& name, const juce::StringArray& choices)
{
    setName (name);
    setTitle (name);
    setFocusContainerType (FocusContainerType::focusContainer);
    for (int i = 0; i < choices.size(); ++i)
    {
        segments.push_back (std::make_unique<Segment> (choices[i]));
        auto& s = *segments.back();
        s.setTooltip (name + ": " + choices[i]);
        s.onClick = [this, i] { pick (i); };
        addAndMakeVisible (s);
    }
}

void SegmentedSwitch::pick (int index)
{
    if (picked != nullptr)
        picked (index);
    setChosen (index);
}

juce::Button& SegmentedSwitch::segment (int index) { return *segments[static_cast<size_t> (index)]; }

int SegmentedSwitch::idealWidth() const
{
    int widest = 0;
    for (const auto& s : segments)
        widest = std::max (widest, staple::textWidth (segmentFont(), s->getName()));
    return static_cast<int> (segments.size()) * (widest + 2 * segmentPadding) + 4;
}

void SegmentedSwitch::setChosen (int index)
{
    choice = juce::jlimit (0, static_cast<int> (segments.size()) - 1, index);
    for (size_t i = 0; i < segments.size(); ++i)
        segments[i]->setToggleState (static_cast<int> (i) == choice, juce::dontSendNotification);
    repaint();
}

void SegmentedSwitch::resized()
{
    auto area = getLocalBounds().reduced (2);
    const int each = area.getWidth() / std::max (1, static_cast<int> (segments.size()));
    for (auto& s : segments)
        s->setBounds (area.removeFromLeft (each));
}

void SegmentedSwitch::paint (juce::Graphics& g)
{
    const auto track = getLocalBounds().toFloat();
    const float radius = track.getHeight() / 2.0f;
    g.setColour (juce::Colours::black.withAlpha (0.28f));
    g.fillRoundedRectangle (track, radius);
    g.setColour (colour::line2);
    g.drawRoundedRectangle (track.reduced (0.5f), radius, 1.0f);
    if (segments.empty())
        return;
    // The chosen segment raised: a lighter face, an amber hairline around it.
    const auto thumb = segments[static_cast<size_t> (choice)]->getBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xFF34363C), thumb.getX(), thumb.getY(), juce::Colour (0xFF25272C), thumb.getX(),
                                             thumb.getBottom(), false));
    g.fillRoundedRectangle (thumb, thumb.getHeight() / 2.0f);
    g.setColour (palette::amber.withAlpha (0.55f));
    g.drawRoundedRectangle (thumb.reduced (0.5f), thumb.getHeight() / 2.0f, 1.0f);
}

// ---- ControlSlab ----------------------------------------------------------------------------------------------

namespace
{
// The wash's and the top hairline's strength (gate1's).
constexpr float washTop = 0.07f, washMid = 0.02f, hairlineAlpha = 0.4f;
} // namespace

ControlSlab::ControlSlab()
{
    setName ("Controls");
    setInterceptsMouseClicks (false, false);
}

void ControlSlab::setDividers (std::vector<juce::Rectangle<int>> lines)
{
    dividers = std::move (lines);
    repaint();
}

void ControlSlab::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto amber = palette::amber;
    juce::Path slab;
    slab.addRoundedRectangle (bounds, size::r3);
    g.setColour (juce::Colour (0xF0141619));
    g.fillPath (slab);
    {
        const juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (slab);
        const juce::Point<float> top { bounds.getCentreX(), 0.0f };
        const float rx = 0.55f * bounds.getWidth(), ry = 1.2f * bounds.getHeight();
        staple::fillSquashedRadial (g, { top.x - rx, 0.0f, 2.0f * rx, ry }, top, rx, ry / rx, amber.withAlpha (washTop),
                                    std::pair { 0.55, amber.withAlpha (washMid) });
    }
    // The hairline along the top edge, 0 at both ends and brightest at the centre.
    {
        juce::ColourGradient line (amber.withAlpha (0.0f), 0.0f, 0.0f, amber.withAlpha (0.0f), bounds.getWidth(), 0.0f, false);
        line.addColour (0.5, amber.withAlpha (hairlineAlpha));
        g.setGradientFill (line);
        g.fillRect (juce::Rectangle<float> (size::r3, 0.0f, bounds.getWidth() - 2.0f * size::r3, 1.0f));
    }
    g.setColour (colour::line1);
    g.drawRoundedRectangle (bounds.reduced (0.5f), size::r3, 1.0f);
    g.setColour (colour::fill2);
    for (const auto& d : dividers)
        g.fillRect (d);
}

} // namespace delay1
