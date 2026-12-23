# Quids Axonanon

An original AU MIDI effect for Logic Pro: four stages that hand a melody on from voice to voice, and a loop that feeds the last stage
back into the first until the melody writes itself. Inspired by the Nonlinearcircuits Squid Axon. It is not a copy, contains no
Nonlinearcircuits artwork, and is not affiliated with Nonlinearcircuits. The module has no firmware; its published build guide was used
to understand how it behaves.

In Logic: a MIDI FX slot of a Software Instrument track, **Audio Units > particledots > Quids Axonanon**.

Status: **version 0.1.0 (milestone 1 of 1), finished. Tested in Logic Pro on 2026-12-23, on both Macs: everything works as described.**

## What it does

Put it above an instrument and press Play. Four stages each hold a voltage. A clock works round them one at a time: stage 1 takes a new
value from the source, then stages 2, 3 and 4 copy it, one step apart. So a new value enters on every fourth step, and four voices play
the same line, one step behind each other: a staggered canon. Stage 4 goes back into stage 1 in two ways. **Linear** adds a part of it.
**Nonlinear** does nothing to small voltages and pushes large ones back the other way. Between the two the line begins to vary, to
loop, and at last never repeats. It runs only while Logic plays.

## The controls

| Control | What it does |
|---|---|
| Source | *LFO*; *Keys* (the notes you play); *LFO + keys*, added; *Random*, a fixed row of voltages, one for every new value. |
| Shape, Rate | The LFO: Sine, Triangle, Saw up, Saw down, Square; one cycle is a 1/4 note to 32 bars, locked to the bar. |
| Level | The size of the LFO or Random: 100% is 5 V up and down. Keys always come in at full. |
| Offset | Added to the source, -5 V to +5 V. |
| Step | How long a step is: 4 bars to 1/32, triplets included. |
| Restart | Every 1 to 32 bars the stages are emptied and everything begins again. Off: only at bar 1. |
| Order | *Module*: one stage moves at each step. *Classic*: every stage moves on at every step, so a new value enters every step. With a source that stands still the two are the same. |
| Linear | How much of stage 4 comes back, 0 to 100%. The middle of the knob is 65%, to give the lively end more room. |
| Nonlinear | How early the push begins: at 0% never, at 100% above 1.7 V. |
| Scale, Key | One of the 28 scales of the other particledots plugins. Chromatic is the off position. |
| Notes | *Whole scale*, or chord notes only: its *Triad* or its *Seventh*. |
| Lowest, Range | The note at -10 V, and 1 to 6 octaves above it at +10 V. 0 V is the middle. |
| Voice: On, Octave, Velocity, Channel | Each voice's own. Click the lamp; drag the numbers. |
| Plays | *When the note changes*: a note lasts until the voice's next one. *On each turn*: struck whenever its stage moves. *On every step*: all four on every step. |
| Length | For the last two: 5 to 100% of the turn or the step. |
| CC outputs | Each stage's switch and CC number (0 to 31; the fine part is 32 higher); one MIDI channel for all. |
| Preset | Init and twelve presets (see below). Choosing the one shown loads it again. |
| Zoom | 75% to 200%, saved with the project. |

**Where to turn.** Linear below about 25%, or Nonlinear below about 20%: echoes, which follow the source. Linear above 65% and Nonlinear
above 20%: short loops and long patterns that do not repeat, mixed closely together. A simulation of 79,380 settings gave 10% that never
repeated.

**Chord notes.** Of a seven-note scale: its 1st, 3rd, 5th (and 7th) note. Other scales have no such degrees, so there it is the root and
the nearest things to a third (4, 3, 5 or 2 semitones), a fifth (7, 6, 8) and a seventh (10, 11, 9, 8), in that order.

## The presets

They set the clock, the source, both feedback knobs, Notes, Lowest, Range, the voices' switches, octaves and velocities, Plays and
Length. They never change Scale, Key, the MIDI channels, the CC outputs or the zoom. Opening a project never loads one: it opens as it was
saved.

| Preset | What it is |
|---|---|
| Init | Every default (except what presets leave alone). |
| Plain Canon | No feedback: the LFO's tune, handed from voice to voice. |
| Slow Tide | Long notes of a seventh chord that overlap. |
| Falling Echo | Linear alone: each phrase sinks onto the one before. |
| Soft Fold | The push just begins to bend the tops. |
| Glass Turns | Short high sixteenths of a triad, every turn struck. |
| Low Loop | Two voices: a bass line that folds back on itself. |
| Classic Drift | Classic order in quarter notes. |
| Under Your Hand | LFO + keys: your last key moves the whole pattern. |
| Five Bar Wheel | Triplets against a five-bar wave. |
| Dice Canon | A fixed row of random voltages, half remembered. |
| Standing Wave | A still source: everything that moves is the loop itself. |
| Giant Axon | Both knobs almost full up, no restart for 32 bars. |

## The same place plays the same notes

- The stages at any place are worked out from the last restart, with the settings of now. So any start, jump, cycle pass or bounce lands
  on the same notes, at any buffer size. That holds with automated controls too: starting between two restarts makes no difference.
- The loop is counted in whole numbers, not in rounded ones, so Apple Silicon and Intel agree exactly. Every build proves it: one number
  worked out from 121,000 steps must be the same on Linux, on an Intel Mac and on an Apple Silicon Mac.
- **Limit 1: keys.** If you start playing between two restarts, keys recorded earlier in that stretch have not been heard, so that
  stretch can differ until the next restart.
- **Limit 2: a control that is moving.** Logic hands a moving control over once per audio buffer. In a chaotic setting a step can then
  see a slightly different knob at another buffer size, and play other notes. A control that stands still has no such limit.
- A key exactly on a step counts for that step. To make that safe against a sample of rounding in Logic, every step comes 1/960 of a
  quarter note after its line (half a millisecond at 120 bpm).
- The LFO and Random begin again at every restart. A Rate longer than Restart is therefore never heard to its end.
- In Module order stage 1 looks at the source on every fourth step only. An LFO as fast as that (for example Rate 1/2 with Step 1/8)
  stands still.
- Bars are counted in the time signature at the playhead, as if the whole song were in it.

## Notes, keys and other MIDI

- **When a setting changes while a note sounds**, the note stays as it is until its voice's next note, and is then ended on the channel
  and pitch it began with. A voice switched off ends its note at once.
- Stop, a jump, each pass of the cycle, a restart, bypass, a reset and All Notes Off end every note the plugin has on.
- Keys used as the source are not heard themselves, also while Logic is stopped. Of a chord the last key counts. A key's value stays
  until the next key; a restart forgets it, unless the key is still held. With Source Keys the voices are silent until the first key.
- With both feedback knobs and Offset at zero and Scale on Chromatic, a key inside Range comes back as itself, four times.
- With the other sources keys pass through, and so does everything else always, unchanged, at its own sample. No latency.

## The four CCs in Logic

| | Stage 1 | Stage 2 | Stage 3 | Stage 4 |
|---|---|---|---|---|
| coarse CC + fine CC | 20 + 52 | 21 + 53 | 22 + 54 | 23 + 55 |

On MIDI channel 9, which no other particledots plugin uses. Off at first load. 0 to 100% is -10 V to +10 V, before any scale. A value is
sent when it has moved by 0.2% or after 100 ms, at most once per audio block, and stays where it is on Stop. An output switched off sends
0 once.

The **Quids Axonanon Mapper** (a Scripter script, in the download as `Quids Axonanon Mapper (paste into Scripter).txt`, source in
`tools/mapper/`) sits in a MIDI FX slot below. It has 8 lanes: a Source, a Target (*Learn plug-in parameter*), Min % and Max %.
`INSTALL.txt` has the steps. Two particledots plugins on one track must be set to different CC channels.

## Into Vates IV

Each voice has its own MIDI channel, 1 to 4, which are Vates IV's four channels.

1. MIDI FX slot: Quids Axonanon. Set Scale to Chromatic: Vates IV does the quantizing. (Any other scale works too, one after the other.)
2. The slot below: Vates IV. Load its slot 7, "Bank: modes".
3. In Vates IV select each of the four channels in turn and set MIDI (Expand) Mode to **Notes + quantize**. Leave Interaction on None.

Harmony in Vates IV then chooses the scale of all four voices. Do not use its first-load table: its channels 2 to 4 have one note each.
Vates IV strikes a note only when it changes, so *On every step* sounds like *On each turn* or less there.

## From the module to the plugin

| Module | Plugin |
|---|---|
| Clock input | Logic's tempo and song position, Step |
| Inputs 1 and 2 | The LFO and your keys, added; Offset |
| Input 3 / feedback knob | Linear (the feedback only) |
| Nonlinear feedback knob | Nonlinear |
| Outputs 1 to 4 | Four voices and four CCs |

**From the schematic** (page 3 of the build guide): a counter closes four sample switches in turn, so a new value enters on every fourth
clock; the inputs, the linear and the nonlinear feedback are added into stage 1; both feedbacks come from stage 4.

**The nonlinear feedback is not the schematic's.** It is the diode formula of Michael Hetrick's VCV Rack version
([mhetrick/nonlinearcircuits](https://github.com/mhetrick/nonlinearcircuits), `src/SquidAxon.cpp`, released as public domain, CC0):
nothing up to a threshold, then a rising push, level at 6.3 V. The schematic, read part by part, gives the reverse: it is strongest on
small voltages and levels off near 2.7 V. Both were simulated and listened to; read that way the schematic left only 0.16% of the settings
without a repeat, against 10% for the formula, so the formula was chosen. How a real module sounds was not checked.

**Taken from the VCV version:** the limit of 10 V up and down. **This version's own, not the module's:** Restart and the empty stages after
it; the Classic order; the LFO, Random, Level and Offset; scales, notes, voices and the range of voltages to notes; the knob ranges
(Nonlinear starts where VCV's knob begins to do something); the LFO is looked at half way through the time a value stays in stage 1.

## How it differs from two other particledots plugins

- **8-Bit Cyfucked** has stages that are on or off, each with its own fixed note. Here the stages carry the melody itself, and the
  feedback writes new notes.
- **Shift in Vates IV** hands your own notes along and stops there. Here they come back into the first stage and go on changing.

## Left out

- A separate input 3 (it would replace the linear feedback), running at audio speed, the sample switches' fine timing.

## Later (ideas, not built unless asked)

- A Seed for Random, for other rows of voltages.
- The schematic's nonlinear shape as a second choice.

## The panel

The "gold sections" look of Anamnesis 0.3.1 (`Style.h` copied; only the panel's size and the title's text and place differ), 1040 x 760
units. Blue lamps are the only colour and mean "on", "chosen" or "now". Gold flow lines show how it works: the source, Linear and Nonlinear
are added and go into stage 1; stage 4 goes back to both knobs; the clock moves the stages; each stage goes to its voice, through the notes
allowed, and to its CC. The fixed artwork is drawn once into a stored picture; 30 times a second each live part looks at the plugin and
redraws itself only if it changed.

## Folders

| Folder | What it is |
|---|---|
| `engine/` | The engine, plain C++: `Loop.h` (the stages, the loop, the LFO; new), `Engine` (song position, keys, voices, CC; adapted from 8-Bit Cyfucked 0.2.0), `Presets.h` (new presets, built like its), `Scales.h` (from COMPLICATOR), `CcStream` (from Func Tione; one function added). |
| `plugin/` | What Logic sees, the control list (`Parameters`) and the panel (`PluginEditor`, `Controls`, `Style`; fonts with their licences). |
| `check/` | `QaxCheck`: tests the plugin layer without a host; `golden/` holds the control list and a saved state of each version. |
| `tools/` | The mapper, the shared installer, `INSTALL.txt`. |

## Tested in Logic

Version 0.1.0 (commit e72cb1b), 2026-12-23, by Bryn Corbett, on an M4 Mac mini (macOS Tahoe, Logic Pro 11.2.2) and an Intel Mac
(macOS 12.7.8, Logic Pro 10.7.8). Every step of the test list worked as described on both:

1. It installs with the shared installer and shows up in Logic.
2. First load: Play, no key held: four voices enter one after another, in C minor.
3. A cycle of 8 bars is the same on each pass, and Stop leaves it silent.
4. The presets Plain Canon, Low Loop, Standing Wave and Giant Axon play; Scale and Key stay as they were.
5. Linear and Nonlinear turned all the way down and up while it plays: simpler, then wilder again; no hanging note.
6. Zoom and Key are kept when the project is saved, closed and opened again.
7. Into Vates IV (slot 7, "Notes + quantize" on all four channels): four voices, and Harmony changes their scale.
8. The Stage 1 CC moves a filter cutoff through the mapper.

## Checks run on every push (each one can turn the build red)

- **Engine test** (Linux, Apple Silicon and Intel): the loop against a second copy written from the VCV version, 6.4 million clocks at 4,000
  settings; the fingerprint, the same number on all three; the same place plays the same notes for 260 random settings from 780 random
  starts, at many block sizes and three sample rates; every control moved and moved back; cycles, jumps, tempo changes, time signatures;
  keys on the grid with rounding either way; the notes allowed in all 28 scales and the nearest note against a separate search; the three
  Plays settings and Length; every preset plays through 64 bars; passing through; the CC values; a stuck-note fuzz; CPU (limit 0.5% of one
  core at the busiest settings).
- **Chain test**: Quids Axonanon's engine into an exact copy of Vates IV 0.2.1's (`engine/tests/vates-0.2.1/`, never edited), every preset at
  three harmonies, every note checked; then stops, jumps and cycles.
- **Mapper test**: the real script on the engine's real stream, also chained with the Func Tione, Ogdoad, CELLOMATA and 8-Bit Cyfucked
  mappers in every order.
- **Plugin-layer check**: golden control list and a saved state of every version; every control is heard; each preset sets what it should
  and leaves the rest alone, and opening a project never loads one; the MIDI path byte for byte; every control automated at once with stops,
  jumps, resets and bypass; the panel at five zooms (title in the drawn pixels, every text and menu entry fits, nothing touches or overlaps,
  every control moves only its own parameter, what does nothing is dimmed); the live parts against what the plugin really does; drawing
  cost. Pictures: artifact **QuidsAxonanon-panel-pictures**.
- **macOS build**: universal, macOS 11 or newer, ad-hoc signed; `auval -v aumi Quax Pdot` on Apple Silicon and on Intel; pluginval at
  strictness 5 (AU and VST3); the name as macOS reads it; the package.

## Fixed names

Plugin code `Quax`, manufacturer `Pdot`, bundle id `com.particledots.quidsaxonanon`, AU type `aumi`, bundle `QuidsAxonanon`. The 43 controls
(ids, order, ranges, menu lists) are in `check/golden/` and never change; new ones are only added at the end.
