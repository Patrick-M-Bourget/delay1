#include "PluginProcessor.h"

#include "FactoryPresets.h"
#include "PluginEditor.h"

#include "plugkit/NoSubnormals.h"
#include "plugkit/Units.h"
#include "plugkit/ui/HostTransport.h"
#include "plugkit/ui/SetTogether.h"

#include <cmath>
#include <functional>
#include <map>
#include <utility>
#include <vector>

namespace delay1
{

namespace
{

const juce::Identifier versionProperty { "version" };
// The editor's own view, saved with the session beside the parameters: which view the visualizer shows, and whether
// the advanced row is open.
const juce::Identifier viewProperty { "view" }, advancedProperty { "advanced" };
const juce::String trailView { "trail" }, fieldView { "field" }, toneView { "tone" }, advancedOpen { "open" }, advancedClosed { "closed" };

double peakDb (float peak) { return peak > 0.0f ? std::max (plugkit::levelFloorDb, plugkit::gainToDecibels (static_cast<double> (peak))) : plugkit::levelFloorDb; }

// Takes Freeze's old host parameter out of a state and every child of it.
void removeFormerFreeze (juce::ValueTree& state)
{
    for (int i = state.getNumChildren(); --i >= 0;)
    {
        auto child = state.getChild (i);
        if (child.hasType ("PARAM") && child.getProperty ("id").toString() == delay1::parameters::formerFreezeId)
            state.removeChild (i, nullptr);
        else
            removeFormerFreeze (child);
    }
}

// Brings a saved state, or a Preset, from an older version up to stateVersion, one version at a time.
void migrate (juce::ValueTree& state)
{
    const int version = state.getProperty (versionProperty, 0);
    if (version < 1)
        state.setProperty (versionProperty, 1, nullptr);
    // 1 to 2: A/B Compare. The settings are side A's, B is a copy of them, and neither has a Loaded Preset.
    if (version < 2)
    {
        state.appendChild (plugkit::ui::ABCompare::initialState(), nullptr);
        state.setProperty (versionProperty, 2, nullptr);
    }
    // Freeze was a host parameter until it became the button's alone: a Preset file or a session saved then still
    // holds it, A/B Compare's other side too, which nothing reads now, so it goes.
    removeFormerFreeze (state);
}

// The Factory Presets the plugin bundles (presets/factory). Default is one file named Default; each other is named
// "Group – Name" and lists as Name in its group (Factory/Group in the Preset browser), the groups and their Presets in
// the spec's order by job, each with its one-line Try note, shown under the browser's list while it is highlighted.
struct FactoryPresetInfo
{
    const char* group;
    const char* name;
    const char* hint;
};
const std::vector<FactoryPresetInfo>& factoryPresetInfo()
{
    static const std::vector<FactoryPresetInfo> info {
        { "Vocals", "Slapback", "Try: Time, then Mix." },
        { "Vocals", "Vocal Throw", "Try: Duck, then Mix." },
        { "Vocals", "Gated Echo", "Try: drag the Gate line on the Key meter." },
        { "Guitar", "Dotted Eighth", "Try: Tap, then Feedback." },
        { "Guitar", "Tape Echo", "Try: Drive and Wow." },
        { "Keys & Synths", "Ping-Pong Synth", "Try: Width, by the edge arrows in Field view." },
        { "Keys & Synths", "Ambient Wash", "Try: Diffuse, then Feedback." },
        { "Keys & Synths", "Freeze Pad", "Try: play a chord, then press Freeze." },
        { "Drums", "Gated Drums", "Try: send a kick to the sidechain, then drag the Gate line." },
        { "Drums", "Tap Rhythm", "Try: drag the taps on Trail, or right-click them for a pattern." },
        { "Creative", "Lo-Fi Haze", "Try: Wow, then Freeze." },
        { "Creative", "Runaway", "Try: ride Feedback and turn Time for pitch swoops." },
        { "Creative", "Shimmer", "Try: Pitch under Advanced, up an octave or a fifth." },
        { "Creative", "Scattered Taps", "Try: right-click the taps on Trail and pick Random." },
        { "Mix Tools", "Wide Double", "Try: Spread, under Advanced." },
    };
    return info;
}

std::vector<plugkit::ui::PresetLibrary::FactoryPresetData> factoryPresets (const juce::String& fileExtension)
{
    const auto dash = juce::String::fromUTF8 (" \xe2\x80\x93 ");
    std::map<juce::String, plugkit::ui::PresetLibrary::FactoryPresetData> files; // by file name, without the extension
    for (int i = 0; i < FactoryPresets::namedResourceListSize; ++i)
    {
        int size = 0;
        const auto* data = FactoryPresets::getNamedResource (FactoryPresets::namedResourceList[i], size);
        const auto fileName = juce::String::fromUTF8 (FactoryPresets::originalFilenames[i]).upToLastOccurrenceOf (fileExtension, false, false);
        files[fileName] = { fileName, data, size };
    }
    std::vector<plugkit::ui::PresetLibrary::FactoryPresetData> presets;
    for (const auto& [group, name, hint] : factoryPresetInfo())
        if (const auto file = files.extract (juce::String (group) + dash + name))
            presets.push_back ({ name, file.mapped().data, file.mapped().size, group, hint });
    // Default, and any file the table doesn't name, in Factory itself.
    for (const auto& [fileName, data] : files)
        presets.push_back (data);
    return presets;
}

// freezeOff turns Freeze off: Freeze never comes back on, so a Preset always plays when it loads, and a restored
// session, whose echoes are gone, doesn't hold silence. Both run the migration, so it turns Freeze off after it.
plugkit::ui::Session::Config sessionConfig (juce::File userSettingsFile, juce::File presetFolder, std::function<void()> freezeOff)
{
    plugkit::ui::Session::Config config;
    config.productName = "delay1";
    // The root type is the saved state's, delay1. The extension and the type are permanent once released: a Preset
    // file keeps both.
    config.presetFileExtension = ".delay1preset";
    config.factoryPresets = factoryPresets (config.presetFileExtension);
    // Mix is the session's Mix, so the Preset Bar offers Lock Mix: browsing Presets on an aux keeps the blend.
    config.mixParameterId = parameters::mixId;
    config.stateVersion = PluginProcessor::stateVersion;
    config.migrate = [freezeOff = std::move (freezeOff)] (juce::ValueTree& state) {
        migrate (state);
        freezeOff();
    };
    config.window = PluginProcessor::window;
    config.userSettingsFile = std::move (userSettingsFile);
    config.presetFolder = std::move (presetFolder);
    return config;
}

} // namespace

PluginProcessor::PluginProcessor() : PluginProcessor (plugkit::ui::UserSettings::defaultFile ("delay1"), {}) {}

PluginProcessor::PluginProcessor (juce::File userSettingsFile, juce::File presetFolder)
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "delay1", parameters::createLayout()),
      sessionState (*this, parameters, sessionConfig (std::move (userSettingsFile), std::move (presetFolder), [this] { setFreeze (false); }))
{
}

void PluginProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
    engine.prepare (sampleRate, maximumExpectedSamplesPerBlock, getMainBusNumOutputChannels());
    for (auto& tap : outputLevels)
        tap.prepare (sampleRate);
    sidechainHeard.store (false);
    publishedSincePrepare = false;
    latency.reportNow (Engine::latencySamplesFor (reader.read(), sampleRate));
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Mono and stereo tracks, the same in and out, with a stereo, mono or no Sidechain.
    const auto& main = layouts.getMainOutputChannelSet();
    const auto sidechain = layouts.getChannelSet (true, 1);
    return layouts.getMainInputChannelSet() == main
           && (main == juce::AudioChannelSet::mono() || main == juce::AudioChannelSet::stereo())
           && (sidechain.isDisabled() || sidechain == juce::AudioChannelSet::mono() || sidechain == juce::AudioChannelSet::stereo());
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    play (buffer, false);
}

void PluginProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    play (buffer, true);
}

void PluginProcessor::play (juce::AudioBuffer<float>& buffer, bool hostBypassed)
{
    const plugkit::NoSubnormals noSubnormals;
    // Host Automation arrives on the audio thread, so the Settings are read here, once per block, and handed over
    // only when they differ from the last. The host's bypass rides along, as Global Bypass.
    auto settings = reader.read();
    settings.globalBypass = settings.globalBypass || hostBypassed;
    if (! publishedSincePrepare || settings != publishedSettings)
    {
        publishedSettings = settings;
        publishedSincePrepare = true;
        engine.setSettings (settings);
        // A setting that changes the latency reaches the host from the message thread, a timer tick later.
        latency.post (Engine::latencySamplesFor (settings, getSampleRate()));
    }

    const auto transport = plugkit::ui::hostTransport (getPlayHead());
    engine.setTransport (transport);
    lastTempo.store (transport.tempo());

    auto main = getBusBuffer (buffer, false, 0);
    const auto sidechainBuffer = getBusBuffer (buffer, true, 1);
    const ConstAudioBlock sidechain { sidechainBuffer.getArrayOfReadPointers(), sidechainBuffer.getNumChannels(), sidechainBuffer.getNumSamples() };

    // The level feed: the input's peak before the Engine plays it, and the key's (getMagnitude allocates nothing).
    const int samples = main.getNumSamples();
    const auto magnitude = [samples] (const juce::AudioBuffer<float>& audio) {
        float peak = 0.0f;
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
            peak = std::max (peak, audio.getMagnitude (ch, 0, samples));
        return std::isfinite (peak) ? peak : 0.0f;
    };
    const float inputLevel = magnitude (main);
    const float sidechainLevel = sidechain.numChannels > 0 ? magnitude (sidechainBuffer) : 0.0f;
    if (sidechainLevel > 0.0f && ! sidechainHeard.load (std::memory_order_relaxed))
        sidechainHeard.store (true, std::memory_order_relaxed);
    // Keyed by the Sidechain, the key is the Sidechain's, silent while none is connected.
    raise (inputPeak, inputLevel);
    raise (keyPeak, settings.keySource == KeySource::sidechain ? sidechainLevel : inputLevel);

    engine.process ({ main.getArrayOfWritePointers(), main.getNumChannels(), samples },
                    sidechain.numChannels > 0 ? &sidechain : nullptr);
    for (int ch = 0; ch < std::min (main.getNumChannels(), static_cast<int> (outputLevels.size())); ++ch)
        outputLevels[static_cast<std::size_t> (ch)].process (main.getReadPointer (ch), samples);
}

void PluginProcessor::raise (std::atomic<float>& peak, float value)
{
    float held = peak.load (std::memory_order_relaxed);
    while (value > held && ! peak.compare_exchange_weak (held, value, std::memory_order_relaxed))
    {
    }
}

PluginProcessor::Levels PluginProcessor::readLevels()
{
    return { .inputDb = peakDb (inputPeak.exchange (0.0f, std::memory_order_relaxed)),
             .echoDb = peakDb (engine.readEchoPeak()),
             .keyDb = peakDb (keyPeak.exchange (0.0f, std::memory_order_relaxed)) };
}

bool PluginProcessor::sidechainConnected() const
{
    return getChannelCountOfBus (true, 1) > 0 && sidechainHeard.load (std::memory_order_relaxed);
}

plugkit::OutputLevel PluginProcessor::readOutputLevel (int channel)
{
    if (channel < 0 || channel >= static_cast<int> (outputLevels.size()))
        return {};
    return clipLights.note (channel, outputLevels[static_cast<std::size_t> (channel)].read());
}

void PluginProcessor::tap (double nowSeconds)
{
    const auto interval = tapTempo.tap (nowSeconds);
    if (! interval)
        return;
    const auto settings = reader.read();
    std::vector<plugkit::ui::NewValue> values;
    const auto write = [this, &values] (const char* id, double plain) {
        auto* parameter = parameters.getParameter (id);
        values.push_back ({ parameter, parameter->convertTo0to1 (static_cast<float> (plain)) });
    };
    if (settings.sync)
    {
        const auto note = static_cast<double> (plugkit::noteValueIndex (nearestNoteValue (*interval, lastTempo.load()), noteValueCount));
        write (parameters::noteLeftId, note);
        write (parameters::noteRightId, note);
    }
    else
    {
        const double ms = std::clamp (*interval * 1000.0, parameterRanges::timeMs.low, parameterRanges::timeMs.high);
        write (parameters::timeLeftId, ms);
        write (parameters::timeRightId, ms);
    }
    sessionState.editHistory().beginTransaction();
    plugkit::ui::setTogether (values);
    sessionState.editHistory().endTransaction();
}

void PluginProcessor::chooseStyle (Style style)
{
    const auto v = voicing (style);
    // Off is the bottom of Low Cut's range and the top of Tone's.
    const std::vector<std::pair<const char*, double>> writes {
        { parameters::styleId, static_cast<double> (style) },
        { parameters::lowCutId, v.lowCutHz > 0.0 ? v.lowCutHz : parameterRanges::lowCutHz.low },
        { parameters::toneId, v.toneHz > 0.0 ? v.toneHz : parameterRanges::toneHz.high },
    };
    std::vector<plugkit::ui::NewValue> values;
    for (const auto& [id, plain] : writes)
    {
        auto* parameter = parameters.getParameter (id);
        values.push_back ({ parameter, parameter->convertTo0to1 (static_cast<float> (plain)) });
    }
    // One transaction around the gestures, so the pick is one undo step however the host orders them.
    sessionState.editHistory().beginTransaction();
    plugkit::ui::setTogether (values);
    sessionState.editHistory().endTransaction();
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor (*this);
}

void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = sessionState.saved();
    state.setProperty (viewProperty, view() == View::field ? fieldView : view() == View::tone ? toneView : trailView, nullptr);
    state.setProperty (advancedProperty, expandedView() ? advancedOpen : advancedClosed, nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;
    // A session saved without the editor's view, or by a host that dropped it, opens on Trail with the advanced row
    // closed.
    sessionState.restore (juce::ValueTree::fromXml (*xml), [this] (juce::ValueTree& state) {
        const auto saved = state.getProperty (viewProperty).toString();
        setView (saved == fieldView ? View::field : saved == toneView ? View::tone : View::trail);
        setExpandedView (state.getProperty (advancedProperty).toString() == advancedOpen);
        state.removeProperty (viewProperty, nullptr);
        state.removeProperty (advancedProperty, nullptr);
    });
    // The Clip Lights belong to the playing, not the session: a restored one starts with them out.
    clearClipLights();
}

} // namespace delay1

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new delay1::PluginProcessor();
}
