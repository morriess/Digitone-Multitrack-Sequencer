# Multitrack Sequencer: roadmap

Digitone Multitrack Sequencer builds on Drum Mode (forked from
[Digitone-Drum-Mode](https://github.com/morriess/Digitone-Drum-Mode) at 0.11.0 plus the Modwerk
base patches). The aim is OXI One Multitrack-style sequencing: one MIDI track drives up to 8
lanes, and **each lane can send on its own MIDI channel**. That turns 4 MIDI tracks into up to
32 mono parts.

## Version 1: a MIDI channel per lane (in progress)

- Each lane gets a channel setting: `TRK` (the track's own channel, the default) or 1–16.
- It's stored per pattern and per track, alongside the existing Drum Mode settings, at about
  4 bytes per track. With every lane on `TRK`, a pattern plays exactly as it does in Drum Mode,
  so existing patterns keep working.
- Note on, note off, ratchets and note repeat go out on the lane's channel.
- **No per-lane CC or p-locks.** The track's 8 CCs, its LFO and its p-locks keep going to the
  track's main channel, as in the stock firmware. This gets documented in the manual.
- UI (to design): set a lane's channel from the DRUM page, and maybe with a pad shortcut
  (hold the pad and turn a knob, like OXI's hold-lane-and-turn).

## Later (maybe)

These are parked until version 1 is out:

- **One CC per lane**, like OXI's single mod lane per Multitrack lane: one CC number per lane
  with a value per step, or a simple LFO.
- **A length per lane** (polymeter, e.g. a 16-step kick against 12-step percussion). Each lane
  needs its own playhead, and the grid has to show lanes running out of sync.
- **Speed and start/end per lane.**

## Open questions

- What happens when two lanes on the same channel play the same note on one step? Probably
  the same as Drum Mode does today.
- Should note-offs and All Notes Off on stop go to every channel the track's lanes use?
  (Most likely yes, to avoid hanging notes.)
