#pragma once

// The visualizer that fills the top of delay1's editor, drawn from the Engine's Settings and the processor's level feed
// (the spec's Layout and visualizer), and the Key meter at its right.
//
// Trail: the echoes as bars on the host's beat grid, over a faint picture of the input as it travels along it: the
// input at the left edge now, and what was played a moment ago further right, where its echoes land. Each echo's bar
// is as tall as its level, Feedback to the power of the echo before it; in Ping-Pong the left echoes stand above the
// centre line and the right ones below it, in Single and Dual each channel's on its own side. Later echoes darken as
// Tone (the High Cut) works on them. Duck draws a red band along the top and bottom edges, deeper where the key plays
// (Duck changes nothing yet: the band shows its setting), and the Gate, while on, shades the stretches where the key is
// over Gate Threshold, where it lets the echoes through. Dragging the first echo sideways sets Time (Left's, the
// Note Value nearest it while Sync is on, else ms); dragging the tail's handle up or down sets Feedback.
//
// Field: a stereo floor in perspective, the echoes receding into it as they come later and bouncing left and right as
// Ping-Pong and Width place them. Dragging the first echo nearer or farther sets Time, dragging the farthest echo up or
// down sets Feedback, and the arrows at the floor's two edges set Width, outwards wider.
//
// The Style shows in both: Tape smears the echoes and wobbles them with Wow, Lo-Fi draws them as pixel grain, Analog
// gives them a soft glow and Clean keeps them crisp. Freeze tints the view icy blue and holds the echoes still, all as
// loud as the first, with a line across the top saying they hold until you let go. With Key on Sidechain and no
// Sidechain connected, it says so in its centre.
//
// Every drag is one gesture, one undo step (Shift for fine), and a double-click sets the setting back to its default.
// A screen reader skips the visualizer: its knobs are the same controls.

#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/LevelBallistics.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>
#include <vector>

namespace delay1
{

class Visualizer final : public juce::Component
{
public:
    explicit Visualizer (PluginProcessor& processor);
    ~Visualizer() override;

    // The level feed's latest reading, seconds after the one before, and the settings now: what the next paint draws.
    void update (const PluginProcessor::Levels& levels, double seconds);
    // Whether it is animating: sound in its picture, echoes ringing, or Wow wobbling them.
    bool isMoving() const;

    // What it draws on: the view and the area its echoes take.
    PluginProcessor::View view() const;
    juce::Rectangle<float> plotArea() const;

    // The handles a drag moves, in its own coordinates: the first echo's (Time), the tail's or farthest echo's
    // (Feedback), and in Field the Width arrows at the floor's left and right.
    juce::Point<float> firstEchoHandle() const;
    juce::Point<float> tailHandle() const;
    juce::Point<float> widthArrow (bool right) const;
    // The readouts beside them: "1/4 · 500 ms", "375 ms"; "Feedback 35%"; "Width 100%".
    juce::String timeReadout() const;
    juce::String feedbackReadout() const;
    juce::String widthReadout() const;
    // How many echoes it draws (Single, Dual: each channel's).
    int echoCount() const { return static_cast<int> (echoes.size()); }
    // The message in its centre with Key on Sidechain and no Sidechain connected, else empty.
    juce::String message() const;
    static const char* missingSidechainText;

    void paint (juce::Graphics& g) override;
    void resized() override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    static constexpr float handleRadius = 7.0f, hitRadius = 13.0f;

    // One echo as drawn: when it comes, in seconds after the input, its channel (0 Left, 1 Right) and its level, as a
    // gain, 1 for the first.
    struct Echo
    {
        double seconds = 0.0;
        int channel = 0;
        double level = 1.0;
        int number = 1; // 1 for each channel's first
    };

private:
    enum class Handle
    {
        time,
        feedback,
        widthLeft,
        widthRight
    };

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    // Lays the echoes out from the settings, the host's tempo and, while one is dragged, the span it started with.
    void layOut();
    std::optional<Handle> handleAt (juce::Point<float> p) const;

    // Trail's mapping: seconds after the input to x, and an echo's level to its bar's height.
    float trailX (double seconds) const;
    float barHeight (double level) const;
    // Field's mapping: depth (0 near, growing farther) and pan (-1 left to 1 right) to a point on the floor, and its
    // scale there.
    static double depthScale (double depth);
    juce::Point<float> fieldPoint (double depth, double pan) const;
    double depthOf (double seconds) const;
    double panOf (const Echo& echo) const;
    juce::Point<float> echoPoint (const Echo& echo) const;

    void paintTrail (juce::Graphics& g);
    void paintField (juce::Graphics& g);
    void paintEcho (juce::Graphics& g, juce::Rectangle<float> shape, juce::Colour colour, int number, bool round);
    void paintPill (juce::Graphics& g, juce::Point<float> anchor, const juce::String& text, bool lit, bool rightOf = true);
    void paintMessage (juce::Graphics& g);
    juce::Colour echoColour (const Echo& echo) const;

    // The setting a drag moves, written as one gesture.
    juce::RangedAudioParameter& parameterOf (Handle handle) const;
    void writeTime (double seconds);

    PluginProcessor& processor;
    juce::RangedAudioParameter &noteLeft, &timeLeft, &feedback, &width;
    Settings settings;
    double bpm = plugkit::fallbackBpm;

    // The picture of the input and the key: each reading's age in seconds and level in dBFS, newest last.
    struct Reading
    {
        double age = 0.0, inputDb = plugkit::levelFloorDb, keyDb = plugkit::levelFloorDb;
    };
    std::vector<Reading> readings;
    plugkit::ui::LevelBallistics echoBallistics, inputBallistics;
    double echoDb = plugkit::levelFloorDb, inputDb = plugkit::levelFloorDb;
    double wobblePhase = 0.0;

    std::vector<Echo> echoes;
    double spanSeconds = 3.0;  // Trail's width in seconds after the input, and Field's depth scale
    double beatSeconds = 0.5;
    std::optional<double> heldSpan; // the span a drag started with, held until it ends

    std::optional<Handle> hovered, dragging;
    float dragFromValue = 0.0f;
    double dragFromSeconds = 0.0;
};

// The Key meter: the key's level (the input, or the Sidechain on Key Source Sidechain), 0 to −60 dBFS, its scale at its
// left, rising at once and falling at 20 dB/s. While the Gate is on, Gate Threshold is a red line across it with a
// handle, dragged up and down (Shift for fine), one gesture, one undo step; a double-click sets it back to its default.
// A screen reader reads it as "Key Level"; the line it skips, the Gate knob being the same control.
class KeyMeter final : public juce::Component
{
public:
    KeyMeter (PluginProcessor& processor, juce::RangedAudioParameter& threshold);
    ~KeyMeter() override;

    // The key's level read seconds after the one before.
    void update (double keyDb, double seconds);
    double shownDb() const { return shown; }
    bool isMoving() const { return shown > -60.0; }

    // Where a level sits on the scale, 0 at -60 dBFS and below to 1 at 0 dBFS.
    static double position (double db);
    // The bar's area, and where Gate Threshold's line is (or nothing while the Gate is off).
    juce::Rectangle<float> barArea() const;
    std::optional<float> thresholdY() const;

    void paint (juce::Graphics& g) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    static constexpr int scaleWidth = 26;
    static constexpr float grabDistance = 6.0f;

private:
    PluginProcessor& processor;
    juce::RangedAudioParameter& parameter;
    juce::ParameterAttachment attachment;
    plugkit::ui::LevelBallistics ballistics;
    double shown = plugkit::levelFloorDb;
    float dragStartDb = 0.0f;
    bool dragging = false;
};

} // namespace delay1
