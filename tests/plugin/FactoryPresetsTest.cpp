// Factory Presets recall their processing settings including Mix. The input and output routing stays in place.

#include "Parameters.h"
#include "TemporaryProcessor.h"
#include "plugkit/ui/ValueText.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>
#include <set>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
namespace ids = delay1::parameters;

namespace
{


juce::RangedAudioParameter* parameter (juce::AudioProcessor& processor, const juce::String& id)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            return ranged;
    return nullptr;
}

float plainValue (const juce::RangedAudioParameter& p) { return p.convertFrom0to1 (p.getValue()); }
float plainDefault (const juce::RangedAudioParameter& p) { return p.convertFrom0to1 (p.getDefaultValue()); }

void set (juce::AudioProcessor& processor, const juce::String& id, float plain)
{
    auto* p = parameter (processor, id);
    REQUIRE (p != nullptr);
    p->setValueNotifyingHost (p->convertTo0to1 (plain));
}

// Each PARAM a Preset holds, by its ID.
std::map<juce::String, float> settingsOf (const juce::ValueTree& preset)
{
    std::map<juce::String, float> settings;
    for (const auto& child : preset)
        if (child.hasType ("PARAM"))
            settings[child.getProperty ("id").toString()] = static_cast<float> (child.getProperty ("value").toString().getDoubleValue());
    return settings;
}

// Moves every host parameter but Global Bypass off its default, so a load that leaves one alone shows.
void moveEverything (juce::AudioProcessor& processor)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() != ids::globalBypassId)
            ranged->setValueNotifyingHost (ranged->getDefaultValue() < 0.5f ? 0.9f : 0.1f);
}

const juce::StringArray groups { "Vocals", "Guitar", "Keys & Synths", "Drums", "Creative", "Mix Tools" };

} // namespace

TEST_CASE ("Default and twelve Factory Presets in six groups by job are bundled, in the spec's order, each with its Try note")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    const auto& library = processor.session().presetLibrary();
    juce::StringArray listed;
    for (const auto& entry : library.listing())
        if (entry.folder.startsWith ("Factory"))
        {
            listed.add (entry.folder + ": " + entry.name);
            CAPTURE (entry.name);
            // Each but Default has a one-line Try note, as the spec's menu shows under the list.
            if (entry.name == "Default")
                CHECK (entry.hint.isEmpty());
            else
            {
                CHECK (entry.hint.startsWith ("Try: "));
                CHECK_FALSE (entry.hint.containsIgnoreCase ("Advanced"));
                CHECK_FALSE (entry.hint.containsChar ('\n'));
            }
        }
    CHECK (listed
           == juce::StringArray ({ "Factory: Default",
                                   "Factory/Vocals: Slapback",
                                   "Factory/Vocals: Vocal Throw",
                                   "Factory/Vocals: Gated Echo",
                                   "Factory/Guitar: Dotted Eighth",
                                   "Factory/Guitar: Tape Echo",
                                   "Factory/Keys & Synths: Ping-Pong Synth",
                                   "Factory/Keys & Synths: Ambient Wash",
                                   "Factory/Keys & Synths: Freeze Pad",
                                   "Factory/Drums: Gated Drums",
                                   "Factory/Drums: Tap Rhythm",
                                   "Factory/Creative: Lo-Fi Haze",
                                   "Factory/Creative: Runaway",
                                   "Factory/Creative: Shimmer",
                                   "Factory/Creative: Scattered Taps",
                                   "Factory/Mix Tools: Wide Double" }));

    // The browser's folders: Factory, then the six groups in that order, then User.
    juce::StringArray folders;
    for (const auto& folder : plugkit::ui::PresetLibrary::folders (library.listing()))
        folders.add (folder.path);
    juce::StringArray expected { "Factory" };
    for (const auto& group : groups)
        expected.add ("Factory/" + group);
    expected.add ("User");
    CHECK (folders == expected);
}

TEST_CASE ("Factory Presets restore processing parameters while preserving input and output routing")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    const auto factory = session.presetLibrary().factoryPresets();
    REQUIRE (factory.size() == 16);
    for (const auto& preset : factory)
    {
        CAPTURE (preset.name);
        const auto settings = settingsOf (preset.preset);
        // Every setting names a host parameter, inside its range, and never Global Bypass or Freeze.
        for (const auto& [id, value] : settings)
        {
            CAPTURE (id);
            const auto* p = parameter (processor, id);
            REQUIRE (p != nullptr);
            CHECK (id != juce::String (ids::globalBypassId));
            CHECK (id != juce::String (ids::formerFreezeId));
            const auto range = p->getNormalisableRange();
            CHECK (value >= range.start);
            CHECK (value <= range.end);
        }

        moveEverything (processor);
        std::map<juce::String, float> routing;
        for (const auto* id : { ids::inputGainId, ids::inputPanId, ids::outputGainId, ids::outputPanId, ids::panModeId, ids::phaseInvertId })
            routing[id] = plainValue (*parameter (processor, id));
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        CHECK (session.loadedPresetName() == preset.name);
        for (auto* raw : processor.getParameters())
        {
            auto* p = dynamic_cast<juce::RangedAudioParameter*> (raw);
            if (p == nullptr || p->getParameterID() == ids::globalBypassId)
                continue;
            CAPTURE (p->getParameterID());
            if (const auto saved = routing.find (p->getParameterID()); saved != routing.end())
            {
                CHECK_THAT (plainValue (*p), WithinAbs (saved->second, 1.0e-5));
                continue;
            }
            const auto found = settings.find (p->getParameterID());
            const float expected = found != settings.end() ? found->second : plainDefault (*p);
            const float loaded = plainValue (*p);
            if (std::abs (expected) < 1.0e-9f)
                CHECK_THAT (loaded, WithinAbs (0.0, 1.0e-6));
            else
                CHECK_THAT (loaded, WithinRel (expected, 1.0e-4f));
        }
    }
}

TEST_CASE ("Each Factory Preset sets the spec's Style, Stereo mode and time, and its Style's cuts where it names none")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    struct Want
    {
        delay1::Style style;
        delay1::DelayMode mode;
        juce::String time; // the Note Value's name, or the time in ms with Sync off
    };
    using S = delay1::Style;
    using M = delay1::DelayMode;
    const std::map<juce::String, Want> wanted {
        { "Slapback", { S::tape, M::single, "110" } },
        { "Vocal Throw", { S::tape, M::pingPong, "1/4" } },
        { "Gated Echo", { S::analog, M::single, "1/8" } },
        { "Dotted Eighth", { S::clean, M::single, "1/8 dotted" } },
        { "Tape Echo", { S::tape, M::single, "1/4" } },
        { "Ping-Pong Synth", { S::clean, M::pingPong, "1/8" } },
        { "Ambient Wash", { S::analog, M::pingPong, "1/2" } },
        { "Freeze Pad", { S::clean, M::pingPong, "1/4" } },
        { "Gated Drums", { S::clean, M::single, "1/16" } },
        { "Lo-Fi Haze", { S::loFi, M::pingPong, "1/4 dotted" } },
        { "Runaway", { S::tape, M::single, "1/8" } },
        { "Shimmer", { S::clean, M::pingPong, "1/4" } },
        { "Tap Rhythm", { S::clean, M::single, "1/4" } },
        { "Scattered Taps", { S::tape, M::single, "1/2" } },
        { "Wide Double", { S::clean, M::single, "25" } },
    };
    int checked = 0;
    juce::StringArray diffused, tapped;
    for (const auto& preset : session.presetLibrary().factoryPresets())
    {
        if (preset.name == "Default")
            continue;
        CAPTURE (preset.name);
        REQUIRE (wanted.count (preset.name) == 1);
        const auto& want = wanted.at (preset.name);
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        const auto held = processor.heldSettings();
        CHECK (held.style == want.style);
        CHECK (held.delayMode == want.mode);
        if (held.sync)
        {
            CHECK (plugkit::ui::valueText::noteValue (held.noteLeft) == want.time);
            CHECK (held.noteLeft == held.noteRight);
        }
        else
        {
            CHECK_THAT (held.timeLeftMs, WithinRel (want.time.getDoubleValue(), 1.0e-4));
        }
        CHECK_FALSE (held.freeze);
        const auto settings = settingsOf (preset.preset);
        // Each names its Low Cut and Tone: the spec's, or its Style's own on choosing.
        CHECK (settings.count (ids::lowCutId) == 1);
        CHECK (settings.count (ids::toneId) == 1);
        if (held.diffuse > 0.0)
            diffused.add (preset.name);
        if (held.taps)
            tapped.add (preset.name);
        ++checked;
    }
    CHECK (checked == 15);
    // Two play Taps.
    CHECK (tapped == juce::StringArray { "Tap Rhythm", "Scattered Taps" });
    // Two wash with Diffuse.
    CHECK (diffused == juce::StringArray { "Ambient Wash", "Lo-Fi Haze", "Shimmer" });
}

TEST_CASE ("Every Factory Preset plays: echoes come back, finite and bounded, even Runaway")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    // Renders a tone for 40 blocks, then silence, with the preset loaded and Mix at mix (as a share), into out.
    const auto render = [] (host::TemporaryProcessor& processor, const juce::ValueTree& preset, const juce::String& name, float mixPercent, std::vector<float>& out)
    {
        REQUIRE (processor.session().loadPreset (preset, name));
        if (mixPercent >= 0.0f)
            set (processor, ids::mixId, mixPercent);
        processor.prepareToPlay (48000.0, 512);
        const int channels = std::max (processor.getTotalNumInputChannels(), processor.getTotalNumOutputChannels());
        juce::AudioBuffer<float> buffer (channels, 512);
        juce::MidiBuffer midi;
        out.clear();
        for (int block = 0; block < 300; ++block)
        {
            buffer.clear();
            if (block < 40)
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 512; ++i)
                        buffer.setSample (ch, i, 0.5f * std::sin (0.06f * static_cast<float> (block * 512 + i)));
            processor.processBlock (buffer, midi);
            for (int i = 0; i < 512; ++i)
                out.push_back (buffer.getSample (0, i));
        }
        processor.releaseResources();
    };
    host::TemporaryProcessor probe;
    for (const auto& preset : probe.session().presetLibrary().factoryPresets())
    {
        CAPTURE (preset.name);
        host::TemporaryProcessor withEchoes, dryOnly;
        std::vector<float> played, dry;
        render (withEchoes, preset.preset, preset.name, -1.0f, played);
        const float mix = plainValue (*parameter (withEchoes, ids::mixId)) / 100.0f;
        render (dryOnly, preset.preset, preset.name, 0.0f, dry);
        // What the preset plays less its share of the dry signal is Mix times the echoes.
        float wetPeak = 0.0f;
        bool finite = true;
        for (std::size_t i = 0; i < played.size(); ++i)
        {
            finite = finite && std::isfinite (played[i]);
            wetPeak = std::max (wetPeak, std::abs (played[i] - (1.0f - mix) * dry[i]));
        }
        CHECK (finite);
        CHECK (wetPeak > 1.0e-2f);
        CHECK (wetPeak < 4.0f);
    }
}

TEST_CASE ("Freeze never comes back on: not from a Factory Preset, a User Preset saved frozen, or a restored session")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();

    for (const auto& preset : session.presetLibrary().factoryPresets())
    {
        CAPTURE (preset.name);
        processor.setFreeze (true);
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        CHECK_FALSE (processor.freezeOn());
    }

    // A User Preset saved while frozen, loaded again, plays.
    set (processor, ids::feedbackId, 70.0f);
    processor.setFreeze (true);
    const auto saved = session.presetState();
    set (processor, ids::feedbackId, 20.0f);
    REQUIRE (session.loadPreset (saved, "Frozen"));
    CHECK_FALSE (processor.freezeOn());
    CHECK_THAT (plainValue (*parameter (processor, ids::feedbackId)), WithinRel (70.0f, 1.0e-4f));

    // A session saved while frozen restores with Freeze off: its echoes went with it.
    processor.setFreeze (true);
    juce::MemoryBlock state;
    processor.getStateInformation (state);
    host::TemporaryProcessor other;
    other.setFreeze (true);
    other.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK_FALSE (other.freezeOn());
    CHECK_THAT (plainValue (*parameter (other, ids::feedbackId)), WithinRel (70.0f, 1.0e-4f));
}

TEST_CASE ("A user preset recalls its Mix and Auto Gain while preserving signal routing")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    set (processor, ids::mixId, 38.0f);
    set (processor, ids::autoGainId, 1.0f);
    const auto preset = session.presetState();
    set (processor, ids::mixId, 100.0f);
    set (processor, ids::autoGainId, 0.0f);
    set (processor, ids::inputGainId, -6.0f);
    set (processor, ids::outputPanId, 27.0f);
    REQUIRE (session.loadPreset (preset, "Blend"));
    CHECK_THAT (plainValue (*parameter (processor, ids::mixId)), WithinAbs (38.0, 1.0e-4));
    CHECK_THAT (plainValue (*parameter (processor, ids::autoGainId)), WithinAbs (1.0, 1.0e-4));
    CHECK_THAT (plainValue (*parameter (processor, ids::inputGainId)), WithinAbs (-6.0, 1.0e-4));
    CHECK_THAT (plainValue (*parameter (processor, ids::outputPanId)), WithinAbs (27.0, 1.0e-4));
    CHECK_FALSE (session.isLoadedPresetModified());
    set (processor, ids::outputGainId, -3.5f);
    CHECK_FALSE (session.isLoadedPresetModified());
    set (processor, ids::mixId, 47.0f);
    CHECK (session.isLoadedPresetModified());
}
