#include "Visualizer.h"

#include "Controls.h"
#include "Parameters.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace delay1
{

namespace colour = staple::tokens::colour;
namespace size = staple::tokens::size;
namespace ids = parameters;

namespace
{
// The quietest echo drawn, in dB under the first: a bar's height runs from here to the first's.
constexpr double quietestDb = -48.0;
// How many echo times Trail shows past the input, at least 4 beats; the picture of the input keeps as long as the
// longest span can be.
constexpr double echoesShown = 5.5, minimumBeats = 4.0;
constexpr double longestSpan = longestDelaySeconds * echoesShown + 1.0;
constexpr std::size_t mostReadings = 3200;
// Field: how deep the first echo sits.
constexpr double firstDepth = 0.6;
// Across the top while Freeze holds.
const juce::String frozenCaption = juce::String::fromUTF8 ("FROZEN \xc2\xb7 THE ECHOES HOLD UNTIL YOU LET GO");
// Trail's input picture: how many bins either side its envelope averages over; Duck's band, how many bins it holds
// over a gap and ramps in and out over; the Gate's shading, how many bins either side of a key over Gate Threshold it
// counts as open.
constexpr int envelopeReach = 4, duckHold = 5, duckRamp = 4, gateReach = 2;
// Trail's margins around its plot: the switch row above, the L and R labels at its left, the beat ticks below.
constexpr float marginTop = 46.0f, marginLeft = 34.0f, marginRight = 14.0f, marginBottom = 22.0f;

juce::Font capsFont() { return staple::capsLabelFont(); }

double levelDb (double level) { return level > 0.0 ? 20.0 * std::log10 (level) : -1000.0; }
// A level in dBFS as a share of the picture's 60 dB.
double share60 (double db) { return std::clamp ((db + 60.0) / 60.0, 0.0, 1.0); }

const juce::String middleDot = juce::String::fromUTF8 (" \xc2\xb7 ");

// The echoes a handle stands on: Left's, or every echo in Ping-Pong, in time order.
std::vector<Visualizer::Echo> streamOf (const std::vector<Visualizer::Echo>& echoes, DelayMode mode)
{
    std::vector<Visualizer::Echo> stream;
    for (const auto& e : echoes)
        if (mode == DelayMode::pingPong || e.channel == 0)
            stream.push_back (e);
    return stream;
}
} // namespace

Visualizer::Visualizer (PluginProcessor& p)
    : TimeEffectView ("Visualizer", { "Trail", "Field" }),
      processor (p),
      noteLeft (*p.parameterState().getParameter (ids::noteLeftId)),
      timeLeft (*p.parameterState().getParameter (ids::timeLeftId)),
      feedback (*p.parameterState().getParameter (ids::feedbackId)),
      width (*p.parameterState().getParameter (ids::widthId)),
      history (longestSpan, mostReadings),
      // Where handles overlap, the one added later takes the press: Time over Feedback, the Width arrows over both.
      feedbackHandle (addHandle (feedback, "Feedback", Handle::Axis::vertical,
                                 [this] (double from, float pixels, bool fine) {
                                     // Up for more: the view's height is the whole range.
                                     const auto range = feedback.getNormalisableRange();
                                     const float dy = -pixels * (fine ? 0.25f : 1.0f);
                                     return static_cast<double> (juce::jlimit (range.start, range.end,
                                                                               static_cast<float> (from) - dy / std::max (1.0f, plotArea().getHeight()) * (range.end - range.start)));
                                 })),
      timeHandle (addHandle (noteLeft, "Time", Handle::Axis::horizontal,
                             [this] (double from, float pixels, bool fine) { return timeDraggedBy (from, pixels, fine); })),
      widthLeft (addHandle (width, "Width", Handle::Axis::horizontal,
                            [this] (double from, float pixels, bool fine) {
                                const auto range = width.getNormalisableRange();
                                return plugkit::ui::FieldFloor::widthDraggedBy (from, pixels, fine, false, { range.start, range.end }, plotArea().getWidth() * 0.35f);
                            })),
      widthRight (addHandle (width, "Width", Handle::Axis::horizontal, [this] (double from, float pixels, bool fine) {
          const auto range = width.getNormalisableRange();
          return plugkit::ui::FieldFloor::widthDraggedBy (from, pixels, fine, true, { range.start, range.end }, plotArea().getWidth() * 0.35f);
      }))
{
    setStateWords ("Echoing", "Frozen");
    setFrozenCaption (frozenCaption);
    // The left arrow is the right one's twin: one Width for a screen reader and for Tab.
    widthLeft.setAccessible (false);
    widthLeft.setWantsKeyboardFocus (false);
    for (auto* h : { &feedbackHandle, &timeHandle, &widthLeft, &widthRight })
    {
        h->onValueChange = [this] {
            layOut();
            repaint();
        };
        // A drag holds the span it started with, so the echoes don't rescale under the pointer.
        h->onGrab = [this] { heldSpan = spanSeconds; };
        h->onLetGo = [this] {
            heldSpan.reset();
            layOut();
            repaint();
        };
    }
    layOut();
}

Visualizer::~Visualizer() = default;

PluginProcessor::View Visualizer::view() const { return processor.view(); }

void Visualizer::setView (PluginProcessor::View v)
{
    TimeEffectView::setView (v == PluginProcessor::View::field ? 1 : 0);
    layOut();
    repaint();
}

void Visualizer::update (const PluginProcessor::Levels& levels, double seconds)
{
    history.add (levels.inputDb, levels.keyDb, seconds);
    echoDb = echoBallistics.update (levels.echoDb, seconds);
    layOut();
    if (! settings.freeze)
        wobblePhase = std::fmod (wobblePhase + seconds * 2.0 * std::numbers::pi * std::max (0.4, voicing (settings.style).wowRateHz),
                                 2.0 * std::numbers::pi);
    repaint();
}

bool Visualizer::isMoving() const
{
    if (history.shownInputDb() > -70.0 || echoDb > -70.0)
        return true;
    return history.hasSound (spanSeconds, -60.0);
}

// ---- Layout -----------------------------------------------------------------------------------------------------

juce::Rectangle<float> Visualizer::plotArea() const
{
    auto area = getLocalBounds().toFloat();
    area.removeFromTop (marginTop);
    area.removeFromLeft (marginLeft);
    area.removeFromRight (marginRight);
    area.removeFromBottom (marginBottom);
    return area;
}

void Visualizer::resized()
{
    TimeEffectView::resized();
    floor.setArea (getLocalBounds().toFloat());
    layOut();
}

void Visualizer::layOut()
{
    if (layingOut)
        return;
    const juce::ScopedValueSetter<bool> busy (layingOut, true);
    settings = processor.heldSettings();
    bpm = processor.tempo();
    beatSeconds = 60.0 / bpm;
    const bool single = settings.delayMode == DelayMode::single;
    const double feel = settings.feelMs / 1000.0, spread = single ? settings.spreadMs / 1000.0 : 0.0;
    const std::array times { std::max (0.001, baseDelaySeconds (settings, 0, bpm) + feel + spread),
                             std::max (0.001, baseDelaySeconds (settings, 1, bpm) + feel - spread) };
    const double longest = std::max (times[0], times[1]);
    spanSeconds = heldSpan.value_or (beatSeconds * std::max (minimumBeats, std::ceil (longest * echoesShown / beatSeconds)));
    // Freeze holds what is in the line, every echo as loud as the first.
    const double fb = settings.freeze ? 1.0 : settings.feedback;

    echoes.clear();
    const auto stream = [&] (double every, int channel, bool alternate) {
        double level = 1.0;
        for (int k = 1; k <= 64; ++k)
        {
            const double at = every * k;
            const bool quiet = levelDb (level) < quietestDb;
            if (k > 2 && (at > spanSeconds * 1.02 || quiet))
                break;
            echoes.push_back ({ at, alternate ? (k - 1) % 2 : channel, level, k });
            level *= fb;
        }
    };
    if (settings.delayMode == DelayMode::pingPong)
        stream (times[0], 0, true);
    else
    {
        stream (times[0], 0, false);
        stream (times[1], 1, false);
    }
    // Field: the echo time Trail spaces its span by stands firstDepth deep.
    floor.setTimeScale (spanSeconds / echoesShown, firstDepth);

    setFrozen (settings.freeze);
    setMessage (settings.keySource == KeySource::sidechain && ! processor.sidechainConnected() ? juce::String (missingSidechainText) : juce::String());
    placeHandles();
}

void Visualizer::placeHandles()
{
    const bool field = view() == PluginProcessor::View::field;
    if (TimeEffectView::view() != (field ? 1 : 0))
        TimeEffectView::setView (field ? 1 : 0);
    const auto stream = streamOf (echoes, settings.delayMode);
    timeHandle.attachTo (settings.sync ? noteLeft : timeLeft);
    timeHandle.setAxis (field ? Handle::Axis::vertical : Handle::Axis::horizontal);
    timeHandle.setVisible (! stream.empty());
    timeHandle.place (firstEchoHandle());
    feedbackHandle.setVisible (stream.size() > 1);
    feedbackHandle.place (tailHandle());
    for (auto* arrow : { &widthLeft, &widthRight })
    {
        const bool right = arrow == &widthRight;
        arrow->setVisible (field);
        arrow->place (widthArrow (right), floor.widthGrab (right));
    }
}

float Visualizer::trailX (double seconds) const
{
    const auto plot = plotArea();
    return plot.getX() + static_cast<float> (seconds / spanSeconds) * plot.getWidth();
}

float Visualizer::barHeight (double level) const
{
    const float half = plotArea().getHeight() / 2.0f - 10.0f;
    return half * 0.92f * static_cast<float> (std::clamp (1.0 - levelDb (level) / quietestDb, 0.0, 1.0));
}

double Visualizer::panOf (const Echo& echo) const
{
    const double w = settings.width;
    switch (settings.delayMode)
    {
        case DelayMode::pingPong: return (echo.channel == 0 ? -1.0 : 1.0) * w;
        case DelayMode::dual: return (echo.channel == 0 ? -0.55 : 0.55) * w;
        case DelayMode::single: break;
    }
    return settings.spreadMs > 0.0 ? (echo.channel == 0 ? -0.15 : 0.15) * w : 0.0;
}

juce::Point<float> Visualizer::echoPoint (const Echo& echo) const
{
    if (view() == PluginProcessor::View::field)
        return floor.point (floor.depthOf (echo.seconds), panOf (echo));
    const float y = plotArea().getCentreY();
    return { trailX (echo.seconds), echo.channel == 0 ? y - barHeight (echo.level) : y + barHeight (echo.level) };
}

juce::Point<float> Visualizer::firstEchoHandle() const
{
    const auto stream = streamOf (echoes, settings.delayMode);
    if (stream.empty())
        return {};
    if (view() == PluginProcessor::View::field)
        return echoPoint (stream.front());
    return { trailX (stream.front().seconds), plotArea().getY() + 12.0f };
}

juce::Point<float> Visualizer::tailHandle() const
{
    const auto stream = streamOf (echoes, settings.delayMode);
    if (stream.size() < 2)
        return {};
    if (view() == PluginProcessor::View::field)
    {
        // The farthest echo still heard.
        auto farthest = stream[1];
        for (std::size_t i = 2; i < stream.size(); ++i)
            if (stream[i].level > 0.0 && levelDb (stream[i].level) >= quietestDb && plugkit::ui::FieldFloor::scaleOf (floor.depthOf (stream[i].seconds)) >= 0.12)
                farthest = stream[i];
        return echoPoint (farthest);
    }
    // In Trail, on the decay curve over the fourth echo, or the last drawn.
    const auto& e = stream[std::min<std::size_t> (3, stream.size() - 1)];
    const auto plot = plotArea();
    return { std::min (trailX (e.seconds), plot.getRight() - handleRadius), plot.getCentreY() - barHeight (e.level) };
}

juce::Point<float> Visualizer::widthArrow (bool right) const { return floor.widthArrow (right); }

juce::String Visualizer::timeReadout() const
{
    const double ms = baseDelaySeconds (settings, 0, bpm) * 1000.0;
    if (settings.sync)
        return parameters::noteValueText (settings.noteLeft) + middleDot + msText (ms);
    return msText (ms);
}

juce::String Visualizer::feedbackReadout() const
{
    return "Feedback " + readoutText (ids::feedbackId, settings.feedback * parameters::percent);
}

juce::String Visualizer::widthReadout() const { return "Width " + readoutText (ids::widthId, settings.width * parameters::percent); }

// ---- Painting ---------------------------------------------------------------------------------------------------

juce::Colour Visualizer::echoColour (const Echo& echo) const
{
    if (settings.freeze)
        return colour::freeze;
    // Tone darkens each echo more than the one before: the High Cut works on it again each time round the loop.
    const double darkness = settings.toneHz > 0.0 ? std::clamp (std::log2 (20000.0 / settings.toneHz) / 4.3, 0.0, 1.0) : 0.0;
    const double amount = darkness * std::min (1.0, (echo.number - 1) / 4.0);
    return colour::curveMain.interpolatedWith (colour::curveMainDeep, static_cast<float> (amount));
}

void Visualizer::paintEcho (juce::Graphics& g, juce::Rectangle<float> shape, juce::Colour c, int number, bool round)
{
    // Wow wobbles every echo; Tape a little even without it.
    const double wobble = (settings.style == Style::tape ? 1.0 : 0.0) + 5.0 * settings.wow;
    shape = shape.translated (static_cast<float> (std::sin (wobblePhase + number * 1.7) * wobble), 0.0f);
    const float corner = round ? shape.getWidth() / 2.0f : std::min (shape.getWidth() / 2.0f, 3.0f);
    const auto fill = [&] (juce::Rectangle<float> r) {
        if (round)
            g.fillEllipse (r);
        else
            g.fillRoundedRectangle (r, corner);
    };
    switch (settings.style)
    {
        case Style::clean:
            g.setColour (c);
            fill (shape);
            break;
        case Style::analog:
            // A soft glow around it.
            for (int i = 4; i >= 1; --i)
            {
                g.setColour (c.withMultipliedAlpha (0.07f));
                fill (shape.expanded (static_cast<float> (i) * 2.5f));
            }
            g.setColour (c.withMultipliedAlpha (0.95f));
            fill (shape);
            break;
        case Style::tape:
            // Smeared behind as it moves on.
            for (int i = 3; i >= 1; --i)
            {
                g.setColour (c.withMultipliedAlpha (0.16f));
                fill (shape.translated (static_cast<float> (i) * 2.5f, 0.0f).expanded (0.0f, static_cast<float> (i)));
            }
            g.setColour (c);
            fill (shape);
            break;
        case Style::loFi:
        {
            // Pixel grain: square cells, some dimmer than others.
            const float cell = std::max (3.0f, std::round (std::min (shape.getWidth(), 10.0f) / 2.0f));
            const auto centre = shape.getCentre();
            int n = 0;
            for (float y = shape.getY(); y < shape.getBottom() - 0.5f; y += cell + 1.0f)
                for (float x = shape.getX(); x < shape.getRight() - 0.5f; x += cell + 1.0f, ++n)
                {
                    const juce::Rectangle<float> r { x, y, cell, cell };
                    if (round)
                    {
                        const auto d = r.getCentre() - centre;
                        const float rx = shape.getWidth() / 2.0f, ry = shape.getHeight() / 2.0f;
                        if ((d.x * d.x) / (rx * rx) + (d.y * d.y) / (ry * ry) > 1.0f)
                            continue;
                    }
                    const auto grain = static_cast<float> (((n * 7919 + number * 104729) % 97) / 97.0);
                    g.setColour (c.withMultipliedAlpha (0.55f + 0.45f * grain));
                    g.fillRect (r);
                }
            break;
        }
    }
}

void Visualizer::paintView (juce::Graphics& g)
{
    if (view() == PluginProcessor::View::field)
        paintField (g);
    else
        paintTrail (g);
}

void Visualizer::paintTrail (juce::Graphics& g)
{
    const auto plot = plotArea();
    const float centreY = plot.getCentreY();
    const float half = plot.getHeight() / 2.0f;

    // The picture of the input and the key, binned across the span: each bin the loudest reading of its age.
    constexpr int binCount = 180;
    std::array<double, binCount> input {}, key {};
    history.bin (spanSeconds, input, key);
    const auto binX = [&] (int bin) { return plot.getX() + plot.getWidth() * static_cast<float> (bin) / static_cast<float> (binCount - 1); };
    // A level's envelope, as drawn: each bin's share of the 60 dB scale, averaged with its neighbours, so a phrase
    // reads as one shape rather than as each block's peak.
    const auto envelopeOf = [] (const std::array<double, binCount>& levels) {
        std::array<double, binCount> shape {};
        for (int b = 0; b < binCount; ++b)
        {
            double sum = 0.0, weights = 0.0;
            for (int k = -envelopeReach; k <= envelopeReach; ++k)
                if (const int at = b + k; at >= 0 && at < binCount)
                {
                    const double weight = envelopeReach + 1 - std::abs (k);
                    sum += weight * share60 (levels[static_cast<std::size_t> (at)]);
                    weights += weight;
                }
            shape[static_cast<std::size_t> (b)] = sum / weights;
        }
        return shape;
    };
    const auto envelope = envelopeOf (input);

    // The Gate, while on: the stretches where the key is over Gate Threshold, where it lets the echoes through.
    if (settings.gateOn)
    {
        const auto teal = colour::anSc;
        // Over Gate Threshold at a bin or one within gateReach of it, so the stretches read whole, not block by block.
        const auto over = [&] (int b) {
            for (int k = -gateReach; k <= gateReach; ++k)
                if (const int at = b + k; at >= 0 && at < binCount && key[static_cast<std::size_t> (at)] >= settings.gateThresholdDb)
                    return true;
            return false;
        };
        // Each stretch open, as one shaded column with a teal line along its top.
        for (int b = 0; b < binCount;)
        {
            if (! over (b))
            {
                ++b;
                continue;
            }
            const int from = b;
            while (b < binCount && over (b))
                ++b;
            const auto open = juce::Rectangle<float>::leftTopRightBottom (binX (from), plot.getY(), std::min (plot.getRight(), binX (b)), plot.getBottom());
            g.setColour (teal.withAlpha (0.07f));
            g.fillRect (open);
            g.setColour (teal.withAlpha (0.55f));
            g.fillRect (open.withHeight (2.0f));
        }
        g.setFont (staple::capsLabelFont());
        g.setColour (teal.withAlpha (0.8f));
        g.drawText ("GATE OPENS OVER " + readoutText (ids::gateThresholdId, settings.gateThresholdDb).toUpperCase(),
                    juce::Rectangle<float> (plot.getX() + 8.0f, plot.getBottom() - 18.0f, 260.0f, 16.0f), juce::Justification::centredLeft, false);
    }

    // The beat grid: a line each beat (each bar on a long span), brighter on the bars, with the bars numbered.
    const double beats = spanSeconds / beatSeconds;
    const int step = beats > 16.0 ? 4 : 1;
    g.setFont (staple::font (size::fs2));
    for (int beat = 0; beat <= static_cast<int> (beats); beat += step)
    {
        const float x = trailX (beat * beatSeconds);
        const bool bar = beat % 4 == 0;
        g.setColour (bar ? colour::gridMajor : colour::gridMinor.withMultipliedAlpha (2.0f));
        g.fillRect (juce::Rectangle<float> (x, plot.getY(), 1.0f, plot.getHeight()));
        g.setColour (colour::text4);
        g.fillRect (juce::Rectangle<float> (x, plot.getBottom() + 2.0f, 1.0f, 6.0f));
        if (bar && beat > 0 && x + 50.0f < plot.getRight())
        {
            g.setColour (colour::text3);
            g.drawText ("bar " + juce::String (beat / 4 + 1), juce::Rectangle<float> (x + 5.0f, plot.getBottom() + 3.0f, 60.0f, 16.0f),
                        juce::Justification::centredLeft, false);
        }
    }

    // The input, faint, travelling along the span from the left edge: mirrored about the centre line.
    {
        juce::Path picture;
        picture.startNewSubPath (binX (0), centreY);
        for (int b = 0; b < binCount; ++b)
            picture.lineTo (binX (b), centreY - static_cast<float> (envelope[static_cast<std::size_t> (b)]) * half * 0.7f);
        for (int b = binCount - 1; b >= 0; --b)
            picture.lineTo (binX (b), centreY + static_cast<float> (envelope[static_cast<std::size_t> (b)]) * half * 0.7f);
        picture.closeSubPath();
        g.setColour (colour::text1.withAlpha (0.08f));
        g.fillPath (picture);
    }

    // Duck: a red band along the top and bottom edges, deeper where the key plays (the input, or the Sidechain): held
    // over the gaps between notes and ramping in and out, as a ducker's release does.
    if (settings.duck > 0.0)
    {
        const auto keyEnvelope = envelopeOf (key);
        std::array<double, binCount> held {};
        for (int b = 0; b < binCount; ++b)
            for (int k = -duckHold; k <= duckHold; ++k)
                if (const int at = b + k; at >= 0 && at < binCount)
                    held[static_cast<std::size_t> (b)] = std::max (held[static_cast<std::size_t> (b)],
                                                                   keyEnvelope[static_cast<std::size_t> (at)] > 0.25 ? 1.0 : 0.0);
        std::array<double, binCount> ramped {};
        for (int b = 0; b < binCount; ++b)
        {
            double sum = 0.0;
            int n = 0;
            for (int k = -duckRamp; k <= duckRamp; ++k)
                if (const int at = b + k; at >= 0 && at < binCount)
                {
                    sum += held[static_cast<std::size_t> (at)];
                    ++n;
                }
            ramped[static_cast<std::size_t> (b)] = sum / n;
        }
        juce::Path top, bottom;
        top.startNewSubPath (plot.getX(), plot.getY());
        bottom.startNewSubPath (plot.getX(), plot.getBottom());
        const auto depthAt = [&] (int b) {
            return static_cast<float> (2.0 + settings.duck * 0.12 * half * ramped[static_cast<std::size_t> (b)]);
        };
        for (int b = 0; b < binCount; ++b)
        {
            top.lineTo (binX (b), plot.getY() + depthAt (b));
            bottom.lineTo (binX (b), plot.getBottom() - depthAt (b));
        }
        top.lineTo (plot.getRight(), plot.getY());
        bottom.lineTo (plot.getRight(), plot.getBottom());
        top.closeSubPath();
        bottom.closeSubPath();
        for (auto* band : { &top, &bottom })
        {
            g.setColour (palette::duckRed.withAlpha (0.22f));
            g.fillPath (*band);
            g.setColour (palette::duckRed.withAlpha (0.75f));
            g.strokePath (*band, juce::PathStrokeType (1.2f));
        }
    }

    // The centre line, the channels' letters and the Delay Mode.
    g.setColour (colour::line2);
    g.fillRect (juce::Rectangle<float> (plot.getX(), centreY - 0.5f, plot.getWidth(), 1.0f));
    g.setFont (staple::font (size::fs4, staple::Weight::semiBold));
    g.setColour (colour::text3);
    g.drawText ("L", juce::Rectangle<float> (4.0f, centreY - 26.0f, marginLeft - 8.0f, 18.0f), juce::Justification::centred, false);
    g.drawText ("R", juce::Rectangle<float> (4.0f, centreY + 8.0f, marginLeft - 8.0f, 18.0f), juce::Justification::centred, false);
    g.setFont (staple::capsLabelFont());
    g.drawText (juce::String (delayModeName (settings.delayMode)).toUpperCase(),
                juce::Rectangle<float> (plot.getRight() - 160.0f, centreY - 20.0f, 156.0f, 16.0f), juce::Justification::centredRight, false);
    g.setFont (staple::font (size::fs2));
    g.drawText ("your input", juce::Rectangle<float> (plot.getX() + 6.0f, plot.getBottom() + 3.0f, 120.0f, 16.0f), juce::Justification::centredLeft, false);

    // The echoes: each a bar as tall as its level, lit as they ring.
    const double ringing = share60 (echoDb);
    const float barWidth = std::clamp (static_cast<float> (0.12 * (echoes.size() > 1 ? (echoes[1].seconds - echoes[0].seconds) : spanSeconds)
                                                            / spanSeconds * plot.getWidth()),
                                       3.0f, 8.0f);
    for (const auto& e : echoes)
    {
        const float x = trailX (e.seconds), h = barHeight (e.level);
        if (x + barWidth / 2.0f > plot.getRight())
            continue;
        const auto c = echoColour (e).withMultipliedAlpha (static_cast<float> (0.55 + 0.45 * ringing));
        if (h < 2.0f)
        {
            // Too quiet to draw: where it would land, dashed.
            g.setColour (c.withMultipliedAlpha (0.5f));
            const float y = e.channel == 0 ? centreY - 18.0f : centreY;
            const float dashes[] { 2.0f, 3.0f };
            g.drawDashedLine (juce::Line<float> (x, y, x, y + 18.0f), dashes, 2, 1.0f);
            continue;
        }
        const auto bar = e.channel == 0 ? juce::Rectangle<float> (x - barWidth / 2.0f, centreY - h, barWidth, h)
                                        : juce::Rectangle<float> (x - barWidth / 2.0f, centreY, barWidth, h);
        paintEcho (g, bar, c, e.number, false);
    }

    // The decay: a dashed curve over the tops of the echoes the handles stand on.
    const auto stream = streamOf (echoes, settings.delayMode);
    const auto tint = accent();
    if (stream.size() > 1)
    {
        juce::Path curve;
        const auto first = firstEchoHandle();
        curve.startNewSubPath (first);
        for (const auto& e : stream)
            curve.lineTo (trailX (e.seconds), centreY - barHeight (e.level));
        juce::Path dashed;
        const float dashes[] { 4.0f, 4.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, curve, dashes, 2);
        g.setColour (tint.withAlpha (0.7f));
        g.fillPath (dashed);
    }

    // The first echo's handle, above it, with a dotted line down to it and arrows either side: Time.
    if (! stream.empty())
    {
        const auto handle = firstEchoHandle();
        const auto lit = timeHandle.isLit();
        const float dots[] { 2.0f, 3.0f };
        g.setColour (tint.withAlpha (0.6f));
        g.drawDashedLine (juce::Line<float> (handle.x, handle.y + handleRadius, handle.x, centreY - barHeight (stream.front().level)), dots, 2, 1.0f);
        g.setFont (staple::font (size::fs4, staple::Weight::semiBold));
        g.drawText (juce::String::fromUTF8 ("\xe2\x86\x90"), juce::Rectangle<float> (handle.x - 30.0f, handle.y - 8.0f, 16.0f, 16.0f), juce::Justification::centred, false);
        g.drawText (juce::String::fromUTF8 ("\xe2\x86\x92"), juce::Rectangle<float> (handle.x + 14.0f, handle.y - 8.0f, 16.0f, 16.0f), juce::Justification::centred, false);
        paintHandle (g, timeHandle);
        paintPill (g, { handle.x + 18.0f, handle.y }, timeReadout(), lit);
    }
    // The tail's handle on the curve: Feedback.
    if (stream.size() > 1)
    {
        const auto tail = tailHandle();
        const bool lit = feedbackHandle.isLit();
        paintRing (g, tail, lit, true);
        g.setColour (tint);
        g.setFont (staple::font (size::fs3, staple::Weight::semiBold));
        g.drawText (juce::String::fromUTF8 ("\xe2\x86\x95"), juce::Rectangle<float> (tail.x - 8.0f, tail.y - 26.0f, 16.0f, 14.0f), juce::Justification::centred, false);
        paintPill (g, { tail.x, tail.y - 28.0f }, feedbackReadout(), lit);
    }
}

void Visualizer::paintField (juce::Graphics& g)
{
    const auto tint = accent();
    floor.paintGrid (g);

    // A line across the floor at each echo of the stream, labelled with how many echo times in it is ("2× 1/4." for
    // two dotted quarters), where the label clears the one nearer and the Feedback handle's echo.
    const auto stream = streamOf (echoes, settings.delayMode);
    const auto every = settings.sync ? parameters::noteValueText (settings.noteLeft).replace (" dotted", ".").replace (" triplet", "T")
                                     : msText (baseDelaySeconds (settings, 0, bpm) * 1000.0);
    std::vector<plugkit::ui::FieldFloor::Mark> marks;
    for (const auto& e : stream)
        marks.push_back ({ floor.depthOf (e.seconds), juce::String (e.number) + juce::String::fromUTF8 ("\xc3\x97 ") + every });
    floor.paintDepthMarks (g, marks, tailHandle().y);

    // Your input, at the front centre, as big as it is loud.
    floor.paintInput (g, history.shownInputDb());
    const auto front = floor.inputPoint();

    // The path the sound takes: from the input to each echo in turn, dashed.
    std::vector<Echo> inOrder;
    for (const auto& e : echoes)
        if (! (settings.delayMode == DelayMode::single && settings.spreadMs <= 0.0 && e.channel == 1))
            inOrder.push_back (e);
    std::sort (inOrder.begin(), inOrder.end(), [] (const Echo& a, const Echo& b) { return a.seconds < b.seconds; });
    const auto scaleOf = [this] (const Echo& e) { return plugkit::ui::FieldFloor::scaleOf (floor.depthOf (e.seconds)); };
    {
        juce::Path path;
        path.startNewSubPath (front);
        for (const auto& e : inOrder)
            if (scaleOf (e) >= 0.12)
                path.lineTo (echoPoint (e));
        juce::Path dashed;
        const float dashes[] { 3.0f, 4.0f };
        juce::PathStrokeType (1.1f).createDashedStroke (dashed, path, dashes, 2);
        g.setColour (tint.withAlpha (0.55f));
        g.fillPath (dashed);
    }

    // The echoes, farthest first, each as big as it is loud and smaller as it recedes.
    const double ringing = share60 (echoDb);
    for (auto it = inOrder.rbegin(); it != inOrder.rend(); ++it)
    {
        const auto& e = *it;
        const auto s = static_cast<float> (scaleOf (e));
        if (s < 0.12f || e.level <= 0.0 || levelDb (e.level) < quietestDb)
            continue;
        const auto loud = static_cast<float> (std::clamp (1.0 - levelDb (e.level) / quietestDb, 0.0, 1.0));
        const float radius = (6.0f + 18.0f * loud) * s * 1.6f + 2.0f;
        const auto c = echoColour (e).withMultipliedAlpha (static_cast<float> (0.5 + 0.5 * ringing) * (0.45f + 0.55f * loud));
        paintEcho (g, juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre (echoPoint (e)), c, e.number, true);
    }

    // The handles: the first echo (Time) and the farthest (Feedback).
    if (! stream.empty())
    {
        paintHandle (g, timeHandle);
        paintPill (g, firstEchoHandle(), timeReadout(), timeHandle.isLit());
    }
    if (stream.size() > 1)
    {
        const auto tail = tailHandle();
        paintRing (g, tail, feedbackHandle.isLit(), false);
        paintPill (g, tail, feedbackReadout(), feedbackHandle.isLit());
    }

    // Width: an arrow at each edge of the floor, dragged outwards wider, and the L and R corners.
    floor.paintWidth (g, widthReadout(), widthLeft.isLit(), widthRight.isLit(), tint);
}

// ---- Dragging ---------------------------------------------------------------------------------------------------

double Visualizer::firstEchoSeconds (double from) const
{
    // Where the first echo of the stream lands with Time at from: Left's time plus what Feel and Spread add.
    auto at = settings;
    if (at.sync)
        at.noteLeft = noteValueAt (static_cast<int> (std::lround (from)));
    else
        at.timeLeftMs = from;
    const double spread = at.delayMode == DelayMode::single ? at.spreadMs / 1000.0 : 0.0;
    return std::max (0.001, baseDelaySeconds (at, 0, bpm) + at.feelMs / 1000.0 + spread);
}

double Visualizer::timeValueFor (double seconds) const
{
    // The echo's time less what Feel and Spread add to Left's.
    const double spread = settings.delayMode == DelayMode::single ? settings.spreadMs / 1000.0 : 0.0;
    const double base = std::max (0.001, seconds - settings.feelMs / 1000.0 - spread);
    return settings.sync ? static_cast<double> (noteValueIndex (nearestNoteValue (base, bpm)))
                         : std::clamp (base * 1000.0, parameterRanges::timeMs.low, parameterRanges::timeMs.high);
}

double Visualizer::timeDraggedBy (double from, float pixels, bool fine) const
{
    const float moved = pixels * (fine ? 0.25f : 1.0f);
    const double startSeconds = firstEchoSeconds (from);
    if (view() == PluginProcessor::View::field)
    {
        // Nearer or farther along the floor (pixels count upwards, farther): the depth under the pointer, back to
        // seconds.
        const float startY = floor.point (floor.depthOf (startSeconds), 0.0).y;
        const float s = juce::jlimit (0.06f, 0.98f, floor.scaleAt (startY - moved));
        const double depth = 1.0 / static_cast<double> (s) - 1.0;
        return timeValueFor (depth / firstDepth * (spanSeconds / echoesShown));
    }
    return timeValueFor (startSeconds + static_cast<double> (moved / plotArea().getWidth()) * spanSeconds);
}

// ---- KeyMeter ---------------------------------------------------------------------------------------------------

KeyMeter::KeyMeter (PluginProcessor& p, juce::RangedAudioParameter& threshold)
    : processor (p), parameter (threshold), attachment (threshold, [this] (float) { repaint(); })
{
    setName ("Key Level");
    setTitle ("Key Level");
}

KeyMeter::~KeyMeter() = default;

double KeyMeter::position (double db) { return std::clamp ((db + 60.0) / 60.0, 0.0, 1.0); }

juce::Rectangle<float> KeyMeter::barArea() const
{
    auto area = getLocalBounds().toFloat().reduced (0.0f, 4.0f);
    area.removeFromLeft (static_cast<float> (scaleWidth));
    return area.withSizeKeepingCentre (std::min (14.0f, area.getWidth()), area.getHeight());
}

std::optional<float> KeyMeter::thresholdY() const
{
    if (! processor.heldSettings().gateOn)
        return std::nullopt;
    const auto bar = barArea();
    const auto db = static_cast<double> (parameter.convertFrom0to1 (parameter.getValue()));
    return bar.getBottom() - static_cast<float> (position (db)) * bar.getHeight();
}

void KeyMeter::update (double keyDb, double seconds)
{
    const double now = ballistics.update (keyDb, seconds);
    if (std::abs (now - shown) > 0.05 && (now > -61.0 || shown > -61.0))
        repaint();
    shown = now;
}

void KeyMeter::paint (juce::Graphics& g)
{
    const auto bar = barArea();
    // The scale at its left: 0 to −60 dBFS.
    g.setFont (staple::font (size::fs1));
    g.setColour (colour::text3);
    for (const int db : { 0, -20, -40, -60 })
    {
        const float y = bar.getBottom() - static_cast<float> (position (db)) * bar.getHeight();
        g.drawText (db == 0 ? juce::String ("0") : juce::String::fromUTF8 ("\xe2\x88\x92") + juce::String (-db),
                    juce::Rectangle<float> (0.0f, y - 6.0f, static_cast<float> (scaleWidth) - 6.0f, 12.0f), juce::Justification::centredRight, false);
    }
    g.setColour (colour::meterTrack);
    g.fillRect (bar);
    const bool sidechain = processor.heldSettings().keySource == KeySource::sidechain;
    const float level = static_cast<float> (position (shown)) * bar.getHeight();
    g.setColour (sidechain ? colour::anSc.withAlpha (0.85f) : colour::text3);
    g.fillRect (bar.withTop (bar.getBottom() - level));
    if (const auto y = thresholdY())
    {
        g.setColour (palette::duckRed);
        g.fillRect (juce::Rectangle<float> (bar.getX() - 6.0f, *y - (dragging ? 1.0f : 0.75f), bar.getWidth() + 12.0f, dragging ? 2.0f : 1.5f));
        juce::Path pointer;
        const float x = bar.getRight() + 6.0f;
        pointer.addTriangle (x, *y, x + 7.0f, *y - 5.0f, x + 7.0f, *y + 5.0f);
        g.fillPath (pointer);
    }
}

bool KeyMeter::hitTest (int, int y)
{
    const auto line = thresholdY();
    return line && std::abs (static_cast<float> (y) - *line) <= grabDistance;
}

void KeyMeter::mouseDown (const juce::MouseEvent&)
{
    dragging = true;
    dragStartDb = parameter.convertFrom0to1 (parameter.getValue());
    attachment.beginGesture();
    repaint();
}

void KeyMeter::mouseDrag (const juce::MouseEvent& e)
{
    const float dbPerPixel = 60.0f / std::max (1.0f, barArea().getHeight());
    const float scale = e.mods.isShiftDown() ? 0.25f : 1.0f;
    const auto range = parameter.getNormalisableRange();
    attachment.setValueAsPartOfGesture (juce::jlimit (range.start, range.end, dragStartDb - static_cast<float> (e.getDistanceFromDragStartY()) * dbPerPixel * scale));
    repaint();
}

void KeyMeter::mouseUp (const juce::MouseEvent&)
{
    dragging = false;
    attachment.endGesture();
    repaint();
}

void KeyMeter::mouseDoubleClick (const juce::MouseEvent&)
{
    attachment.setValueAsCompleteGesture (parameter.convertFrom0to1 (parameter.getDefaultValue()));
}

} // namespace delay1
