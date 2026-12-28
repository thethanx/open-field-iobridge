// H1 bridge level test pack (bridge/PATCH_MAP.md, stage 2). Needs base.pack 86 or newer (mark op1f_bridge_1).
//
// The pack joins the base's bridge audio place from its frame function. The base pushes the eight channels of the
// OP-XY USB host audio stream into its ring and calls h1levels_block once per 64-frame audio block. The callback
// measures the peak of each of the eight channels over the block and stores the eight peaks as single words. The
// frame function logs two lines every 250 ms: peaks of channels 1 to 4, then peaks of channels 5 to 8.
//
// Audio-thread rules in h1levels_block: no logging, no float, no division, no allocation, no firmware call. It only
// reads the 64 words of each channel and writes single words of its own.
//
// No firmware addresses and no patch sites: the pack changes no place of the firmware. The bridge names are weak
// imports, so the pack still loads on an older base and logs that the base is too old.

#include "build_r6e_card.h"

typedef unsigned int u32;
typedef int i32;

// The bridge's names as weak names: their addresses are 0 on a base without the bridge.
extern "C" const char op1f_bridge_1 OP1F_NAMED("op1f_bridge_1") __attribute__((weak));
extern "C" int op1f_bridge_audio_join(const Op1fCard* card, const Op1fBridgeAudio* join) OP1F_NAMED("op1f_bridge_audio_join") __attribute__((weak));

// The pack's own card, written by tools/pack_build.py from its recipe.
extern "C" const Op1fCard op1f_card_h1levels OP1F_NAMED("op1f_card_h1levels");

static const char LOG_FILE[] = "op1f/h1levels.cpp";
enum { PERIOD_MS = 250, BLOCK = 64, CHANNELS = 8 };

// Written on the audio thread as single words; read by the frame function.
static volatile u32 peaks[CHANNELS];
static volatile u32 block_count;
static volatile u32 last_flags;

// Audio thread, once per 64-frame block.
extern "C" void h1levels_block(unsigned seq, const int* const channels[8], unsigned flags) OP1F_NAMED("h1levels_block");
extern "C" void h1levels_block(unsigned seq, const int* const channels[8], unsigned flags) {
    (void)seq;
    for (u32 c = 0; c < (u32)CHANNELS; ++c) {
        u32 peak = 0;
        const i32* in = channels[c];
        if (in != 0) {
            for (u32 i = 0; i < (u32)BLOCK; ++i) {
                u32 v = (u32)in[i];
                if (v & 0x80000000u) v = 0u - v;      // magnitude; -2^31 stays 2^31, which is enough for a peak
                if (v > peak) peak = v;
            }
        }
        peaks[c] = peak;
    }
    last_flags = flags;
    block_count = block_count + 1u;
}

static const Op1fBridgeAudio AUDIO = { sizeof(Op1fBridgeAudio), 0, h1levels_block };

static struct {
    u32 started;
    u32 last_ms;
    u32 joined;
    u32 said;
} state;

// Display thread, once a frame.
extern "C" void h1levels_frame(const Op1fFrame* now) OP1F_NAMED("h1levels_frame");
extern "C" void h1levels_frame(const Op1fFrame* now) {
    if (now == 0 || now->bytes < 28u) return;
    if (!state.started) {
        state.started = 1;
        state.last_ms = now->ms;
    }
    if (!state.joined) {
        if (&op1f_bridge_1 == 0 || &op1f_bridge_audio_join == 0) {
            if (!state.said) {
                state.said = 1;
                op1f_log(2, LOG_FILE, 1, "h1levels: needs a base with op1f_bridge_1 (base 86 source): no levels shown");
            }
            return;
        }
        int answer = op1f_bridge_audio_join(&op1f_card_h1levels, &AUDIO);
        if (answer != 1) {
            if (!state.said) {
                state.said = 1;
                op1f_log(2, LOG_FILE, 2, "h1levels: the base refused the bridge audio join");
            }
            return;
        }
        state.joined = 1;
        op1f_log(3, LOG_FILE, 3, "h1levels: joined the bridge audio place; 8 channel peaks are logged every 250 ms");
    }
    if (now->ms - state.last_ms < (u32)PERIOD_MS) return;
    state.last_ms = now->ms;
    op1f_log(3, LOG_FILE, 4, "h1levels: ch1=%u ch2=%u ch3=%u ch4=%u blocks=%u flags=%u",
             peaks[0], peaks[1], peaks[2], peaks[3], block_count, last_flags);
    op1f_log(3, LOG_FILE, 5, "h1levels: ch5=%u ch6=%u ch7=%u ch8=%u",
             peaks[4], peaks[5], peaks[6], peaks[7]);
}
