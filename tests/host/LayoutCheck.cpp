// Loads a built delay1 the way a host does, through its format wrapper (VST3 or AU), and checks it plays on a mono and
// a stereo track with a stereo, mono or no Sidechain: each layout must load and play its input with Output Gain
// applied, at Mix 0% so the repeats stay out of the measure. The Sidechain only keys Duck and Gate on the repeats, which
// Mix 0% keeps out of the measure, so it is checked here for loading alone (tests/engine/DuckGateTest.cpp keys them). Run by plugkit's check harness
// (validate), which looks for it as delay1_sidechain_routing_check. Adapted from comp1's
// tests/host/SidechainRoutingCheck.cpp (comp1 at 1b33045).
//
//   delay1_sidechain_routing_check <path to delay1.vst3>
//   delay1_sidechain_routing_check AU   (the AU must be installed and registered)

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <iostream>
#include <memory>
#include <numbers>
#include <vector>

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;

std::unique_ptr<juce::AudioPluginInstance> load (juce::AudioPluginFormatManager& formats, const juce::String& what)
{
    for (int f = 0; f < formats.getNumFormats(); ++f)
    {
        auto* format = formats.getFormat (f);
        const bool au = what == "AU";
        if (au != (format->getName() == "AudioUnit") || (! au && format->getName() != "VST3"))
            continue;
        juce::StringArray candidates;
        if (au)
            candidates = format->searchPathsForPlugins ({}, false, false);
        else
            candidates.add (what);
        for (const auto& candidate : candidates)
        {
            juce::OwnedArray<juce::PluginDescription> types;
            format->findAllTypesForFile (types, candidate);
            for (auto* type : types)
                if (type->name == "delay1")
                {
                    juce::String error;
                    if (auto instance = formats.createPluginInstance (*type, sampleRate, blockSize, error))
                        return instance;
                    std::cerr << "Couldn't load " << type->fileOrIdentifier << ": " << error << "\n";
                }
        }
    }
    return nullptr;
}

// Sets a host parameter, found by name, to a plain value through the plugin's own text conversion.
bool set (juce::AudioProcessor& plugin, const juce::String& name, const juce::String& text)
{
    for (auto* parameter : plugin.getParameters())
        if (parameter->getName (100) == name)
        {
            parameter->setValueNotifyingHost (parameter->getValueForText (text));
            return true;
        }
    std::cerr << "No parameter " << name << "\n";
    return false;
}

// Level change in dB, on each channel, of a 100 Hz sine through the plugin (a different phase per channel), once
// Output Gain has settled. The worst channel's: the one furthest from expectedDb.
double gainDb (juce::AudioProcessor& plugin, double expectedDb)
{
    const int channels = plugin.getMainBusNumOutputChannels();
    juce::AudioBuffer<float> buffer (std::max (plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels()), blockSize);
    juce::MidiBuffer midi;
    std::vector<double> input (static_cast<size_t> (channels)), output (static_cast<size_t> (channels));
    for (int block = 0, n = 0; block < 64; ++block)
    {
        buffer.clear();
        for (int i = 0; i < blockSize; ++i, ++n)
            for (int ch = 0; ch < channels; ++ch)
            {
                const auto s = static_cast<float> (0.25 * std::sin (2.0 * std::numbers::pi * 100.0 * n / sampleRate + ch));
                buffer.setSample (ch, i, s);
                if (block >= 32)
                    input[static_cast<size_t> (ch)] += s * s;
            }
        plugin.processBlock (buffer, midi);
        if (block >= 32)
            for (int ch = 0; ch < channels; ++ch)
                for (int i = 0; i < blockSize; ++i)
                    output[static_cast<size_t> (ch)] += buffer.getSample (ch, i) * buffer.getSample (ch, i);
    }
    double worst = expectedDb;
    for (int ch = 0; ch < channels; ++ch)
    {
        const double db = 10.0 * std::log10 (output[static_cast<size_t> (ch)] / input[static_cast<size_t> (ch)]);
        if (std::abs (db - expectedDb) > std::abs (worst - expectedDb))
            worst = db;
    }
    return worst;
}
} // namespace

int main (int argc, char* argv[])
{
    if (argc != 2)
    {
        std::cerr << "usage: delay1_sidechain_routing_check <delay1.vst3 path | AU>\n";
        return 2;
    }
    const juce::ScopedJuceInitialiser_GUI juce;
    juce::AudioPluginFormatManager formats;
    juce::addHeadlessDefaultFormatsToManager (formats);
    auto plugin = load (formats, argv[1]);
    if (plugin == nullptr)
    {
        std::cerr << "delay1 not found: " << argv[1] << "\n";
        return 1;
    }
    std::cout << "Main layouts through " << plugin->getPluginDescription().pluginFormatName << "\n";
    int failures = 0;
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    for (const auto& channels : { mono, stereo })
        for (const auto& sidechain : { mono, stereo, juce::AudioChannelSet::disabled() })
    {
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (channels);
        layout.inputBuses.add (sidechain);
        layout.outputBuses.add (channels);
        const auto description = channels.getDescription() + ", Sidechain " + (sidechain.isDisabled() ? juce::String ("none") : sidechain.getDescription());
        if (! plugin->setBusesLayout (layout))
        {
            // An AU has no disabled bus: its input elements are fixed in number and each always has a stream format of
            // one channel or more, so JUCE's AU wrapper enables every bus and refuses a 0-channel format on the
            // Sidechain's element. A host leaves the element unconnected instead, and the wrapper hands the plugin
            // silence on it. So Sidechain none is not applicable through AU, and counts as neither a pass nor a
            // failure. Any other format must take the layout. (gate1's LayoutCheck.cpp, from comp1's
            // SidechainRoutingCheck.cpp at f5b4b5b.)
            const bool notApplicable = sidechain.isDisabled() && plugin->getPluginDescription().pluginFormatName == "AudioUnit";
            std::cout << (notApplicable ? "  n/a   " : "  FAIL  ") << description
                      << (notApplicable ? ": AU has no disabled bus\n" : ": layout refused\n");
            failures += notApplicable ? 0 : 1;
            continue;
        }
        plugin->prepareToPlay (sampleRate, blockSize);
        if (! set (*plugin, "Mix", "0") || ! set (*plugin, "Output Gain", "-12"))
            return 1;
        const double measured = gainDb (*plugin, -12.0);
        const bool ok = std::abs (measured + 12.0) <= 0.01;
        failures += ok ? 0 : 1;
        std::cout << (ok ? "  ok    " : "  FAIL  ") << description << ": " << juce::String (measured, 3) << " dB (expected -12.0)\n";
        plugin->releaseResources();
    }
    std::cout << (failures == 0 ? "SUCCESS\n" : "FAILED\n");
    return failures == 0 ? 0 : 1;
}
