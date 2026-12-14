#pragma once

// The visualizer that fills the top of delay1's editor, drawn from the Engine's Settings and the processor's level feed
// (the spec's Layout and visualizer). The Key meter at its right is plugkit's (plugkit/ui/KeyMeter.h).
//
// Trail: the echoes as bars on the host's beat grid, over a faint picture of the input as it travels along it: the
// input at the left edge now, and what was played a moment ago further right, where its echoes land. Each echo's bar
// is as tall as its level, Feedback to the power of the echo before it; in Ping-Pong the left echoes stand above the
// centre line and the right ones below it, in Single and Dual each channel's on its own side. Later echoes darken as
// Tone (the High Cut) works on them. Duck draws plugkit's Duck band along the top and bottom edges, deeper where the key
// plays (the band shows its setting and the key's level), and the Gate, while on, shades the stretches where the key is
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
// It is drawn in plugkit's Time-effect View (plugkit/ui/TimeEffectView.h), as every time effect in the suite is: the
// frame, the Trail and Field switch, Freeze's tint and caption, the message, the handles (eq1's control handle look)
// and the value pills, which show only while their handle is hovered or dragged, are the kit's, and Field stands on the kit's floor (plugkit/ui/FieldFloor.h). Every drag
// is one gesture, one undo step (Shift for fine), and a double-click sets the setting back to its default; a screen
// reader reads the handles as sliders (Time, Feedback, Width) and the switch's views.

#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/FieldFloor.h"
#include "plugkit/ui/InputHistory.h"
#include "plugkit/ui/LevelBallistics.h"
#include "plugkit/ui/LoopFilterResponse.h"
#include "plugkit/ui/TapLane.h"
#include "plugkit/ui/TimeEffectView.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>
#include <vector>

namespace delay1
{

class Visualizer final : public plugkit::ui::TimeEffectView
{
public:
    explicit Visualizer (PluginProcessor& processor);
    ~Visualizer() override;

    // The level feed's latest reading, seconds after the one before, and the settings now: what the next paint draws.
    void update (const PluginProcessor::Levels& levels, double seconds);
    // Whether it is animating: sound in its picture, echoes ringing, or Wow wobbling them.
    bool isMoving() const;

    // What it draws on: the view (the processor's, which the switch shows) and the area its echoes take.
    PluginProcessor::View view() const;
    void setView (PluginProcessor::View view);
    juce::Rectangle<float> plotArea() const;

    // The handles a drag moves, in its own coordinates: the first echo's (Time), the tail's or farthest echo's
    // (Feedback), and in Field the Width arrows at the floor's left and right.
    juce::Point<float> firstEchoHandle() const;
    juce::Point<float> tailHandle() const;
    juce::Point<float> widthArrow (bool right) const;
    // The readouts beside them: "1/4 · 500 ms", "375 ms"; "Feedback · 35%"; "Width · 100%".
    juce::String timeReadout() const;
    juce::String feedbackReadout() const;
    juce::String widthReadout() const;
    // How many echoes it draws (Single, Dual: each channel's).
    int echoCount() const { return static_cast<int> (echoes.size()); }

    void resized() override;

    // One echo as drawn: when it comes, in seconds after the input, its channel (0 Left, 1 Right) and its level, as a
    // gain, 1 for the first.
    struct Echo
    {
        double seconds = 0.0;
        int channel = 0;
        double level = 1.0;
        int number = 1; // 1 for each channel's first
    };
    // The echoes as drawn, in the order laid out. In Ping-Pong each repeat lists its louder side first and its quieter
    // one beside it while Cross is under 100%.
    const std::vector<Echo>& drawnEchoes() const { return echoes; }
    // Tone's picture and its cutoffs' handles.
    const plugkit::ui::LoopFilterResponse& toneCurves() const { return loopFilter; }
    // Trail's handles: the first echo (Time, and Feedback with it) and the tail (Feedback).
    Handle& timeControl() { return timeHandle; }
    Handle& feedbackControl() { return feedbackHandle; }
    Handle& lowCutControl() { return lowCutHandle; }
    // Taps on Trail: plugkit's Tap Lane over the span from the input to the first echo (Left's), shown while Taps is on.
    plugkit::ui::TapLane& tapLane() { return *taps; }
    Handle& toneControl() { return toneHandle; }
    // Where Tone's picture stands: the plot, down to the top of the slab floating over the view.
    juce::Rectangle<float> tonePlot() const;

private:
    void paintView (juce::Graphics& g) override;
    void paintOverFades (juce::Graphics& g) override;
    void openAreaChanged() override;
    // Lays the echoes out from the settings, the host's tempo and, while one is dragged, the span it started with, and
    // places the handles on them.
    void layOut();
    void placeHandles();

    // Trail's mapping: seconds after the input to x, and an echo's level to its bar's height.
    float trailX (double seconds) const;
    float barHeight (double level) const;
    // Field's: an echo's pan (-1 left to 1 right) and its point on the floor.
    double panOf (const Echo& echo) const;
    juce::Point<float> echoPoint (const Echo& echo) const;

    // Tone's picture: Low Cut and Tone's curve after each of the first four passes (plugkit's Loop-filter Response),
    // over the plot, the cutoffs its handles.
    void paintTone (juce::Graphics& g);
    void paintToneHandles (juce::Graphics& g);
    // A cutoff's frequency as its handle stands: Low Cut at 20 Hz and Tone at 20 kHz when off.
    double lowCutHzShown() const;
    double toneHzShown() const;
    void paintTrail (juce::Graphics& g);
    void paintField (juce::Graphics& g);
    void paintTrailHandles (juce::Graphics& g);
    void paintFieldHandles (juce::Graphics& g);
    void paintEcho (juce::Graphics& g, juce::Rectangle<float> shape, juce::Colour colour, int number, bool round);
    juce::Colour echoColour (const Echo& echo) const;

    // Where a drag of the Time handle by pixels (right in Trail, up the floor in Field) from the value from takes it, and
    // the first echo's time with Time at a value.
    double timeDraggedBy (double from, float pixels, bool fine) const;
    double firstEchoSeconds (double timeValue) const;
    // The Time parameter's value for the first echo at seconds.
    double timeValueFor (double seconds) const;

    PluginProcessor& processor;
    juce::RangedAudioParameter &noteLeft, &timeLeft, &feedback, &width, &lowCut, &tone;
    Settings settings;
    double bpm = plugkit::fallbackBpm;

    // The picture of the input and the key.
    plugkit::ui::InputHistory history;
    plugkit::ui::LevelBallistics echoBallistics;
    double echoDb = plugkit::levelFloorDb;
    double wobblePhase = 0.0;
    plugkit::ui::FieldFloor floor;
    plugkit::ui::LoopFilterResponse loopFilter;

    std::vector<Echo> echoes;
    double spanSeconds = 3.0;  // Trail's width in seconds after the input, and Field's depth scale
    double beatSeconds = 0.5;
    std::optional<double> heldSpan; // the span a drag started with, held until it ends
    bool layingOut = false;

    Handle &feedbackHandle, &timeHandle, &widthLeft, &widthRight, &lowCutHandle, &toneHandle;
    std::unique_ptr<plugkit::ui::TapLane> taps;
    double firstEchoAt = 0.375; // Left's echo time, in seconds: the span the taps divide
    // The taps between later echoes, faded with them (Taps on Trail).
    void paintLaterTaps (juce::Graphics& g);
};

} // namespace delay1
