# Glossary

delay1's own terms. The terms it shares with every plugin on plugkit (Engine, Plugin Shell, Global Bypass, Output Gain, Preset, A/B Compare, and the Delay Line, Feedback, Loop Stage, Freeze, Note Value, Ducker, Wet Gate, Key Source and the rest) are defined in plugkit's GLOSSARY.md, at the `PLUGKIT_TAG` in `plugkit.conf` (`.deps/plugkit-src/GLOSSARY.md` once built). Define a term here only where delay1 narrows or adds to one.

- **Output Gain**: plugkit's Output Gain, eq1's: from -inf to +36 dB, in the footer's Output readout and its popover.
- **Output section**: plugkit's and eq1's, last of all: Output Gain, Output Pan in its Pan Mode (L/R or M/S), Phase Invert and Auto Gain, set in the output popover the footer's Output readout opens.
- **Auto Gain**: plugkit's measured Auto Gain: the output brought back to the input's loudness, so the echoes are heard without a level change. It measures only while Global Bypass is off. Off by default.
- **Global Bypass**: plugkit's Global Bypass, under which the repeats ring out (plugkit's ADR 0005). The input into the loop fades out, the Dry signal plays whole with Output Gain gliding back to 0 dB, and what is already in the line plays on over it at the Mix it had, still fed back at Feedback. A Freeze that holds stays held. The host's bypass plays the same way. The power button at the footer's far left (plugkit's FooterBypass), Cmd-B and the host's bypass switch it.
- **Factory Preset**: a Preset bundled with the plugin, from `presets/factory/`: Default, and twelve more in six Preset Groups by job (Vocals, Guitar, Keys & Synths, Drums, Creative, Mix Tools), each with a "Try:" line as its Preset Hint. None holds Freeze, which is never saved.

## The sound (`engine/`)

The signal flow, in order: the input goes into the loop on Left and Right as it is (Single and Dual), or summed to mono into Left (Ping-Pong), with Freeze's input share faded in. Each channel is read before it is written, at its delay time moved by Wow, and what it reads is an echo. The echo goes through the Loop Stage (through the Diffuser first, at Diffuse above 0) and back into the line at Feedback. The echoes, as read, are the wet signal: it takes Width, then the Wet Gate and the Ducker, keyed by Key Source, before Mix sums it with the Dry signal and the Output section sets the level, pan and phase. The Engine adds no latency.

- **Style**: the character of the echoes: Clean, Tape (the default), Analog or Lo-Fi. A Style is a set of settings for plugkit's pieces, not an engine of its own. Picking one writes its Low Cut and Tone into those controls, as one undo step with the pick. Behind the panel it sets how much the Loop Stage saturates on top of Drive (Clean not at all at Drive 0), Wow's LFO shape, rate and stereo spread, and whether a time change glides (Tape and Analog) or jumps (Clean and Lo-Fi).
- **Delay Mode**: how the two channels' echoes run, shown in the footer as the Stereo selector. **Single** gives both channels Left's time, Spread apart, each fed back into itself (the default). **Dual** gives Left and Right each a time of their own. **Ping-Pong** sums the input to mono into Start's side (Left by default) and feeds each echo back into the other side, Cross of it, so the echoes bounce (plugkit's Ping-pong Feedback Routing).
- **Time**: each channel's delay time, from 1 ms to 4 s, while Sync is off. Right's Time plays only in Dual. A time longer than 8 s, such as a long Note Value at a slow tempo, is held at 8 s.
- **Sync**: Time as a Note Value at the host's tempo (plugkit's Synced delay time), on by default. delay1's Note Values run from 1/64 to 2 bars, each straight, dotted or triplet, and default to 1/8 dotted.
- **Time Channel**: the Left and Right switch under the Time knob in Dual, which picks which channel's time the knob sets. It is editor state, not saved, and starts on Left.
- **Tap**: the small button left of Time's name that sets the time from the beat you tap. The time between taps, averaged over the last four, sets both channels' Time, or with Sync on the Note Value nearest it at the host's tempo. A pause of more than 2 s starts a new count. Each set is one undo step.
- **Feedback**: plugkit's Feedback, from 0% to 200%. Above 100% the echoes grow until the Loop Stage's soft limit holds them.
- **Mix**: plugkit's Dry and Wet balance, 0% to 100%: the Dry signal at 1 less Mix and the Wet at Mix.
- **Tone**: the Loop Stage's high cut, from 1 kHz to 20 kHz. At 20 kHz it reads Off.
- **Low Cut**: the Loop Stage's low cut, from 20 Hz to 2 kHz. At 20 Hz it reads Off.
- **Drive**: the Loop Stage's saturation, from 0 dB to 24 dB, plus the Style's own.
- **Wow**: how far the Style's LFO moves each channel's read, 0% to 100%, up to 2 ms either way. It bends the echoes' pitch, as a tape machine's wow does.
- **Pitch**: the repeats shifted by up to 12 semitones either way (plugkit's PitchShifter), in the advanced row. **In Loop** (on by default, the icon above Pitch) shifts each pass again, so the repeats climb or fall (a shimmer); off, every echo heard is shifted once and what goes back stays as it was. The shifter's heads lag by half a window (30 ms), which it reads early to make up for, so the repeats keep their time; at 0 semitones it is skipped.
- **Diffuse**: how far each pass through the loop smears its echo, 0% (crisp, the Diffuser skipped) to 100% (a wash). plugkit's Diffuser, four allpass stages a channel, sits before the Loop Stage on what goes back, never on the echo as it is heard, so the first repeat stays crisp and each later one washes more. Its stages delay by about 30 ms, which the loop reads early to make up for, so the repeats keep their time.
- **Feel**: moves every echo early or late, from -20 ms to +20 ms.
- **Spread**: in Single, adds up to 25 ms to Left's time and takes it from Right's. It does nothing in Dual and Ping-Pong, where its knob reads Single only.
- **Cross**: in Ping-Pong, how much of each echo bounces to the other side, 0% to 100% (the default, a full bounce); the rest stays on its own side. On Feedback's ring. Single and Dual never cross.
- **Start Side**: in Ping-Pong, the side the first echo plays on, Left (the default) or Right. The Start switch in the advanced row's Motion group.
- **Width**: the wet signal's stereo width, 0% (mono) to 100% (as it is), on its Mid and Side.
- **Time Change**: what a new time does: **By Style** (the default, the Style's way), **Glide**, which slides there and bends the pitch, or **Jump**, which crossfades with no bend. They are plugkit's Delay time change in its Glide and Crossfade modes.
- **Freeze**: plugkit's Freeze on the loop: the input fades out of it and the echo goes back round as it is, at 100%, so it neither fades nor changes, while the Dry signal plays on. It is no host parameter and is never saved: loading a Preset or restoring a session turns it off.
- **Duck**: plugkit's Duck Depth as a share, 0% to 100% of 24 dB, on the wet signal, keyed by Key Source.
- **Gate**: plugkit's Wet Gate on the wet signal, keyed by Key Source, with its on switch, Gate Threshold (-60 dB to 0 dB) and Gate Release (10 ms to 1 s).
- **Key Source**: plugkit's Key Source for Duck and the Gate, shown in the footer as the Key selector: Input (the default) or Sidechain.

## The editor (`plugin/`)

The window, top to bottom: plugkit's header with the preset bar; the visualizer, with the Key Meter and the Output Meter at its right, open on the window's ground with its edges fading into it and no outline (plugkit's open Time-effect View); the control slab, eq1's floating bell shape centred on the bottom, as wide as its rows and never the window's width, the visualizer running on behind its bell; and the footer (Global Bypass, the Style, Stereo and Key selectors, Advanced, the Output readout and UI Scale).

- **Main row**: the controls up front, in groups centred on the slab: Time (with Tap and Sync on its caption line, and the Time Channel switch between them in Dual), Feedback and Mix as large knobs; Color, with Tone, Drive, Wow and Diffuse; and Duck & Gate, with Duck and the Gate's knob (Gate Threshold) with its on switch. Every knob has its name under it, as eq1's; its value shows in its readout while the pointer is over it or it is dragged, and what it does is in the Help strip.
- **Advanced**: plugkit's FooterAdvanced, the first piece on the footer's right, which opens and closes the advanced row over the main row: Tone (Low Cut), Motion (Feel, Spread, Width and Time Change), Gate (Gate Release, labelled Release) and a note on what Duck and the Gate listen to. Whether it is open is saved with the session, in no Preset or A/B side and no undo step.
- **View**: what the visualizer draws, picked on plugkit's View Switch in its top-left corner: **Trail** or **Field**. It is saved with the session, in no Preset or A/B side and no undo step.
- **Trail**: the echoes as bars on the host's beat grid, over plugkit's Input History of the input travelling along it. Each bar is as tall as its echo's level. In Ping-Pong the left echoes stand above the centre line and the right ones below it. Later echoes darken as Tone works on them. Dragging the first echo sideways sets Time, and dragging the tail's Handle up or down sets Feedback.
- **Field**: plugkit's Field, with the echoes receding into it as they come later and placed left and right by Delay Mode and Width. Dragging the first echo nearer or farther sets Time, dragging the farthest echo sets Feedback, and the arrows at the floor's edges set Width.
- **Freeze button**: a compact pill with the freeze icon on the visualizer's top bar, after the View Switch, lit ice blue while Freeze holds.
- **Help strip**: plugkit's thin strip under the footer that says what the control under the pointer does. It starts open and remembers being closed.
