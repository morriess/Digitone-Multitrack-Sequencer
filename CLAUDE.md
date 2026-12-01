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
- Plan and parked ideas: [ROADMAP.md](ROADMAP.md). Version 1 is a MIDI channel per lane only:
  no per-lane CC or p-locks.
