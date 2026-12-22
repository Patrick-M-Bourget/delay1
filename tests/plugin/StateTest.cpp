#include "Parameters.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/PresetSettings.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace
{

float value (juce::AudioProcessor& processor, const juce::String& id)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            return ranged->convertFrom0to1 (ranged->getValue());
    FAIL ("No host parameter has the ID " << id);
    return 0.0f;
}

void set (juce::AudioProcessor& processor, const juce::String& id, float plain)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            ranged->setValueNotifyingHost (ranged->convertTo0to1 (plain));
}

} // namespace

TEST_CASE ("A saved session restores every parameter in a new instance, with Freeze off")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor saved;
    namespace ids = delay1::parameters;
    // A value away from its default for each parameter, as the host saves it.
    const std::vector<std::pair<const char*, float>> values {
        { ids::styleId, 3.0f },           { ids::delayModeId, 2.0f },  { ids::syncId, 0.0f },
        { ids::noteLeftId, 7.0f },        { ids::noteRightId, 13.0f }, { ids::timeLeftId, 250.0f },
        { ids::timeRightId, 1234.5f },    { ids::feedbackId, 150.0f }, { ids::mixId, 62.5f },
        { ids::driveId, 9.5f },           { ids::wowId, 40.0f },       { ids::lowCutId, 300.0f },
        { ids::toneId, 2500.0f },         { ids::duckId, 35.0f },      { ids::gateId, 1.0f },
        { ids::gateHoldId, 660.0f }, { ids::gateAutoId, 1.0f }, { ids::gateHoldSyncId, 1.0f }, { ids::gateHoldNoteId, 3.0f },
        { ids::gateThresholdId, -22.5f }, { ids::gateReleaseId, 400.0f }, { ids::keySourceId, 1.0f },
        { ids::widthId, 55.0f },          { ids::feelId, -7.5f },      { ids::crossId, 40.0f },
        { ids::startSideId, 1.0f },
        { ids::spreadId, 12.0f },         { ids::timeChangeId, 2.0f }, { ids::outputGainId, -7.5f },
        { ids::inputGainId, -3.0f },      { ids::inputPanId, 25.0f },
        { ids::outputPanId, -40.0f },     { ids::panModeId, 1.0f },    { ids::phaseInvertId, 1.0f },
        { ids::autoGainId, 1.0f },        { ids::globalBypassId, 1.0f }, { ids::pitchId, -7.0f },
        { ids::pitchInLoopId, 0.0f },     { ids::pitchMirrorId, 1.0f },      { ids::resonanceId, 45.0f },
    };
    for (const auto& [id, plain] : values)
        set (saved, id, plain);
    saved.setFreeze (true);
    juce::MemoryBlock state;
    saved.getStateInformation (state);

    host::TemporaryProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    for (const auto& [id, plain] : values)
    {
        CAPTURE (id);
        CHECK (std::abs (value (restored, id) - plain) <= 1.0e-3f * std::max (1.0f, std::abs (plain)));
    }
    // Freeze restores off: the echoes it held are not saved, so held on it would hold silence.
    CHECK_FALSE (restored.freezeOn());
}

TEST_CASE ("Freeze is no host parameter, so a host's saved state reloads exactly, frozen or not")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    namespace ids = delay1::parameters;
    for (const auto* parameter : processor.getParameters())
        if (const auto* withId = dynamic_cast<const juce::AudioProcessorParameterWithID*> (parameter))
            CHECK (withId->getParameterID() != juce::String (ids::formerFreezeId));

    // clap-validator's reload check: save, load, save again, and the two match, with Freeze on when saved.
    processor.setFreeze (true);
    juce::MemoryBlock first, second;
    processor.getStateInformation (first);
    processor.setStateInformation (first.getData(), static_cast<int> (first.getSize()));
    processor.getStateInformation (second);
    CHECK (first == second);

    // A session saved while Freeze was a host parameter, held on, loads with it gone and Freeze off.
    auto xml = juce::AudioProcessor::getXmlFromBinary (first.getData(), static_cast<int> (first.getSize()));
    REQUIRE (xml != nullptr);
    auto* former = xml->createNewChildElement ("PARAM");
    former->setAttribute ("id", ids::formerFreezeId);
    former->setAttribute ("value", 1.0);
    juce::MemoryBlock older;
    juce::AudioProcessor::copyXmlToBinary (*xml, older);
    processor.setFreeze (true);
    processor.setStateInformation (older.getData(), static_cast<int> (older.getSize()));
    CHECK_FALSE (processor.freezeOn());
    juce::MemoryBlock resaved;
    processor.getStateInformation (resaved);
    CHECK_FALSE (harness::savedNames (harness::savedState (resaved)).contains (ids::formerFreezeId));
}

TEST_CASE ("Older sessions restore manual Gate timing, original Ping-Pong routing and neutral input trim and pan")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    namespace ids = delay1::parameters;
    host::TemporaryProcessor saved;
    set (saved, ids::delayModeId, 2.0f);
    set (saved, ids::crossId, 30.0f);
    set (saved, ids::startSideId, 1.0f);
    juce::MemoryBlock state;
    saved.getStateInformation (state);
    // Strip controls absent in older sessions.
    auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), static_cast<int> (state.getSize()));
    REQUIRE (xml != nullptr);
    for (const auto* id : { ids::crossId, ids::startSideId, ids::inputGainId, ids::inputPanId,
                            ids::gateHoldId, ids::gateAutoId, ids::gateHoldSyncId, ids::gateHoldNoteId })
        while (auto* p = xml->getChildByAttribute ("id", id))
            xml->removeChildElement (p, true);
    juce::MemoryBlock older;
    juce::AudioProcessor::copyXmlToBinary (*xml, older);

    host::TemporaryProcessor restored;
    restored.setKeyListen (true);
    set (restored, ids::gateHoldId, 500.0f);
    set (restored, ids::gateHoldSyncId, 1.0f);
    set (restored, ids::gateAutoId, 1.0f);
    set (restored, ids::gateHoldNoteId, 1.0f);
    set (restored, ids::inputGainId, 6.0f);
    set (restored, ids::inputPanId, 48.0f);
    set (restored, ids::crossId, 10.0f);
    set (restored, ids::startSideId, 1.0f);
    restored.setStateInformation (older.getData(), static_cast<int> (older.getSize()));
    const auto held = restored.heldSettings();
    CHECK_FALSE (restored.keyListen());
    CHECK_FALSE (held.gateAuto);
    CHECK_FALSE (held.gateHoldSync);
    CHECK (held.gateHoldMs == 10.0);
    CHECK (held.gateHoldNote == delay1::Settings{}.gateHoldNote);
    CHECK (held.delayMode == delay1::DelayMode::pingPong);
    CHECK (held.cross == 1.0);
    CHECK_THAT (held.inputGainDb, Catch::Matchers::WithinAbs (0.0, 1.0e-5));
    CHECK_THAT (held.inputPan, Catch::Matchers::WithinAbs (0.0, 1.0e-5));
    CHECK (held.startSide == delay1::StartSide::left);
}

TEST_CASE ("A state of another plugin's type changes nothing")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    set (processor, delay1::parameters::outputGainId, 3.0f);
    juce::MemoryBlock other;
    juce::AudioProcessor::copyXmlToBinary (juce::XmlElement ("not_delay1"), other);
    processor.setStateInformation (other.getData(), static_cast<int> (other.getSize()));
    CHECK_THAT (value (processor, delay1::parameters::outputGainId), Catch::Matchers::WithinAbs (3.0f, 1.0e-4f));
}

TEST_CASE ("Every Factory Preset is bundled, and Default preserves Output Gain")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    set (processor, delay1::parameters::outputGainId, 6.0f);
    auto& session = processor.session();
    const auto factory = session.presetLibrary().factoryPresets();
    // One bundled for each file in presets/factory.
    CHECK (factory.size()
           == static_cast<size_t> (juce::File (DELAY1_FACTORY_PRESETS).getNumberOfChildFiles (juce::File::findFiles, "*.delay1preset")));
    const auto found = std::find_if (factory.begin(), factory.end(), [] (const auto& preset) { return preset.name == "Default"; });
    REQUIRE (found != factory.end());
    REQUIRE (session.loadPreset (found->preset, found->name));
    CHECK_THAT (value (processor, delay1::parameters::outputGainId), Catch::Matchers::WithinAbs (6.0, 1.0e-4));
    CHECK (session.loadedPresetName() == "Default");
}

TEST_CASE ("Global Bypass is plugkit's, so Presets and A/B sides leave it out")
{
    CHECK (juce::String (delay1::parameters::globalBypassId) == plugkit::ui::globalBypassId);
}
