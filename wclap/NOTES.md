# JC303

WCLAP port of [JC303](https://github.com/midilab/jc303) 0.14.1, midilab's TB-303 bass line synthesizer with a step sequencer (GPL-3.0; the
filters, the LFO and the output network by David Löwenfels are AGPL-3.0-or-later). It is not an official build.

Build: `scripts/build-port.sh ../jc303` in `circuit-forge`, with the submodules `modules/chowdsp_utils`, `modules/RTNeural` with its
`modules/xsimd`, `modules/ea_variant` and `modules/math_approx`. The original fetches them while configuring.

## The editor

The original's own, theme midilabv2. It works on a stand-in processor. The pattern, record and transport state, commands (generate, clear,
undo), tuning and the assignment of the two mod knobs go through frames of their own (`sync.h`). Presets and banks of the user are kept by
the module and shared between its instances.

## What was changed

- Overdrive models are built on the main thread and swapped in. The original parsed them while playing.
- An overdrive model without a drive input was 3 dB quieter after a session was opened, until "Drive" moved.
- The audio thread doesn't wait for the pattern: while the main thread holds it, commands and recorded notes wait for the next block.
- Nothing is allocated while playing: the list of notes has a fixed size, and the wave table isn't rebuilt without need.
- Notes hung when the host or the sequencer stopped in the middle of one, here and on the MIDI output.
- "Generate" and "Clear" act when they are switched on, not when they go off or a state is loaded: that overwrote the saved pattern. Several
  commands in one block are all done.
- The sequencer keeps to the beat at song positions below 0 (count-in).
- "All sound off" (CC 120) ends the notes.
- A reset by the host ends the notes and clears everything that still sounds: envelopes, filters, LFO and overdrive. After it the plugin
  sounds as a new one with the same settings, only that smoothed values already stand at them. The same happens when an output isn't
  finite.
- Generate, clear and undo also work while the host's audio is off.
- The silver knob, the switch, the sequencer buttons and the step selector are new pictures, computed by `artwork.py`. The original's don't
  say where they come from.
- The font Omegle ("personal use only") of another theme was removed.

## What differs from the original

- Only the 37 built-in overdrive models: none from a folder of the user's.
- No preset discovery or preset load for CLAP hosts, the presets are in the editor's menu.
- A factory preset that was deleted is back when the editor is opened again. Banks can't be imported from a folder.
- Undo and redo: in the menu's sequencer page. Ctrl/Cmd+Z belongs to the host.
- The LFO's random waveforms use the C library's random numbers, which aren't the same here.

As in the original: with internal sync and start by a note, the sequencer runs until it is stopped with "Play/Stop".

The overdrive models are named after amplifiers and pedals of other makers. The names only describe the sound.
