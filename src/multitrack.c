/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Multitrack Sequencer for the Digitone mk1 (OS 1.44, core-dn1 5.3 or later, seq-events): a MIDI track becomes 8
 * lanes, each a mono sequence with a pitch per step and a MIDI channel and velocity of its own, as the OXI One's
 * Multitrack mode. Its own mod, beside Drum Mode (github.com/morriess/Digitone-Drum-Mode), whose ways of finding
 * things in the OS it follows; its own ids, page and project data, so the two can share a firmware later.
 *
 * 0.1:
 * - MULTITRACK in the Mod Menu (hold a track key) turns it on or off for the active MIDI track (A-D), per pattern.
 *   It refuses a track where Drum Mode is on (Drum Mode's lane parameter 191, read through core, if it's there).
 * - The lanes' pitches live in the track's own steps: a MIDI step has 8 note slots (the stock's chord: a note and
 *   7 intervals), and on a Multitrack track slot n is lane n's pitch (1-127; 0: the lane rests). A step where any
 *   lane plays has a normal trig, so the stock saves, copies, clears and plays the steps, with their length, micro
 *   timing, conditions and swing. At each step the sequencer fires, the step's notes become the lanes' pitches
 *   (ev_fire_notes), and each note the MIDI engine sends goes out on its lane's channel at its lane's velocity
 *   (ev_seq_midi, which may change the message in place: checked on DIN in digiemu). Two or more lanes on one pitch
 *   in one step: the chord holds the pitch once, for the first of them (it can't hold a note twice); the others ride
 *   on it: when its note on goes out, Multitrack's note task sends theirs, on their channels at their velocities, and
 *   their note offs with its note off. (Two lanes on one pitch and one channel are one note: it plays once.)
 * - Each lane's channel (TRK: the track's own, SRC's CHAN; or 1-16) and velocity, per pattern and per track: kept as
 *   kits in the project ("MTRK", copied when shared and changed, merged when equal) and named by the pattern's lane
 *   value (id 189, with on/off and the lane mutes), as Drum Mode keeps its drum kits.
 * - The trig keys, on a Multitrack track:
 *   - GRID RECORDING: the 16 keys are the selected lane's steps on the shown page; a tap adds the lane at its pen
 *     note (the note it last played) or takes it out. A held step is the stock's (its locks, micro timing, LEN),
 *     but knob A (NOTE on the TRIG page) steps the selected lane's pitch on the held steps.
 *   - KEYBOARD mode: the stock's keyboard plays the selected lane on its channel (ev_live_note; MIDI in on the
 *     track's channel too), and LIVE RECORDING writes the keys into that lane at the nearest step.
 *   - Otherwise keys 1-8 select lanes 1-8 and play the lane's pen note while held; hold one and turn A to pick the
 *     pen note. FUNC + 1-8 mutes a lane. TRIG held + 1-8 selects a lane silently, in any mode.
 * - The MULTITRACK page (mod page 28, behind the MIDI tracks' LFO key: LFO, then Lane Channels, then LFO again for
 *   Lane Velocity), knobs A-H for lanes 1-8. The screen's corner shows the 8 lanes as they play.
 * - No CC or p-locks per lane: the track's CCs, LFO and locks stay on the track's channel. The track's CHAN must be
 *   on for anything to be sent.
 */
#include "digitone-mk1/core3.h"
#include "digitone-mk1/seq.h"

typedef void (*rect_fn)(void *bmp, int x0, int y0, int x1, int y1, int colour);
typedef void (*text_fn)(void *bmp, const void *font, int x, int y, int maxlen, const char *fmt, ...);

/* ---- OS 1.44 locations (found for Drum Mode: see its src/drummode.c and docs/design.md) ------------------------ */
#define FW_REC_OBJ          (*(uint8_t *volatile *)0x419f0dd8)  /* the recorder's state */
#define REC_GRID_ON         0x161       /* the next three are valid while this is set */
#define REC_KEYBOARD        0x167       /* KEYBOARD mode */
#define REC_GRID            0x168       /* GRID RECORDING (STEP RECORDING sets it too) */
#define REC_LIVE            0x169       /* LIVE RECORDING (armed or running) */
#define REC_STEP            0x16a       /* STEP RECORDING */
#define TRACK_OBJ_FIRST     0x11f4      /* each pattern's tracks' edit objects, from fw_project */
#define TRACK_OBJ_SETS      128
#define TRACK_OBJ_SET_STEP  0x38c
#define TRACK_OBJ_STRIDE    0x58
#define TRACK_OBJ_DATA      16
#define PATTERN_SIZE        0x1611d
#define TRACK_DATA_SIZE     976         /* a track's pattern data: step words at +2 s, note slots at +448 + 8 s */
#define TRACK_SLOTS         448
typedef void (*trig_set_fn)(void *obj, int32_t step, int32_t mask, int32_t on);
typedef void (*step_note_fn)(void *obj, int32_t step, int32_t note, int32_t slot);
#define FW_TRIG_SET         ((trig_set_fn)0x4003673a)
#define FW_STEP_NOTE        ((step_note_fn)0x40035858)
#define MIDI_TRACK_STATE    0x419c5b30  /* 158 bytes a MIDI track: the channel (CHAN, 0-15) at +38 */
#define MIDI_TRACK_STRIDE   158
#define MIDI_TRACK_CHAN     38
#define MIDI_TRACK_ON       0x419c5b10  /* CHAN on: bit 0 of the long at + 4 * (186 + track) */
typedef int32_t (*midi_on_fn)(int32_t channel, int32_t note, int32_t velocity);
typedef int32_t (*midi_off_fn)(int32_t channel, int32_t note);
#define FW_MIDI_NOTE_ON     ((midi_on_fn)0x400ee232)    /* the port switch's note senders */
#define FW_MIDI_NOTE_OFF    ((midi_off_fn)0x400ee29e)
#define PAGE_VTABLE         0x401c3f34u /* the parameter pages' class */
#define MAIN_SCREEN_PP      0x419f0e50u
#define IDLE_VIEW_VTABLE    0x401c3cf0u
#define SELECT_VIEW_VTABLE  0x401c68dcu /* the pattern/bank select */
#define SCALE_VIEW_VTABLE   0x401c6a84u /* the SCALE menu */
#define FW_GRID_PAGE        (*(volatile int32_t *)0x41368ce8)   /* the page of steps the trig keys show */
typedef void (*led_set_fn)(void *mgr, int32_t led, int32_t layer, int32_t colour);
#define FW_LED_SET          ((led_set_fn)0x40016e62)
#define LED_LAYER           2
#define LED_DARK            2
#define LED_RED             3
#define LED_DIM_RED         5
#define LED_WHITE           20
#define LED_DIM_WHITE       21

#define MT_TRACKS       4               /* MIDI tracks A-D: firmware tracks 4-7 */
#define MT_FIRST        4
#define MT_LANES        8

#define KEY_PTN         4
#define KEY_BANK        5
#define KEY_RECORD      10
#define KEY_STOP        12
#define KEY_TRIG        20
#define KEY_LFO         25
#define KEY_STEP1       26              /* trig keys 1-16: 26-41 */
#define KEY_STEPS       16
#define ENC_A           1
#define COUNTS          4               /* encoder counts a detent */
#define PAGE_MIDI_TRIG  19
#define PAGE_MIDI_LFO   23

#define FLASH_TICKS     6
#define SEQ_FLASH_TICKS 3
#define NOTE_TICKS      60
#define STOCK_KEY_TICKS 45
#define PASTE_TICKS     15
#define RELOAD_TICKS    10
#define PEN_DEFAULT     60              /* a lane's pen note to start with: C5 in the Digitone's naming */
#define TIMELINE_16TH   5400000u        /* fw_timeline units a 16th */
#define LEAD_STEPS      1               /* the sequencer fires a step this many steps before it plays */
#define DRUM_LANE_ID    191             /* Drum Mode's lane value: set 0x2000, on 0x1000 */

/* ---- the settings: per pattern and per track ------------------------------------------------------------------ */
/* The pattern's lane value (id 189, a value per track, saved with the pattern; 0 none yet): on/off, the lanes' mutes,
 * and the number of the kit holding the lanes' channels and velocities. */
#define MT_LANE_ID      189
#define LV_SET          0x2000
#define LV_ON           0x1000
#define LV_KIT_SHIFT    8
#define LV_MAX          0x3fff
#define MAX_KITS        8
#define MAX_PINS        8
#define MT_PATTERNS     128
#define STORE_VERSION   2               /* 2: lane length and speed in the kits (0.2) */
#define CHAN_TRK        0               /* a lane's channel: 0 the track's, 1-16 */
#define CHAN_MAX        16

struct mt_kit {
    uint8_t chan[MT_LANES];
    uint8_t vel[MT_LANES];
    uint8_t len[MT_LANES];              /* 0.2: the lane's length, 0 the track's, else 1-64 (at most the track's) */
    uint8_t speed[MT_LANES];            /* 0.2: SPEED_1X, or another of mt_speeds */
};
/* 0.2: a lane's speed, as the stock's track SCALE, relative to its track: p/q of the track's steps per step. */
#define SPEEDS          7
#define SPEED_1X        4
static const uint8_t mt_speed_p[SPEEDS] = { 1, 1, 1, 3, 1, 3, 2 };
static const uint8_t mt_speed_q[SPEEDS] = { 8, 4, 2, 4, 1, 2, 1 };
static const char *const mt_speed_names[SPEEDS] = { "1/8X", "1/4X", "1/2X", "3/4X", "1X", "3/2X", "2X" };
/* The project's kits ("MTRK", a variable block: core saves the bytes it holds). Each kit counts its uses: pattern
 * tracks, and pins (a saved pattern's kit, so a pattern reload brings it back as it was). */
struct mt_store {
    uint32_t bytes;                     /* +0  core's variable block: what it holds now */
    uint8_t version;                    /* +4 */
    uint8_t nkits;                      /* +5  kits 0..nkits-1 are in the block */
    uint8_t selected[2];                /* +6  the selected lane per track, a nibble each (A low, B high, ...) */
    uint8_t refs[MAX_KITS];             /* +8 */
    uint8_t npins, pad[3];              /* +16 */
    uint16_t pins[MAX_PINS];            /* +20 pattern << 2 | track, kit << 12 */
    struct mt_kit kit[MAX_KITS];        /* +36 */
};
#define STORE_HEAD      36              /* then MAX_KITS kits of 32 bytes: 292 bytes at most */
static struct mt_store mt_store;

/* The playing pattern's working copy. */
static struct {
    uint8_t enabled;                    /* bit per track */
    uint8_t mutes[MT_TRACKS];           /* bit per lane */
    uint8_t chan[MT_TRACKS][MT_LANES];
    uint8_t vel[MT_TRACKS][MT_LANES];
    uint8_t len[MT_TRACKS][MT_LANES];   /* 0 the track's */
    uint8_t speed[MT_TRACKS][MT_LANES];
} mt;
static int8_t mt_kit_of[MT_TRACKS];     /* the kit each track of the playing pattern uses, -1 none yet */
static volatile uint8_t mt_unset;       /* bit t: the playing pattern has no settings for track t yet */
volatile int32_t mt_cur_pat = -1;       /* the pattern mt belongs to, -1 none yet */
static uint8_t mt_pen[MT_TRACKS][MT_LANES];    /* each lane's pen note: what a grid tap adds (not saved) */

static void mt_lane_format(int32_t value, char *buf)
{
    static const char hex[] = "0123456789ABCDEF";
    value >>= 8;
    buf[0] = hex[(value >> 12) & 0xf];
    buf[1] = hex[(value >> 8) & 0xf];
    buf[2] = hex[(value >> 4) & 0xf];
    buf[3] = hex[value & 0xf];
    buf[4] = 0;
}
const struct core_param mt_lane_param = {
    MT_LANE_ID, 16, CORE_SLOT_LANE, 0, LV_MAX << 8, 0, 0, -1, -1, -1, 0,
    "Multitrack", "Multi", "MTK", mt_lane_format, fw_str_empty, 0, CORE_LANE_NOLOCK
};

static const char *const mt_note_names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

/* ---- the corner's messages ------------------------------------------------------------------------------------ */
static const char *mt_msg;
static int32_t mt_msg_a, mt_msg_b, mt_msg_ticks;
static char mt_msg_buf[24];
static int32_t mt_dirty;

static void say(const char *what, int32_t a, int32_t b)
{
    mt_msg = what;
    mt_msg_a = a;
    mt_msg_b = b;
    mt_msg_ticks = NOTE_TICKS;
    mt_dirty = 1;
}

/* "L3 C#5": a lane and a pitch, in a message. */
static void say_pitch(int32_t lane, int32_t note)
{
    mt_msg_buf[0] = 'L';
    mt_msg_buf[1] = (char)('1' + lane);
    mt_msg_buf[2] = ' ';
    {
        const char *n = mt_note_names[note % 12];
        int32_t i = 3;
        while (*n)
            mt_msg_buf[i++] = *n++;
        if (note / 12 >= 10)
            mt_msg_buf[i++] = '1';
        mt_msg_buf[i++] = (char)('0' + (note / 12) % 10);
        mt_msg_buf[i] = 0;
    }
    say(mt_msg_buf, 0, 0);
}

/* ---- tracks, lanes, kits -------------------------------------------------------------------------------------- */
static int32_t mt_track(int32_t track)
{
    return track >= MT_FIRST && track < MT_FIRST + MT_TRACKS && ((mt.enabled >> (track - MT_FIRST)) & 1);
}

static int32_t selected_lane(int32_t t)
{
    return (mt_store.selected[t >> 1] >> (4 * (t & 1))) & 7;
}

static void select_lane(int32_t t, int32_t lane)
{
    uint8_t *b = &mt_store.selected[t >> 1];
    *b = (uint8_t)((*b & ~(0xf << (4 * (t & 1)))) | (lane << (4 * (t & 1))));
    mt_dirty = 1;
}

static void track_defaults(int32_t t)
{
    mt.enabled &= (uint8_t)~(1u << t);
    mt.mutes[t] = 0;
    for (int32_t l = 0; l < MT_LANES; l++) {
        mt.chan[t][l] = CHAN_TRK;
        mt.vel[t][l] = 100;
        mt.len[t][l] = 0;
        mt.speed[t][l] = SPEED_1X;
    }
}

static int32_t kit_same(const struct mt_kit *k, int32_t t)
{
    for (int32_t l = 0; l < MT_LANES; l++)
        if (k->chan[l] != mt.chan[t][l] || k->vel[l] != mt.vel[t][l] || k->len[l] != mt.len[t][l]
            || k->speed[l] != mt.speed[t][l])
            return 0;
    return 1;
}

static void kit_put(struct mt_kit *k, int32_t t)
{
    for (int32_t l = 0; l < MT_LANES; l++) {
        k->chan[l] = mt.chan[t][l];
        k->vel[l] = mt.vel[t][l];
        k->len[l] = mt.len[t][l];
        k->speed[l] = mt.speed[t][l];
    }
}

static void kit_get(const struct mt_kit *k, int32_t t)
{
    for (int32_t l = 0; l < MT_LANES; l++) {
        mt.chan[t][l] = k->chan[l] > CHAN_MAX ? CHAN_TRK : k->chan[l];
        mt.vel[t][l] = k->vel[l] < 1 || k->vel[l] > 127 ? 100 : k->vel[l];
        mt.len[t][l] = k->len[l] > 64 ? 0 : k->len[l];
        mt.speed[t][l] = k->speed[l] >= SPEEDS ? SPEED_1X : k->speed[l];
    }
}

static void kits_trim(void)
{
    int32_t n = MAX_KITS;
    while (n > 0 && !mt_store.refs[n - 1])
        n--;
    mt_store.nkits = (uint8_t)n;
    mt_store.bytes = STORE_HEAD + sizeof(struct mt_kit) * (uint32_t)n;
}

/* A kit holding track t's settings: an identical one, else a free one; its uses go up. -> its number, -1 all full. */
static int32_t kit_take(int32_t t)
{
    int32_t free_k = -1;
    for (int32_t k = 0; k < MAX_KITS; k++) {
        if (mt_store.refs[k] && kit_same(&mt_store.kit[k], t)) {
            mt_store.refs[k]++;
            return k;
        }
        if (!mt_store.refs[k] && free_k < 0)
            free_k = k;
    }
    if (free_k < 0)
        return -1;
    kit_put(&mt_store.kit[free_k], t);
    mt_store.refs[free_k] = 1;
    kits_trim();
    return free_k;
}

static void kit_drop(int32_t k)
{
    if (k >= 0 && k < MAX_KITS && mt_store.refs[k]) {
        mt_store.refs[k]--;
        kits_trim();
    }
}

static int32_t pin_find(int32_t key)
{
    for (int32_t i = 0; i < mt_store.npins; i++)
        if ((mt_store.pins[i] & 0x1ff) == key)
            return i;
    return -1;
}

static void pin_drop(int32_t i)
{
    kit_drop(mt_store.pins[i] >> 12);
    for (int32_t j = i + 1; j < mt_store.npins; j++)
        mt_store.pins[j - 1] = mt_store.pins[j];
    mt_store.npins--;
}

static void pin_set(int32_t pattern, int32_t t, int32_t kit)
{
    int32_t key = (pattern << 2) | t, i = pin_find(key);
    if (i >= 0) {
        if (kit >= 0 && (mt_store.pins[i] >> 12) == kit)
            return;
        pin_drop(i);
    }
    if (kit < 0 || kit >= MAX_KITS)
        return;
    if (mt_store.npins >= MAX_PINS) {
        pin_drop(0);
        say("PINS FULL", 0, 0);
    }
    mt_store.refs[kit]++;
    mt_store.pins[mt_store.npins++] = (uint16_t)(key | (kit << 12));
    kits_trim();
}

static int32_t lane_value(int32_t t)
{
    return LV_SET | (((mt.enabled >> t) & 1) ? LV_ON : 0) | ((mt_kit_of[t] & 0xf) << LV_KIT_SHIFT) | mt.mutes[t];
}

static int32_t pattern_index(void)
{
    uint32_t idx = (uint32_t)(fw_pattern - fw_patterns) / PATTERN_SIZE;
    return idx < MT_PATTERNS ? (int32_t)idx : -1;
}

/* Keep mt on the playing pattern: when it changed, each track's settings come from the pattern's lane value; a track
 * without any is off, with the default kit, until a setting is changed there. The UI tick and the sequencer's stages
 * (interrupt level: reads only). -> 1 when it changed. */
static int32_t pattern_follow(void)
{
    int32_t idx = pattern_index();
    uint8_t unset = 0;
    if (idx < 0 || idx == mt_cur_pat)
        return 0;
    for (int32_t t = 0; t < MT_TRACKS; t++) {
        int32_t v = core_lane_track(MT_LANE_ID, MT_FIRST + t), k = (v >> LV_KIT_SHIFT) & 0xf;
        if (v < 0 || !(v & LV_SET) || k >= MAX_KITS || !mt_store.refs[k]) {
            unset |= (uint8_t)(1u << t);
            track_defaults(t);
            mt_kit_of[t] = -1;
            continue;
        }
        mt.enabled = (uint8_t)((mt.enabled & ~(1u << t)) | ((v & LV_ON) ? 1u << t : 0));
        mt.mutes[t] = (uint8_t)(v & 0xff);
        mt_kit_of[t] = (int8_t)k;
        kit_get(&mt_store.kit[k], t);
    }
    mt_unset = unset;
    mt_cur_pat = idx;
    return 1;
}

/* A setting of track changed in mt: the playing pattern keeps it (a kit edited in place when only this pattern track
 * uses it, else copied; an identical one shared), then the sequencer prepares its first step again. The UI task. */
static void rearm(int32_t track)
{
    int32_t t = track - MT_FIRST, k;
    if (t < 0 || t >= MT_TRACKS)
        return;
    if (mt_cur_pat >= 0 && mt_cur_pat == pattern_index()) {
        if ((mt_unset >> t) & 1) {      /* its first setting */
            k = kit_take(t);
            if (k < 0) {
                say("KIT MEM FULL", 0, 0);
                sq_rearm(1u << track);
                return;
            }
            mt_kit_of[t] = (int8_t)k;
            mt_unset &= (uint8_t)~(1u << t);
        } else {
            k = mt_kit_of[t];
            if (k < 0 || k >= MAX_KITS || !kit_same(&mt_store.kit[k], t)) {
                int32_t same = -1;
                for (int32_t m = 0; m < MAX_KITS; m++)
                    if (m != k && mt_store.refs[m] && kit_same(&mt_store.kit[m], t)) {
                        same = m;
                        break;
                    }
                if (same >= 0) {
                    kit_drop(k);
                    mt_store.refs[same]++;
                    mt_kit_of[t] = (int8_t)same;
                } else if (k >= 0 && k < MAX_KITS && mt_store.refs[k] == 1) {
                    kit_put(&mt_store.kit[k], t);
                } else {
                    int32_t n = kit_take(t);
                    if (n < 0) {
                        if (k >= 0 && k < MAX_KITS)
                            kit_get(&mt_store.kit[k], t);
                        say("KIT MEM FULL", 0, 0);
                    } else {
                        kit_drop(k);
                        mt_kit_of[t] = (int8_t)n;
                    }
                }
            }
        }
        core_lane_set(MT_LANE_ID, track, -1, lane_value(t));
    }
    sq_rearm(1u << track);
}

/* ---- the MIDI out --------------------------------------------------------------------------------------------- */
/* A MIDI track's channel (0-15), or -1 when its CHAN is off. */
static int32_t midi_channel(int32_t track)
{
    int32_t m = track - MT_FIRST, ch;
    if (!(*(volatile uint32_t *)(MIDI_TRACK_ON + 4 * (186 + m)) & 1))
        return -1;
    ch = *(volatile int8_t *)(MIDI_TRACK_STATE + MIDI_TRACK_STRIDE * m + MIDI_TRACK_CHAN);
    return ch >= 0 && ch < 16 ? ch : -1;
}

/* The channel a lane sends on (0-15): its own, else the track's; -1 when the track's CHAN is off. */
static int32_t lane_channel(int32_t track, int32_t lane)
{
    int32_t ch = midi_channel(track), c = mt.chan[track - MT_FIRST][lane];
    if (ch < 0)
        return -1;
    return c ? c - 1 : ch;
}

/* ---- the steps ------------------------------------------------------------------------------------------------ */
static void *track_obj(int32_t track)
{
    uint8_t *first = fw_project + TRACK_OBJ_FIRST + TRACK_OBJ_STRIDE * track;
    uint8_t *want = fw_pattern + TRACK_DATA_SIZE * track;
    uint32_t idx = (uint32_t)(fw_pattern - fw_patterns) / PATTERN_SIZE;
    uint8_t *obj;
    if (idx < TRACK_OBJ_SETS) {
        obj = first + TRACK_OBJ_SET_STEP * idx;
        if (*(void *const *)obj == *(void *const *)first && *(uint8_t *const volatile *)(obj + TRACK_OBJ_DATA) == want)
            return obj;
    }
    for (int32_t k = 0; k < TRACK_OBJ_SETS; k++) {
        obj = first + TRACK_OBJ_SET_STEP * k;
        if (*(void *const *)obj == *(void *const *)first && *(uint8_t *const volatile *)(obj + TRACK_OBJ_DATA) == want)
            return obj;
    }
    return first;
}

static uint8_t *track_data(void *obj)
{
    void *const *vt = *(void *const *const *)obj;
    return (uint8_t *)((uint32_t (*)(void *))vt[10])(obj);
}

static int32_t track_len(int32_t track)
{
    struct sq_track info;
    if (sq_track_info(track, &info, sizeof info) < 0 || info.len < 1)
        return 16;
    return info.len > 64 ? 64 : info.len;
}

/* The pitch lane plays on step (0: it rests, or the step has no trig). */
static int32_t lane_pitch(const uint8_t *data, int32_t step, int32_t lane)
{
    uint8_t p;
    if (!data || step < 0 || step > 63 || !(*(const volatile uint16_t *)(data + 2 * step) & FW_STEP_TRIG))
        return 0;
    p = data[TRACK_SLOTS + 8 * step + lane];
    return p > 127 ? 0 : p;
}

volatile int32_t mt_step_edits;         /* steps written, for the tests */

/* Lane plays pitch on step (1-127), or rests (0). A step that gets its first lane gets a trig, its other slots cleared
 * (they may hold an old chord); a step left with none loses its trig, as the stock's trig key would take it. */
static void set_lane_pitch(int32_t track, int32_t step, int32_t lane, int32_t pitch)
{
    void *obj = track_obj(track);
    uint8_t *data = track_data(obj);
    int32_t any = 0;
    if (!data || step < 0 || step > 63)
        return;
    if (!(*(volatile uint16_t *)(data + 2 * step) & FW_STEP_TRIG)) {
        if (!pitch)
            return;
        FW_TRIG_SET(obj, step, FW_STEP_TRIG, 1);
        for (int32_t k = 0; k < MT_LANES; k++)
            FW_STEP_NOTE(obj, step, k == lane ? pitch : 0, k);
    } else {
        FW_STEP_NOTE(obj, step, pitch, lane);
        for (int32_t k = 0; k < MT_LANES; k++)
            if (lane_pitch(data, step, k))
                any = 1;
        if (!any) {
            FW_TRIG_SET(obj, step, FW_STEP_TRIG, 0);
            FW_TRIG_SET(obj, step, 2, 0);
        }
    }
    mt_step_edits++;
}

/* ---- recording state ------------------------------------------------------------------------------------------ */
static int32_t rec_flag(int32_t at)
{
    uint8_t *rec = FW_REC_OBJ;
    return rec && rec[REC_GRID_ON] && rec[at];
}

static int32_t grid_recording(void)
{
    return rec_flag(REC_GRID);
}

static int32_t any_recording(void)
{
    return rec_flag(REC_GRID) || rec_flag(REC_LIVE) || rec_flag(REC_STEP);
}

static int32_t live_recording(void)
{
    uint8_t *rec = FW_REC_OBJ;
    return rec && rec[REC_LIVE] && fw_transport == 1;
}

static int32_t keyboard_mode(void)
{
    return rec_flag(REC_KEYBOARD);
}

static int32_t grid_page(int32_t track)
{
    int32_t p = FW_GRID_PAGE, pages = (track_len(track) + 15) / 16;
    return p >= 0 && p < pages ? p : 0;
}

/* ---- the sequencer -------------------------------------------------------------------------------------------- */
/* Each track's last fired steps (the trig stage), for the step a live note belongs to and the running light. */
struct mt_fire {
    volatile int32_t step, prev_step;
    volatile uint32_t time, prev_time;
};
static struct mt_fire mt_fire[MT_TRACKS];
static volatile uint8_t mt_seq_next[MT_TRACKS], mt_seq_hits[MT_TRACKS];   /* lanes fired / now playing, for the strip */

/* What each fired step plays, for routing the notes the MIDI engine sends when it plays (a step is fired one step
 * before it plays, and micro timing moves it either way): the last two fired steps' lane pitches, and the lanes whose
 * note on hasn't gone out yet. A note on takes the older step's lane with its pitch first, then the newer's. */
struct mt_map {
    uint8_t pitch[MT_LANES];
    uint8_t riders[MT_LANES];           /* bit per lane: lanes on the same pitch, riding on this lane's note */
    volatile uint8_t pending;
};
static struct mt_map mt_map[MT_TRACKS][2];
static volatile uint8_t mt_map_new[MT_TRACKS];

/* The routed notes sounding (note on sent, note off not yet): per track and lane, the pitch and channel, so the note
 * off goes where its note on went, whatever changed since; STOP ends any left (stop_routed). */
static volatile uint8_t mt_on[MT_TRACKS];
static uint8_t mt_on_pitch[MT_TRACKS][MT_LANES], mt_on_chan[MT_TRACKS][MT_LANES];
static uint8_t mt_on_riders[MT_TRACKS][MT_LANES];      /* the riders sounding with each lane's note */
volatile int32_t mt_routed_count;       /* for the tests */

/* Notes Multitrack sends itself, at a timeline time (0.2): the riders on a shared pitch (queued by mt_seq_midi, to go
 * at once) and the lanes it plays on their own playheads (queued by mt_gen_trig, a step ahead). Slots 0-15 are the
 * riders', 16-63 the lanes', so each range has one writer (two interrupts); a slot is written, then marked waiting,
 * and only the task frees it. The render (ev_render_params, about 1500 times a second) wakes Multitrack's task when
 * one is due; the task sends it through the port switch (MIDI isn't sent from inside the engine's interrupt). A note
 * and its note off share an id: a note off is sent only while its note is the one sounding on that channel and pitch,
 * so a later note on the same pitch isn't cut by an earlier note's off; and a lane is mono: its new note ends the one
 * before. As Drum Mode 0.11's note queue (github.com/morriess/Digitone-Drum-Mode). */
struct mt_rev {
    volatile uint8_t state;             /* 0 free, 1 waiting */
    int8_t channel;
    uint8_t note, vel;                  /* vel 0: the note off */
    int8_t track, lane;                 /* a lane's note (track 0-3), or -1: a rider */
    uint8_t id, pad;
    uint32_t time;
};
#define RQ_RIDERS       16
#define RQ_ALL          64
static struct mt_rev mt_rq[RQ_ALL];
extern int mt_os_task_create(void *tcb, void (*fn)(void), int prio, void *stack, int size);
extern void mt_os_task_start(void *tcb);
extern void mt_os_sem_init(void *sem, int count);
extern void mt_os_sem_pend(void *sem);
extern void mt_os_sem_post(void *sem);
static uint32_t mt_tcb[32], mt_stack[1024], mt_sem[4];
static volatile int32_t mt_task_on, mt_task_woken;
volatile int32_t mt_rider_count;        /* rider notes sent, for the tests */
volatile int32_t mt_lane_sent;          /* lane notes sent, for the tests */
static uint8_t mt_cur_id[16][128];      /* the task's: the id of the note sounding on each channel and pitch, 0 none */
static uint8_t mt_lane_id[MT_TRACKS][MT_LANES], mt_lane_ch[MT_TRACKS][MT_LANES], mt_lane_note[MT_TRACKS][MT_LANES];
static volatile uint8_t mt_next_id[2];  /* per writer */

static void rq_put(int32_t from, int32_t to, uint32_t time, int32_t channel, int32_t note, int32_t vel,
                   int32_t track, int32_t lane, int32_t id)
{
    for (int32_t i = from; i < to; i++)
        if (!mt_rq[i].state) {
            struct mt_rev *e = &mt_rq[i];
            e->channel = (int8_t)channel;
            e->note = (uint8_t)note;
            e->vel = (uint8_t)vel;
            e->track = (int8_t)track;
            e->lane = (int8_t)lane;
            e->id = (uint8_t)id;
            e->time = time;
            e->state = 1;
            return;
        }
}

/* A rider's note on or off, now (id 0: its off always goes). */
static void send_put(int32_t channel, int32_t note, int32_t vel)
{
    rq_put(0, RQ_RIDERS, fw_timeline, channel, note, vel, -1, -1, 0);
}

static void send_off(int32_t ch, int32_t note)
{
    FW_MIDI_NOTE_OFF(ch, note);
    mt_cur_id[ch][note] = 0;
}

static void mt_task(void)
{
    for (;;) {
        mt_os_sem_pend(mt_sem);
        mt_task_woken = 0;
        for (int32_t i = 0; i < RQ_ALL; i++) {
            struct mt_rev *e = &mt_rq[i];
            int32_t ch = e->channel & 15, n = e->note & 127;
            if (!e->state)
                continue;
            if (fw_transport != 1 && e->vel && e->lane >= 0) {
                e->state = 0;           /* stopped: a lane's note still to come is dropped, its note off still goes */
                continue;
            }
            if (fw_transport == 1 && (int32_t)(fw_timeline - e->time) < 0)
                continue;
            if (e->vel) {
                if (e->lane >= 0) {     /* a lane is mono: its note before ends */
                    int32_t t = e->track, l = e->lane, pc = mt_lane_ch[t][l], pn = mt_lane_note[t][l];
                    if (mt_lane_id[t][l] && mt_cur_id[pc][pn] == mt_lane_id[t][l])
                        send_off(pc, pn);
                    mt_lane_id[t][l] = e->id;
                    mt_lane_ch[t][l] = (uint8_t)ch;
                    mt_lane_note[t][l] = (uint8_t)n;
                    mt_seq_hits[t] |= (uint8_t)(1u << l);
                    mt_lane_sent++;
                } else
                    mt_rider_count++;
                if (mt_cur_id[ch][n])
                    send_off(ch, n);    /* the same pitch still sounding on this channel: ended first */
                FW_MIDI_NOTE_ON(ch, n, e->vel);
                mt_cur_id[ch][n] = e->id ? e->id : 0xff;
            } else {
                if (!e->id || mt_cur_id[ch][n] == e->id)
                    send_off(ch, n);
                if (e->lane >= 0 && mt_lane_id[e->track][e->lane] == e->id)
                    mt_lane_id[e->track][e->lane] = 0;
                if (e->lane < 0)
                    mt_rider_count++;
            }
            e->state = 0;
        }
    }
}

/* ev_render_params, interrupt level: wake the task when a note is due (or the transport stopped with notes left). */
void mt_render(int16_t *words)
{
    (void)words;
    if (!mt_task_on || mt_task_woken)
        return;
    for (int32_t i = 0; i < RQ_ALL; i++)
        if (mt_rq[i].state && (fw_transport != 1 || (int32_t)(fw_timeline - mt_rq[i].time) >= 0)) {
            mt_task_woken = 1;
            mt_os_sem_post(mt_sem);
            return;
        }
}

static void task_start(void)
{
    if (mt_task_on)
        return;
    mt_os_sem_init(mt_sem, 0);
    mt_task_on = 1;
    mt_os_task_create(mt_tcb, mt_task, 1, mt_stack, sizeof mt_stack);
    mt_os_task_start(mt_tcb);
}

/* ---- 0.2: lanes on their own playheads -------------------------------------------------------------------------
 * A lane with a length of its own (shorter than its track's) or a speed other than 1X is left out of the stock's chord
 * (mt_fire_notes) and played by Multitrack: at each step the sequencer fires, the lane's steps that fall in the step
 * about to play are queued at their times, with the stock's timing rules applied as the stock would to a track:
 * - the step grid: the track's steps since PLAY (n) and their length D (the sequencer fires on the grid, one step
 *   ahead; D measured between fires, 1/16 until there are two); a lane at speed p/q has steps of D q/p, lane step j at
 *   track step j q/p, and plays its step j mod its length;
 * - swing: the pattern's SWING (50-80 %) delays the lane's odd steps by (swing - 50) / 50 of its step, as the stock
 *   delays a track's odd steps;
 * - micro timing: the micro timing on the lane's own step (1/384 of a bar, 24 to a 16th) moves its note by that part of
 *   its step;
 * - length: the track's LEN (TRIG page), in the lane's steps (no per-step LEN locks; up to 16 steps).
 * Trig conditions and probability aren't applied to these lanes (0.2). Found in OS 1.44 with digiemu: the swing is
 * the byte SWING_ADDR (swing - 50); a MIDI step's micro timing the signed byte at its track's data + 256 + step; the
 * track's LEN the byte at its data + 962, an index into Elektron's length table (mt_len16). */
#define SWING_ADDR      ((volatile uint8_t *)0x4055a930)
#define TRACK_MICRO     256
#define TRACK_LEN       962
#define LEN_INF         127
static volatile int32_t mt_n[MT_TRACKS] = { -1, -1, -1, -1 };  /* the track's steps since PLAY, -1 stopped */
static uint32_t mt_step_d[MT_TRACKS] = { TIMELINE_16TH, TIMELINE_16TH, TIMELINE_16TH, TIMELINE_16TH };
static uint32_t mt_g0[MT_TRACKS];       /* when step 0 played */
static volatile uint8_t mt_lane_k[MT_TRACKS][MT_LANES];        /* each own lane's step last queued, for the LEDs */
volatile int32_t mt_lane_queued;        /* for the tests */

/* A length index (the TRIG page's LEN) in 16ths of a step: 0.125 to 2 by 1/16, to 4 by 1/8, ... to 128 by 4. */
static uint32_t mt_len16(int32_t v)
{
    static const uint8_t seg_start[7] = { 0, 31, 47, 63, 79, 95, 111 };
    static const uint16_t base16[7] = { 2, 34, 68, 136, 272, 544, 1088 };    /* each segment's first, in 1/16 */
    static const uint8_t inc16[7] = { 1, 2, 4, 8, 16, 32, 64 };
    int32_t s = 6;
    if (v < 0)
        v = 0;
    if (v >= LEN_INF)
        return 16 * 16;                 /* INF: held, up to 16 steps (a lane's next note ends it sooner) */
    while (s > 0 && v < seg_start[s])
        s--;
    return base16[s] + inc16[s] * (uint32_t)(v - seg_start[s]);
}

static int32_t own_lane(int32_t t, int32_t lane, int32_t tlen)
{
    return (mt.len[t][lane] && mt.len[t][lane] < tlen) || mt.speed[t][lane] != SPEED_1X;
}

static void queue_lanes(int32_t track, int32_t n, uint32_t g, uint32_t d)
{
    int32_t t = track - MT_FIRST, tlen = track_len(track), swing = *SWING_ADDR;
    const uint8_t *data = fw_pattern + TRACK_DATA_SIZE * track;
    uint32_t len16 = mt_len16(data[TRACK_LEN]);
    if (swing > 30)
        swing = 0;
    for (int32_t l = 0; l < MT_LANES; l++) {
        int32_t p, q, len, j, jend, ch;
        uint32_t dl, gate;
        if (!own_lane(t, l, tlen) || ((mt.mutes[t] >> l) & 1) || (ch = lane_channel(track, l)) < 0)
            continue;
        p = mt_speed_p[mt.speed[t][l]];
        q = mt_speed_q[mt.speed[t][l]];
        len = mt.len[t][l] ? mt.len[t][l] : tlen;
        dl = d * (uint32_t)q / (uint32_t)p;
        gate = dl / 16 * (len16 > 256 ? 256 : len16);
        if (gate < dl / 16)
            gate = dl / 16;
        for (j = (n * p + q - 1) / q, jend = ((n + 1) * p + q - 1) / q; j < jend; j++) {
            int32_t k = j % len, pitch = lane_pitch(data, k, l), off;
            uint32_t at;
            if (!pitch)
                continue;
            off = (int32_t)((uint32_t)(j * q - n * p) * d / (uint32_t)p);
            if (j & 1)
                off += (int32_t)(dl / 50 * (uint32_t)swing);
            off += (int8_t)data[TRACK_MICRO + k] * (int32_t)(dl / 24);
            at = g + (uint32_t)off;
            if ((int32_t)(at - fw_timeline) < 0)
                at = fw_timeline;       /* early micro timing on PLAY's first step: as soon as can be */
            {
                uint8_t id = (uint8_t)(mt_next_id[1] + 1);
                if (!id)
                    id = 1;             /* 0 is the riders' */
                mt_next_id[1] = id;
                rq_put(RQ_RIDERS, RQ_ALL, at, ch, pitch, mt.vel[t][l], t, l, id);
                rq_put(RQ_RIDERS, RQ_ALL, at + gate, ch, pitch, 0, t, l, id);
            }
            mt_lane_k[t][l] = (uint8_t)k;
            mt_lane_queued++;
        }
    }
}

/* seq-events' trig stage, interrupt level (every step the sequencer fires): the fired step and its time; on a
 * Multitrack track playing, its own lanes' notes for the step about to play. */
void mt_gen_trig(int32_t track, int32_t step, int32_t first, uint32_t *trig)
{
    struct mt_fire *f;
    int32_t t = track - MT_FIRST;
    uint32_t now = fw_timeline;
    (void)trig;
    if (!first || t < 0 || t >= MT_TRACKS)
        return;
    pattern_follow();
    f = &mt_fire[t];
    f->prev_step = f->step;
    f->prev_time = f->time;
    f->time = now;
    f->step = step;
    mt_seq_hits[t] |= mt_seq_next[t];   /* the step fired before plays now */
    mt_seq_next[t] = 0;
    if (fw_transport != 1)
        return;
    {
        int32_t n = mt_n[t];
        uint32_t g;
        if (n < 0) {                    /* the first fire with the transport running */
            if (step > 0) {             /* PLAY's own step was fired while stopped (measured: step 1 comes first)
                                         * and plays now: its lanes' notes too */
                mt_g0[t] = now - (uint32_t)(step - 1) * mt_step_d[t];
                if (mt_track(track))
                    queue_lanes(track, step - 1, now, mt_step_d[t]);
            }
            n = step;
            g = step == 0 ? now : now + mt_step_d[t];
        } else {
            uint32_t dd = now - f->prev_time;
            n++;
            if (n >= 2 && dd > TIMELINE_16TH / 16 && dd < TIMELINE_16TH * 16)
                mt_step_d[t] = dd;
            g = now + mt_step_d[t];
        }
        mt_n[t] = n;
        if (n == 0)
            mt_g0[t] = g;
        if (mt_track(track))
            queue_lanes(track, n, g, mt_step_d[t]);
    }
}

/* The step of a lane playing on its own playhead nearest to now, for live recording; -1 stopped. */
static int32_t own_hit_step(int32_t track, int32_t lane)
{
    int32_t t = track - MT_FIRST, tlen = track_len(track), len = mt.len[t][lane] ? mt.len[t][lane] : tlen, j;
    uint32_t dl = mt_step_d[t] * mt_speed_q[mt.speed[t][lane]] / mt_speed_p[mt.speed[t][lane]];
    if (mt_n[t] < 0 || fw_transport != 1 || !dl)
        return -1;
    j = (int32_t)((fw_timeline - mt_g0[t] + dl / 2) / dl);
    return j % len;
}

volatile int32_t mt_fired_steps;        /* for the tests */

/* The notes stage, interrupt level: on a Multitrack track the step plays its lanes' pitches (muted lanes left out; a
 * pitch already taken by a lane before it, too), as a chord: the first pitch, the others as intervals from it. */
void mt_fire_notes(int32_t track, int32_t step, int8_t notes[SQ_NOTES])
{
    int32_t t = track - MT_FIRST, n = 0, first = -1, tlen;
    const uint8_t *data;
    struct mt_map *map;
    uint8_t lanes = 0;
    pattern_follow();
    if (!mt_track(track))
        return;
    data = fw_pattern + TRACK_DATA_SIZE * track;
    tlen = track_len(track);
    mt_seq_next[t] = 0;
    mt_map_new[t] ^= 1;
    map = &mt_map[t][mt_map_new[t]];
    map->pending = 0;
    for (int32_t l = 0; l < MT_LANES; l++)
        map->riders[l] = 0;
    for (int32_t l = 0; l < MT_LANES; l++) {
        int32_t p = (step >= 0 && step < 64) ? data[TRACK_SLOTS + 8 * step + l] : 0, carrier = -1;
        map->pitch[l] = 0;
        if (p < 1 || p > 127 || ((mt.mutes[t] >> l) & 1) || own_lane(t, l, tlen))
            continue;                   /* muted, or on its own playhead (queue_lanes) */
        for (int32_t k = 0; k < l && carrier < 0; k++)
            if (((lanes >> k) & 1) && map->pitch[k] == p)
                carrier = k;
        if (carrier >= 0) {             /* the pitch is in the chord already: this lane rides on that lane's note */
            map->riders[carrier] |= (uint8_t)(1u << l);
            mt_seq_next[t] |= (uint8_t)(1u << l);
            continue;
        }
        map->pitch[l] = (uint8_t)p;
        lanes |= (uint8_t)(1u << l);
        if (first < 0) {
            first = p;
            notes[0] = (int8_t)p;
            n = 1;
        } else if (n < SQ_NOTES) {
            notes[n++] = (int8_t)(p - first);
        }
    }
    if (first < 0)
        notes[0] = -1;                  /* a trig with no lane: plays nothing */
    for (int32_t i = n ? n : 1; i < SQ_NOTES; i++)
        notes[i] = 0;
    map->pending = lanes;
    mt_seq_next[t] |= lanes;
    mt_fired_steps++;
}

/* The MIDI engine's messages (ev_seq_midi), interrupt level, before they're queued: a Multitrack track's note on or
 * off gets its lane's channel, and a note on its lane's velocity, changed in place (the engine copies the message
 * after the handlers). */
int32_t mt_seq_midi(const uint8_t *msg, int32_t len, int32_t buffer)
{
    uint8_t *m = (uint8_t *)msg;
    int32_t st, ch, on;
    (void)buffer;
    if (len < 3)
        return 0;
    st = m[0] & 0xf0;
    if (st != 0x90 && st != 0x80)
        return 0;
    ch = m[0] & 0x0f;
    on = st == 0x90 && m[2];
    for (int32_t t = 0; t < MT_TRACKS; t++) {
        int32_t track = MT_FIRST + t;
        if (!mt_track(track) || midi_channel(track) != ch)
            continue;
        if (!on) {
            for (int32_t l = 0; l < MT_LANES; l++)
                if (((mt_on[t] >> l) & 1) && mt_on_pitch[t][l] == m[1]) {
                    uint8_t riders = mt_on_riders[t][l];
                    m[0] = (uint8_t)(st | mt_on_chan[t][l]);
                    mt_on[t] &= (uint8_t)~(1u << l);
                    mt_on_riders[t][l] = 0;
                    for (int32_t r = 0; r < MT_LANES && riders; r++)
                        if ((riders >> r) & 1) {    /* the riders end with it */
                            riders &= (uint8_t)~(1u << r);
                            if ((mt_on[t] >> r) & 1) {
                                mt_on[t] &= (uint8_t)~(1u << r);
                                send_put(mt_on_chan[t][r], mt_on_pitch[t][r], 0);
                            }
                        }
                    return 0;
                }
            continue;
        }
        for (int32_t age = 0; age < 2; age++) {
            struct mt_map *map = &mt_map[t][mt_map_new[t] ^ (age ? 0 : 1)];    /* the older first */
            for (int32_t l = 0; l < MT_LANES; l++) {
                int32_t lch;
                if (!((map->pending >> l) & 1) || map->pitch[l] != m[1])
                    continue;
                map->pending &= (uint8_t)~(1u << l);
                lch = mt.chan[t][l] ? mt.chan[t][l] - 1 : ch;
                m[0] = (uint8_t)(st | lch);
                m[2] = mt.vel[t][l];
                mt_on_pitch[t][l] = m[1];
                mt_on_chan[t][l] = (uint8_t)lch;
                mt_on[t] |= (uint8_t)(1u << l);
                mt_on_riders[t][l] = 0;
                mt_routed_count++;
                for (int32_t r = 0; r < MT_LANES; r++) {
                    int32_t rch;
                    if (!((map->riders[l] >> r) & 1))
                        continue;
                    rch = mt.chan[t][r] ? mt.chan[t][r] - 1 : ch;
                    if (rch == lch)
                        continue;       /* the same pitch on the same channel: one note, already playing */
                    if ((mt_on[t] >> r) & 1)
                        send_put(mt_on_chan[t][r], mt_on_pitch[t][r], 0);   /* its note before, if still on */
                    send_put(rch, m[1], mt.vel[t][r]);
                    mt_on_pitch[t][r] = m[1];
                    mt_on_chan[t][r] = (uint8_t)rch;
                    mt_on[t] |= (uint8_t)(1u << r);
                    mt_on_riders[t][l] |= (uint8_t)(1u << r);
                }
                return 0;
            }
        }
    }
    return 0;
}

/* The UI tick: stopped, the routed notes still sounding get their note off (the stock's All Sound Off at STOP goes to
 * the tracks' own channels only). The fired steps' maps stay: the sequencer fires step 1 at STOP, ahead, and PLAY
 * plays it (measured in digiemu: clearing them here sent PLAY's first notes on the track's channel). */
static void stop_routed(void)
{
    if (fw_transport == 1)
        return;
    for (int32_t t = 0; t < MT_TRACKS; t++)
        mt_n[t] = -1;                   /* 0.2: the playheads start over at PLAY */
    for (int32_t t = 0; t < MT_TRACKS; t++) {
        for (int32_t l = 0; l < MT_LANES && mt_on[t]; l++)
            if ((mt_on[t] >> l) & 1) {
                mt_on[t] &= (uint8_t)~(1u << l);
                mt_on_riders[t][l] = 0;
                FW_MIDI_NOTE_OFF(mt_on_chan[t][l], mt_on_pitch[t][l]);
            }
    }
}

/* The step a note played now belongs to: the nearest to the one playing. The last fired step S plays LEAD_STEPS
 * steps after its fire, so the playing position is S - LEAD_STEPS + (now - fire) / length. */
static int32_t hit_step(int32_t track)
{
    struct mt_fire *f = &mt_fire[track - MT_FIRST];
    int32_t s = f->step, len = track_len(track), k, x;
    uint32_t d = TIMELINE_16TH;
    if (s < 0)
        return -1;
    if (f->prev_step >= 0 && (f->prev_step + 1) % len == s) {
        uint32_t dd = f->time - f->prev_time;
        if (dd > TIMELINE_16TH / 8 && dd < TIMELINE_16TH * 16)
            d = dd;
    }
    x = (int32_t)(fw_timeline - f->time) - (int32_t)(LEAD_STEPS * d) + (int32_t)(d / 2);
    k = x >= 0 ? x / (int32_t)d : -((-x + (int32_t)d - 1) / (int32_t)d);
    s = (s + k) % len;
    return s < 0 ? s + len : s;
}

/* The running light, as the stock's playhead: the playing step's key, one key per step. */
static struct { int32_t step; } mt_clock[MT_TRACKS];
volatile int32_t mt_run_key = -1;

static int32_t run_key(int32_t track)
{
    int32_t t = track - MT_FIRST, s, len, pos;
    uint32_t last = sq_clock[track].last;
    if (fw_transport != 1 || last == SQ_CLOCK_NONE)
        return -1;
    mt_clock[t].step = s = (int32_t)last;
    len = track_len(track);
    pos = (s - LEAD_STEPS) % len;
    if (pos < 0)
        pos += len;
    return pos % 16;
}

/* ---- live notes ----------------------------------------------------------------------------------------------- */
/* What each sounding live note went out on, so its release ends it there: per track, per note, the channel or -1. */
static int8_t mt_live_chan[MT_TRACKS][128];
static uint8_t mt_live_lane[MT_TRACKS][128];
static uint8_t mt_flash[MT_TRACKS][MT_LANES];
static uint8_t mt_held_lanes[MT_TRACKS];   /* bit per lane: a live note or a lane key sounding */
volatile int32_t mt_rec_count;          /* notes recorded live, for the tests */

static void note_start(int32_t track, int32_t lane, int32_t note)
{
    int32_t t = track - MT_FIRST, ch = lane_channel(track, lane);
    if (note < 0 || note > 127)
        return;
    if (mt_live_chan[t][note] >= 0)
        FW_MIDI_NOTE_OFF(mt_live_chan[t][note], note);
    if (ch >= 0)
        FW_MIDI_NOTE_ON(ch, note, mt.vel[t][lane]);
    mt_live_chan[t][note] = (int8_t)ch;
    mt_live_lane[t][note] = (uint8_t)lane;
    mt_held_lanes[t] |= (uint8_t)(1u << lane);
    mt_flash[t][lane] = FLASH_TICKS;
    mt_dirty = 1;
}

static void note_stop(int32_t track, int32_t note)
{
    int32_t t = track - MT_FIRST;
    if (note < 0 || note > 127)
        return;
    if (mt_live_chan[t][note] >= 0)
        FW_MIDI_NOTE_OFF(mt_live_chan[t][note], note);
    mt_live_chan[t][note] = -1;
    mt_held_lanes[t] &= (uint8_t)~(1u << mt_live_lane[t][note]);
    mt_dirty = 1;
}

static void release_track(int32_t track)
{
    int32_t t = track - MT_FIRST;
    for (int32_t n = 0; n < 128; n++)
        if (mt_live_chan[t][n] >= 0)
            note_stop(track, n);
    mt_held_lanes[t] = 0;
}

/* ev_live_note: KEYBOARD mode's trig keys and MIDI in on a Multitrack track play the selected lane on its channel, at
 * its velocity; KEYBOARD mode's keys are recorded into that lane in LIVE RECORDING. Taken, so the stock neither plays
 * nor records them. The UI task (keys) or the MIDI task. */
int32_t mt_live_note(int32_t track, int32_t note, int32_t vel, int32_t on, int32_t source)
{
    int32_t t = track - MT_FIRST, lane, step;
    (void)vel;
    if (!mt_track(track))
        return 0;
    if (!on) {
        note_stop(track, note);
        return 1;
    }
    lane = selected_lane(t);
    note_start(track, lane, note);
    if (note >= 1 && note <= 127)
        mt_pen[t][lane] = (uint8_t)note;
    if ((source == 0x40 || source == 0x80) && live_recording()
        && (step = own_lane(t, lane, track_len(track)) ? own_hit_step(track, lane) : hit_step(track)) >= 0) {
        set_lane_pitch(track, step, lane, note);
        mt_rec_count++;
    }
    return 1;
}

/* ---- the project ---------------------------------------------------------------------------------------------- */
static void store_reset(void)
{
    fw_memset(&mt_store, 0, sizeof mt_store);
    mt_store.version = STORE_VERSION;
    kits_trim();
}

void mt_boot(void)
{
    for (int32_t t = 0; t < MT_TRACKS; t++) {
        mt_fire[t].step = mt_fire[t].prev_step = -1;
        mt_kit_of[t] = -1;
        track_defaults(t);
        for (int32_t l = 0; l < MT_LANES; l++)
            mt_pen[t][l] = PEN_DEFAULT;
        for (int32_t n = 0; n < 128; n++)
            mt_live_chan[t][n] = -1;
    }
    if (mt_store.version != STORE_VERSION)
        store_reset();
}

/* After every project load ("MTRK"): its kits and selected lanes; none: no kits. Each pattern's on/off, mutes and kit
 * come back with the pattern (core's lanes): the next pattern_follow reads them. The engine task. */
static void mt_loaded(int32_t found)
{
    mt_cur_pat = -1;
    mt_unset = 0;
    for (int32_t t = 0; t < MT_TRACKS; t++) {
        track_defaults(t);
        mt_kit_of[t] = -1;
    }
    if (!found || mt_store.version != STORE_VERSION || mt_store.nkits > MAX_KITS || mt_store.npins > MAX_PINS) {
        store_reset();
        return;
    }
    for (int32_t k = mt_store.nkits; k < MAX_KITS; k++)
        mt_store.refs[k] = 0;
    {
        int32_t n = 0;
        for (int32_t i = 0; i < mt_store.npins; i++)
            if ((mt_store.pins[i] >> 12) < mt_store.nkits)
                mt_store.pins[n++] = mt_store.pins[i];
        mt_store.npins = (uint8_t)n;
    }
}

const struct core_projdata mt_projdata = { 0x4d54524bu /* "MTRK" */, CORE_PROJDATA_VARIABLE | sizeof mt_store,
                                           &mt_store, mt_loaded };

/* ---- the MULTITRACK page -------------------------------------------------------------------------------------- */
/* Mod page 28 (Drum Mode has 27, core 30), after the MIDI tracks' LFO page: LFO steps to it. It shows Lane Channels;
 * LFO pressed there shows Lane Velocity on the same page, and pressed again goes on to the stock's next page. Its knob
 * boxes are empty: Multitrack draws the 8 lanes over them and takes the knobs while it's shown. */
struct core_page mt_page = { 28, PAGE_MIDI_LFO, "MULTI", "Lane Channels", { 0 }, 0, 0, 0 };
static int32_t mt_page_view;            /* 0 Lane Channels, 1 Lane Velocity, 2 Lane Length, 3 Lane Speed */
static const char *const mt_view_titles[4] = { "Lane Channels", "Lane Velocity", "Lane Length", "Lane Speed" };
static int32_t mt_lfo_taken;
static void *mt_brain;
static int32_t mt_page_acc[8];

/* The page index shown, or -1 (the Brain's view stack, its page manager, the key view's list at its place). */
static int32_t shown_page_idx(void)
{
    uint8_t *b = mt_brain, *top, *mgr, *v;
    int32_t *beg, *end, cur;
    if (!b)
        return -1;
    top = *(uint8_t **)(b + 0x54);
    if (!top || top != *(uint8_t **)(b + 0x5c))
        return -1;
    mgr = *(uint8_t **)(top + 8);
    if (!mgr || !(v = *(uint8_t **)(mgr + 0xc0)))
        return -1;
    beg = *(int32_t **)(v + 124);
    end = *(int32_t **)(v + 128);
    cur = *(int32_t *)(v + 144);
    if (!beg || cur < 0 || beg + cur >= end)
        return -1;
    return beg[cur];
}

/* 1 Lane Channels, 2 Lane Velocity, 3 Lane Length, 4 Lane Speed; 0 the page isn't shown. */
static int32_t multi_page(void)
{
    int32_t idx = shown_page_idx();
    if (idx < 0)
        return 0;
    if (idx != mt_page.idx) {
        mt_page_view = 0;
        mt_page.title = mt_view_titles[0];
        return 0;
    }
    return mt_page_view + 1;
}

static void page_turn(int32_t page, int32_t enc, int32_t counts)
{
    int32_t track = fw_active_track, t = track - MT_FIRST, lane = enc - 1, steps = 0;
    int32_t *acc = &mt_page_acc[lane];
    *acc += counts;
    while (*acc >= COUNTS) {
        *acc -= COUNTS;
        steps++;
    }
    while (*acc <= -COUNTS) {
        *acc += COUNTS;
        steps--;
    }
    if (!steps)
        return;
    if (page == 1) {
        int32_t c = mt.chan[t][lane] + steps;
        c = c < CHAN_TRK ? CHAN_TRK : c > CHAN_MAX ? CHAN_MAX : c;
        if (c == mt.chan[t][lane])
            return;
        release_track(track);           /* a held note ends on the channel it started on */
        mt.chan[t][lane] = (uint8_t)c;
    } else if (page == 2) {
        int32_t v = mt.vel[t][lane] + steps;
        mt.vel[t][lane] = (uint8_t)(v < 1 ? 1 : v > 127 ? 127 : v);
    } else if (page == 3) {             /* 0.2: 1 up to the track's length; the track's own length is TRK (0) */
        int32_t tl = track_len(track), v = (mt.len[t][lane] ? mt.len[t][lane] : tl) + steps;
        v = v < 1 ? 1 : v > tl ? tl : v;
        mt.len[t][lane] = (uint8_t)(v == tl ? 0 : v);
    } else {                            /* 0.2: a speed of mt_speeds */
        int32_t v = mt.speed[t][lane] + steps;
        mt.speed[t][lane] = (uint8_t)(v < 0 ? 0 : v >= SPEEDS ? SPEEDS - 1 : v);
    }
    rearm(track);
    mt_flash[t][lane] = FLASH_TICKS;
    mt_dirty = 1;
}

/* ---- the views on top ----------------------------------------------------------------------------------------- */
static int32_t top_view_is(uint32_t vtable)
{
    uint8_t *ms = *(uint8_t *const volatile *)MAIN_SCREEN_PP, *node, *v;
    if (!ms)
        return 0;
    node = *(uint8_t *const volatile *)(ms + 0x58);
    if (!node || node == ms + 0x54 || !(v = *(uint8_t *const volatile *)(node + 8)))
        return 0;
    return *(volatile uint32_t *)v == vtable;
}

static void *shown_view(void)
{
    uint8_t *ms = *(uint8_t *const volatile *)MAIN_SCREEN_PP, *head, *node, *v;
    if (!ms)
        return fw_view();
    head = ms + 0x54;
    node = *(uint8_t *const volatile *)(ms + 0x58);
    for (int32_t i = 0; i < 4 && node && node != head; i++) {
        v = *(uint8_t *const volatile *)(node + 8);
        if (!v || *(volatile uint32_t *)v != IDLE_VIEW_VTABLE)
            return v;
        node = *(uint8_t *const volatile *)(node + 4);
    }
    return 0;
}

static int32_t on_page(void)
{
    void *v = shown_view();
    return v && *(volatile uint32_t *)v == PAGE_VTABLE;
}

/* ---- keys ----------------------------------------------------------------------------------------------------- */
static uint32_t mt_taken;               /* bit k: trig key k's press was ours; its repeats and release are too */
static int8_t mt_key_note[KEY_STEPS];   /* the pen note a lane key sounds, -1 none */
static volatile uint32_t mt_stock, mt_grid_keys, mt_grid_long, mt_grid_remove;
static uint8_t mt_stock_age[KEY_STEPS];
static volatile int32_t mt_ptn_held, mt_bank_held, mt_trig_held;
static int32_t mt_last_key = -1;        /* the lane key held last: knob A picks its pen note */
static int32_t mt_enc_acc;
static int32_t mt_note_acc;
volatile int32_t mt_clip = -1, mt_paste_dst = -1;
static int32_t mt_paste_ticks, mt_reload_ticks;

static int32_t stock_keys(void)
{
    return mt_ptn_held || mt_bank_held || mt_stock || top_view_is(SELECT_VIEW_VTABLE) || top_view_is(SCALE_VIEW_VTABLE);
}

/* A trig key pressed in GRID RECORDING: the selected lane goes on that step of the shown page at its pen note if it
 * rests there; if it plays there, a quick tap takes it out on release (grid_remove), while a step held long or used
 * while held keeps it. -> 1 when the step has a trig the stock can see held. */
static int32_t grid_press(int32_t track, int32_t key)
{
    int32_t t = track - MT_FIRST, lane = selected_lane(t), step = 16 * grid_page(track) + key;
    uint8_t *data = track_data(track_obj(track));
    uint32_t bit = 1u << key;
    if (!data || step >= track_len(track))
        return 0;
    mt_grid_long &= ~bit;
    if (lane_pitch(data, step, lane))
        mt_grid_remove |= bit;
    else {
        set_lane_pitch(track, step, lane, mt_pen[t][lane]);
        mt_grid_remove &= ~bit;
        mt_flash[t][lane] = FLASH_TICKS;
    }
    mt_dirty = 1;
    return 1;
}

static void grid_remove(int32_t track, int32_t key)
{
    int32_t t = track - MT_FIRST, lane = selected_lane(t), step = 16 * grid_page(track) + key;
    uint8_t *data = track_data(track_obj(track));
    if (!data || step >= track_len(track) || !lane_pitch(data, step, lane))
        return;
    set_lane_pitch(track, step, lane, 0);
    mt_dirty = 1;
}

static void clip_copy(void);

int32_t mt_key(void *brain, void *ev)
{
    int32_t key = CORE_KEY_ID(ev);
    uint32_t flags = CORE_KEY_FLAGS(ev);
    int32_t up = (flags & CORE_KEY_UP) || !(flags & CORE_KEY_DOWN);
    int32_t k, track = fw_active_track, t = track - MT_FIRST;
    uint32_t bit;
    mt_brain = brain;

    if (key == KEY_TRIG) {
        mt_trig_held = !up;             /* watched, never taken */
        return 0;
    }
    if (key == KEY_LFO) {               /* Lane Channels -> Lane Velocity on the one page */
        if (mt_lfo_taken) {
            if (up)
                mt_lfo_taken = 0;
            return 1;
        }
        if (!up && !(flags & CORE_KEY_REPEAT) && !(flags & CORE_KEY_FUNC) && (k = multi_page()) >= 1 && k <= 3) {
            mt_page_view = k;           /* Channels -> Velocity -> Length -> Speed, then the stock's next page */
            mt_page.title = mt_view_titles[k];
            mt_lfo_taken = 1;
            mt_dirty = 1;
            return 1;
        }
        return 0;
    }
    if (key == KEY_PTN) {
        mt_ptn_held = !up;
        mt_dirty = 1;
    }
    if (key == KEY_BANK) {
        mt_bank_held = !up;
        mt_dirty = 1;
    }
    if (!up && !(flags & CORE_KEY_REPEAT) && (flags & CORE_KEY_FUNC) && !grid_recording()) {
        if (key == KEY_RECORD)          /* the stock copies the active pattern (watched) */
            clip_copy();
        else if (key == KEY_STOP && mt_clip >= 0) {
            mt_paste_dst = -1;          /* the stock pastes into the active pattern: checked a moment later */
            mt_paste_ticks = PASTE_TICKS;
        }
    }
    if (key < KEY_STEP1 || key >= KEY_STEP1 + KEY_STEPS) {
        if (mt_grid_keys && !up)
            mt_grid_long |= mt_grid_keys;
        return 0;
    }
    k = key - KEY_STEP1;
    bit = 1u << k;

    if ((mt_stock & bit) && !up && !(flags & CORE_KEY_REPEAT))
        mt_stock &= ~bit;
    if (mt_stock & bit) {               /* the stock's press: its repeats and release too */
        mt_stock_age[k] = 0;
        if (up)
            mt_stock &= ~bit;
        return 0;
    }
    if (mt_grid_keys & bit) {           /* a step held in GRID RECORDING */
        if (!up) {
            if (flags & CORE_KEY_REPEAT)
                mt_grid_long |= bit;
            return 0;
        }
        if (!(mt_grid_long & bit)) {    /* a quick tap: the stock must not take the step's trig away on release */
            uint8_t copy[32];
            for (int32_t i = 0; i < 32; i++)
                copy[i] = ((const uint8_t *)ev)[i];
            CORE_KEY_FLAGS(copy) = (flags & ~CORE_KEY_UP) | CORE_KEY_DOWN | CORE_KEY_REPEAT;
            fw_brain_key(brain, copy);
            if ((mt_grid_remove & bit) && mt_track(track))
                grid_remove(track, k);
        }
        mt_grid_keys &= ~bit;
        mt_grid_long &= ~bit;
        mt_grid_remove &= ~bit;
        return 0;
    }
    if (!up && !(mt_taken & bit) && stock_keys()) {
        mt_stock |= bit;                /* pattern/bank select, chains, the SCALE menu */
        mt_stock_age[k] = 0;
        return 0;
    }
    if (mt_taken & bit) {
        if (up) {
            if (mt_key_note[k] >= 0 && track >= MT_FIRST && track < MT_FIRST + MT_TRACKS)
                note_stop(track, mt_key_note[k]);
            mt_key_note[k] = -1;
            mt_taken &= ~bit;
            if (mt_last_key == k)
                mt_last_key = -1;
        }
        return 1;
    }
    if (up || (flags & CORE_KEY_REPEAT) || !mt_track(track))
        return 0;
    if (mt_trig_held && k < MT_LANES) { /* TRIG + 1-8: select the lane, silently */
        select_lane(t, k);
        mt_taken |= bit;
        mt_key_note[k] = -1;
        say("LANE %d", k + 1, 0);
        return 1;
    }
    if (grid_recording()) {             /* the 16 keys are the selected lane's steps */
        if (grid_press(track, k)) {
            mt_grid_keys |= bit;        /* the stock sees the step held */
            return 0;
        }
        mt_taken |= bit;
        mt_key_note[k] = -1;
        return 1;
    }
    if (keyboard_mode())
        return 0;                       /* the stock's keyboard: its notes come back through mt_live_note */
    if ((flags & CORE_KEY_FUNC) && any_recording())
        return 0;                       /* FUNC + a trig key while recording: the stock's */
    if (k >= MT_LANES || rec_flag(REC_STEP)) {
        if (!any_recording())
            return 0;                   /* 9-16 outside recording: the stock's */
        mt_taken |= bit;                /* while recording they'd write the stock's chord into the lanes: nothing */
        mt_key_note[k] = -1;
        return 1;
    }
    mt_taken |= bit;
    mt_key_note[k] = -1;
    if (flags & CORE_KEY_FUNC) {        /* FUNC + 1-8: mute the lane */
        mt.mutes[t] ^= (uint8_t)(1u << k);
        rearm(track);
        say(((mt.mutes[t] >> k) & 1) ? "L%d MUTE" : "L%d ON", k + 1, 0);
        return 1;
    }
    if (!live_recording())
        select_lane(t, k);              /* 1-8: select the lane and sound its pen note while held */
    mt_key_note[k] = (int8_t)mt_pen[t][k];
    note_start(track, k, mt_pen[t][k]);
    if (live_recording()) {             /* LIVE RECORDING: the lane's pen note at the nearest step */
        int32_t step = own_lane(t, k, track_len(track)) ? own_hit_step(track, k) : hit_step(track);
        if (step >= 0) {
            set_lane_pitch(track, step, k, mt_pen[t][k]);
            mt_rec_count++;
        }
    }
    mt_last_key = k;
    mt_enc_acc = 0;
    say_pitch(k, mt_pen[t][k]);
    return 1;
}

/* ---- knobs ---------------------------------------------------------------------------------------------------- */
static int32_t detents(int32_t *acc, int32_t counts)
{
    int32_t steps = 0;
    *acc += counts;
    while (*acc >= COUNTS) {
        *acc -= COUNTS;
        steps++;
    }
    while (*acc <= -COUNTS) {
        *acc += COUNTS;
        steps--;
    }
    return steps;
}

volatile int32_t mt_note_edits;         /* for the tests */

/* Knob A with steps held in GRID RECORDING (NOTE on the TRIG page): the selected lane's pitch on the held steps that
 * play it moves by the knob's detents; it becomes the lane's pen note too. */
static void note_turn(int32_t track, int32_t counts)
{
    int32_t t = track - MT_FIRST, lane = selected_lane(t), steps = detents(&mt_note_acc, counts), shown = -1;
    int32_t first = 16 * grid_page(track), len = track_len(track);
    uint8_t *data;
    if (!steps)
        return;
    data = track_data(track_obj(track));
    for (int32_t k = 0; k < KEY_STEPS; k++) {
        int32_t step = first + k, p;
        if (!((mt_grid_keys >> k) & 1) || step >= len || !(p = lane_pitch(data, step, lane)))
            continue;
        p += steps;
        p = p < 1 ? 1 : p > 127 ? 127 : p;
        set_lane_pitch(track, step, lane, p);
        shown = p;
        mt_note_edits++;
    }
    if (shown > 0) {
        mt_pen[t][lane] = (uint8_t)shown;
        say_pitch(lane, shown);
    }
}

int32_t mt_enc(void *brain, void *ev)
{
    int32_t enc = CORE_KEY_ID(ev), counts = (int32_t)CORE_KEY_FLAGS(ev), track = fw_active_track, page;
    mt_brain = brain;
    if (!mt_track(track))
        return 0;
    if (mt_grid_keys) {                 /* steps held in GRID RECORDING: the stock's locks, but A is the lane's pitch */
        mt_grid_long |= mt_grid_keys;
        if (enc == ENC_A && shown_page_idx() == PAGE_MIDI_TRIG) {
            note_turn(track, counts);
            return 1;
        }
        return 0;
    }
    if (mt_last_key >= 0 && (mt_taken >> mt_last_key) & 1 && mt_key_note[mt_last_key] >= 0) {
        /* a lane key held: A picks its pen note (heard at once), the other knobs do nothing */
        int32_t t = track - MT_FIRST, lane = mt_last_key, steps, n;
        if (enc != ENC_A)
            return 1;
        steps = detents(&mt_enc_acc, counts);
        if (!steps)
            return 1;
        n = mt_pen[t][lane] + steps;
        n = n < 1 ? 1 : n > 127 ? 127 : n;
        if (n != mt_pen[t][lane]) {
            note_stop(track, mt_key_note[lane]);
            mt_pen[t][lane] = (uint8_t)n;
            mt_key_note[lane] = (int8_t)n;
            note_start(track, lane, n);
            say_pitch(lane, n);
        }
        return 1;
    }
    page = multi_page();
    if (!page || enc < 1 || enc > 8)
        return 0;
    page_turn(page, enc, counts);
    return 1;
}

/* ---- the Mod Menu --------------------------------------------------------------------------------------------- */
struct item {
    const char *name;
    void (*open)(void *brain, void *ev, int32_t track);
    unsigned long tag;
    const unsigned short *icon;
};

static const unsigned short mt_icon[16] = {             /* 4 lanes of steps at different heights */
    0x0000, 0x0000, 0x3000, 0x0300, 0x0030, 0x0003, 0x0000, 0x0c00,
    0x00c0, 0x000c, 0x0000, 0xc000, 0x0c0c, 0x0000, 0xffff, 0x0000
};

static void mt_open(void *brain, void *event, int32_t track)
{
    uint8_t bit;
    int32_t dv;
    (void)brain; (void)event; (void)track;
    track = fw_active_track;
    if (track < MT_FIRST || track >= MT_FIRST + MT_TRACKS) {
        say("MIDI TRK ONLY", 0, 0);
        return;
    }
    bit = (uint8_t)(1u << (track - MT_FIRST));
    dv = core_lane_track(DRUM_LANE_ID, track);  /* Drum Mode in the same firmware: one or the other per track */
    if (!(mt.enabled & bit) && dv > 0 && (dv & 0x2000) && (dv & 0x1000)) {
        say("DRUM MODE ON", 0, 0);
        return;
    }
    mt.enabled ^= bit;
    rearm(track);
    if (!(mt.enabled & bit))
        release_track(track);
    say((mt.enabled & bit) ? "MULTI %c ON" : "MULTI %c OFF", 'A' + track - MT_FIRST, 0);
}

const struct item mt_menu = { "MULTITRACK", mt_open, CORE_MENU_ICON, mt_icon };

/* ---- patterns: save, reload, copy and paste ------------------------------------------------------------------- */
void mt_pattern_op(int32_t op, int32_t index, int32_t what)
{
    if (op == CORE_PATTERN_SAVE && (what & CORE_PATTERN_SEQ) && mt_cur_pat >= 0 && index == mt_cur_pat) {
        for (int32_t t = 0; t < MT_TRACKS; t++)     /* pin the kits the saved copy points to */
            pin_set(index, t, ((mt_unset >> t) & 1) ? -1 : mt_kit_of[t]);
        return;
    }
    if (op == CORE_PATTERN_RELOAD && (what & CORE_PATTERN_SEQ) && mt_cur_pat >= 0)
        mt_reload_ticks = RELOAD_TICKS;
}

/* The kits the tracks used before are let go only after the reloaded ones are taken (a reload the stock refuses
 * reads the same settings back). */
static void reload_done(void)
{
    int8_t old[MT_TRACKS];
    uint8_t old_unset = mt_unset;
    for (int32_t t = 0; t < MT_TRACKS; t++)
        old[t] = mt_kit_of[t];
    mt_cur_pat = -1;
    pattern_follow();
    for (int32_t t = 0; t < MT_TRACKS; t++)
        if (!((mt_unset >> t) & 1))
            mt_store.refs[mt_kit_of[t]]++;
    for (int32_t t = 0; t < MT_TRACKS; t++)
        if (!((old_unset >> t) & 1))
            kit_drop(old[t]);
    kits_trim();
    sq_rearm(0xf0u);
    mt_dirty = 1;
}

static uint8_t mt_clip_on, mt_clip_mutes[MT_TRACKS];
static struct mt_kit mt_clip_kit[MT_TRACKS];

static void clip_copy(void)
{
    pattern_follow();
    mt_clip = mt_cur_pat;
    mt_clip_on = mt.enabled;
    for (int32_t t = 0; t < MT_TRACKS; t++) {
        mt_clip_mutes[t] = mt.mutes[t];
        kit_put(&mt_clip_kit[t], t);
    }
}

/* A pattern paste the stock did (FUNC + STOP): once the playing pattern's tracks equal the copied pattern's, its
 * Multitrack settings follow. */
static void paste_check(void)
{
    int32_t dst = pattern_index(), src = mt_clip;
    const uint8_t *a, *b;
    if (src < 0 || dst < 0 || src == dst || dst != mt_cur_pat)
        return;
    a = fw_patterns + PATTERN_SIZE * src;
    b = fw_patterns + PATTERN_SIZE * dst;
    for (int32_t i = 0; i < TRACK_DATA_SIZE * 8; i++)
        if (a[i] != b[i])
            return;
    for (int32_t t = 0; t < MT_TRACKS; t++)
        release_track(MT_FIRST + t);
    mt.enabled = mt_clip_on;
    for (int32_t t = 0; t < MT_TRACKS; t++) {
        mt.mutes[t] = mt_clip_mutes[t];
        kit_get(&mt_clip_kit[t], t);
        rearm(MT_FIRST + t);
    }
    mt_paste_dst = dst;
    mt_dirty = 1;
}

/* ---- the UI tick ---------------------------------------------------------------------------------------------- */
void mt_tick(void *ctrl)
{
    task_start();                       /* the task that sends the riders' notes */
    stop_routed();
    if (pattern_follow()) {
        sq_rearm(0xf0u);
        mt_dirty = 1;
    }
    if (mt_reload_ticks > 0 && --mt_reload_ticks == 0)
        reload_done();
    if (mt_paste_ticks > 0 && --mt_paste_ticks == 0)
        paste_check();
    for (int32_t k = 0; k < KEY_STEPS; k++)
        if (((mt_stock >> k) & 1) && ++mt_stock_age[k] >= STOCK_KEY_TICKS)
            mt_stock &= ~(1u << k);
    for (int32_t t = 0; t < MT_TRACKS; t++) {
        uint8_t hits = mt_seq_hits[t];
        if (!hits)
            continue;
        mt_seq_hits[t] &= (uint8_t)~hits;
        if (fw_transport != 1)
            continue;
        for (int32_t l = 0; l < MT_LANES; l++)
            if (((hits >> l) & 1) && mt_flash[t][l] < SEQ_FLASH_TICKS)
                mt_flash[t][l] = SEQ_FLASH_TICKS;
        mt_dirty = 1;
    }
    for (int32_t t = 0; t < MT_TRACKS; t++)
        for (int32_t l = 0; l < MT_LANES; l++)
            if (mt_flash[t][l] && --mt_flash[t][l] == 0)
                mt_dirty = 1;
    if (mt_msg_ticks > 0 && --mt_msg_ticks == 0)
        mt_dirty = 1;
    {                                   /* the LEDs follow GRID RECORDING, its page, the track and the stock's keys */
        static int32_t last_grid = -1, last_page = -1, last_track = -1, last_stock = -1, last_run = -2;
        int32_t g = grid_recording(), track = fw_active_track, r = -1;
        int32_t p = mt_track(track) ? grid_page(track) : 0, st = stock_keys();
        if (mt_track(track) && !g)
            r = run_key(track);
        if (g != last_grid || p != last_page || track != last_track || st != last_stock || r != last_run)
            mt_dirty = 1;
        last_grid = g;
        last_page = p;
        last_track = track;
        last_stock = st;
        last_run = r;
        mt_run_key = r;
    }
    if (mt_dirty || mt_msg_ticks > 0) {
        *((unsigned char *)ctrl + 0x20) = 1;    /* redraw */
        *((unsigned char *)ctrl + 0x21) = 1;    /* and an LED frame */
        mt_dirty = 0;
    }
}

/* The key LEDs on a Multitrack track: in GRID RECORDING the shown page's steps, red where the selected lane plays (the
 * playing step and steps past the length left to the stock); else keys 1-8 as the lanes (white while sounding or just
 * played, the selected lane dim white, a muted lane dim red) and the running light over all 16. */
void mt_leds(void *mgr)
{
    int32_t track = fw_active_track, t, run;
    if (!mt_track(track) || stock_keys())
        return;
    t = track - MT_FIRST;
    if (grid_recording()) {
        uint8_t *data = track_data(track_obj(track));
        int32_t len = track_len(track), first = 16 * grid_page(track), lane = selected_lane(t), playing = -1;
        if (!data)
            return;
        int32_t own = own_lane(t, lane, len), llen = mt.len[t][lane] ? mt.len[t][lane] : len;
        if (fw_transport == 1 && own && mt_n[t] >= 0)
            playing = mt_lane_k[t][lane];   /* 0.2: a lane on its own playhead shows its own step */
        else if (fw_transport == 1 && mt_fire[t].step >= 0)
            playing = (mt_fire[t].step - LEAD_STEPS + len) % len;
        for (int32_t k = 0; k < KEY_STEPS; k++) {
            int32_t step = first + k, c;
            if (step >= len)
                continue;
            if (step == playing) {
                if (!own)
                    continue;           /* the stock's playhead */
                c = LED_WHITE;
            } else if (step >= llen)
                c = lane_pitch(data, step, lane) ? LED_DIM_RED : LED_DARK;  /* past the lane's length: not played */
            else
                c = lane_pitch(data, step, lane) ? LED_RED : LED_DARK;
            FW_LED_SET(mgr, k + 1, LED_LAYER, c);
        }
        return;
    }
    if (keyboard_mode())
        return;                         /* the stock's keyboard LEDs */
    run = run_key(track);
    for (int32_t k = 0; k < KEY_STEPS; k++) {
        int32_t c = k == run ? LED_RED : LED_DARK;
        if (k < MT_LANES && k != run) {
            int32_t muted = (mt.mutes[t] >> k) & 1;
            if (((mt_held_lanes[t] >> k) & 1) || mt_flash[t][k])
                c = LED_WHITE;
            else if (k == selected_lane(t))
                c = muted ? LED_RED : LED_DIM_WHITE;
            else if (muted)
                c = LED_DIM_RED;
        }
        FW_LED_SET(mgr, k + 1, LED_LAYER, c);
    }
}

/* ---- the screen ----------------------------------------------------------------------------------------------- */
#define TITLE_Y         56

/* The MULTITRACK page's body over its empty knob boxes: 4 x 2 cells, lane 1-8 in knob order, each with the lane's
 * number and its channel (CH n, or TRK and the track's channel) or velocity (MUTE under a muted lane's); the selected
 * lane's cell inverted. */
static void draw_page(void *bmp, int32_t page, int32_t track)
{
    int32_t t = track - MT_FIRST, sel, tch;
    ((rect_fn)fw_fillrect)(bmp, 20, 0, 127, 52, 0);
    if (!mt_track(track)) {
        ((text_fn)fw_textf)(bmp, (const void *)fw_font5, 30, 34, -1, "MULTITRACK IS OFF");
        ((text_fn)fw_textf)(bmp, (const void *)fw_font5, 30, 24, -1, "HOLD A TRACK KEY");
        return;
    }
    sel = selected_lane(t);
    tch = midi_channel(track);
    ((rect_fn)fw_fillrect)(bmp, 19, 54, 118, 63, 0);
    ((text_fn)fw_textf)(bmp, (const void *)fw_font_title, 20, TITLE_Y, -1, "%s (%d/4)", mt_view_titles[page - 1],
                        (int)page);
    ((rect_fn)fw_fillrect)(bmp, 19, 54, 118, 63, -1);
    for (int32_t l = 0; l < MT_LANES; l++) {
        int32_t x = 20 + 27 * (l & 3), top = 12 + 26 * (l >> 2);
        int32_t y0 = 63 - (top + 24), y1 = 63 - (top + 1);
        ((rect_fn)fw_framerect)(bmp, x + 1, y0, x + 25, y1, -1);
        ((text_fn)fw_textf)(bmp, (const void *)fw_font5, x + 4, 59 - (top + 3), -1, "L%d", (int)l + 1);
        if (page == 1) {
            int32_t c = mt.chan[t][l];
            if (c)
                ((text_fn)fw_textf)(bmp, (const void *)fw_font5, x + 4, 59 - (top + 11), -1, "CH %d", (int)c);
            else {
                ((text_fn)fw_textf)(bmp, (const void *)fw_font5, x + 4, 59 - (top + 11), -1, "TRK");
                if (tch >= 0)
                    ((text_fn)fw_textf)(bmp, (const void *)fw_font5, x + 4, 59 - (top + 18), -1, "(%d)", (int)tch + 1);
                else
                    ((text_fn)fw_textf)(bmp, (const void *)fw_font5, x + 4, 59 - (top + 18), -1, "OFF");
            }
        } else if (page == 2) {
            ((text_fn)fw_textf)(bmp, (const void *)fw_font5, x + 4, 59 - (top + 11), -1, "%d", (int)mt.vel[t][l]);
            if ((mt.mutes[t] >> l) & 1)
                ((text_fn)fw_textf)(bmp, (const void *)fw_font5, x + 4, 59 - (top + 18), -1, "MUTE");
        } else if (page == 3) {         /* 0.2: TRK and the track's length, or the lane's own */
            if (mt.len[t][l])
                ((text_fn)fw_textf)(bmp, (const void *)fw_font5, x + 4, 59 - (top + 11), -1, "%d", (int)mt.len[t][l]);
            else {
                ((text_fn)fw_textf)(bmp, (const void *)fw_font5, x + 4, 59 - (top + 11), -1, "TRK");
                ((text_fn)fw_textf)(bmp, (const void *)fw_font5, x + 4, 59 - (top + 18), -1, "(%d)",
                                    (int)track_len(track));
            }
        } else {                        /* 0.2: the lane's speed */
            ((text_fn)fw_textf)(bmp, (const void *)fw_font5, x + 4, 59 - (top + 11), -1, "%s",
                                mt_speed_names[mt.speed[t][l]]);
        }
        if (l == sel)
            ((rect_fn)fw_fillrect)(bmp, x + 2, y0 + 1, x + 24, y1 - 1, -1);
    }
}

/* The top-right corner of the parameter pages (not over menus): a message, else on a Multitrack track the 8 lanes as
 * small boxes, filled while sounding or just played, a dash when muted, the selected lane underlined. */
void mt_draw(void *bmp, void *ctrl)
{
    int32_t track = fw_active_track, t, page;
    (void)ctrl;
    if (!on_page())
        return;
    page = (track >= MT_FIRST && track < MT_FIRST + MT_TRACKS) ? multi_page() : 0;
    if (page) {
        draw_page(bmp, page, track);
        if (!(mt_msg_ticks > 0 && mt_msg))
            return;
    }
    if (mt_msg_ticks > 0 && mt_msg) {
        ((rect_fn)fw_fillrect)(bmp, 84, 54, 127, 63, 0);
        ((text_fn)fw_textf)(bmp, (const void *)fw_font5, 87, 57, -1, mt_msg, (int)mt_msg_a, (int)mt_msg_b);
        ((rect_fn)fw_fillrect)(bmp, 84, 54, 127, 63, -1);
        return;
    }
    if (!mt_track(track))
        return;
    t = track - MT_FIRST;
    ((rect_fn)fw_fillrect)(bmp, 94, 54, 127, 63, 0);
    for (int32_t l = 0; l < MT_LANES; l++) {
        int32_t x0 = 96 + 4 * l, x1 = x0 + 2;
        if ((mt_held_lanes[t] >> l) & 1 || mt_flash[t][l])
            ((rect_fn)fw_fillrect)(bmp, x0, 56, x1, 61, -1);
        else if ((mt.mutes[t] >> l) & 1)
            ((rect_fn)fw_fillrect)(bmp, x0, 58, x1, 59, -1);
        else
            ((rect_fn)fw_framerect)(bmp, x0, 56, x1, 61, -1);
    }
    {
        int32_t x0 = 96 + 4 * selected_lane(t);
        ((rect_fn)fw_fillrect)(bmp, x0, 54, x0 + 2, 54, -1);
    }
}
