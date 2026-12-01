![Multitrack Sequencer: 8 lanes per MIDI track, a channel per lane](docs/banner/multitrack-banner.jpg)

# Digitone Multitrack Sequencer

A custom-firmware mod for the **Elektron Digitone mk1 (OS 1.44)** that turns a MIDI track
into **8 lanes**, in the spirit of the OXI One's Multitrack mode. Each lane is a **mono
sequence with a pitch per step**, and sends on **a MIDI channel of its own** at its own
velocity. One MIDI track can play up to 8 parts on different instruments, and the 4 MIDI
tracks up to 32.

> **Beta (0.2.0).** Tested in the [digiemu](https://github.com/irpina/digiemu) emulator, not
> yet on a unit. See the [roadmap](ROADMAP.md).

It's its own mod and builds its own firmware. It's a sibling of
[Drum Mode](https://github.com/morriess/Digitone-Drum-Mode), and follows the same ways of
finding things in the OS. It uses its own IDs, page and project data, so the two can go into
one firmware later. Multitrack already refuses to turn on for a track where Drum Mode is on.

## Using it

**Turn it on:** hold a MIDI track's key for the Mod Menu and pick **MULTITRACK**. It's per
MIDI track (A–D) and per pattern. The track's **CHAN must be on** (MIDI track, SRC page:
FUNC + push A), or nothing is sent.

**Lanes:** on a Multitrack track (KEYBOARD mode off, not recording):
- **Keys 1–8** select lanes 1–8 and play the lane's *pen note* while held.
- **Hold a lane key and turn A** to pick its pen note, the note new steps get.
- **TRIG held + 1–8** selects a lane silently, in any mode.
- **FUNC + 1–8** mutes or unmutes a lane.
- The screen's top-right corner shows the 8 lanes: lit while they play, a dash when
  muted, the selected one underlined.

**Programming steps (GRID RECORDING):** the 16 trig keys show the **selected lane's** steps
on the current page. A tap adds the lane at its pen note, and a tap on a step it already
plays takes it out. **Hold steps and turn A** (NOTE on the TRIG page) to move the selected
lane's pitch on those steps. The other knobs stay the stock's for the held steps (LEN,
micro timing, conditions and so on), and those apply to the whole step, all lanes together.

**Playing and recording live:** in **KEYBOARD mode** the trig keys play the selected lane
chromatically on its channel, and **LIVE RECORDING** writes what you play into that lane.
Without KEYBOARD mode, keys 1–8 record their lane's pen note in LIVE RECORDING. MIDI notes
coming in on the track's channel play the selected lane but aren't recorded.

**Lane settings:** on the **MULTITRACK page**, press LFO to reach the LFO page, then LFO
again for **Lane Channels**, and keep pressing LFO for **Lane Velocity**, **Lane Length** and
**Lane Speed**. Knobs A–H are lanes 1–8. All of these are saved **per pattern and per
track** with the project.
- **Channel:** `TRK` (the track's own channel, shown underneath) or 1–16.
- **Velocity:** 1–127.
- **Length:** `TRK` (the track's length, shown underneath) or 1 up to the track's length.
  A shorter lane loops on its own: a 3-step lane against a 16-step track is polymeter.
- **Speed:** 1/8X, 1/4X, 1/2X, 3/4X, 1X, 3/2X or 2X, relative to the track, like the
  stock's SCALE.

**Lanes with their own length or speed** are played by Multitrack itself, from their own
playhead, with the stock's timing rules:
- **Swing:** the pattern's swing delays the lane's odd steps, the same way the stock delays
  a track's odd steps.
- **Micro timing:** the micro timing on the lane's own step moves its note.
- **Note length:** the track's LEN (TRIG page), in the lane's own steps.
- **Not yet:** trig conditions, probability and per-step LEN locks don't apply to these
  lanes. They do apply to lanes at the track's own length and speed.
- In GRID RECORDING the selected lane's playing step lights white, and steps past its length
  light dim (they don't play).

**Playback:** lanes at the track's own length and speed are played by the stock sequencer,
so timing, swing, micro timing, conditions and note length are the stock's. Multitrack swaps
in each lane's pitch and sends it on the lane's channel at the lane's velocity.

### Not in 0.1

- **No CC or p-locks per lane.** The track's CCs, LFO and p-locks stay on the track's own
  channel.
- **One length per step for all lanes, and no velocity per step.** Each lane has one
  velocity.
- See the [roadmap](ROADMAP.md) for what's planned.

### Things to know

- **How the lanes are stored:** a MIDI step has 8 note slots, which the stock uses for a
  chord. Multitrack uses slot *n* for lane *n*'s pitch. So the stock saves, copies, clears
  and reloads the lanes with the pattern, and they cost no extra memory. If you turn
  Multitrack on for a track that already has chords, its notes are read as lanes.
  Turned off, the track plays its steps as stock chords again.
- Two or more lanes can play the **same pitch on the same step** (a unison on different
  synths). A chord holds each pitch once, so the extra lanes ride along with the first lane's
  note: they go out right after it, on their own channels at their own velocities, and stop
  when it stops. Two lanes on the same pitch *and* channel are one note, so it plays once.
- The STEP RECORDING mode's trig keys do nothing on a Multitrack track. Use GRID
  RECORDING, or KEYBOARD mode with LIVE RECORDING.
- It uses mod page **28**, which machines-dn1 also uses, so the two can't share a firmware.
  (Drum Mode uses 27.)

## Build

```sh
./build.sh /path/to/Digitone_and_Digitone_Keys_OS1.44.syx
# -> out/Digitone_OS1.44_Multitrack.syx  (shows as OS version M020 on the unit)
```

Needs git, python3 and an m68k cross compiler (`m68k-elf-gcc` or `m68k-linux-gnu-gcc`). The
script fetches [elekloader](https://github.com/irpina/elekloader) at a fixed commit and
builds core, seq-events and Multitrack into the firmware. Your stock OS file is never copied
into the repo.

## Test (emulator)

With a [digiemu](https://github.com/irpina/digiemu) checkout and its patched Unicorn
(`tools/install-patched-unicorn.sh`), after a build:

```sh
DIGIEMU=~/digiemu uv run --project ~/digiemu python tests/test_multitrack.py $PWD/out/Digitone_OS1.44_Multitrack.syx
DIGIEMU=~/digiemu uv run --project ~/digiemu python tests/test_polymeter.py $PWD/out/Digitone_OS1.44_Multitrack.syx
```

`test_polymeter.py` times the notes on DIN against a lane the stock plays: length, speed,
swing and micro timing.

`tests/emu_session.py` is the emulator harness from Drum Mode's tests.

## License

GPL-2.0-or-later, as elekloader and Drum Mode.
