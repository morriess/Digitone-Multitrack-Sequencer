# Notes for Claude

- This mod builds on **Drum Mode**: https://github.com/morriess/Digitone-Drum-Mode. Its files
  are deliberately **not** copied into this repo, to keep the two projects apart.
- Look in the Drum Mode repo whenever you need to know how something was done before: the
  build setup (`build.sh`, elekloader's Digitone mk1 core and its sequencer-events mod), the
  source in `src/` (e.g. `src/drummode.c`), the tests, the Modwerk base patches in `modwerk/`,
  and the docs (`docs/design.md` for how it works inside and its findings, `docs/debugging.md`
  for the debugging log, `docs/MANUAL.md`, `docs/ui/`).
- Attach that repo to the session (read access is enough) and read it there. Don't
  re-derive what's already worked out in it.
- How the code is kept: `build.sh` fetches Drum Mode at a pinned commit into `.cache/drum-mode`
  and applies `patches/*.patch`. Edit in `.cache/drum-mode`, build there, then write the diff
  back to the patch (see README, "Working on the patch") before running this repo's
  `build.sh`, which resets the checkout. Mark Multitrack changes in the code with a
  "Multitrack" comment, so they're easy to tell from Drum Mode's.
- Emulator tests need digiemu with its patched Unicorn (`tools/install-patched-unicorn.sh`).
  The harness logs sequencer notes before `ev_seq_midi` changes them, so check routed
  channels on DIN (`d.din_sent`), as `tests/test_lane_channels.py` does.
- Plan and parked ideas: [ROADMAP.md](ROADMAP.md). Version 1 is a MIDI channel per lane only:
  no per-lane CC or p-locks.
