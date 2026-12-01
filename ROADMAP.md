# Multitrack Sequencer: roadmap

Digitone Multitrack Sequencer builds on
[Drum Mode](https://github.com/morriess/Digitone-Drum-Mode) (0.11.0 plus the Modwerk base
patches), whose code lives in its own repo. The aim is OXI One Multitrack-style sequencing: one MIDI track drives up to 8
lanes, and **each lane can send on its own MIDI channel**. That turns 4 MIDI tracks into up to
32 mono parts.

## Version 1 (0.1.0): a MIDI channel per lane (built, testing next)

- Each lane gets a channel setting: `TRK` (the track's own channel, the default) or 1–16. *Done.*
- It's stored per pattern and per track, in three of core's lane parameters (ids 187–189, 5 bits
  a lane), so it's saved and reloaded with the pattern and costs no project memory. A pattern
  without channels plays exactly as in Drum Mode. *Done.*
- The stock sequencer still plays the steps. Its note messages for a routed lane are moved to
  the lane's channel (`ev_seq_midi`) with the lane's own velocity, so timing, swing, micro
  timing and note length stay the stock's. Pads, ratchets and note repeat send on the lane's
  channel. Routed notes left at STOP get their note off. *Done.*
- FUNC + RECORD / STOP (pattern copy) carries the channels. *Done.*
- **No per-lane CC or p-locks.** The track's 8 CCs, its LFO and its p-locks keep going to the
  track's main channel, as in the stock firmware. *Documented in the README.*
- UI: a third DRUM view, Drum Channels (LFO after Drum Velocity), knobs A–H. *Done.* Maybe later
  a pad shortcut (hold the pad and turn a knob, like OXI's hold-lane-and-turn).
- Test: `tests/test_lane_channels.py` in the emulator (*to run*), then on the unit with two
  or more instruments.

## Later (maybe)

These are parked until version 1 is out:

- **One CC per lane**, like OXI's single mod lane per Multitrack lane: one CC number per lane
  with a value per step, or a simple LFO.
- **A length per lane** (polymeter, e.g. a 16-step kick against 12-step percussion). Each lane
  needs its own playhead, and the grid has to show lanes running out of sync.
- **Speed and start/end per lane.**

## Open questions

- *Two lanes with the same note?* Answered in 0.1: the first lane decides the channel, as for
  the mutes.
- *Note-offs at STOP?* Answered in 0.1: the routed notes still sounding get their note off.
  The stock's All Sound Off still only goes to the track's own channel.
- **Melodies per lane.** Lanes play a fixed note (Drum Mode's lane note). OXI's Multitrack
  lanes are mono sequencers with a pitch per step. A pitch per step per lane would make
  melodic parts possible. That's a bigger change, parked for after 0.1.
- To verify in the emulator: core's `ev_seq_midi` hands over the message the engine is about
  to queue, and 0.1 changes it in place. The test reads DIN to confirm the changed bytes are
  what goes out.
