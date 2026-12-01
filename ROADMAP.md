# Multitrack Sequencer: roadmap

A Digitone mk1 mod in the spirit of the OXI One's Multitrack mode: a MIDI track becomes 8
lanes, each a mono sequence with a pitch per step, on its own MIDI channel. It's its own mod
with its own firmware, separate from [Drum Mode](https://github.com/morriess/Digitone-Drum-Mode).
Its IDs are chosen so the two can share a firmware later.

## 0.1.0: lanes with a pitch per step and a channel per lane (built, tested in the emulator)

- On/off per MIDI track and per pattern (Mod Menu, MULTITRACK). It refuses a track where
  Drum Mode is on.
- 8 lanes. Lane *n*'s pitch is in note slot *n* of each step, so the stock saves, copies,
  clears and plays the steps.
- Channel (TRK or 1–16) and velocity per lane, per pattern and per track. They're kept as
  shared kits in the project (`MTRK`), with the kit number in the pattern's setting (id 189),
  the same way Drum Mode keeps its kits.
- Playback through the stock sequencer: lane pitches swapped in at each step, notes moved
  to the lane's channel and velocity on the way out. Lanes sharing a pitch on a step ride on
  the first one's note, sent by Multitrack's own note task.
- Editing: lane keys, pen note, mutes, GRID RECORDING per lane with knob A for pitch,
  KEYBOARD mode and LIVE RECORDING into the selected lane.
- The MULTITRACK page (mod page 28): Lane Channels and Lane Velocity.
- **No CC or p-locks per lane.**

**Next:** test on the unit with two or more instruments.

## Later (maybe)

- **A length per lane** (polymeter, e.g. a 16-step bass against a 12-step arp) and **speed and
  start/end per lane**. Each lane needs its own playhead, and those lanes would be played by
  Multitrack itself instead of the stock sequencer.
  - **Must keep swing and microtiming.** The stock applies them only to the notes it plays,
    so Multitrack applies them itself to the lanes it plays: the pattern's swing on the
    lane's even steps, and the microtiming nudge stored on the lane's own step. First step:
    find where swing and per-step microtiming are kept in the pattern data (diff memory in
    digiemu while changing them).
  - To decide: trig conditions and probability on those lanes (recreate them too, or leave
    them out at first).
  - The same approach should work for Drum Mode's lanes later. Drum Mode 0.11 already has a
    note task with precise timing.
- **One CC per lane**, like OXI's single mod lane per Multitrack lane: one CC number per lane
  with a value per step, or a simple LFO.
- **Velocity and gate per step per lane.** Today a step's length is shared by its lanes,
  and each lane has one velocity.
- **Combining with Drum Mode in one firmware.** Multitrack already refuses Drum Mode tracks.
  Drum Mode needs the same check (reading Multitrack's id 189), and the combined project
  data has to fit core's 480 bytes (Drum Mode about 180, Multitrack about 164, DigiArp 272).
- A pad shortcut to set a lane's channel (hold the lane key and turn a knob).
