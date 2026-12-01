# Digitone Multitrack Sequencer

A custom-firmware mod for the **Elektron Digitone mk1 (OS 1.44)** that adds OXI One
Multitrack-style sequencing to the MIDI tracks: each of a track's 8 lanes can send on
**its own MIDI channel**, so one MIDI track can drive up to 8 parts on different
instruments, and the 4 MIDI tracks up to 32.

> **Early development: 0.1.0 builds, but hasn't been tested in the emulator or on a unit yet.**
> See the [roadmap](ROADMAP.md).

## Based on Drum Mode

This mod builds on **[Drum Mode](https://github.com/morriess/Digitone-Drum-Mode)**, which turns
a MIDI track into 8 drum lanes on the track's one MIDI channel. Drum Mode's code, docs and
history stay in its own repo. This repo holds only the changes, as patches, and a build script
that fetches Drum Mode at a fixed commit and applies them. For a stable, released build, use
Drum Mode.

## What 0.1 adds

- **A channel per lane:** `TRK` (the track's own channel, as in Drum Mode) or **1–16**.
  Saved per pattern and per track. A pattern without channels plays exactly as in Drum Mode.
- **Drum Channels**, a third DRUM view: on a Drum Mode track press LFO (LFO page), then
  LFO again for Drum Notes, Drum Velocity and then **Drum Channels**. Knobs A–H set lanes 1–8.
  A `TRK` cell shows the track's channel underneath.
- **Playback keeps the stock timing.** The stock sequencer still plays the steps. A routed
  lane's notes are moved to its channel just before they leave, so swing, micro timing and
  note length stay the stock's. Each routed lane plays at **its own velocity**, where Drum
  Mode plays a whole step at its loudest lane's velocity.
- The pads, note repeat and ratchets send on the lane's channel too. A routed note still
  sounding at STOP gets its note off.

**Not in 0.1:** CCs or p-locks per lane. The track's CCs, LFO and p-locks stay on the track's
own channel. The track's **CHAN must be on** for any lane to send. Lanes play their fixed lane
note (as in Drum Mode), so 0.1 suits drums and one-shot parts spread over several instruments,
not melodies. See the [roadmap](ROADMAP.md) for what's parked.

**Things to know:**
- If two lanes have the same note, the first one decides the channel, as Drum Mode does for mutes.
- A stock MIDI track on the same channel as a Drum Mode track also gets its notes moved, if
  they match one of the routed lanes' notes. Give each track its own channel.
- In the Mod Menu the entry is still called DRUM MODE.

## Build

```sh
./build.sh /path/to/Digitone_and_Digitone_Keys_OS1.44.syx
# -> out/Digitone_OS1.44_Multitrack.syx  (shows as OS version M010 on the unit)
```

Needs git, python3 and an m68k cross compiler (`m68k-elf-gcc` or `m68k-linux-gnu-gcc`). The
script fetches Drum Mode into `.cache/drum-mode` at the commit pinned in `build.sh`, applies
`patches/*.patch` in order, and runs Drum Mode's build, which fetches elekloader.

## Test (emulator)

With a [digiemu](https://github.com/irpina/digiemu) checkout (and its patched Unicorn), after
a build:

```sh
cd .cache/drum-mode
DIGIEMU=~/digiemu uv run --project ~/digiemu python tests/test_lane_channels.py ../../out/Digitone_OS1.44_Multitrack.syx
```

Drum Mode's own tests in `.cache/drum-mode/tests/` run against the same build.

## Working on the patch

Edit the files in `.cache/drum-mode`, build there (`./build.sh <stock.syx>`), then write the
changes back to the patch:

```sh
git -C .cache/drum-mode add -N src tests && git -C .cache/drum-mode diff > patches/0001-lane-channels.patch
```

Note: running `./build.sh` in this repo resets `.cache/drum-mode` to the pinned commit plus
the patches, so save your edits to the patch first.

## License

GPL-2.0-or-later, as Drum Mode and elekloader.
