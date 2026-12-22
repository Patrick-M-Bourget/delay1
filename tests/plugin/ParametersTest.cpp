// delay1's host parameters as a host and the Engine see them: the IDs sessions are saved by, the Settings read from
// them (percent to share, Low Cut and Tone's Off ends), and choosing a Style, which writes its Low Cut and Tone.

#include "Parameters.h"
#include "TemporaryProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <set>

namespace
{

juce::RangedAudioParameter& parameter (juce::AudioProcessor& processor, const juce::String& id)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            return *ranged;
    FAIL ("No host parameter has the ID " << id);
    throw std::logic_error ("unreachable");
}

void set (juce::AudioProcessor& processor, const juce::String& id, float plain)
{
    auto& p = parameter (processor, id);
    p.setValueNotifyingHost (p.convertTo0to1 (plain));
}

float value (juce::AudioProcessor& processor, const juce::String& id)
{
    auto& p = parameter (processor, id);
    return p.convertFrom0to1 (p.getValue());
}

} // namespace

TEST_CASE ("The host parameters are the spec's, under IDs that never change")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    std::set<juce::String> expected { "style",    "delay_mode", "sync",       "note_left",      "note_right",
                                            "time_left", "time_right", "feedback",   "mix",            "drive",
                                            "wow",      "diffuse",    "resonance",    "low_cut",    "tone",       "duck",           "gate",
                                            "gate_hold", "gate_auto", "gate_hold_sync", "gate_hold_note",
                                            "gate_threshold", "gate_release", "key_source", "width",      "cross",      "start_side",
                                            "feel",     "spread",     "time_change", "pitch", "pitch_in_loop", "pitch_mirror", "output_gain",   "global_bypass",
                                            // The Output section's, plugkit's and eq1's.
                                            "input_gain", "input_pan", "auto_gain", "output_pan", "pan_mode", "phase_invert",
                                            // Taps: on, Count, and each tap's Time, Level and Pan.
                                            "taps", "tap_count" };
    for (const auto* tap : { "1", "2", "3", "4", "5", "6", "7", "8" })
        for (const auto* part : { "_time", "_level", "_pan" })
            expected.insert (juce::String ("tap") + tap + part);
    std::set<juce::String> ids;
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            ids.insert (ranged->getParameterID());
    CHECK (ids == expected);
}

TEST_CASE ("A new instance holds the Engine's default Settings")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    const auto held = processor.heldSettings();
    const delay1::Settings defaults;
    // The host holds each as a float, so a value can differ in its last bits.
    const auto near = [] (double a, double b) { return std::abs (a - b) <= 1.0e-5 * std::max (1.0, std::abs (b)); };
    CHECK (held.style == defaults.style);
    CHECK (held.delayMode == defaults.delayMode);
    CHECK (held.sync == defaults.sync);
    CHECK (held.noteLeft == defaults.noteLeft);
    CHECK (held.noteRight == defaults.noteRight);
    CHECK (near (held.timeLeftMs, defaults.timeLeftMs));
    CHECK (near (held.timeRightMs, defaults.timeRightMs));
    CHECK (near (held.feedback, defaults.feedback));
    CHECK (near (held.mix, defaults.mix));
    CHECK (near (held.driveDb, defaults.driveDb));
    CHECK (near (held.wow, defaults.wow));
    CHECK (near (held.diffuse, defaults.diffuse));
    CHECK (near (held.lowCutHz, defaults.lowCutHz));
    CHECK (near (held.toneHz, defaults.toneHz));
    CHECK (near (held.duck, defaults.duck));
    CHECK (held.gateOn == defaults.gateOn);
    CHECK (near (held.gateThresholdDb, defaults.gateThresholdDb));
    CHECK (near (held.gateReleaseMs, defaults.gateReleaseMs));
    CHECK (held.keySource == defaults.keySource);
    CHECK (near (held.width, defaults.width));
    CHECK (near (held.cross, defaults.cross));
    CHECK (held.startSide == defaults.startSide);
    CHECK (held.freeze == defaults.freeze);
    CHECK (near (held.feelMs, defaults.feelMs));
    CHECK (near (held.spreadMs, defaults.spreadMs));
    CHECK (held.timeChange == defaults.timeChange);
    CHECK (near (held.pitchSemitones, defaults.pitchSemitones));
    CHECK (held.pitchInLoop == defaults.pitchInLoop);
    CHECK (held.pitchMirror == defaults.pitchMirror);
    CHECK (near (held.toneResonance, defaults.toneResonance));
    CHECK (held.taps == defaults.taps);
    CHECK (held.tapCount == defaults.tapCount);
    for (std::size_t i = 0; i < defaults.tapList.size(); ++i)
    {
        CHECK (near (held.tapList[i].fraction, defaults.tapList[i].fraction));
        CHECK (near (held.tapList[i].level, defaults.tapList[i].level));
        CHECK (near (held.tapList[i].pan, defaults.tapList[i].pan));
    }
    CHECK (near (held.inputGainDb, defaults.inputGainDb));
    CHECK (near (held.inputPan, defaults.inputPan));
    CHECK (held.output == defaults.output);
    CHECK (held.autoGain == defaults.autoGain);
    CHECK (held.globalBypass == defaults.globalBypass);
}

TEST_CASE ("Percent controls reach the Engine as shares, and Low Cut and Tone switch off at their ends")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    namespace ids = delay1::parameters;
    set (processor, ids::feedbackId, 150.0f);
    set (processor, ids::mixId, 50.0f);
    set (processor, ids::widthId, 25.0f);
    set (processor, ids::inputPanId, -42.0f);
    auto settings = processor.heldSettings();
    CHECK (std::abs (settings.feedback - 1.5) < 1.0e-6);
    CHECK (std::abs (settings.mix - 0.5) < 1.0e-6);
    CHECK (std::abs (settings.width - 0.25) < 1.0e-6);
    CHECK (std::abs (settings.inputPan + 0.42) < 1.0e-6);

    set (processor, ids::lowCutId, 20.0f);
    set (processor, ids::toneId, 20000.0f);
    settings = processor.heldSettings();
    CHECK (settings.lowCutHz == 0.0);
    CHECK (settings.toneHz == 0.0);
    CHECK (parameter (processor, ids::lowCutId).getCurrentValueAsText() == "Off");
    CHECK (parameter (processor, ids::toneId).getCurrentValueAsText() == "Off");

    set (processor, ids::lowCutId, 120.0f);
    set (processor, ids::toneId, 3500.0f);
    settings = processor.heldSettings();
    CHECK (std::abs (settings.lowCutHz - 120.0) < 0.01);
    CHECK (std::abs (settings.toneHz - 3500.0) < 0.1);
}

TEST_CASE ("The Note Values read as their names, 1/64 to 2 bars")
{
    const auto names = delay1::parameters::noteValueNames();
    REQUIRE (names.size() == delay1::noteValueCount);
    CHECK (names.contains ("1/8 dotted"));
    CHECK (names[plugkit::noteValueIndex (delay1::Settings {}.noteLeft, delay1::noteValueCount)] == "1/8 dotted");
}

TEST_CASE ("Choosing a Style writes its Low Cut and Tone, as one undo step, and leaves the rest as it is")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    namespace ids = delay1::parameters;
    set (processor, ids::driveId, 7.0f);
    set (processor, ids::feedbackId, 80.0f);
    const int steps = processor.session().editHistory().undoSteps();

    processor.chooseStyle (delay1::Style::loFi);
    auto settings = processor.heldSettings();
    CHECK (settings.style == delay1::Style::loFi);
    CHECK (std::abs (settings.lowCutHz - 300.0) < 0.01);
    CHECK (std::abs (settings.toneHz - 3000.0) < 0.1);
    CHECK (value (processor, ids::driveId) == 7.0f);
    CHECK (std::abs (value (processor, ids::feedbackId) - 80.0f) < 1.0e-4f);
    CHECK (processor.session().editHistory().undoSteps() == steps + 1);

    processor.chooseStyle (delay1::Style::clean);
    settings = processor.heldSettings();
    CHECK (settings.lowCutHz == 0.0);
    CHECK (settings.toneHz == 0.0);
}
