# Notes for Claude

- Multitrack is **its own mod** (`src/multitrack.c`, `src/mod.json`) with its own firmware
  (`build.sh`: core + seq-events + Multitrack). It is **not** a Drum Mode patch, and Drum Mode's
  files are deliberately not copied here, to keep the two projects apart. A Multitrack track
  and a Drum Mode track are exclusive: one or the other per track.
- Keep it combinable with Drum Mode later: don't take Drum Mode's IDs (lane parameters
  190/191, mod page 27, project data `DRMK`, symbols `dm_*`). Multitrack has parameter 189,
  page 28, project data `MTRK` and symbols `mt_*`.
- Look in the Drum Mode repo (https://github.com/morriess/Digitone-Drum-Mode) whenever you need
  to know how something was done before: OS 1.44 addresses, the build, the key and grid
  handling, kits and pins, the tests (`docs/design.md` for how it works inside,
  `docs/debugging.md` for the debugging log). Attach that repo to the session (read access is
  enough) and read it there. Don't re-derive what's already worked out in it.
- Emulator tests need digiemu with its patched Unicorn (`tools/install-patched-unicorn.sh`).
  The harness logs sequencer notes before `ev_seq_midi` changes them, so check routed
  channels on DIN (`d.din_sent`), as `tests/test_multitrack.py` does. Project slot 1 holds
  the write-protected presets: save tests to slot 2 or later.
- Plan and parked ideas: [ROADMAP.md](ROADMAP.md). 0.1 has no per-lane CC or p-locks.
