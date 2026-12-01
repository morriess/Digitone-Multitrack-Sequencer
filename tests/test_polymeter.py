# SPDX-License-Identifier: GPL-2.0-or-later
"""Multitrack Sequencer 0.2 in digiemu: lane length and speed, with the stock's swing and micro timing.

    uv run --project $DIGIEMU python tests/test_polymeter.py out/Digitone_OS1.44_Multitrack.syx [workdir]

MIDI A, Multitrack on. Lane 1 (channel 3) stays at the track's length and speed, so the stock plays it: the timing
reference. Lane 2 (channel 5) gets length 3 and a note on step 3 with micro timing; lane 3 (channel 7) gets speed 2X
and notes on steps 1 and 2. Swing goes up. Then the notes leaving on DIN are timed (timeline units, polled each ms):
lane 2 must land 2 steps + its micro timing after lane 1's matching notes, on an even step and on a swung odd one;
lane 3 half a step apart, its second note swung; and their loops must repeat at their own lengths.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from emu_session import Digitone          # noqa: E402

results = []
SWING_ADDR = 0x4055a930


def check(name, ok, detail=''):
    results.append((name, ok))
    print('%s  %s%s' % ('PASS' if ok else 'FAIL', name, ('  (%s)' % detail) if detail else ''))


def main():
    syx = os.path.abspath(sys.argv[1])
    work = os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else 'emu-work')
    os.makedirs(work, exist_ok=True)
    d = Digitone(syx, os.path.join(work, 'home'), audio=True)
    S = d.symbols

    # mt: enabled, mutes[4], chan[4][8] (+5), vel (+37), len (+69), speed (+101)
    def field(off):
        return list(d.mem(S['mt'] + off, 8))

    def slots(step):
        pat = d.peek32(S['fw_pattern'])
        return list(d.mem(pat + 976 * 4 + 448 + 8 * step, 8))

    def micro(step):
        pat = d.peek32(S['fw_pattern'])
        return int.from_bytes(d.mem(pat + 976 * 4 + 256 + step, 1), 'big', signed=True)

    def timeline():
        return int.from_bytes(d.mem(0x80004614, 4), 'big')

    def turn_until(knob, get, want, limit=60):
        for _ in range(limit):
            have = get()
            if have == want:
                return True
            d.turn(knob, 1 if have < want else -1, after_ms=60)
        return get() == want

    def select(lane):
        d.press('TRIG', after_ms=60)
        d.tap(str(lane), after_ms=200)
        d.release('TRIG', after_ms=300)

    d.setup_midi_track_a()
    d.mod_menu_first()
    d.wait(1500)

    # Channels: lanes 1, 2, 3 on 3, 5, 7. Length: lane 2 to 3. Speed: lane 3 to 2X.
    d.tap('LFO', after_ms=500)
    d.tap('LFO', after_ms=500)
    turn_until('A', lambda: field(5)[0], 3)
    turn_until('B', lambda: field(5)[1], 5)
    turn_until('C', lambda: field(5)[2], 7)
    d.tap('LFO', after_ms=500)                          # Lane Velocity
    d.tap('LFO', after_ms=500)                          # Lane Length
    d.turn('B', -8, after_ms=60)
    turn_until('B', lambda: field(69)[1], 3)
    d.screen_png(os.path.join(work, 'page-length.png'))
    d.tap('LFO', after_ms=500)                          # Lane Speed
    turn_until('C', lambda: field(101)[2], 6)
    d.screen_png(os.path.join(work, 'page-speed.png'))
    check('lanes on channels 3, 5, 7; lane 2 length 3; lane 3 speed 2X (index 6)',
          field(5)[:3] == [3, 5, 7] and field(69)[:3] == [0, 3, 0] and field(101)[:3] == [4, 4, 6],
          '%s %s %s' % (field(5)[:3], field(69)[:3], field(101)[:3]))

    # GRID RECORDING: lane 1 on steps 1, 4, 5, 9, 13; lane 2 on step 3, with micro timing; lane 3 on steps 1 and 2.
    d.tap('TRIG', after_ms=400)
    d.tap('RECORD', after_ms=400)
    select(1)
    for k in ('1', '4', '5', '9', '13'):
        d.tap(k, hold_ms=60, after_ms=150)
    select(2)
    d.tap('3', hold_ms=60, after_ms=150)
    d.press('3', after_ms=200)
    for _ in range(7):                                  # the first press opens the micro timing menu
        d.tap('RIGHT', hold_ms=40, after_ms=120)
    d.screen_png(os.path.join(work, 'micro.png'))
    d.release('3', after_ms=300)
    select(3)
    d.tap('1', hold_ms=60, after_ms=150)
    d.tap('2', hold_ms=60, after_ms=150)
    d.screen_png(os.path.join(work, 'grid-lane3.png'))
    d.tap('RECORD', after_ms=400)
    m3 = micro(2)
    check('the steps: lane 1 on 1, 4, 5, 9, 13; lane 2 on 3; lane 3 on 1 and 2',
          [slots(s)[0] for s in (0, 3, 4, 8, 12)] == [60] * 5 and slots(2)[1] == 60 and slots(0)[2] == 60
          and slots(1)[2] == 60, '%s' % [slots(s)[:3] for s in range(5)])
    check('step 3 has micro timing', m3 > 0, str(m3))

    # Swing up.
    d.tap('TEMPO', after_ms=500)
    d.turn('E', 80, after_ms=300)
    d.tap('NO', after_ms=400)
    swing = 50 + d.mem(SWING_ADDR, 1)[0]
    check('swing is up', swing > 55, '%d%%' % swing)

    # Play and time the notes on DIN.
    d.din_sent.clear()
    d.midi_sent.clear()
    events = []                                         # (timeline, channel, note) per note on
    run, args = None, []
    d.tap('PLAY', hold_ms=30, after_ms=0)
    t_end = None
    for _ in range(4200):
        d.wait(1)
        now = timeline()
        data = b''.join(bytes(x) if not isinstance(x, int) else bytes((x,)) for x in d.din_sent)
        d.din_sent.clear()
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
                if (run & 0xF0) == 0x90 and args[1]:
                    events.append((now, run & 0xF, args[0]))
                args = []
        if t_end is None and len([e for e in events if e[1] == 2]) >= 8:
            t_end = now
        if t_end is not None and now - t_end > 5400000 * 2:
            break
    d.tap('STOP', after_ms=600)
    lane1 = [t for t, c, n in events if c == 2]
    lane2 = [t for t, c, n in events if c == 4]
    lane3 = [t for t, c, n in events if c == 6]
    print('lane 1 (stock):', [t - lane1[0] for t in lane1][:10] if lane1 else [])
    print('lane 2 (len 3):', [t - lane1[0] for t in lane2][:10] if lane1 else lane2[:10])
    print('lane 3 (2X):   ', [t - lane1[0] for t in lane3][:10] if lane1 else lane3[:10])
    if len(lane1) < 6 or len(lane2) < 4 or len(lane3) < 4:
        check('enough notes to time', False, '%d %d %d' % (len(lane1), len(lane2), len(lane3)))
    else:
        # The grid from lane 1's steps 5 and 9 (both even: no swing); the stock's first note at PLAY comes a little
        # after the grid (measured: about 0.15 step), so the grid's step 1 is lane 1's step 5 less 4 steps.
        D = (lane1[3] - lane1[2]) / 4
        t0 = lane1[2] - 4 * D
        tol = D * 0.04
        sw = (swing - 50) / 50
        mic = m3 / 24
        print('step D = %d timeline units, swing %d%%, micro %d/384' % (D, swing, m3))
        check('lane 1: step 4 (odd) is swung by the stock', abs(lane1[1] - t0 - (3 + sw) * D) < tol,
              '%.3f steps' % ((lane1[1] - t0) / D))
        check('lane 2 (length 3) plays its step 3 at track step 3, with its micro timing',
              abs(lane2[0] - t0 - (2 + mic) * D) < tol, '%.3f steps, expected %.3f' % ((lane2[0] - t0) / D, 2 + mic))
        check('lane 2 again 3 steps on (track step 6, odd: swung as the stock swings step 4)',
              abs(lane2[1] - t0 - (5 + sw + mic) * D) < tol,
              '%.3f steps, expected %.3f' % ((lane2[1] - t0) / D, 5 + sw + mic))
        # Lane 2 plays track steps 2, 5, 8, ... 20: where lane 1 (the stock) plays the same step (8: its step 9;
        # 20: its step 5 in the second bar), lane 2 must come exactly its micro timing after it.
        check('lane 2 keeps its loop: at track step 8, its micro timing after the stock\'s note there',
              abs(lane2[2] - lane1[3] - mic * D) < tol, '%.3f steps' % ((lane2[2] - lane1[3]) / D))
        check('and at track step 20 (the second bar), still its micro timing after the stock',
              len(lane2) > 6 and len(lane1) > 7 and abs(lane2[6] - lane1[7] - mic * D) < tol,
              '%.3f steps' % ((lane2[6] - lane1[7]) / D) if len(lane2) > 6 and len(lane1) > 7 else 'too few')
        check('lane 3 (2X) plays its step 1 at PLAY, with the stock\'s first note', abs(lane3[0] - lane1[0]) < tol,
              '%.3f steps' % ((lane3[0] - lane1[0]) / D))
        check('lane 3\'s step 2 half a step later, swung on its own (odd) step',
              abs(lane3[1] - t0 - (0.5 + sw * 0.5) * D) < tol,
              '%.3f steps, expected %.3f' % ((lane3[1] - t0) / D, 0.5 + sw * 0.5))
        check('lane 3 loops every 8 track steps (16 steps at 2X)', abs(lane3[2] - t0 - 8 * D) < tol,
              '%.3f steps' % ((lane3[2] - t0) / D))
    check('the lane notes went through Multitrack\'s queue', d.peek32(S['mt_lane_sent']) >= 6,
          str(d.peek32(S['mt_lane_sent'])))
    check('the firmware is still running', not d.halted, str(d.halted))

    failed = [n for n, ok in results if not ok]
    print('\n%d passed, %d failed' % (len(results) - len(failed), len(failed)))
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
