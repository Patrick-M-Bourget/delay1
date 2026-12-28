# delay1

An audio effect plugin (VST3, AU, AAX, CLAP and Standalone) built on [plugkit](https://github.com/Patrick-M-Bourget/plugkit), pinned at `PLUGKIT_TAG` in `plugkit.conf`. It started from plugkit's new-plugin template at v0.15.0.

## Layout

- [Echo and feedback measurements](tools/delay-lab/README.md) include the Timeless 3 reference and instructions for rerunning the tests.

- `engine/`: the DSP Engine, plain C++ with no JUCE (the `engine_has_no_juce` test checks it). It plays a stereo echo (Style, Delay Mode, Time, Feedback, Freeze and the rest, in GLOSSARY.md) on plugkit's Delay Line, Loop Stage, Freeze, Ducker and Wet Gate, with no latency. Its tail includes the wait for the first echo plus the time the repeats take to fall 60 dB, at most 30 s, and 30 s with Feedback at 100% or more or with Freeze on; the Plugin Shell tells the host both for its settings. `Tap.*` holds the Tap button's tempo.
- `plugin/`: the Plugin Shell. The host parameters (`Parameters.*`), the processor with its Session (Presets, A/B Compare, undo and redo), and the editor on plugkit's Editor Shell: its body (`Body.*`) with the visualizer (`Visualizer.*`, on plugkit's Time-effect View), the Output Meter and the curved strip shared with the Gallery through plugkit's `DelayControls.h` (`Controls.*` holds their readouts, written by plugkit's ValueText, and colours), Global Bypass at the right of the header, and a footer holding In, Key, Start in Ping-Pong, Mode, Time Change, the Output readout (which opens plugkit's output popover: Output Gain, Pan, Phase Invert, Auto Gain and Mix) and the UI Scale menu, with plugkit's Help strip under it. Choose Style with the dots on Time. Hold the headphones to audition the Duck and Gate key. Open Gate above Width for manual or automatic timing and turn the ring on Release to set Hold in milliseconds or beats.
- `presets/factory/`: the Factory Presets, bundled into the plugin, each but Default in a file named `Group – Name`. Their groups, order and Try lines are in `plugin/PluginProcessor.cpp`.
- `tests/`: the Engine tests, the Plugin Shell tests on plugkit's editor harness, and the host check that plugkit's `validate` stage runs on the built VST3 and AU.

## What plugkit offers

Before writing a DSP stage, a control, a meter or a test helper, look for it in plugkit. Its `README.md` lists every header under "Every header": the filters, glides, crossfade, delay line, Dry/Wet, oversampling and saturation, the dynamics kit (Transfer Curve, detector, Auto Release, Detection EQ, sidechain delay, Lookahead and the Gate), the taps and meters, the session state, the Analyzer, Staple's controls, the test helpers (signals, measurements, spectra, render checks, allocation counts) and the editor harness. Its `GLOSSARY.md` defines the terms they share. Both are in `.deps/plugkit-src/` once the first build has run, at the `PLUGKIT_TAG` this plugin pins.

## Building and checking

On macOS or Windows (Git Bash), from this folder, with a plugkit checkout at `$PLUGKIT`:

```
"$PLUGKIT/scripts/check.sh" build
"$PLUGKIT/scripts/check.sh" test
"$PLUGKIT/scripts/check.sh" validate
"$PLUGKIT/scripts/check.sh" docs
```

The first build fetches JUCE and plugkit into `.deps/`. From then on the git hooks, which `core.hooksPath` points at `.deps/plugkit-src/.githooks`, build and test before each commit. CI (`.github/workflows/ci.yml`) runs the same stages on every push and pull request.

## Before the first release

- Check the plugin and manufacturer codes, the bundle ID and the Preset extension: hosts and saved sessions keep them, so they are permanent once released.
