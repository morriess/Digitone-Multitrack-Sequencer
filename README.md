# Digitone Multitrack Sequencer

A custom-firmware mod for the **Elektron Digitone mk1 (OS 1.44)** that adds OXI One
Multitrack-style sequencing to the MIDI tracks: each of a track's 8 lanes can send on
**its own MIDI channel**, so one MIDI track can drive up to 8 mono parts on different
synths, and the 4 MIDI tracks up to 32.

> **Early development.** Nothing to install yet. See the [roadmap](ROADMAP.md).

## Based on Drum Mode

This mod builds on **[Drum Mode](https://github.com/morriess/Digitone-Drum-Mode)**, which turns
a MIDI track into 8 drum lanes on the track's one MIDI channel. Drum Mode's code, docs, build
setup and history stay in its own repo. For a stable, released build, use Drum Mode.
