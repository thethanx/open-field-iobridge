// Host-tested core of the H1 hardware probe pack (PATCH_MAP.md section 3.2.1).
// Plain C++11. No allocation, no locks, no logging, no firmware addresses.
//
// Audio thread: Probe::onCall() counts calls, copies a small record into a
// fixed ring, and returns. Display thread: the pack drains the ring in its
// frame function and formats the records for the log. Nothing here divides.
#ifndef H1PROBE_HPP
#define H1PROBE_HPP

#include <stdint.h>

namespace h1probe {

enum : unsigned {
    kCopyWords = 16,        // words copied from the candidate buffer (64 bytes)
    kRingRecords = 64,      // records held between audio thread and frame function
    kFirstCalls = 8,        // every call among the first 8 is kept
    kEveryCalls = 1000,     // after that, every 1000th call is kept
    kInputWords = 128,      // stock input block at 0x119025a0: 2 x 64 words
    kInputHalf = 64
};

struct ProbeRecord {
    uint32_t call;          // 1-based call number
    uint32_t ptr;           // buffer pointer argument given to onCall
    uint32_t length;        // byte length argument
    uint32_t third;         // third argument (context word)
    uint32_t ret;           // return address
    uint32_t words;         // words copied into first[] (0 to 16)
    int32_t first[kCopyWords];
};

// Single-producer, single-consumer ring. Zero-initialised memory is empty.
struct RecordRing {
    ProbeRecord slot[kRingRecords];
    volatile uint32_t head; // next write index, changed on the audio thread
    volatile uint32_t tail; // next read index, changed on the frame thread
    uint32_t dropped;       // records lost because the ring was full

    void clear();
    bool push(const ProbeRecord& r); // false when full (the new record is dropped)
    bool pop(ProbeRecord& r);        // false when empty
    uint32_t pending() const { return head - tail; }
};

// Zero-initialised memory is ready to use: onCall() sets its first checkpoint.
struct Probe {
    RecordRing ring;
    uint32_t calls;         // all candidate calls seen
    uint32_t kept;          // records pushed into the ring
    uint32_t nextEvery;     // next call number to keep at or above (1000, 2000, ...)

    void clear();
    // Audio thread. ptr: buffer pointer, length: byte length, third: context
    // word, ret: the call's return address. The site adapter (h1probe.cpp)
    // maps the hook's registers to these four values.
    // Copies at most 16 words from ptr when ptr is not 0 and length is at
    // least 4. No logging, allocation, locks, files or division.
    void onCall(const void* ptr, uint32_t length, uint32_t third, uint32_t ret);
};

// Unsigned magnitude of a 32-bit word: 0x80000000 gives 0x80000000.
uint32_t magnitude(int32_t v);

// Formats the input-block line. block: 128 words at 0x119025a0, left and
// right in turn (interleaved), Q1.31. Prints source, route, USB mode, new
// block count, calls, kept, dropped, peaks of the first and second 64-word
// halves (peakL, peakR), and the first four words as signed values. Writes
// a NUL-terminated line; returns its length without the NUL.
unsigned formatInput(char* out, unsigned cap, const int32_t* block,
                     uint32_t source, uint32_t route, uint32_t usbMode,
                     uint32_t blocks, const Probe& probe);

// Formats one probe record: call, pointer (hex), length, third argument (hex),
// return address (hex), words copied, and those words as signed decimals.
unsigned formatRecord(char* out, unsigned cap, const ProbeRecord& r);

}  // namespace h1probe

#endif
