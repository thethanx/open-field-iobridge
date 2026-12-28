// H1 probe pack (PATCH_MAP.md section 3.2.1). Draft for OS 1.7.3+0.
//
// Frame function (display thread, every 250 ms): logs the stock input block
// at 0x119025a0 (128 words, interleaved left/right, 64 frames), input source
// 0x11902e48, input route 0x11902e44, USB mode words 0x848ce514 and
// 0x8401bd68, block count, probe counts, peaks of the two 64-word halves and
// the first four words. Every frame it drains the probe ring and logs records.
//
// Candidate entry (from h1probe_pack.s, at the stock call 0x8d4e4a00):
// op1f_h1probe_candidate copies RETS, R0, R1 and R2 into the fixed probe
// ring. At that call R0 is the host context, R1 the received PCM buffer and
// R2 its byte length (R3 holds the same length). It logs nothing, allocates
// nothing and takes no lock.
//
// Reads of stock addresses here are read-only. Nothing in this pack writes
// firmware memory. The candidate site was read from the owner's OS 1.7.3+0
// image: R1 is the buffer and R2 the length (see PATCH_MAP.md section 3.2.1).

#include "build_m1_card.h"
#include "probe.hpp"

typedef unsigned u32;

enum { FRAME_BYTES = 28, LOG_PERIOD_MS = 250, LINES_MOST = 96, RECORDS_PER_FRAME = 8, TEXT_ROOM = 256 };

static const char LOG_FILE[] = "op1f/h1probe.cpp";

// Stock words read by the frame function (OS 1.7.3, read-only).
static const u32 INPUT_BLOCK_ADDR = 0x119025a0u;   // 128 words: 2 x 64 (stereo input)
static const u32 INPUT_SOURCE_ADDR = 0x11902e48u;  // input page source
static const u32 INPUT_ROUTE_ADDR = 0x11902e44u;   // input page route
static const u32 USB_MODE_ADDR = 0x848ce514u;      // loopback's USB mode word: 1 = device
static const u32 USB_MODE_DOOR_ADDR = 0x8401bd68u; // base door's USB mode word: 1 = device

// Zeroed BSS: Probe::onCall sets its first checkpoint, frame state is 0.
static h1probe::Probe probe_state;

struct FrameState {
    u32 started;
    u32 last_ms;
    u32 periods;
    u32 blocks;      // 250 ms periods seen, used as the "new block" count in the input line
    u32 lines;
};
static FrameState frame_state;
static char input_text[TEXT_ROOM];
static char record_text[TEXT_ROOM];

// Candidate entry. saved[0] = RETS, [1] = R0 (host context), [2] = R1 (buffer),
// [3] = R2 (byte length).
extern "C" void op1f_h1probe_candidate(const u32* saved) OP1F_NAMED("op1f_h1probe_candidate");
extern "C" void op1f_h1probe_candidate(const u32* saved) {
    if (!saved) return;
    probe_state.onCall((const void*)saved[2], saved[3], saved[1], saved[0]);
}

// Display thread, once a frame.
extern "C" void h1probe_frame(const Op1fFrame* now) OP1F_NAMED("h1probe_frame");
extern "C" void h1probe_frame(const Op1fFrame* now) {
    if (!now || now->bytes < (u32)FRAME_BYTES) return;

    if (!frame_state.started) {
        frame_state.started = 1;
        frame_state.last_ms = now->ms;
        op1f_log(3, LOG_FILE, 1, "h1probe: started; candidate calls are counted on the audio thread and logged every frame");
        ++frame_state.lines;
    }

    // Drain the ring every frame. Formatting and logging happen here only.
    h1probe::ProbeRecord rec;
    for (unsigned n = 0; n < (unsigned)RECORDS_PER_FRAME; ++n) {
        if (frame_state.lines >= (u32)LINES_MOST) return;
        if (!probe_state.ring.pop(rec)) break;
        h1probe::formatRecord(record_text, (unsigned)sizeof record_text, rec);
        op1f_log(3, LOG_FILE, 2, "%s", record_text);
        ++frame_state.periods;
        ++frame_state.lines;
    }

    if (now->ms - frame_state.last_ms < (u32)LOG_PERIOD_MS) return;
    frame_state.last_ms = now->ms;
    if (frame_state.lines >= (u32)LINES_MOST) return;

    const int32_t* block = (const int32_t*)(uintptr_t)INPUT_BLOCK_ADDR;
    u32 source = *(volatile const u32*)(uintptr_t)INPUT_SOURCE_ADDR;
    u32 route = *(volatile const u32*)(uintptr_t)INPUT_ROUTE_ADDR;
    u32 mode = *(volatile const u32*)(uintptr_t)USB_MODE_ADDR;
    u32 door_mode = *(volatile const u32*)(uintptr_t)USB_MODE_DOOR_ADDR;
    ++frame_state.blocks;
    h1probe::formatInput(input_text, (unsigned)sizeof input_text, block, source, route, mode | (door_mode << 8),
                         frame_state.blocks, probe_state);
    op1f_log(3, LOG_FILE, 3, "%s", input_text);
    ++frame_state.lines;
}
