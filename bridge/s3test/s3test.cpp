// Stage 3/4 bridge record test pack, version 6 (bridge/PATCH_MAP.md, stages 3 and 4). Needs a base with the bridge
// API of base 86 (op1f_bridge_1 and the counters op1f_bridge_takes and later); the cycle probe words are optional.
//
// The pack joins the base's bridge audio place and record place, stages all eight USB host channels, and arms tracks
// 1 to 4, or tracks 1 to 8 when the 8 tracks pack (v27) offers op1f_cache_tracks == 8. The base calls s3test_block
// once per 64-frame audio block with the eight channels; the pack stages the channels and measures their peak.
// During a bridge take the base calls s3test_fill inside the stock record step; the pack copies each armed track's
// staged channel into both left and right (mono on both sides), tracks the peak written per track, and returns the
// written mask.
//
// Version 5: the pack stays in normal arm after each report (version 3 moved the mode by itself, normal -> split
// -> off, which could leave it in split or off and stopped recording). Shift + Help still steps the ring when this
// pack receives it (the meter pack claims Shift + Help on a unit where it is installed). In off mode the pack
// watches the stock recording byte: after a stock take it logs an off check report (no bridge take, no fill, no
// gated block during stock recording) and returns to normal. Off mode returns to normal with a note after 30 s
// without stock recording. The status lines also log the base's cycle probes (audio place, record place, stock
// record step, pack fill) and whether the base muted the armed tracks' playback during a take. Base 86 follows
// the tape's speed: the bridge writes by the tape's advance and resamples, so a tape in midi sync records too.
//
// Version 6: each frame the pack calls the base's op1f_bridge_tempo_follow (weak; optional), so while midi sync
// drives the tape the base moves the Field tape tempo to the OP-XY clock tempo (closest tenth of a BPM) and the
// tape runs at 1:1. While the tape is stopped the base samples the stock clock ratio word, so the Field tempo
// settles before the tape moves. The probe line adds bpm=<OP-XY BPM matched>, sets=<tempo changes> and
// spd=<ratio sample x 1000, 1000 = 1:1>.
//
// Version 4: the card is level 4 and the pack joins the base's late paint call (base 61 on). During a bridge take it
// paints the written range of every written track but the selected one as a red clip bar in the band the tape view
// gives for that track (five rows in the 8 tracks lanes; the selected track keeps the stock tape screen's own red
// recording bar). The bars use the base's live take words (op1f_bridge_take_active, op1f_bridge_live_mask,
// op1f_bridge_live_start and op1f_bridge_live_stop); after the take ends the stock clips take over. The late paint
// and tape view names are optional weak imports.
//
// The frame function logs status every 500 ms and, after each take, one self-checking REPORT line with a PASS or
// FAIL verdict plus DETAIL lines per track. The report compares the take against what the pack and base should have
// done: split expected in split mode, taken mask == armed mask, nonzero fills and take peaks per armed track, per-track
// base block counts, base clips == written tracks minus the selected track, and zero gated, underrun, overrun, clip
// miss and skip counts. The saved log holds the verdict; no live view is needed.
//
// Audio-thread rules in s3test_block and s3test_fill: no logging, no float, no division except shifts, no allocation,
// no firmware call. They read stock tape words read-only (bridge/PATCH_MAP.md section 2).
//
// No firmware patch sites: the pack changes no place of the firmware. The bridge names are weak imports, so an older
// base loads the pack and the frame function logs that the base is too old.

#include "build_r6e_card.h"

typedef unsigned int u32;
typedef int i32;
typedef unsigned char u8;

// The bridge's names as weak names: their addresses are 0 on a base without them.
extern "C" const char op1f_bridge_1 OP1F_NAMED("op1f_bridge_1") __attribute__((weak));
extern "C" int op1f_bridge_audio_join(const Op1fCard* card, const Op1fBridgeAudio* join) OP1F_NAMED("op1f_bridge_audio_join") __attribute__((weak));
extern "C" int op1f_bridge_record_join(const Op1fCard* card, const Op1fBridgeRecord* join) OP1F_NAMED("op1f_bridge_record_join") __attribute__((weak));
extern "C" int op1f_bridge_arm(const Op1fCard* card, unsigned mask) OP1F_NAMED("op1f_bridge_arm") __attribute__((weak));
extern "C" void op1f_bridge_end(const Op1fCard* card) OP1F_NAMED("op1f_bridge_end") __attribute__((weak));
extern "C" int op1f_bridge_latch_split(const Op1fCard* card, unsigned on) OP1F_NAMED("op1f_bridge_latch_split") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_blocks OP1F_NAMED("op1f_bridge_blocks") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_overruns OP1F_NAMED("op1f_bridge_overruns") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_underruns OP1F_NAMED("op1f_bridge_underruns") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_drops OP1F_NAMED("op1f_bridge_drops") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_dups OP1F_NAMED("op1f_bridge_dups") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_tracks OP1F_NAMED("op1f_bridge_tracks") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_takes OP1F_NAMED("op1f_bridge_takes") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_split_takes OP1F_NAMED("op1f_bridge_split_takes") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_gated OP1F_NAMED("op1f_bridge_gated") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_clips OP1F_NAMED("op1f_bridge_clips") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_clip_misses OP1F_NAMED("op1f_bridge_clip_misses") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_clip_mask OP1F_NAMED("op1f_bridge_clip_mask") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_clip_start OP1F_NAMED("op1f_bridge_clip_start") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_clip_end OP1F_NAMED("op1f_bridge_clip_end") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_skips OP1F_NAMED("op1f_bridge_skips") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_track_blocks[8] OP1F_NAMED("op1f_bridge_track_blocks") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_last_mask OP1F_NAMED("op1f_bridge_last_mask") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_last_start OP1F_NAMED("op1f_bridge_last_start") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_last_end OP1F_NAMED("op1f_bridge_last_end") __attribute__((weak));
// Optional probe words of a base 86 with the cycle probes (0 or absent on an older bridge base).
extern "C" volatile unsigned op1f_bridge_audio_cycles OP1F_NAMED("op1f_bridge_audio_cycles") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_audio_peak OP1F_NAMED("op1f_bridge_audio_peak") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_record_cycles OP1F_NAMED("op1f_bridge_record_cycles") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_record_peak OP1F_NAMED("op1f_bridge_record_peak") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_stock_cycles OP1F_NAMED("op1f_bridge_stock_cycles") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_stock_peak OP1F_NAMED("op1f_bridge_stock_peak") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_fill_cycles OP1F_NAMED("op1f_bridge_fill_cycles") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_fill_peak OP1F_NAMED("op1f_bridge_fill_peak") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_playback_mute OP1F_NAMED("op1f_bridge_playback_mute") __attribute__((weak));
// Tempo follow words of a base 86 with the tempo follow (0 or absent on an older bridge base).
extern "C" int op1f_bridge_tempo_follow(const Op1fCard* card) OP1F_NAMED("op1f_bridge_tempo_follow") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_tempo_sets OP1F_NAMED("op1f_bridge_tempo_sets") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_bpm10 OP1F_NAMED("op1f_bridge_bpm10") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_speed OP1F_NAMED("op1f_bridge_speed") __attribute__((weak));
// Live take words of a base 86 with the live range (0 or absent on an older bridge base).
extern "C" volatile unsigned op1f_bridge_take_active OP1F_NAMED("op1f_bridge_take_active") __attribute__((weak));
extern "C" volatile unsigned op1f_bridge_live_mask OP1F_NAMED("op1f_bridge_live_mask") __attribute__((weak));
extern "C" volatile int op1f_bridge_live_start[8] OP1F_NAMED("op1f_bridge_live_start") __attribute__((weak));
extern "C" volatile int op1f_bridge_live_stop[8] OP1F_NAMED("op1f_bridge_live_stop") __attribute__((weak));
// Base 61's late paint call and base 55's tape view, as weak names: their addresses are 0 on an older base.
extern "C" const char op1f_late_1 OP1F_NAMED("op1f_late_1") __attribute__((weak));
extern "C" int op1f_late_join(const Op1fCard* card, Op1fLateFn fn) OP1F_NAMED("op1f_late_join") __attribute__((weak));
extern "C" const char op1f_tape_view_1 OP1F_NAMED("op1f_tape_view_1") __attribute__((weak));
extern "C" const Op1fTapeView* op1f_tape_view(void) OP1F_NAMED("op1f_tape_view") __attribute__((weak));
extern "C" int op1f_tape_view_column(unsigned frame, unsigned place, int* column) OP1F_NAMED("op1f_tape_view_column") __attribute__((weak));
extern "C" int op1f_tape_now(Op1fTapeNow* now) OP1F_NAMED("op1f_tape_now") __attribute__((weak));
// The 8 tracks pack (v27) offers this: 8 with eight-track cache, 4 after its fallback, 0 without the pack.
extern "C" unsigned op1f_cache_tracks OP1F_NAMED("op1f_cache_tracks") __attribute__((weak));

// The pack's own card, written by tools/pack_build.py from its recipe.
extern "C" const Op1fCard op1f_card_s3test OP1F_NAMED("op1f_card_s3test");

static const char LOG_FILE[] = "op1f/s3test.cpp";
enum {
    PERIOD_MS = 500,
    BLOCK = 64,
    TRACKS = 8,
    KEY_HELP = 0,
    INPUT_LEVEL_2 = 36,
    FRAME_LEVEL_4 = 40,
    MODE_TAPE = 2,
    SCREEN_TAPE = 27,
    TAPE_VIEW_BYTES = 60,
    CLIP_ROWS = 5,                // rows of a stock clip bar; in a taller band the bar is centred
    BRIDGE_RED = OP1F_COLOUR(0xe5, 0x28, 0x17),
    TAPE_CHUNK_FRAMES = 16384,
    OFF_WAIT_TICKS = 2,          // 1 s with the stock recording byte 0 after a stock take: off check
    OFF_IDLE_TICKS = 60          // 30 s in off mode with no stock recording: skip the off check
};

// Stock tape words on OS 1.7.3+0, read-only (bridge/PATCH_MAP.md section 2):
//   0x11905a18  tape place, in 64ths of a frame (first frame of the block read now)
//   0x848ce538  recording byte (0 on the latch block before the stock record step sets it)
//   0x11905a04  transport (0 stopped, 1 recording, 2 playing, 3 winding)
//   0x11905a08  selected track (0 to 7)
static u32 block_start_frame(void) {
    i32 p = *(volatile i32*)0x11905a18u;
    i32 f = p - 0x800;
    if ((u32)f > 0xf0000000u) f = 0;
    f = f >> 6;
    if (f < 0) f = 0;
    return (u32)f;
}

static u32 stock_recording(void) {
    return (u32)(*(volatile u8*)0x848ce538u);
}

// Sample magnitude; -2^31 stays 2^31, which is enough for a peak.
static inline u32 sample_mag(i32 v) {
    u32 a = (u32)v;
    if ((a & 0x80000000u) != 0u) a = 0u - a;
    return a;
}

// Audio thread only: written in block, read in fill in the same audio block.
static i32 staged[TRACKS][BLOCK];

// Each volatile word below has one writer thread: block writes window_peak[c], fill writes take_peak and its sequence
// count (odd while fill updates take_peak), and the frame function writes peak_clear and reads the rest.
static volatile u32 window_peak[TRACKS];          // max |sample| of each channel since the last peak_clear
static volatile u32 peak_clear;                   // frame function increments it after reading window_peak
static volatile u32 take_peak[TRACKS];            // max |sample| written per track since the last take start
static volatile u32 take_mask;                    // tracks the pack filled in the take (with take_peak's count)
static volatile u32 take_seq;                     // odd while fill updates take_peak and take_mask
static volatile u32 block_calls;
static volatile u32 fill_calls;
static volatile u32 last_fill_frame;
static volatile u32 last_flags;
static volatile u32 seen_flags;
static volatile u32 gated_blocks;

// Audio thread only: fill run tracking.
static u32 peak_clear_seen;
static u32 have_fill;
static u32 last_fill_blocks;
static u32 fill_takes_seen;
static u32 fill_split_seen;
// Take-start snapshots of the base counters, written by fill on the latch block (audio thread) before any take write,
// with fill_capture_take set last. The frame function waits for fill_capture_take to equal the new take number.
static volatile u32 fill_capture_take;
static volatile u32 fc_base_fills;
static volatile u32 fc_base_clips;
static volatile u32 fc_base_miss;
static volatile u32 fc_base_skip;
static volatile u32 fc_base_gated;
static volatile u32 fc_base_under;
static volatile u32 fc_base_over;
static volatile u32 fc_base_blocks[TRACKS];
static volatile u32 fc_selected;

// Latched fill event, published by fill with a sequence count (fields first, count last).
// kind 0 is a take start; kind 1 is fill resuming after a GATED pause inside the same take.
static volatile u32 burst_seq;
static volatile u32 burst_kind;
static volatile u32 burst_frame;
static volatile u32 burst_mask;
static volatile u32 burst_blocks;
static volatile u32 burst_split;

// Written by the input function (a single word); read and applied by the frame function.
static volatile u32 toggle_requests;

// Audio thread, once per 64-frame block.
extern "C" void s3test_block(unsigned seq, const int* const channels[8], unsigned flags) OP1F_NAMED("s3test_block");
extern "C" void s3test_block(unsigned seq, const int* const channels[8], unsigned flags) {
    (void)seq;
    u32 pk[TRACKS];
    for (u32 c = 0; c < (u32)TRACKS; ++c) {
        u32 p = 0;
        const i32* in = channels[c];
        if (in != 0) {
            for (u32 i = 0; i < (u32)BLOCK; ++i) {
                i32 v = in[i];
                staged[c][i] = v;
                u32 a = sample_mag(v);
                if (a > p) p = a;
            }
        } else {
            for (u32 i = 0; i < (u32)BLOCK; ++i) staged[c][i] = 0;
        }
        pk[c] = p;
    }
    u32 clear = peak_clear;
    if (clear != peak_clear_seen) {
        peak_clear_seen = clear;
        for (u32 c = 0; c < (u32)TRACKS; ++c) window_peak[c] = pk[c];
    } else {
        for (u32 c = 0; c < (u32)TRACKS; ++c) {
            u32 wp = window_peak[c];
            if (pk[c] > wp) window_peak[c] = pk[c];
        }
    }
    last_flags = flags;
    seen_flags = seen_flags | flags;
    if ((flags & (u32)OP1F_BRIDGE_GATED) != 0u) gated_blocks = gated_blocks + 1u;
    block_calls = block_calls + 1u;
}

static const Op1fBridgeAudio AUDIO = { sizeof(Op1fBridgeAudio), 0, s3test_block };

// Audio thread, inside the base record place only while a bridge take is active and its gate is open.
extern "C" unsigned s3test_fill(unsigned armed, int* const left[8], int* const right[8]) OP1F_NAMED("s3test_fill");
extern "C" unsigned s3test_fill(unsigned armed, int* const left[8], int* const right[8]) {
    u32 bpeak[TRACKS];
    for (u32 t = 0; t < (u32)TRACKS; ++t) bpeak[t] = 0;
    u32 done = 0;
    for (u32 t = 0; t < (u32)TRACKS; ++t) {
        if ((armed & (1u << t)) == 0u) continue;
        i32* l = left[t];
        i32* r = right[t];
        if (l == 0 || r == 0) continue;
        const i32* src = staged[t];
        u32 pk = 0;
        for (u32 i = 0; i < (u32)BLOCK; ++i) {
            i32 v = src[i];
            l[i] = v;
            r[i] = v;
            u32 a = sample_mag(v);
            if (a > pk) pk = a;
        }
        bpeak[t] = pk;
        done |= 1u << t;
    }
    u32 tk = op1f_bridge_takes;
    u32 sp = op1f_bridge_split_takes;
    u32 b = block_calls;
    u32 start = block_start_frame();
    u32 split = sp != fill_split_seen ? 1u : 0u;                 // the base counted this new take as split
    u32 rec = stock_recording();
    last_fill_frame = start;
    int fresh = (tk != fill_takes_seen) || !have_fill || rec == 0u;   // new take (take counter changed or stock start)
    u32 gap = !have_fill || b > last_fill_blocks + 1u;
    if (fresh) {
        fc_base_fills = fill_calls;
        fc_base_clips = op1f_bridge_clips;
        fc_base_miss = op1f_bridge_clip_misses;
        fc_base_skip = op1f_bridge_skips;
        fc_base_gated = op1f_bridge_gated;
        fc_base_under = op1f_bridge_underruns;
        fc_base_over = op1f_bridge_overruns;
        for (u32 t = 0; t < (u32)TRACKS; ++t) fc_base_blocks[t] = op1f_bridge_track_blocks[t];
        fc_selected = (u32)(*(volatile i32*)0x11905a08u);
        fill_capture_take = tk;                                      // published last
    }
    if (fresh || done != 0u) {
        u32 kind = 0xffffffffu;
        if (done != 0u) {
            if (fresh) kind = 0u;                                    // take start
            else if (gap) kind = 1u;                                 // gate-paused take resumed
        }
        take_seq = take_seq + 1u;                                    // odd while the eight take peaks change
        if (fresh) {
            for (u32 t = 0; t < (u32)TRACKS; ++t) take_peak[t] = bpeak[t];
            take_mask = done;
        } else {
            for (u32 t = 0; t < (u32)TRACKS; ++t) {
                if (bpeak[t] > take_peak[t]) take_peak[t] = bpeak[t];
            }
            take_mask = take_mask | done;
        }
        take_seq = take_seq + 1u;                                    // even: one take's peaks and mask
        if (kind != 0xffffffffu) {
            burst_kind = kind;
            burst_frame = start;
            burst_mask = done;
            burst_blocks = b;
            burst_split = split;
            burst_seq = burst_seq + 1u;                              // published last
        }
    }
    fill_takes_seen = tk;
    fill_split_seen = sp;
    last_fill_blocks = b;
    have_fill = 1;
    fill_calls = fill_calls + 1u;
    return done;
}

static const Op1fBridgeRecord RECORD = { sizeof(Op1fBridgeRecord), 0, s3test_fill };

// Keys: on the key thread, write one word only; no log, no base call (docs/level-4.md). Shift + Help is only a
// best-effort manual step: on a unit with the meter pack installed, that pack takes Shift + Help first. The pack
// stays in normal arm after each report, so every take records.
extern "C" int s3test_input(const Op1fInput* e) OP1F_NAMED("s3test_input");
extern "C" int s3test_input(const Op1fInput* e) {
    if (e == 0 || e->bytes < (u32)INPUT_LEVEL_2) return 0;
    if (e->what == (u32)OP1F_DOWN_SHIFT && e->key == (u32)KEY_HELP) {
        toggle_requests = toggle_requests + 1u;
        return 1;
    }
    if (e->what == (u32)OP1F_UP) return 1;                  // the up of a key whose down this pack took
    return 0;
}

static struct {
    u32 started;
    u32 last_ms;
    u32 tried;
    u32 joined;
    u32 supported;              // 4 or 8 tracks the base writes
    u32 full_mask;              // 0x0f or 0xff
    u32 mode;                   // 0 normal arm, 1 split-test arm, 2 off
    u32 want_mode;
    u32 arm_mask;
    u32 toggles_seen;
    u32 burst_seen;
    u32 gated_seen;
    u32 gated_active;
    // take counter and tick tracking
    u32 takes_prev;
    u32 split_prev;
    u32 fills_last_tick;
    u32 takes_last_tick;
    u32 gated_last_tick;
    u32 take_pending;
    u32 quiet_ticks;
    // snapshot taken when the frame function first sees the new take
    u32 take_num;
    u32 take_prev_num;
    u32 take_arm;
    u32 take_mode;
    u32 take_selected;
    u32 take_split_delta;
    u32 take_base_fills;
    u32 take_base_clips;
    u32 take_base_miss;
    u32 take_base_skip;
    u32 take_base_gated;
    u32 take_base_under;
    u32 take_base_over;
    u32 take_base_blocks[TRACKS];
    // latest published take peaks
    u32 take_peaks[TRACKS];
    u32 take_fill_mask;
    // off-mode stock recording check
    u32 off_start_takes;
    u32 off_start_fills;
    u32 off_start_gated;
    u32 off_start_blocks;
    u32 off_seen;               // stock recording byte seen since off mode began
    u32 off_frames;             // frames with the stock recording byte set
    u32 off_wait;               // 500 ms ticks with the recording byte 0 after it was seen
    u32 off_ticks;              // 500 ms ticks in off mode with no stock recording seen
    u32 late_tried;
} state;

static void snapshot_window(u32 out[TRACKS]) {
    for (u32 c = 0; c < (u32)TRACKS; ++c) out[c] = window_peak[c];
    peak_clear = peak_clear + 1u;                        // block resets window_peak on its next call
}

static void snapshot_take(void) {
    for (u32 tries = 0; tries < 4u; ++tries) {
        u32 s1 = take_seq;
        u32 tmp[TRACKS];
        for (u32 t = 0; t < (u32)TRACKS; ++t) tmp[t] = take_peak[t];
        u32 fm = take_mask;
        u32 s2 = take_seq;
        if (s1 == s2 && (s1 & 1u) == 0u) {               // stable snapshot of one take's peak set and mask
            for (u32 t = 0; t < (u32)TRACKS; ++t) state.take_peaks[t] = tmp[t];
            state.take_fill_mask = fm;
            return;
        }
    }
}

static u32 popcount8(u32 m) {
    u32 n = 0;
    for (u32 t = 0; t < 8u; ++t) {
        if ((m & (1u << t)) != 0u) ++n;
    }
    return n;
}

static u32 fail_add(char* out, u32 n, const char* tag) {
    if (n != 0u && n < 70u) out[n++] = ',';
    while (*tag != 0 && n < 70u) out[n++] = *tag++;
    out[n] = 0;
    return n;
}

static const char* mode_name(u32 m) {
    return m == 0u ? "normal" : m == 1u ? "split" : "off";
}

// Display thread. Take the off-mode baselines. op1f_bridge_arm(0) has made the base release the arm.
static void off_reset(void) {
    state.arm_mask = 0u;
    state.mode = 2u;
    state.want_mode = 2u;
    state.off_start_takes = op1f_bridge_takes;
    state.off_start_fills = fill_calls;
    state.off_start_gated = op1f_bridge_gated;
    state.off_start_blocks = block_calls;
    state.off_seen = 0u;
    state.off_frames = 0u;
    state.off_wait = 0u;
    state.off_ticks = 0u;
}

// Display thread. Set the arm and the split-latch switch for one mode and log it. `why` names what moved the mode.
static int set_mode(u32 want, const char* why) {
    if (want == 2u) {
        int a = op1f_bridge_arm(&op1f_card_s3test, 0u);
        if (a != 1) return 0;
        int l = op1f_bridge_latch_split(&op1f_card_s3test, 0u);
        if (l != 1) return 0;
        off_reset();
        op1f_log(3, LOG_FILE, 4, "s3test: mode=off arm=0 latch_split=off tracks=1..%u (%s); record a 1 s stock take",
                 state.supported, why);
        return 1;
    }
    u32 mask = state.full_mask;
    int a = op1f_bridge_arm(&op1f_card_s3test, mask);
    if (a != 1) return 0;
    int l = op1f_bridge_latch_split(&op1f_card_s3test, want == 1u ? 1u : 0u);
    if (l != 1) {                                         // do not leave the arm set without its mode
        op1f_bridge_arm(&op1f_card_s3test, 0u);
        return 0;
    }
    state.arm_mask = mask;
    state.mode = want;
    state.want_mode = want;
    op1f_log(3, LOG_FILE, 4, "s3test: mode=%s arm=%x latch_split=%s tracks=1..%u (%s)", mode_name(want), mask,
             want == 1u ? "on" : "off", state.supported, why);
    return 1;
}

// A weak probe word: 0 when an older base has no such name.
static u32 probe_word(const volatile unsigned* p) {
    return p != 0 ? *p : 0u;
}

// Display thread. Move to the next mode of the ring: normal -> split -> off -> normal.
static void next_mode(const char* why) {
    u32 next = state.mode == 0u ? 1u : state.mode == 1u ? 2u : 0u;
    if (!set_mode(next, why)) {
        op1f_log(2, LOG_FILE, 5, "s3test: the base refused mode=%s", mode_name(next));
    }
}

// Display thread. Log the self-checking report for the take that just ended.
static void report_take(u32 fills_now, u32 split_now, u32 gated_now, u32 clips_now, u32 miss_now, u32 skip_now,
                        u32 under_now, u32 over_now) {
    snapshot_take();
    u32 tk = state.take_num;
    u32 arm = state.take_arm;
    u32 expected = arm & state.full_mask;
    u32 written = op1f_bridge_last_mask;
    u32 start = op1f_bridge_last_start;
    u32 end = op1f_bridge_last_end;
    u32 clip_mask = op1f_bridge_clip_mask;
    u32 clip_start = op1f_bridge_clip_start;
    u32 clip_stop = op1f_bridge_clip_end;
    u32 fills = fills_now - state.take_base_fills;
    u32 clips = clips_now - state.take_base_clips;
    u32 miss = miss_now - state.take_base_miss;
    u32 skip = skip_now - state.take_base_skip;
    u32 gated = gated_now - state.take_base_gated;
    u32 under = under_now - state.take_base_under;
    u32 over = over_now - state.take_base_over;
    u32 takes_delta = tk - state.take_prev_num;
    u32 split_delta = state.take_split_delta;
    u32 sel = state.take_selected;
    u32 selbit = sel < 8u ? (1u << sel) : 0u;
    u32 want_clip_mask = written & ~selbit;
    u32 want_clips = popcount8(want_clip_mask);
    u32 blocks[TRACKS];
    for (u32 t = 0; t < (u32)TRACKS; ++t) {
        blocks[t] = op1f_bridge_track_blocks[t] - state.take_base_blocks[t];
    }
    char fail[72];
    u32 n = 0;
    fail[0] = 0;
    if (written != expected || arm == 0u) n = fail_add(fail, n, "mask");
    if (takes_delta != 1u) n = fail_add(fail, n, "takes");
    if (fills == 0u) n = fail_add(fail, n, "fills");
    if (state.take_mode == 1u && split_delta == 0u) n = fail_add(fail, n, "split");
    if (state.take_fill_mask != expected) n = fail_add(fail, n, "fillmask");
    if (end <= start) n = fail_add(fail, n, "range");
    for (u32 t = 0; t < (u32)TRACKS; ++t) {
        u32 bit = 1u << t;
        if ((expected & bit) != 0u) {
            if (blocks[t] == 0u) n = fail_add(fail, n, "blocks");
            if (state.take_peaks[t] == 0u) n = fail_add(fail, n, "peaks");
        } else if (blocks[t] != 0u) {
            n = fail_add(fail, n, "blocks");
        }
    }
    if (clips != want_clips) n = fail_add(fail, n, "clips");
    if (clip_mask != want_clip_mask) n = fail_add(fail, n, "clipmask");
    if (want_clip_mask != 0u && (clip_start != start || clip_stop != end)) n = fail_add(fail, n, "cliprange");
    if (miss != 0u) n = fail_add(fail, n, "miss");
    if (skip != 0u) n = fail_add(fail, n, "skip");
    if (gated != 0u) n = fail_add(fail, n, "gated");
    if (under != 0u) n = fail_add(fail, n, "under");
    if (over != 0u) n = fail_add(fail, n, "over");
    const char* verdict = n == 0u ? "PASS" : "FAIL";
    op1f_log(3, LOG_FILE, 12,
             "s3test: REPORT take=%u verdict=%s mode=%s split=%s arm=%x mask=%x fills=%u clips=%u/%u gated=%u miss=%u skip=%u under=%u over=%u fail=%s",
             tk, verdict, mode_name(state.take_mode), split_delta != 0u ? "yes" : "no", arm, written, fills, clips,
             want_clips, gated, miss, skip, under, over, n == 0u ? "none" : fail);
    op1f_log(3, LOG_FILE, 13, "s3test: DETAIL take=%u start=%u end=%u peaks=%u/%u/%u/%u/%u/%u/%u/%u",
             tk, start, end, state.take_peaks[0], state.take_peaks[1], state.take_peaks[2], state.take_peaks[3],
             state.take_peaks[4], state.take_peaks[5], state.take_peaks[6], state.take_peaks[7]);
    op1f_log(3, LOG_FILE, 14, "s3test: DETAIL take=%u blocks=%u/%u/%u/%u/%u/%u/%u/%u fills_seen=%u split_takes=%u",
             tk, blocks[0], blocks[1], blocks[2], blocks[3], blocks[4], blocks[5], blocks[6], blocks[7], fills,
             split_now);
    op1f_log(3, LOG_FILE, 15, "s3test: CLIP take=%u mask=%x expect=%x start=%u stop=%u want=%u got=%u",
             tk, clip_mask, want_clip_mask, clip_start, clip_stop, want_clips, clips);
}

// Display thread. Log the off-mode check after a stock take and return to normal mode.
static void report_offcheck(u32 takes_now, u32 fills_now, u32 gated_now) {
    u32 takes_delta = takes_now - state.off_start_takes;
    u32 fills_delta = fills_now - state.off_start_fills;
    u32 gated_delta = gated_now - state.off_start_gated;
    u32 blocks_delta = block_calls - state.off_start_blocks;
    char fail[72];
    u32 n = 0;
    fail[0] = 0;
    if (state.off_seen == 0u) n = fail_add(fail, n, "stock");
    if (takes_delta != 0u) n = fail_add(fail, n, "takes");
    if (fills_delta != 0u) n = fail_add(fail, n, "fills");
    if (gated_delta != 0u) n = fail_add(fail, n, "gated");
    const char* verdict = n == 0u ? "PASS" : "FAIL";
    op1f_log(3, LOG_FILE, 18,
             "s3test: REPORT offcheck verdict=%s mode=off stock=%s frames=%u blocks=%u takes=%u fills=%u gated=%u fail=%s",
             verdict, state.off_seen != 0u ? "yes" : "no", state.off_frames, blocks_delta, takes_delta, fills_delta,
             gated_delta, n == 0u ? "none" : fail);
}

// Display thread, late call: paint the written range of the running bridge take as a red clip bar in each written
// track's band of the tape view. The selected track is left to the stock tape screen, whose own red recording bar it
// already draws. Does nothing outside the stock tape screen, with no canvas, or with no take active.
static void s3test_late(const Op1fFrame* now) {
    if (now == 0 || now->bytes < (u32)FRAME_LEVEL_4 || now->canvas == 0) return;
    if (now->mode != (u32)MODE_TAPE || now->screen != (u32)SCREEN_TAPE || now->page != 0 || now->disk != 0) return;
    if (&op1f_tape_view == 0 || &op1f_tape_view_column == 0 || &op1f_tape_now == 0) return;
    if (&op1f_bridge_take_active == 0 || &op1f_bridge_live_mask == 0 || &op1f_bridge_live_start == 0 ||
        &op1f_bridge_live_stop == 0) return;
    if (op1f_bridge_take_active == 0u) return;
    u32 mask = 0u;
    int starts[TRACKS], stops[TRACKS];
    for (u32 tries = 0; tries < 4u; ++tries) {              // stable snapshot of the live words of one take
        u32 m1 = op1f_bridge_live_mask;
        for (u32 t = 0; t < (u32)TRACKS; ++t) {
            starts[t] = op1f_bridge_live_start[t];
            stops[t] = op1f_bridge_live_stop[t];
        }
        u32 m2 = op1f_bridge_live_mask;
        if (m1 == m2 && op1f_bridge_take_active != 0u) {
            mask = m1;
            break;
        }
    }
    if (mask == 0u) return;
    Op1fTapeNow tn;
    tn.bytes = sizeof(tn);
    if (op1f_tape_now(&tn) != 0) return;
    const Op1fTapeView* v = op1f_tape_view();
    if (v == 0 || v->bytes < (u32)TAPE_VIEW_BYTES) return;
    const int left = v->left, right = v->right;
    if (right <= left) return;
    for (u32 t = 0; t < (u32)TRACKS; ++t) {
        if ((mask & (1u << t)) == 0u || t == tn.track) continue;
        int top = v->track[t].top, rows = v->track[t].rows;
        if (rows <= 0) continue;
        int y = top, h = rows;
        if (rows > CLIP_ROWS) {
            h = CLIP_ROWS;
            y = top + (rows - CLIP_ROWS) / 2;
        }
        if (starts[t] < 0 || stops[t] <= starts[t]) continue;
        int c0 = 0, c1 = 0;
        op1f_tape_view_column((u32)starts[t], tn.place, &c0);
        op1f_tape_view_column((u32)stops[t] - 1u, tn.place, &c1);
        if (c1 < left || c0 >= right) continue;
        if (c0 < left) c0 = left;
        if (c1 >= right) c1 = right - 1;
        if (c1 < c0) continue;
        op1f_paint_box(now->canvas, c0, y, c1 - c0 + 1, h, (unsigned)BRIDGE_RED);
    }
}

// Display thread, once a frame.
extern "C" void s3test_frame(const Op1fFrame* now) OP1F_NAMED("s3test_frame");
extern "C" void s3test_frame(const Op1fFrame* now) {
    if (now == 0 || now->bytes < 28u) return;
    if (!state.started) {
        state.started = 1;
        state.last_ms = now->ms;
        state.want_mode = 0;
    }
    if (!state.tried) {
        state.tried = 1;
        if (&op1f_bridge_1 == 0 || &op1f_bridge_audio_join == 0 || &op1f_bridge_record_join == 0 ||
            &op1f_bridge_arm == 0 || &op1f_bridge_end == 0 || &op1f_bridge_latch_split == 0 ||
            &op1f_bridge_takes == 0 || &op1f_bridge_split_takes == 0 || &op1f_bridge_gated == 0 ||
            &op1f_bridge_clips == 0 || &op1f_bridge_clip_misses == 0 || &op1f_bridge_clip_mask == 0 ||
            &op1f_bridge_clip_start == 0 || &op1f_bridge_clip_end == 0 || &op1f_bridge_skips == 0 ||
            &op1f_bridge_track_blocks == 0 || &op1f_bridge_last_mask == 0 || &op1f_bridge_last_start == 0 ||
            &op1f_bridge_last_end == 0 || &op1f_bridge_tracks == 0) {
            op1f_log(2, LOG_FILE, 1, "s3test: needs a base with the bridge API and counters (base 86): no record test");
            return;
        }
        int audio = op1f_bridge_audio_join(&op1f_card_s3test, &AUDIO);
        int record = op1f_bridge_record_join(&op1f_card_s3test, &RECORD);
        if (audio != 1 || record != 1) {
            if (audio == 1) op1f_bridge_end(&op1f_card_s3test);
            op1f_log(2, LOG_FILE, 2, "s3test: the base refused the bridge joins (audio=%d record=%d); remove the other bridge pack",
                     audio, record);
            return;
        }
        state.joined = 1;
        state.supported = 4u;
        if (&op1f_cache_tracks != 0 && op1f_cache_tracks == 8u) state.supported = 8u;
        state.full_mask = state.supported == 8u ? 0xffu : 0x0fu;
        state.takes_prev = op1f_bridge_takes;
        state.take_prev_num = state.takes_prev;
        state.split_prev = op1f_bridge_split_takes;
        state.fills_last_tick = fill_calls;
        state.takes_last_tick = state.takes_prev;
        state.gated_last_tick = op1f_bridge_gated;
        if (!set_mode(0u, "boot")) {
            op1f_bridge_arm(&op1f_card_s3test, 0u);
            off_reset();
        }
        op1f_log(3, LOG_FILE, 3, "s3test: joined the bridge; tracks=1..%u arm=%x mode=%s latch_split=off base_tracks=%u; stays in normal arm, one report per take",
                 state.supported, state.arm_mask, mode_name(state.mode), op1f_bridge_tracks);
        if (&op1f_late_1 == 0 || &op1f_late_join == 0 || &op1f_tape_view == 0 || &op1f_tape_view_column == 0 ||
            &op1f_tape_now == 0) {
            op1f_log(2, LOG_FILE, 20, "s3test: live red lines off: base has no late paint or tape view (needs base 61 or newer)");
        } else if (&op1f_bridge_take_active == 0 || &op1f_bridge_live_mask == 0 || &op1f_bridge_live_start == 0 ||
                   &op1f_bridge_live_stop == 0) {
            op1f_log(2, LOG_FILE, 20, "s3test: live red lines off: base has no live take words (reinstall the new base-bridge.pack)");
        } else if (op1f_late_join(&op1f_card_s3test, s3test_late) == 1) {
            op1f_log(3, LOG_FILE, 20, "s3test: live red lines on: written tracks show during a take");
        } else {
            op1f_log(2, LOG_FILE, 21, "s3test: live red lines off: the base refused the late call (list full)");
        }
    }
    if (!state.joined) return;

    // Follow the OP-XY clock tempo with the Field tape tempo, so midi sync holds the tape at 1:1 (base 86).
    if (&op1f_bridge_tempo_follow != 0) op1f_bridge_tempo_follow(&op1f_card_s3test);

    // Off mode: watch the stock recording byte every frame (stock take for the off check).
    if (state.mode == 2u) {
        u32 rec = stock_recording();
        if (rec != 0u) {
            if (!state.off_seen) {
                state.off_seen = 1u;
                op1f_log(3, LOG_FILE, 17, "s3test: OFF stock recording seen (takes=%u fills=%u); stop it for the off check",
                         op1f_bridge_takes, fill_calls);
            }
            if (state.off_frames < 0xffffffffu) state.off_frames = state.off_frames + 1u;
        }
    }

    // New take? Snapshot what the take starts from before a key toggle in this same frame changes arm or mode.
    // The base counter baselines come from fill's latch-block capture (fill_capture_take == tk).
    u32 tk_now = op1f_bridge_takes;
    u32 sp_now = op1f_bridge_split_takes;
    if (tk_now != state.takes_prev) {
        if (fill_capture_take == tk_now) {
            state.take_prev_num = state.takes_prev;
            state.take_num = tk_now;
            state.take_arm = state.arm_mask;
            state.take_mode = state.mode;
            state.take_selected = fc_selected;
            state.take_split_delta = sp_now - state.split_prev;
            state.take_base_fills = fc_base_fills;
            state.take_base_clips = fc_base_clips;
            state.take_base_miss = fc_base_miss;
            state.take_base_skip = fc_base_skip;
            state.take_base_gated = fc_base_gated;
            state.take_base_under = fc_base_under;
            state.take_base_over = fc_base_over;
            for (u32 t = 0; t < (u32)TRACKS; ++t) state.take_base_blocks[t] = fc_base_blocks[t];
            state.takes_prev = tk_now;
            state.split_prev = sp_now;
            state.take_pending = 1u;
            state.quiet_ticks = 0u;
        }
    } else {
        state.split_prev = sp_now;
    }

    // Shift + Help, when this pack receives it: step the ring by hand (best effort; the meter pack takes it first).
    u32 press = toggle_requests - state.toggles_seen;
    if (press != 0u) {
        state.toggles_seen = toggle_requests;
        u32 steps = press;
        while (steps >= 3u) steps -= 3u;
        while (steps != 0u) {
            state.want_mode = state.want_mode == 2u ? 0u : state.want_mode + 1u;
            steps--;
        }
        if (!set_mode(state.want_mode, "shift+help")) {
            op1f_log(2, LOG_FILE, 5, "s3test: the base refused mode=%s", mode_name(state.want_mode));
        }
    }

    u32 seq = burst_seq;
    if (seq != state.burst_seen) {
        u32 kind = burst_kind;
        u32 frame = burst_frame;
        u32 mask = burst_mask;
        u32 at = burst_blocks;
        u32 split = burst_split;
        if (burst_seq == seq) {                             // stable snapshot
            state.burst_seen = seq;
            u32 mod = frame & (u32)(TAPE_CHUNK_FRAMES - 1);
            op1f_log(3, LOG_FILE, 6, "s3test: %s frame=%u mod=%u split=%s mask=%x at block=%u",
                     kind == 0u ? "take start" : "fill resume", frame, mod,
                     split != 0u ? "yes" : "no", mask, at);
        }
    }

    u32 gated_now_blocks = gated_blocks;
    if (gated_now_blocks != state.gated_seen) {
        if (!state.gated_active) {
            op1f_log(3, LOG_FILE, 7, "s3test: GATED blocks seen (total %u); fills=%u flags=%u",
                     gated_now_blocks, fill_calls, seen_flags);
            state.gated_active = 1;
        }
        state.gated_seen = gated_now_blocks;
    } else {
        state.gated_active = 0;
    }

    if (now->ms - state.last_ms < (u32)PERIOD_MS) return;
    state.last_ms = now->ms;
    u32 fills_now = fill_calls;
    u32 takes_now = op1f_bridge_takes;
    u32 split_now = op1f_bridge_split_takes;
    u32 gated_now = op1f_bridge_gated;
    u32 clips_now = op1f_bridge_clips;
    u32 miss_now = op1f_bridge_clip_misses;
    u32 skip_now = op1f_bridge_skips;
    u32 under_now = op1f_bridge_underruns;
    u32 over_now = op1f_bridge_overruns;
    u32 base_blocks = op1f_bridge_blocks;
    u32 overruns = op1f_bridge_overruns;
    u32 underruns = op1f_bridge_underruns;
    u32 drops = op1f_bridge_drops;
    u32 dups = op1f_bridge_dups;
    u32 tracks_now = op1f_bridge_tracks;
    op1f_log(3, LOG_FILE, 8, "s3test: arm=%x mode=%s fills=%u frame=%u gated=%u flags=%u now=%u",
             state.arm_mask, mode_name(state.mode), fills_now, last_fill_frame, gated_now_blocks, seen_flags, last_flags);
    op1f_log(3, LOG_FILE, 9, "s3test: base blocks=%u over=%u under=%u drop=%u dup=%u tracks=%u takes=%u split=%u clips=%u miss=%u skip=%u",
             base_blocks, overruns, underruns, drops, dups, tracks_now, takes_now, split_now, clips_now, miss_now, skip_now);
    u32 p_aud = probe_word(&op1f_bridge_audio_cycles);
    u32 p_aud_pk = probe_word(&op1f_bridge_audio_peak);
    u32 p_rec = probe_word(&op1f_bridge_record_cycles);
    u32 p_rec_pk = probe_word(&op1f_bridge_record_peak);
    u32 p_stk = probe_word(&op1f_bridge_stock_cycles);
    u32 p_stk_pk = probe_word(&op1f_bridge_stock_peak);
    u32 p_fil = probe_word(&op1f_bridge_fill_cycles);
    u32 p_fil_pk = probe_word(&op1f_bridge_fill_peak);
    const char* mute = &op1f_bridge_playback_mute != 0 ? (op1f_bridge_playback_mute != 0u ? "on" : "off") : "?";
    u32 bpm10 = probe_word(&op1f_bridge_bpm10);
    u32 tempo_sets = probe_word(&op1f_bridge_tempo_sets);
    u32 spd = probe_word(&op1f_bridge_speed);
    u32 spd1000 = ((spd >> 11) * 1000u) >> 16;          // speed x 1000: 1000 is 1:1
    op1f_log(3, LOG_FILE, 16, "s3test: probe aud=%u/%u rec=%u/%u stock=%u/%u fill=%u/%u mute=%s bpm=%u.%u sets=%u spd=%u",
             p_aud, p_aud_pk, p_rec, p_rec_pk, p_stk, p_stk_pk, p_fil, p_fil_pk, mute, bpm10 / 10u, bpm10 % 10u,
             tempo_sets, spd1000);
    u32 ch[TRACKS];
    snapshot_window(ch);
    op1f_log(3, LOG_FILE, 10, "s3test: chan=%u/%u/%u/%u/%u/%u/%u/%u",
             ch[0], ch[1], ch[2], ch[3], ch[4], ch[5], ch[6], ch[7]);
    snapshot_take();
    op1f_log(3, LOG_FILE, 11, "s3test: take=%u/%u/%u/%u/%u/%u/%u/%u",
             state.take_peaks[0], state.take_peaks[1], state.take_peaks[2], state.take_peaks[3],
             state.take_peaks[4], state.take_peaks[5], state.take_peaks[6], state.take_peaks[7]);

    if (state.take_pending) {
        if (fills_now != state.fills_last_tick || takes_now != state.takes_last_tick || gated_now != state.gated_last_tick) {
            state.quiet_ticks = 0u;
        } else {
            state.quiet_ticks = state.quiet_ticks + 1u;
        }
        if (state.quiet_ticks >= 2u) {                     // 1 s with no fill, take or gated change: the take ended
            report_take(fills_now, split_now, gated_now, clips_now, miss_now, skip_now, under_now, over_now);
            state.take_pending = 0u;
            state.quiet_ticks = 0u;                        // stay in the same arm mode: every take records
        }
    } else if (state.mode == 2u) {
        if (state.off_seen != 0u) {
            if (stock_recording() == 0u) state.off_wait = state.off_wait + 1u;
            else state.off_wait = 0u;
            if (state.off_wait >= (u32)OFF_WAIT_TICKS) {   // 1 s after the stock take stopped: off check
                report_offcheck(takes_now, fills_now, gated_now);
                state.off_seen = 0u;
                state.off_wait = 0u;
                next_mode("auto after off check");
            }
        } else {
            state.off_ticks = state.off_ticks + 1u;
            if (state.off_ticks >= (u32)OFF_IDLE_TICKS) {
                op1f_log(3, LOG_FILE, 19, "s3test: off check skipped: no stock recording in 30 s; mode back to normal");
                next_mode("auto: off check skipped");
            }
        }
    }
    state.fills_last_tick = fills_now;
    state.takes_last_tick = takes_now;
    state.gated_last_tick = gated_now;
}
