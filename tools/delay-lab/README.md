# Echo levels and feedback

[Issue #135](https://github.com/Patrick-M-Bourget/delay1/issues/135) covers the calibrated comparison. Use these results to distinguish gain on the way into the delay from gain on each trip through the loop.

## Findings

Measurements at 48 kHz, fully wet, −20 dBFS left impulse. Levels are dB relative to the input. Subtract echo 1 from echo 2 for one trip through the loop.

| 35% feedback | Echo 1 energy | Echo 2 energy | Echo 1 at 1 kHz | Echo 2 at 1 kHz |
|---|---:|---:|---:|---:|
| delay1 Clean, cuts off, 125 ms | 0.00 | −9.12 | 0.00 | −9.12 |
| Timeless, cuts off, 125 ms | −0.64 | −10.07 | 0.00 | −9.12 |
| delay1 Tape, 200 Hz and 5 kHz, 350 ms | 0.00 | −15.30 | 0.00 | −9.45 |
| Timeless, 200 Hz and 5 kHz, 350 ms | −7.84 | −18.00 | −0.02 | −9.19 |

Both neutral loops track 20 log10(0.35) at 1 kHz. Timeless attenuates the top end even with cuts disabled (−2.30 dB at 20 kHz on echo 1). With cuts enabled the spectral difference is already present on its first echo. delay1 plays the first echo before applying the loop filters. Tape names describe different controls. Matching corners leaves slope, phase and colour differences.

At 50% Mix the isolated dry and wet 1 kHz components each measure −6.02 dB in delay1 and about 0 dB in Timeless. Compare fully wet with unity trims. Ping-Pong with a left-only impulse also starts 6 dB lower in delay1, consistent with averaging the inputs. Changing either gain law would change existing sessions. We kept the sound and controls intact.

| Feedback at 125 ms | delay1 T60, seconds | Timeless T60, seconds |
|---|---:|---:|
| 50% | 1.246 | 1.246 |
| 75% | 3.001 | 2.999 |
| 90% | 8.192 | 8.176 |

These are slope estimates from echo 1. At 90% the first observed −60 dB crossings were 66 and 63 passes respectively. Low-level reference noise can move a single crossing. Both rates passed the slope checks.

On six 200 ms excerpts with the same cuts, delay1's first echo energy was within 0.01 dB of input. Timeless measured −8.07 dB on drums, −1.55 on vocal, −1.16 on guitar, −10.56 on bass, −0.26 on synth and −10.68 on the mix. The bass-heavy examples show why a global gain adjustment would be misleading. These are short isolated echoes, with no listening or full-song quality score.

## Host tail correction

The host needs the wait for echo 1 **plus** the decay time. At 500 ms and 50%, the previous 4.983 s estimate ended before echo 10 at 5 s. Its measured peak relative to input was −54.24 dB. The corrected estimate is 5.483 s. For positive effective loop gain g below unity use D × (1 + 3 / log10(1/g)), where D includes the existing delay and diffusion allowances. Zero feedback still gives one delay. The existing 30 s cap applies even if a long or self-sustaining tail remains audible.

[The engine regression](../../tests/engine/TailAndLatencyTest.cpp) plays six seconds and scans samples after the reported end. It failed before the change at 0.01%, 35% and 50% and passed afterwards. [Plugin tests](../../tests/plugin/TailAndLatencyTest.cpp) check forwarding to the host. The VST3 renders have fixed lengths independent of host tail reporting. Their identical CSVs verify unchanged measured output, while the native test verifies the fix.

## Reproduce

From the repository root with the normal CMake dependencies and credentials for the pinned kit, use a single-configuration Release build on macOS.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDELAY1_LTO=OFF
cmake --build build --target delay1_VST3 delay1_engine_tests delay1_plugin_tests
build/tests/delay1_engine_tests
build/tests/delay1_plugin_tests
cd tools/delay-lab
python3 check.py --unchanged before.csv
```

The last command uses only Python 3.12 and the tracked CSVs. To recapture, use a licensed local Timeless 3 with its original startup preset. No DAW routing, device, network or real-time playback is involved. **Keep the stress tests offline.** Above unity, levels can exceed full scale substantially. Twelve echoes at 110% and 200% check finite output over that interval only.

```sh
python3.12 -m venv /tmp/delay-lab
source /tmp/delay-lab/bin/activate
python -m pip install numpy==2.6.0 scipy==1.18.1 soundfile==0.14.0 pedalboard==0.9.26
python lab.py ../../build/plugin/delay1_artefacts/Release/VST3/delay1.vst3 /tmp/delay.csv
python lab.py "/Library/Audio/Plug-Ins/VST3/FabFilter Timeless 3.vst3" /tmp/reference.csv --timeless
python check.py /tmp/delay.csv /tmp/reference.csv
```

Append `--media "/Applications/Ableton Live 12 Suite.app/Contents/App-Resources"` to both capture commands to include the six local examples. The script lists exact paths, averages channels, searches the first three seconds (from 20 s for the mix) for 10% of peak, backs up 10 ms where possible, resamples a 200 ms slice, fades 5 ms at each end and sets peak to −12 dBFS. No source audio is stored. For a same-machine repeat of the full comparison add `--unchanged before.csv` to the checker. Use that strict comparison only when expecting identical rounded delay1 results.

## Measurement contract

- One VST3 per process, stereo float, 48 and 96 kHz, zero reported latency. Allow a second of silence for parameter and rate changes, reset processing and lead each event with another 500 ms. This avoids measuring a moving delay immediately after setup. Default block size 512, timing checks also at 64 and 1024.
- Use free time, equal channels, single delay, unity trims and no modulation or extra taps. Timeless uses Tape read mode, 100% offset, centred pans, disabled effects and bypassed modulation slots. delay1 starts from Default with sync off. Check raw writes and displayed times, feedback and mix. The stock-cuts control keeps 80 Hz and 6 kHz on delay1 versus 200 Hz and 5 kHz on Timeless at −6 dBFS. It still uses calibrated timing. The style sweep uses shared corner frequencies and input peaks from −60 to 0 dBFS. Timeless uses 12 and 24 dB/oct filters.
- Echo 0 is the direct window. Measure ±50 ms around each expected impulse, extending the end by clip length for media. L/R are 20 log10 of window norm over one input channel norm. Peak is relative to input peak across channels. Offset is the largest sample's displacement in samples, blank below −120 dB. Use it for neutral timing only. The hz columns are left impulse FFT magnitudes normalized by input amplitude on 10 Hz bins. Floor is −200 dB. Media omit FFT columns.
- Check neutral first gain and per-pass 1 kHz loss to 0.1 dB through the first 30 dB of predicted decay, through unity feedback. Zero feedback requires subsequent 1 kHz windows below −60 dB. Fit T60 as 60 times the interval divided by median loss through 40 dB, within 2% of theory at 50/75/90%. Check Mix endpoints and intermediate gains, stereo channel activity, integer peak timing and finite renders. Coloured spectra and programme differences are descriptive. The native suite also covers sync, automation, freeze, routing and bypass.
- Captured on Apple silicon from 22a6262 and its tail patch with Plugkit 0e9f4d7. Each capture prints the Mach-O SHA-256. [Before](before.csv) and [after](after.csv) have 990 rows each. [Timeless 3.10](timeless.csv) has 840 since it omits three delay1 styles. Reference noise varies across runs.

| Binary | SHA-256 |
|---|---|
| Before | b3e73c431f67d2892a098e73e051f2a320c66ae95616b91f096d51140e5690c6 |
| After | beb7915dc84e13eb689f5119f98cc01fb77b9baa7b5ac73c2db625c366dd044e |
| Timeless | c70d3dd974d45b17013c0460517346cc483f4b7016411aec34ee18224bab046d |
