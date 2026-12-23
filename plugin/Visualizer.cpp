#include "Visualizer.h"
#include "Parameters.h"

namespace delay1
{
namespace
{
using Display = plugkit::ui::DelayVisualizer;
Display::Bindings bindDelay (PluginProcessor& processor)
{
    namespace ids = parameters;
    auto& state = processor.parameterState();
    std::array<plugkit::ui::TapLane::TapParameters, plugkit::maxTaps> taps {};
    for (int i = 0; i < plugkit::maxTaps; ++i)
        taps[static_cast<std::size_t> (i)] = { state.getParameter (ids::tapTimeId (i)),
                                              state.getParameter (ids::tapLevelId (i)),
                                              state.getParameter (ids::tapPanId (i)) };
    const auto snapshot = std::make_shared<Settings>();
    auto read = [&processor, snapshot] {
        *snapshot = processor.heldSettings();
        const auto& s = *snapshot;
        return Display::Settings {
            .style = static_cast<Display::Style> (s.style), .delayMode = static_cast<Display::DelayMode> (s.delayMode),
            .sync = s.sync, .startRight = s.startSide == StartSide::right, .freeze = s.freeze, .gateOn = s.gateOn,
            .missingKey = s.keySource == KeySource::sidechain && ! processor.sidechainConnected(), .taps = s.taps,
            .tempo = processor.tempo(), .cross = s.cross, .feedback = s.feedback, .width = s.width, .wow = s.wow,
            .wowRateHz = voicing (s.style).wowRateHz, .duck = s.duck, .feelMs = s.feelMs, .spreadMs = s.spreadMs,
            .timeLeftMs = s.timeLeftMs, .timeRightMs = s.timeRightMs, .lowCutHz = s.lowCutHz, .toneHz = s.toneHz,
            .gateThresholdDb = s.gateThresholdDb, .gateAuto = s.gateAuto, .noteLeft = s.noteLeft, .noteRight = s.noteRight,
            .mono = processor.getMainBusNumOutputChannels() == 1 };
    };
    const auto gain = [&processor, snapshot] (double hz) {
        const auto rate = processor.getSampleRate();
        return Engine::loopFilterGain (*snapshot, hz, rate > 0 ? rate : 48000.0);
    };
    return { *state.getParameter (ids::noteLeftId), *state.getParameter (ids::timeLeftId),
             *state.getParameter (ids::feedbackId), *state.getParameter (ids::widthId),
             *state.getParameter (ids::lowCutId), *state.getParameter (ids::toneId),
             *state.getParameter (ids::tapCountId), taps, read, gain, state, processor.session().editHistory(),
             *state.getParameter (ids::resonanceId), state.getRawParameterValue (ids::globalBypassId),
             &processor.analysis (false), &processor.analysis (true), state.getParameter (ids::noteRightId), state.getParameter (ids::timeRightId) };
}
} // namespace

Visualizer::Visualizer (PluginProcessor& p) : DelayVisualizer (bindDelay (p)) {}
} // namespace delay1
