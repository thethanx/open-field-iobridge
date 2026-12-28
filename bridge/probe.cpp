// Host-tested core of the H1 probe pack. See probe.hpp.
#include "probe.hpp"

namespace h1probe {

static_assert((kRingRecords & (kRingRecords - 1)) == 0, "ring size is a power of two");

void RecordRing::clear() {
    head = 0;
    tail = 0;
    dropped = 0;
}

bool RecordRing::push(const ProbeRecord& r) {
    uint32_t h = head;
    if (h - tail >= (uint32_t)kRingRecords) {
        ++dropped;
        return false;
    }
    slot[h & (uint32_t)(kRingRecords - 1)] = r;
    head = h + 1;
    return true;
}

bool RecordRing::pop(ProbeRecord& r) {
    uint32_t t = tail;
    if (t == head) return false;
    r = slot[t & (uint32_t)(kRingRecords - 1)];
    tail = t + 1;
    return true;
}

void Probe::clear() {
    ring.clear();
    calls = 0;
    kept = 0;
    nextEvery = kEveryCalls;
}

void Probe::onCall(const void* ptr, uint32_t length, uint32_t third, uint32_t ret) {
    // ptr: buffer pointer, length: byte length, third: context word (see h1probe.cpp for the site mapping).
    if (nextEvery == 0) nextEvery = kEveryCalls;
    ++calls;
    bool keep = calls <= (uint32_t)kFirstCalls || calls >= nextEvery;
    if (calls == nextEvery) nextEvery += (uint32_t)kEveryCalls;
    else if (calls > nextEvery) nextEvery += (uint32_t)kEveryCalls; // recovery after wrap
    if (!keep) return;

    ProbeRecord r;
    r.call = calls;
    r.ptr = (uint32_t)(uintptr_t)ptr;
    r.length = length;
    r.third = third;
    r.ret = ret;
    uint32_t words = 0;
    if (ptr != 0 && length >= 4) {
        words = length >> 2;                    // length / 4
        if (words > (uint32_t)kCopyWords) words = (uint32_t)kCopyWords;
        const volatile uint8_t* b = (const volatile uint8_t*)ptr;
        for (uint32_t i = 0; i < words; ++i) {
            uint32_t w = (uint32_t)b[4 * i] |
                         ((uint32_t)b[4 * i + 1] << 8) |
                         ((uint32_t)b[4 * i + 2] << 16) |
                         ((uint32_t)b[4 * i + 3] << 24);
            r.first[i] = (int32_t)w;
        }
    }
    r.words = words;
    for (uint32_t i = words; i < (uint32_t)kCopyWords; ++i) r.first[i] = 0;
    if (ring.push(r)) ++kept;
}

uint32_t magnitude(int32_t v) {
    uint32_t u = (uint32_t)v;
    return v < 0 ? 0u - u : u;
}

namespace {

// Small fixed-buffer writer. Never writes past cap - 1; drops extra characters.
// Decimal and hex use subtraction and shifts only, so the pack links no
// division routine.
struct Text {
    char* buf;
    unsigned cap;
    unsigned len;
    Text(char* b, unsigned c) : buf(b), cap(c), len(0) {}
    void put(char ch) {
        if (buf && len + 1 < cap) buf[len++] = ch;
    }
    void end() {
        if (buf && cap) buf[len] = 0;
    }
    void literal(const char* s) {
        while (*s) put(*s++);
    }
    void dec(uint32_t v) {
        static const uint32_t POW10[10] = {1000000000u, 100000000u, 10000000u, 1000000u, 100000u,
                                           10000u, 1000u, 100u, 10u, 1u};
        bool started = false;
        for (unsigned i = 0; i < 10; ++i) {
            uint32_t p = POW10[i], d = 0;
            while (v >= p) { v -= p; ++d; }
            if (d != 0 || started || i == 9) {
                put((char)('0' + d));
                started = true;
            }
        }
    }
    void hex8(uint32_t v) {
        static const char HEX[16] = {'0', '1', '2', '3', '4', '5', '6', '7',
                                     '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};
        for (int s = 28; s >= 0; s -= 4) put(HEX[(v >> s) & 15u]);
    }
    void i32(int32_t v) {
        if (v < 0) {
            put('-');
            dec(0u - (uint32_t)v);
        } else {
            dec((uint32_t)v);
        }
    }
};

uint32_t peakOf(const int32_t* w, unsigned n) {
    uint32_t peak = 0;
    for (unsigned i = 0; i < n; ++i) {
        uint32_t m = magnitude(w[i]);
        if (m > peak) peak = m;
    }
    return peak;
}

}  // namespace

unsigned formatInput(char* out, unsigned cap, const int32_t* block,
                     uint32_t source, uint32_t route, uint32_t usbMode,
                     uint32_t blocks, const Probe& probe) {
    Text t(out, cap);
    t.literal("h1probe: src=");
    t.dec(source);
    t.literal(" route=");
    t.dec(route);
    t.literal(" mode=");
    t.dec(usbMode);
    t.literal(" blocks=");
    t.dec(blocks);
    t.literal(" calls=");
    t.dec(probe.calls);
    t.literal(" kept=");
    t.dec(probe.kept);
    t.literal(" dropped=");
    t.dec(probe.ring.dropped);
    t.literal("peakL=");
    t.dec(peakOf(block, kInputHalf));
    t.literal(" peakR=");
    t.dec(peakOf(block + kInputHalf, kInputHalf));
    t.literal(" first=");
    for (unsigned i = 0; i < 4; ++i) {
        if (i) t.put(',');
        t.i32(block[i]);
    }
    t.end();
    return t.len;
}

unsigned formatRecord(char* out, unsigned cap, const ProbeRecord& r) {
    Text t(out, cap);
    t.literal("h1probe: call=");
    t.dec(r.call);
    t.literal(" ptr=");
    t.hex8(r.ptr);
    t.literal(" len=");
    t.dec(r.length);
    t.literal(" third=");
    t.hex8(r.third);
    t.literal(" ret=");
    t.hex8(r.ret);
    t.literal(" words=");
    t.dec(r.words);
    for (uint32_t i = 0; i < r.words; ++i) {
        if (i == 0) t.literal(": ");
        else t.put(' ');
        t.i32(r.first[i]);
    }
    t.end();
    return t.len;
}

}  // namespace h1probe
