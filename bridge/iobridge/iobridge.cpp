// USB bridge control pack `iobridge`, version 1 (bridge/README.md): assign up to 8 USB host audio
// channels to the Field tape tracks through a settings menu, with low-latency, latency-compensated
// USB direct monitoring of one stereo pair and 1/8" line input direct monitoring.
//
// The pack joins the base's bridge audio place and record place (base 86: op1f_bridge_audio_join,
// op1f_bridge_record_join). The base decodes any USB host audio format the stock driver opens
// (16/24/32-bit, 1..8 channels used, 44.1 kHz or 48 kHz resampled) into 8 channels. This pack maps
// each tape track to OFF, MONO 1..8, STEREO 1+2, 3+4, 5+6, 7+8, or MIDI:
//   - audio tracks (MONO or STEREO) are armed, written to tape by the base during a take, and the
//     selected source is shown on the page;
//   - MIDI and OFF tracks stay untouched (MIDI notes come from the miditracks pack as before).
// Up to 8 mono channels, 4 stereo pairs, or any mix fit in the 8 tape tracks.
//
// The menu opens from the Field's own settings: shift + COM (settings), PACKS, press the ochre knob
// on `iobridge`. The page draws on the base's blank page:
//   BLUE knob   select track 1..8
//   RED knob    set the selected track's source (OFF, MONO 1..8, ST 1+2..7+8, MIDI)
//   OCHRE knob  USB monitor pair (1+2 by default; off, 1+2, 3+4, 5+6, 7+8)
//   GREY knob   latency target (low = 192 frames, about 4.4 ms; safe = 512 frames, about 11.6 ms)
//   T1          close the page (the settings screen returns)
// Track assignments are kept in iobridge.bin in the pack's hidden folder. USB monitor pair and latency are
// the pack's two base options (level 6 options ask), kept in the unit's .options file.
//
// 1/8" line input: when this pack joins the bridge it calls op1f_bridge_input_monitor(card, 1), and it
// calls it again every frame while joined. The base sets the Field input to line (1/8" jack) with direct
// input monitoring on, saves the old input words and restores them when the pack ends. A stock input
// change is overridden at the next frame. While held the base gives the stock record step zero input
// on every path, so the jack input is heard directly with no latency and is never tracked: only the USB
// channels selected by the map are recorded. Turn the Field's input gain to suit the source.
//
// USB direct monitoring: the base calls iobridge_monitor_in every audio block with the selected stereo
// pair from the same drained block that is written to tape (latency compensated: what is heard has
// the ring target's delay and lines up with the recorded tape and the other tape tracks). The
// master_out stage `iobridge_monitor` adds that stereo pair into the unit's output with saturation.
// USB monitoring is on by default for USB channels 1+2; it is silence with no stream, while priming,
// or when the monitor option is off. The 1/8" line monitor stays on too (turn USB MON off, or keep the
// jack quiet, if both carry the same source). Base 86's servo spreads its rare one-frame clock corrections
// smoothly over a block.
//
// Audio-thread rules in iobridge_block, iobridge_fill, iobridge_monitor_in and iobridge_monitor: no
// line logged, no float, no division, no allocation, no base or firmware call. Settings changes on
// the key/display threads write single words the audio thread reads once per block.
//
// Bridge names are weak imports, so an older base loads the pack and the page says the base is too
// old. No firmware patch sites: the pack changes no place of the firmware.

#include "build_r6e_card.h"

typedef unsigned int u32;
typedef int i32;
typedef unsigned char u8;

// Bridge names as weak imports: 0 on a base without the bridge.
extern "C" const char op1f_bridge_1 OP1F_NAMED("op1f_bridge_1") __attribute__((weak));
extern "C" int op1f_bridge_audio_join(const Op1fCard* card, const Op1fBridgeAudio* join) OP1F_NAMED("op1f_bridge_audio_join") __attribute__((weak));
extern "C" int op1f_bridge_record_join(const Op1fCard* card, const Op1fBridgeRecord* join) OP1F_NAMED("op1f_bridge_record_join") __attribute__((weak));
extern "C" int op1f_bridge_arm(const Op1fCard* card, unsigned mask) OP1F_NAMED("op1f_bridge_arm") __attribute__((weak));
extern "C" void op1f_bridge_end(const Op1fCard* card) OP1F_NAMED("op1f_bridge_end") __attribute__((weak));
extern "C" int op1f_bridge_set_target(const Op1fCard* card, unsigned frames) OP1F_NAMED("op1f_bridge_set_target") __attribute__((weak));
extern "C" int op1f_bridge_monitor(const Op1fCard* card, unsigned left, unsigned right) OP1F_NAMED("op1f_bridge_monitor") __attribute__((weak));
extern "C" int op1f_bridge_input_monitor(const Op1fCard* card, unsigned on) OP1F_NAMED("op1f_bridge_input_monitor") __attribute__((weak));
extern "C" int op1f_bridge_clip_free(void) OP1F_NAMED("op1f_bridge_clip_free") __attribute__((weak));
extern "C" int op1f_bridge_tempo_follow(const Op1fCard* card) OP1F_NAMED("op1f_bridge_tempo_follow") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_blocks OP1F_NAMED("op1f_bridge_blocks") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_overruns OP1F_NAMED("op1f_bridge_overruns") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_underruns OP1F_NAMED("op1f_bridge_underruns") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_drops OP1F_NAMED("op1f_bridge_drops") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_dups OP1F_NAMED("op1f_bridge_dups") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_takes OP1F_NAMED("op1f_bridge_takes") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_usb_channels OP1F_NAMED("op1f_bridge_usb_channels") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_usb_bits OP1F_NAMED("op1f_bridge_usb_bits") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_usb_rate OP1F_NAMED("op1f_bridge_usb_rate") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_usb_resampled OP1F_NAMED("op1f_bridge_usb_resampled") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_fmt_errors OP1F_NAMED("op1f_bridge_fmt_errors") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_monitor_channels OP1F_NAMED("op1f_bridge_monitor_channels") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_fill OP1F_NAMED("op1f_bridge_fill") __attribute__((weak));

// Base option helpers (base 32+), weak so the pack still loads on an older base.
extern "C" int op1f_option(const Op1fCard* card, unsigned option) OP1F_NAMED("op1f_option") __attribute__((weak));
extern "C" int op1f_option_set(const Op1fCard* card, unsigned option, unsigned value) OP1F_NAMED("op1f_option_set") __attribute__((weak));

// The pack's own card, generated from recipe.json by tools/pack_build.py.
extern "C" const Op1fCard op1f_card_iobridge OP1F_NAMED("op1f_card_iobridge");

static const char LOG_FILE[] = "op1f/iobridge.cpp";
static const char SAVED[] = "iobridge.bin";

enum {
    TRACKS = 8,
    BLOCK = 64,
    CHANNELS = 8,
    FRAME_LEVEL_4 = 40,
    INPUT_LEVEL_2 = 36,
    BLOCK_LEVEL_6 = 36,
    KEY_T1 = 6,
    KEY_BLUE = 0,
    KEY_OCHRE = 1,
    KEY_GREY = 2,
    KEY_RED = 3,
    SOURCES = 14,                    // 0 OFF, 1..8 MONO 1..8, 9..12 STEREO pairs, 13 MIDI
    SOURCE_MIDI = 13,
    MONITORS = 5,                    // off, 1+2, 3+4, 5+6, 7+8
    MONITOR_DEFAULT = 1,             // 1+2 on by default; USB monitoring works without a page change
    LATENCY_LOW = 0,
    LATENCY_SAFE = 1,
    LATENCIES = 2,
    TARGET_LOW = 192,
    TARGET_SAFE = 512,
    FILE_WORDS = 3,
    FILE_MAGIC = 0x49424f49u,       // "IOBI"
    FOLDER = 0,
    PAGE_W = 480
};

static const unsigned LIGHT_GREY = OP1F_COLOUR(0xcd, 0xd0, 0xc2);
static const unsigned DIM_GREY = OP1F_COLOUR(0x8a, 0x8d, 0x85);
static const unsigned OCHRE = OP1F_COLOUR(0x8a, 0x65, 0x3c);
static const unsigned LIGHT_BLUE = OP1F_COLOUR(0x4c, 0x7d, 0xa8);
static const unsigned BRIDGE_RED = OP1F_COLOUR(0xe5, 0x28, 0x17);
static const unsigned ROW_BG = OP1F_COLOUR(0x20, 0x35, 0x4e);

// Audio thread only: staged USB channels from block, monitor pair from the base, read by fill and
// by the master_out stage in the same block.
static i32 staged[CHANNELS][BLOCK];
static i32 mon_left[BLOCK];
static i32 mon_right[BLOCK];
static volatile u32 mon_nonzero;
static volatile u32 mon_live_calls;
static volatile u32 mon_peak;          // largest absolute sample in the last monitor callback block
static volatile u32 mon_stage_calls;   // master_out stage calls (valid blocks)
static volatile u32 fill_calls;
static volatile u32 mon_blocks;

// Track source map (display thread writes a single word, audio fill reads single words).
static volatile u32 track_map[TRACKS];

// Written by display / input / open threads.
static volatile u32 open_req;
static volatile u32 close_req;
static volatile int turn_blue, turn_red, turn_ochre, turn_grey;

static inline i32 add_sat(i32 a, i32 b) {
    i32 s = (i32)((u32)a + (u32)b);
    if (((a ^ s) & (b ^ s)) < 0) return a < 0 ? (i32)0x80000000u : (i32)0x7fffffff;
    return s;
}

static inline u32 word(const volatile unsigned* p) {
    return p != 0 ? *p : 0u;
}

// ---------------------------------------------------------------- audio thread

extern "C" void iobridge_block(unsigned seq, const int* const channels[8], unsigned flags) OP1F_NAMED("iobridge_block");
extern "C" void iobridge_block(unsigned seq, const int* const channels[8], unsigned flags) {
    (void)seq;
    for (u32 c = 0; c < (u32)CHANNELS; ++c) {
        const i32* in = channels != 0 ? channels[c] : 0;
        if (in != 0) {
            for (u32 i = 0; i < (u32)BLOCK; ++i) staged[c][i] = in[i];
        } else {
            for (u32 i = 0; i < (u32)BLOCK; ++i) staged[c][i] = 0;
        }
    }
    (void)flags;
}

extern "C" unsigned iobridge_fill(unsigned armed, int* const left[8], int* const right[8]) OP1F_NAMED("iobridge_fill");
extern "C" unsigned iobridge_fill(unsigned armed, int* const left[8], int* const right[8]) {
    u32 done = 0u;
    if (left == 0 || right == 0) return 0u;
    for (u32 t = 0; t < (u32)TRACKS; ++t) {
        if ((armed & (1u << t)) == 0u) continue;
        i32* l = left[t];
        i32* r = right[t];
        if (l == 0 || r == 0) continue;
        u32 code = track_map[t];
        if (code >= 1u && code <= 8u) {
            const i32* src = staged[code - 1u];
            for (u32 i = 0; i < (u32)BLOCK; ++i) {
                i32 v = src[i];
                l[i] = v;
                r[i] = v;
            }
            done = done | (1u << t);
        } else if (code >= 9u && code <= 12u) {
            u32 p = code - 9u;
            const i32* sl = staged[p * 2u];
            const i32* sr = staged[p * 2u + 1u];
            for (u32 i = 0; i < (u32)BLOCK; ++i) {
                l[i] = sl[i];
                r[i] = sr[i];
            }
            done = done | (1u << t);
        }
    }
    fill_calls = fill_calls + 1u;
    return done;
}

// Called by the base audio place every block (audio thread) with the selected monitor pair from the
// same drained block that is written to tape; zeros when off or no stream.
extern "C" void iobridge_monitor_in(const int* left, const int* right, unsigned frames, unsigned flags) OP1F_NAMED("iobridge_monitor_in");
extern "C" void iobridge_monitor_in(const int* left, const int* right, unsigned frames, unsigned flags) {
    (void)flags;
    u32 n = frames > (u32)BLOCK ? (u32)BLOCK : frames;
    u32 nz = 0u;
    u32 peak = 0u;
    for (u32 i = 0; i < (u32)BLOCK; ++i) {
        i32 a = (i < n && left != 0) ? (i32)left[i] : 0;
        i32 b = (i < n && right != 0) ? (i32)right[i] : 0;
        mon_left[i] = a;
        mon_right[i] = b;
        u32 ma = a < 0 ? 0u - (u32)a : (u32)a;
        u32 mb = b < 0 ? 0u - (u32)b : (u32)b;
        if (ma > peak) peak = ma;
        if (mb > peak) peak = mb;
        if (a != 0 || b != 0) nz = 1u;
    }
    mon_peak = peak;
    mon_nonzero = nz;
    mon_live_calls = mon_live_calls + 1u;
}

// Master out stage: add the latency-compensated direct monitor pair to the unit's output.
extern "C" void iobridge_monitor(const Op1fBlock* now) OP1F_NAMED("iobridge_monitor");
extern "C" void iobridge_monitor(const Op1fBlock* now) {
    if (now == 0 || now->bytes < (u32)BLOCK_LEVEL_6) return;
    mon_stage_calls = mon_stage_calls + 1u;
    if (now->left == 0 || now->right == 0) return;
    if (mon_nonzero == 0u) return;
    u32 n = now->frames;
    if (n > (u32)BLOCK) n = (u32)BLOCK;
    for (u32 i = 0; i < n; ++i) {
        now->left[i] = add_sat(now->left[i], mon_left[i]);
        now->right[i] = add_sat(now->right[i], mon_right[i]);
    }
    mon_blocks = mon_blocks + 1u;
}

static const Op1fBridgeAudio AUDIO = {
    sizeof(Op1fBridgeAudio), 0, iobridge_block, iobridge_monitor_in
};
static const Op1fBridgeRecord RECORD = { sizeof(Op1fBridgeRecord), 0, iobridge_fill };

// ---------------------------------------------------------------- input and open (key thread / display)

// Called on the display thread before frame functions when the owner presses the ochre knob on this
// pack under settings PACKS. The page itself opens at the next frame (op1f_page_show from a frame).
extern "C" void iobridge_open(void) OP1F_NAMED("iobridge_open");
extern "C" void iobridge_open(void) {
    open_req = 1u;
}

extern "C" int iobridge_input(const Op1fInput* e) OP1F_NAMED("iobridge_input");
extern "C" int iobridge_input(const Op1fInput* e) {
    if (e == 0 || e->bytes < (u32)INPUT_LEVEL_2) return 0;
    if (e->what == (u32)OP1F_UP) return 1;                    // up of a key whose down this pack took
    if (!e->mine) return 0;                                   // only while the page is shown
    if (e->what == (u32)OP1F_TURN) {
        if (e->key == (u32)KEY_BLUE) turn_blue = turn_blue + e->turn;
        else if (e->key == (u32)KEY_RED) turn_red = turn_red + e->turn;
        else if (e->key == (u32)KEY_OCHRE) turn_ochre = turn_ochre + e->turn;
        else if (e->key == (u32)KEY_GREY) turn_grey = turn_grey + e->turn;
        return 1;
    }
    if (e->what == (u32)OP1F_DOWN || e->what == (u32)OP1F_DOWN_SHIFT) {
        if (e->key == (u32)KEY_T1) close_req = 1u;
        return 1;                                             // modal: no key reaches the firmware
    }
    return 1;                                                 // presses and clicks while shown
}

// ---------------------------------------------------------------- display thread

static struct {
    u32 started, joined, no_base, busy;
    u32 line_mon;                                             // 1: 1/8" input direct monitoring held
    int sel;                                                  // selected track 0..7
    u32 monitor_opt, latency_opt;                             // from base options
    u32 applied_monitor, applied_target, applied_mask;
    int clip_free, clip_warn;                                 // stock clips store free records (diagnostic)
    int seen_blue, seen_red, seen_ochre, seen_grey;
    int acc_blue, acc_red, acc_ochre, acc_grey;
    u32 changed, to_write;
    u32 shown;
    u32 last_usb_ch, last_usb_bits, last_usb_rate;
    u32 file[FILE_WORDS];
    u32 countdown;
    u32 last_ms;
} state;

static u32 app(char* out, u32 at, u32 room, const char* s) {
    while (*s != 0 && at + 1u < room) out[at++] = *s++;
    out[at] = 0;
    return at;
}

static u32 app_num(char* out, u32 at, u32 room, u32 n) {
    char digits[12];
    u32 k = 0u;
    do {
        u32 tens = 0u;
        while (n >= 10u) { n -= 10u; ++tens; }                // no division
        digits[k++] = (char)('0' + n);
        n = tens;
    } while (n != 0u && k < sizeof digits);
    while (k > 0u && at + 1u < room) out[at++] = digits[--k];
    out[at] = 0;
    return at;
}

static u32 audio_mask_from_map(void) {
    u32 m = 0u;
    for (u32 t = 0; t < (u32)TRACKS; ++t) {
        u32 c = track_map[t];
        if (c >= 1u && c <= 12u) m = m | (1u << t);
    }
    return m;
}

static u32 popcount8(u32 m) {
    u32 n = 0u;
    for (u32 t = 0; t < 8u; ++t) if ((m & (1u << t)) != 0u) ++n;
    return n;
}

static int wrap_sel(int v) {
    while (v < 0) v += TRACKS;
    while (v >= TRACKS) v -= TRACKS;
    return v;
}

static int wrap_src(int v) {
    while (v < 0) v += SOURCES;
    while (v >= SOURCES) v -= SOURCES;
    return v;
}

static u32 source_label(char* out, u32 room, u32 code) {
    out[0] = 0;
    u32 at = 0u;
    if (code == 0u) return app(out, at, room, "OFF");
    if (code >= 1u && code <= 8u) {
        at = app(out, at, room, "MONO ");
        return app_num(out, at, room, code);
    }
    if (code >= 9u && code <= 12u) {
        u32 p = code - 9u;
        at = app(out, at, room, "ST ");
        at = app_num(out, at, room, p * 2u + 1u);
        at = app(out, at, room, "+");
        return app_num(out, at, room, p * 2u + 2u);
    }
    return app(out, at, room, "MIDI (NO AUDIO)");
}

static u32 monitor_label(char* out, u32 room, u32 opt) {
    if (opt == 0u || opt >= (u32)MONITORS) return app(out, 0u, room, "off");
    u32 p = opt - 1u;
    u32 at = app_num(out, 0u, room, p * 2u + 1u);
    at = app(out, at, room, "+");
    return app_num(out, at, room, p * 2u + 2u);
}

static void load_file(void) {
    for (u32 t = 0; t < (u32)TRACKS; ++t) track_map[t] = t + 1u;   // default: track n <- mono channel n
    int got = op1f_read(&op1f_card_iobridge, FOLDER, SAVED, state.file, sizeof state.file);
    if (got == (int)sizeof state.file && state.file[0] == (u32)FILE_MAGIC) {
        u32 w1 = state.file[1], w2 = state.file[2];
        u32 codes[TRACKS];
        for (u32 i = 0; i < 4u; ++i) codes[i] = (w1 >> (i * 8u)) & 0xffu;
        for (u32 i = 0; i < 4u; ++i) codes[4u + i] = (w2 >> (i * 8u)) & 0xffu;
        u32 ok = 1u;
        for (u32 i = 0; i < (u32)TRACKS; ++i) if (codes[i] >= (u32)SOURCES) ok = 0u;
        if (ok != 0u) {
            for (u32 t = 0; t < (u32)TRACKS; ++t) track_map[t] = codes[t];
            op1f_log(3, LOG_FILE, 1, "iobridge: track map read from iobridge.bin");
            return;
        }
        op1f_log(2, LOG_FILE, 2, "iobridge: iobridge.bin has a bad track code; default map used");
        return;
    }
    if (got < 0 && got != OP1F_NO_FILE)
        op1f_log(2, LOG_FILE, 3, "iobridge: iobridge.bin not read (answer %d); default map used", got);
}

static void save_file(void) {
    u32 w1 = 0u, w2 = 0u;
    for (u32 i = 0; i < 4u; ++i) w1 |= (track_map[i] & 0xffu) << (i * 8u);
    for (u32 i = 0; i < 4u; ++i) w2 |= (track_map[4u + i] & 0xffu) << (i * 8u);
    state.file[0] = (u32)FILE_MAGIC;
    state.file[1] = w1;
    state.file[2] = w2;
    int answer = op1f_write(&op1f_card_iobridge, FOLDER, SAVED, state.file, sizeof state.file);
    if (answer == (int)sizeof state.file) {
        state.changed = 0u;
        state.to_write = 0u;
    } else if (answer == OP1F_NOT_NOW) {
        state.to_write = 1u;
    } else {
        state.changed = 0u;
        state.to_write = 0u;
        op1f_log(2, LOG_FILE, 4, "iobridge: iobridge.bin could not be written (answer %d)", answer);
    }
}

// Drain accumulated knob turns from the input thread into whole steps (1024 a detent).
static int knob_steps(volatile int* total, int* seen, int* acc) {
    int now = *total;
    int d = now - *seen;
    *seen = now;
    *acc += d;
    int steps = *acc >> 10;
    *acc -= steps << 10;
    return steps;
}

static void paint(void* canvas) {
    op1f_paint_text(canvas, 16, 8, "IOBRIDGE", LIGHT_GREY, 2);
    char line[96];
    u32 n = 0u;
    u32 ch = word(&op1f_bridge_usb_channels);
    u32 bits = word(&op1f_bridge_usb_bits);
    u32 rate = word(&op1f_bridge_usb_rate);
    u32 errs = word(&op1f_bridge_fmt_errors);
    u32 fill = word(&op1f_bridge_fill);
    if (state.no_base != 0u) {
        n = app(line, n, sizeof line, "NO BRIDGE BASE (needs base 86)");
    } else if (state.busy != 0u) {
        n = app(line, n, sizeof line, "BRIDGE BUSY: REMOVE s3test.pack");
    } else if (ch == 0u) {
        n = app(line, n, sizeof line, "NO USB AUDIO STREAM");
    } else {
        n = app(line, n, sizeof line, "USB ");
        n = app_num(line, n, sizeof line, ch);
        n = app(line, n, sizeof line, "CH ");
        n = app_num(line, n, sizeof line, bits);
        n = app(line, n, sizeof line, "BIT ");
        if (rate == 48000u) n = app(line, n, sizeof line, "48K");
        else if (rate == 44100u) n = app(line, n, sizeof line, "44.1K");
        else { n = app_num(line, n, sizeof line, rate); n = app(line, n, sizeof line, "HZ"); }
        n = app(line, n, sizeof line, state.latency_opt == (u32)LATENCY_LOW ? " TIGHT" : " SAFE");
        n = app(line, n, sizeof line, " F");
        n = app_num(line, n, sizeof line, fill);
        if (errs != 0u) {
            n = app(line, n, sizeof line, " ERR");
            n = app_num(line, n, sizeof line, errs);
        }
    }
    op1f_paint_text(canvas, 250, 14, line, (state.no_base != 0u || state.busy != 0u) ? BRIDGE_RED : DIM_GREY, 1);

    op1f_paint_text(canvas, 16, 42, "TRACK", DIM_GREY, 1);
    op1f_paint_text(canvas, 120, 42, "SOURCE", DIM_GREY, 1);

    for (u32 t = 0; t < (u32)TRACKS; ++t) {
        int y = 56 + (int)t * 17;
        if ((int)t == state.sel) op1f_paint_box(canvas, 8, y - 3, PAGE_W - 16, 16, ROW_BG);
        char num[8];
        u32 at = app_num(num, 0u, sizeof num, t + 1u);
        (void)at;
        unsigned colour = (int)t == state.sel ? LIGHT_GREY : DIM_GREY;
        op1f_paint_text(canvas, 18, y, num, colour, 1);
        char lab[16];
        source_label(lab, sizeof lab, track_map[t]);
        unsigned lc = track_map[t] == 0u ? DIM_GREY : track_map[t] == (u32)SOURCE_MIDI ? LIGHT_BLUE :
                      track_map[t] >= 9u ? OCHRE : LIGHT_GREY;
        if ((int)t == state.sel) lc = LIGHT_GREY;
        op1f_paint_text(canvas, 120, y, lab, lc, 1);
        op1f_paint_text(canvas, 380, y, (track_map[t] >= 1u && track_map[t] <= 12u) ? "AUDIO" : "", DIM_GREY, 1);
    }

    op1f_paint_text(canvas, 16, 196, "BLUE:TRACK  RED:SOURCE  OCHRE:USB MON  GREY:LATENCY", DIM_GREY, 1);
    n = 0u;
    n = app(line, n, sizeof line, "T1:CLOSE  USB MON ");
    char ml[12];
    monitor_label(ml, sizeof ml, state.monitor_opt);
    n = app(line, n, sizeof line, ml);
    n = app(line, n, sizeof line, state.latency_opt == (u32)LATENCY_LOW ? "  LAT LOW  ARM " : "  LAT SAFE  ARM ");
    n = app_num(line, n, sizeof line, popcount8(audio_mask_from_map()));
    n = app(line, n, sizeof line, "  TAKE ");
    n = app_num(line, n, sizeof line, word(&op1f_bridge_takes));
    if (state.line_mon != 0u) n = app(line, n, sizeof line, "  LINE MON ON");
    if (state.clip_free >= 0) {
        n = app(line, n, sizeof line, "  CLIPS ");
        n = app_num(line, n, sizeof line, (u32)state.clip_free);
    }
    op1f_paint_text(canvas, 16, 210, line, state.clip_free >= 0 && state.clip_free < 32 ? BRIDGE_RED : DIM_GREY, 1);
}

extern "C" void iobridge_frame(const Op1fFrame* now) OP1F_NAMED("iobridge_frame");
extern "C" void iobridge_frame(const Op1fFrame* now) {
    if (now == 0 || now->bytes < (u32)FRAME_LEVEL_4) return;
    if (!state.started) {
        state.started = 1u;
        state.last_ms = now->ms;
        state.sel = 0;
        state.monitor_opt = (u32)MONITOR_DEFAULT;              // USB monitor 1+2 on by default
        state.latency_opt = (u32)LATENCY_LOW;
        state.clip_free = -1;
        state.clip_warn = -1;
        state.applied_monitor = 0xffffffffu;
        state.applied_target = 0u;
        state.applied_mask = 0xffffffffu;
        load_file();
        if (&op1f_option != 0) {
            int mo = op1f_option(&op1f_card_iobridge, 0);
            if (mo >= 0 && mo < MONITORS) state.monitor_opt = (u32)mo;
            int lt = op1f_option(&op1f_card_iobridge, 1);
            if (lt >= 0 && lt < LATENCIES) state.latency_opt = (u32)lt;
        }
        int have = (&op1f_bridge_1 != 0 && &op1f_bridge_audio_join != 0 &&
                    &op1f_bridge_record_join != 0 && &op1f_bridge_arm != 0);
        if (have) {
            int audio = op1f_bridge_audio_join(&op1f_card_iobridge, &AUDIO);
            int record = op1f_bridge_record_join(&op1f_card_iobridge, &RECORD);
            if (audio == 1 && record == 1) {
                state.joined = 1u;
                if (&op1f_bridge_input_monitor != 0) {
                    if (op1f_bridge_input_monitor(&op1f_card_iobridge, 1u) == 1) {
                        state.line_mon = 1u;
                        op1f_log(3, LOG_FILE, 17, "iobridge: 1/8 in direct input monitoring on; the jack input is heard directly and not recorded (USB map picks the tracks; re-applied each frame while active)");
                    } else {
                        op1f_log(2, LOG_FILE, 18, "iobridge: the base refused the 1/8 in direct input monitor");
                    }
                } else {
                    op1f_log(2, LOG_FILE, 18, "iobridge: this base has no 1/8 in direct input monitor; update base.pack");
                }
                char ml[12];
                monitor_label(ml, sizeof ml, state.monitor_opt);
                u32 tgt = state.latency_opt == (u32)LATENCY_LOW ? (u32)TARGET_LOW : (u32)TARGET_SAFE;
                op1f_log(3, LOG_FILE, 5, "iobridge: joined the bridge; %u armed audio track(s); USB monitor %s; latency %s (%u frames)",
                         popcount8(audio_mask_from_map()), ml, state.latency_opt == (u32)LATENCY_LOW ? "low" : "safe", tgt);
            } else {
                if (audio == 1 && &op1f_bridge_end != 0) op1f_bridge_end(&op1f_card_iobridge);
                state.busy = 1u;
                op1f_log(2, LOG_FILE, 6, "iobridge: the bridge is busy (audio=%d record=%d); remove the other bridge pack (s3test)", audio, record);
            }
        } else {
            state.no_base = 1u;
            op1f_log(2, LOG_FILE, 7, "iobridge: base has no bridge API (needs base 86 with the bridge sink and record place)");
        }
    }

    // Page open from settings PACKS: show the blank page from this frame (allowed here).
    if (open_req != 0u) {
        open_req = 0u;
        if (op1f_page_show(&op1f_card_iobridge, 0, 0) == 0)
            op1f_log(2, LOG_FILE, 8, "iobridge: the base refused the page");
    }
    if (close_req != 0u) {
        close_req = 0u;
        op1f_page_close(&op1f_card_iobridge);
    }
    u32 shown = now->page == &op1f_card_iobridge ? 1u : 0u;
    if (shown && !state.shown) {
        op1f_log(3, LOG_FILE, 9, "iobridge: page opened");
    }
    if (!shown && state.shown) {
        if (state.changed != 0u) state.to_write = 1u;
        op1f_log(3, LOG_FILE, 10, "iobridge: page closed; map has %u armed audio track(s)", popcount8(audio_mask_from_map()));
    }
    state.shown = shown;

    // Knob turns (only while the page is shown; the input function took them there).
    int sb = knob_steps(&turn_blue, &state.seen_blue, &state.acc_blue);
    if (sb != 0) state.sel = wrap_sel(state.sel + sb);

    int sr = knob_steps(&turn_red, &state.seen_red, &state.acc_red);
    if (sr != 0) {
        int code = wrap_src((int)track_map[state.sel] + sr);
        if ((u32)code != track_map[state.sel]) {
            track_map[state.sel] = (u32)code;
            state.changed = 1u;
            state.to_write = 0u;
            char lab[16];
            source_label(lab, sizeof lab, (u32)code);
            op1f_log(3, LOG_FILE, 11, "iobridge: track %d <- %.15s", state.sel + 1, lab);
        }
    }

    int so = knob_steps(&turn_ochre, &state.seen_ochre, &state.acc_ochre);
    if (so != 0) {
        int v = (int)state.monitor_opt + so;
        while (v < 0) v += MONITORS;
        while (v >= MONITORS) v -= MONITORS;
        if ((u32)v != state.monitor_opt) {
            state.monitor_opt = (u32)v;
            if (&op1f_option_set != 0) op1f_option_set(&op1f_card_iobridge, 0u, (u32)v);
            char ml[12];
            monitor_label(ml, sizeof ml, (u32)v);
            op1f_log(3, LOG_FILE, 12, "iobridge: USB monitor %s", ml);
        }
    }

    int sg = knob_steps(&turn_grey, &state.seen_grey, &state.acc_grey);
    if (sg != 0) {
        int v = (int)state.latency_opt + sg;
        while (v < 0) v += LATENCIES;
        while (v >= LATENCIES) v -= LATENCIES;
        if ((u32)v != state.latency_opt) {
            state.latency_opt = (u32)v;
            if (&op1f_option_set != 0) op1f_option_set(&op1f_card_iobridge, 1u, (u32)v);
            op1f_log(3, LOG_FILE, 13, "iobridge: latency %s (%u frames)", v == LATENCY_LOW ? "low" : "safe",
                     v == LATENCY_LOW ? TARGET_LOW : TARGET_SAFE);
        }
    }

    // Base options can also change on the base side; read them back each frame (one byte each).
    if (&op1f_option != 0) {
        int mo = op1f_option(&op1f_card_iobridge, 0);
        if (mo >= 0 && mo < MONITORS) state.monitor_opt = (u32)mo;
        int lt = op1f_option(&op1f_card_iobridge, 1);
        if (lt >= 0 && lt < LATENCIES) state.latency_opt = (u32)lt;
    }

    if (state.joined != 0u) {
        // Re-apply the 1/8" line direct monitor each frame: stock input changes are overridden and the monitor and the
        // zero-input record rule stay on for as long as this pack holds the bridge.
        if (state.line_mon != 0u && &op1f_bridge_input_monitor != 0)
            op1f_bridge_input_monitor(&op1f_card_iobridge, 1u);
        if (state.monitor_opt != state.applied_monitor && &op1f_bridge_monitor != 0) {
            unsigned left = 8u, right = 8u;
            if (state.monitor_opt >= 1u && state.monitor_opt < (u32)MONITORS) {
                u32 p = state.monitor_opt - 1u;
                left = p * 2u;
                right = p * 2u + 1u;
            }
            if (op1f_bridge_monitor(&op1f_card_iobridge, left, right) == 1) {
                state.applied_monitor = state.monitor_opt;
                char ml[12];
                monitor_label(ml, sizeof ml, state.monitor_opt);
                op1f_log(3, LOG_FILE, 20, "iobridge: USB monitor pair %s is set in the base", ml);
            }
        }
        u32 want_target = state.latency_opt == (u32)LATENCY_LOW ? (u32)TARGET_LOW : (u32)TARGET_SAFE;
        if (state.applied_target != want_target && &op1f_bridge_set_target != 0) {
            if (op1f_bridge_set_target(&op1f_card_iobridge, want_target) == 1)
                state.applied_target = want_target;
        }
        u32 mask = audio_mask_from_map();
        if (mask != state.applied_mask) {
            if (op1f_bridge_arm(&op1f_card_iobridge, mask) == 1)
                state.applied_mask = mask;
        }
        if (&op1f_bridge_tempo_follow != 0) op1f_bridge_tempo_follow(&op1f_card_iobridge);
    }

    // Clip store free records: stock LIFT and DROP fail when the 512-record clip store is full. Show the count on
    // the page; log a warning while it is low.
    if (&op1f_bridge_clip_free != 0) {
        state.clip_free = op1f_bridge_clip_free();
        if (state.clip_free >= 0 && state.clip_free < 32) {
            if (state.clip_free != state.clip_warn) {
                state.clip_warn = state.clip_free;
                op1f_log(2, LOG_FILE, 19, "iobridge: clip store low: %d free clip slot(s); LIFT and DROP need a free slot", state.clip_free);
            }
        } else {
            state.clip_warn = -1;
        }
    }

    // Log when the USB stream format first appears or changes.
    u32 ch = word(&op1f_bridge_usb_channels);
    u32 bits = word(&op1f_bridge_usb_bits);
    u32 rate = word(&op1f_bridge_usb_rate);
    if (ch != state.last_usb_ch || bits != state.last_usb_bits || rate != state.last_usb_rate) {
        state.last_usb_ch = ch;
        state.last_usb_bits = bits;
        state.last_usb_rate = rate;
        if (ch != 0u)
            op1f_log(3, LOG_FILE, 14, "iobridge: USB host audio format %u ch, %u bits, %u Hz%s", ch, bits, rate,
                     word(&op1f_bridge_usb_resampled) != 0u ? " (resampled 48k to 44.1k)" : "");
        else
            op1f_log(3, LOG_FILE, 15, "iobridge: no USB host audio stream format yet");
    }

    if (!now->disk && state.to_write != 0u) save_file();

    if (shown != 0u && now->canvas != 0) paint(now->canvas);

    if (now->ms - state.last_ms >= 500u) {
        state.last_ms = now->ms;
        if (state.countdown < 0xffffffffu) state.countdown = state.countdown + 1u;
        if (state.countdown == 4u) {                          // one status line every 2 s while running
            state.countdown = 0u;
            op1f_log(3, LOG_FILE, 16,
                     "iobridge: usb=%uch/%ubit/%uHz resample=%u fill=%u tgt=%u blocks=%u fills=%u takes=%u under=%u over=%u drop=%u dup=%u mon_calls=%u mon_stage=%u mon_blocks=%u mon_sel=%x mon_peak=%x fmt_err=%u",
                     ch, bits, rate, word(&op1f_bridge_usb_resampled), word(&op1f_bridge_fill),
                     state.applied_target, word(&op1f_bridge_blocks), fill_calls, word(&op1f_bridge_takes),
                     word(&op1f_bridge_underruns), word(&op1f_bridge_overruns), word(&op1f_bridge_drops),
                     word(&op1f_bridge_dups), mon_live_calls, mon_stage_calls, mon_blocks,
                     word(&op1f_bridge_monitor_channels), mon_peak, word(&op1f_bridge_fmt_errors));
        }
    }
}
