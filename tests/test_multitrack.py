# SPDX-License-Identifier: GPL-2.0-or-later
"""Multitrack Sequencer 0.1 in digiemu: lanes with a pitch per step, each on its own channel.

    uv run --project $DIGIEMU python tests/test_multitrack.py out/Digitone_OS1.44_Multitrack.syx [workdir]

Turns MULTITRACK on for MIDI A, sets lane 1 to channel 3 and lane 2 to channel 5 at velocity 60 on the MULTITRACK
page, plays the lane keys (and picks lane 2's pen note with knob A), writes lane 1 on steps 1, 5, 9, 13 and lane 2
on steps 5 and 11 in GRID RECORDING, moves lane 2's step 5 up 3 semitones with knob A, then plays: every note must
leave on its lane's channel (read on DIN: the harness's own log of the sequencer's notes sees them before they're
routed) at its lane's velocity with its pitch, each with its note off, nothing on the track's channel. Then a lane
mute, turning it off, and the settings after the project is saved and loaded. Audio on: the sequencer needs it.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from emu_session import Digitone          # noqa: E402

results = []


def check(name, ok, detail=''):
    results.append((name, ok))
    print('%s  %s%s' % ('PASS' if ok else 'FAIL', name, ('  (%s)' % detail) if detail else ''))


def main():
    syx = os.path.abspath(sys.argv[1])
    work = os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else 'emu-work')
    os.makedirs(work, exist_ok=True)
    d = Digitone(syx, os.path.join(work, 'home'), audio=True)
    S = d.symbols

    # mt: enabled (1 byte), mutes[4], chan[4][8], vel[4][8]
    def enabled():
        return d.mem(S['mt'], 1)[0]

    def mutes():
        return d.mem(S['mt'] + 1, 1)[0]

    def chans():
        return list(d.mem(S['mt'] + 5, 8))

    def vels():
        return list(d.mem(S['mt'] + 37, 8))

    def slots(step):
        pat = d.peek32(S['fw_pattern'])
        return list(d.mem(pat + 976 * 4 + 448 + 8 * step, 8))

    def trig(step):
        pat = d.peek32(S['fw_pattern'])
        return int.from_bytes(d.mem(pat + 976 * 4 + 2 * step, 2), 'big') & 1

    def din():
        """The note messages that left on DIN since the last call, (status, note, velocity), running status expanded."""
        data = b''.join(bytes(x) if not isinstance(x, int) else bytes((x,)) for x in d.din_sent)
        d.din_sent.clear()
        d.midi_sent.clear()
        out, run, args = [], None, []
        for b in data:
            if b >= 0xF8:
                continue
            if b >= 0x80:
                run, args = b, []
                continue
            if run is None:
                continue
            args.append(b)
            if len(args) == (1 if 0xC0 <= run < 0xE0 else 2):
                if 0x80 <= run < 0xA0:
                    out.append((run, args[0], args[1]))
                args = []
        return out

    def ons(msgs):
        return [(s & 0xF, n, v) for s, n, v in msgs if (s & 0xF0) == 0x90 and v > 0]

    def balanced(msgs):
        left = {}
        for s, n, v in msgs:
            key = (s & 0xF, n)
            if (s & 0xF0) == 0x90 and v:
                left[key] = left.get(key, 0) + 1
            elif left.get(key, 0) > 0:
                left[key] -= 1
        return {k: v for k, v in left.items() if v}

    def turn_until(knob, get, want, limit=40):
        for _ in range(limit):
            have = get()
            if have == want:
                return True
            d.turn(knob, 1 if have < want else -1, after_ms=60)
        return get() == want

    d.setup_midi_track_a()
    tch = d.mem(0x419c5b30 + 38, 1)[0]
    d.mod_menu_first()
    d.wait(1500)
    check('MULTITRACK turns on for MIDI A', enabled() & 1, str(enabled()))
    check('a new pattern: all lanes TRK at velocity 100', chans() == [0] * 8 and vels() == [100] * 8,
          '%s %s' % (chans(), vels()))

    # The MULTITRACK page: LFO, then Lane Channels; LFO again, Lane Velocity.
    d.tap('LFO', after_ms=500)
    d.tap('LFO', after_ms=500)
    d.screen_png(os.path.join(work, 'page-channels.png'))
    check('LFO twice shows Lane Channels: the cells are drawn', sum(d.pixel(21, y) for y in range(13, 36)) > 15)
    turn_until('A', lambda: chans()[0], 3)
    turn_until('B', lambda: chans()[1], 5)
    turn_until('C', lambda: chans()[2], 7)
    check('knob A: lane 1 on channel 3, B: lane 2 on 5, C: lane 3 on 7', chans() == [3, 5, 7, 0, 0, 0, 0, 0], str(chans()))
    d.tap('LFO', after_ms=500)
    d.turn('B', -40, after_ms=30)
    turn_until('B', lambda: vels()[1], 60)
    d.screen_png(os.path.join(work, 'page-velocity.png'))
    check('Lane Velocity: lane 2 at 60', vels()[1] == 60 and vels()[0] == 100, str(vels()))

    # The lane keys: each sounds its pen note on its lane's channel; hold 2 and turn A for its pen note.
    d.tap('TRIG', after_ms=400)
    din()
    d.tap('1', hold_ms=80, after_ms=200)
    m = din()
    check('key 1 plays lane 1\'s pen note (60) on channel 3', (2, 60, 100) in ons(m), str(ons(m)))
    d.press('2', after_ms=100)
    d.turn('A', 2, after_ms=100)
    d.turn('A', 1, after_ms=100)
    d.release('2', after_ms=300)
    m = din()
    pen2 = max([n for c, n, v in ons(m) if c == 4] or [0])
    check('key 2 + knob A steps lane 2\'s pen note up, heard on channel 5 at 60',
          pen2 > 60 and all(c == 4 and v == 60 for c, n, v in ons(m)), str(ons(m)))
    check('and every key note ended', not balanced(m), str(balanced(m)))

    # GRID RECORDING: lane 1 on steps 1, 5, 9, 13; lane 2 on 5 and 11; lane 2's step 5 up 3.
    d.tap('RECORD', after_ms=400)
    d.press('TRIG', after_ms=60)
    d.tap('1', after_ms=200)
    d.release('TRIG', after_ms=300)
    for k in ('1', '5', '9', '13'):
        d.tap(k, hold_ms=60, after_ms=150)
    d.press('TRIG', after_ms=60)
    d.tap('2', after_ms=200)
    d.release('TRIG', after_ms=300)
    for k in ('5', '11'):
        d.tap(k, hold_ms=60, after_ms=150)
    check('lane 1 on steps 1, 5, 9, 13 at 60', [slots(s)[0] for s in (0, 4, 8, 12)] == [60] * 4,
          str([slots(s) for s in (0, 4, 8, 12)]))
    check('lane 2 on steps 5 and 11 at its pen note', slots(4)[1] == pen2 and slots(10)[1] == pen2,
          '%s %s' % (slots(4), slots(10)))
    check('the steps have trigs, the others none', all(trig(s) for s in (0, 4, 8, 10, 12)) and not trig(2),
          str([trig(s) for s in range(16)]))
    check('a step lane 1 doesn\'t play has its slot empty', slots(10)[0] == 0, str(slots(10)))
    d.press('5', after_ms=200)
    d.turn('A', 3, after_ms=100)
    d.wait(300)
    d.release('5', after_ms=300)
    check('step 5 held + knob A: lane 2 there 3 up, lane 1 untouched', slots(4)[1] == pen2 + 3 and slots(4)[0] == 60,
          str(slots(4)))
    check('the held step\'s trig stayed', trig(4), str(trig(4)))
    # Lane 3 on step 1 at its pen note, 60: the same pitch as lane 1 there (a unison on another channel).
    d.press('TRIG', after_ms=60)
    d.tap('3', after_ms=200)
    d.release('TRIG', after_ms=300)
    d.tap('1', hold_ms=60, after_ms=200)
    check('lane 3 on step 1 at 60, beside lane 1\'s 60', slots(0)[:3] == [60, 0, 60], str(slots(0)))
    d.press('TRIG', after_ms=60)
    d.tap('2', after_ms=200)
    d.release('TRIG', after_ms=300)
    d.tap('9', hold_ms=60, after_ms=200)    # a quick tap on a step lane 2 doesn't play: adds it
    d.tap('9', hold_ms=60, after_ms=200)    # and again: takes it out
    check('a quick tap adds the lane, a second takes it out (lane 1 stays)', slots(8)[1] == 0 and slots(8)[0] == 60,
          str(slots(8)))
    d.tap('RECORD', after_ms=400)
    d.screen_png(os.path.join(work, 'grid-done.png'))

    # Playback.
    din()
    d.tap('PLAY', hold_ms=30, after_ms=10)
    d.wait(2300)
    d.tap('STOP', after_ms=600)
    d.wait(400)
    m = din()
    on = ons(m)
    print('note ons in playback:', on)
    check('lane 1 plays 60 on channel 3 at 100 (4 steps a bar)', on.count((2, 60, 100)) >= 4, str(on))
    check('lane 2 plays its step 11 note on channel 5 at 60', (4, pen2, 60) in on, str(on))
    check('lane 2 plays step 5\'s own pitch (3 up) on channel 5', (4, pen2 + 3, 60) in on, str(on))
    check('lane 3 plays the same pitch, 60, on channel 7 (a unison with lane 1)', on.count((6, 60, 100)) >= 1, str(on))
    check('and lane 1 still plays its 60 on step 1 too', on.count((2, 60, 100)) >= 4, str(on))
    check('nothing on the track\'s channel', not any(c == tch for c, n, v in on), str(on))
    check('the rider notes went out through the task', d.peek32(S['mt_rider_count']) >= 2, str(d.peek32(S['mt_rider_count'])))
    check('every note on got its note off on the same channel', not balanced(m), str(balanced(m)))
    check('the sequencer\'s notes were routed', d.peek32(S['mt_routed_count']) >= 6, str(d.peek32(S['mt_routed_count'])))

    # A lane mute: FUNC + 1.
    d.press('FUNC', after_ms=40)
    d.tap('1', hold_ms=60, after_ms=60)
    d.release('FUNC', after_ms=300)
    check('FUNC + 1 mutes lane 1', mutes() & 1, str(mutes()))
    din()
    d.tap('PLAY', hold_ms=30, after_ms=10)
    d.wait(2300)
    d.tap('STOP', after_ms=600)
    m = din()
    check('muted, lane 1 plays nothing; lane 2 still plays', not any(c == 2 for c, n, v in ons(m))
          and any(c == 4 for c, n, v in ons(m)), str(ons(m)))
    check('with lane 1 muted, lane 3 still plays its 60 on channel 7', (6, 60, 100) in ons(m), str(ons(m)))
    check('and every note on got its note off', not balanced(m), str(balanced(m)))
    d.press('FUNC', after_ms=40)
    d.tap('1', hold_ms=60, after_ms=60)
    d.release('FUNC', after_ms=300)

    # Saved with the pattern: save the project (slot 2), change lane 1's channel, load it.
    d.save_project(2)
    d.tap('LFO', after_ms=500)
    d.tap('LFO', after_ms=500)
    turn_until('A', lambda: chans()[0], 0)
    check('lane 1 back to TRK before the load', chans()[0] == 0, str(chans()))
    d.load_project(2)
    d.wait(2000)
    d.tap('TRIG', after_ms=500)
    check('loaded: on, lane 1 on 3, lane 2 on 5 at 60', (enabled() & 1) and chans()[:2] == [3, 5] and vels()[1] == 60,
          '%s %s %s' % (enabled(), chans(), vels()))
    check('loaded: the lanes\' steps are back', slots(0)[0] == 60 and slots(4)[1] == pen2 + 3, '%s %s' % (slots(0), slots(4)))

    # Off again: the menu turns it off.
    d.mod_menu_first()
    d.wait(800)
    check('MULTITRACK again turns it off', not (enabled() & 1), str(enabled()))
    check('the firmware is still running', not d.halted, str(d.halted))

    failed = [n for n, ok in results if not ok]
    print('\n%d passed, %d failed' % (len(results) - len(failed), len(failed)))
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
