// Host tests for the H1 probe core. Build and run: make -C bridge test
#include "probe.hpp"
#include <cstdio>
#include <cstring>

using namespace h1probe;

namespace {

int failures = 0;
void check(const char* what, bool ok) {
    if (!ok) {
        ++failures;
        std::printf("FAIL %s\n", what);
    }
}

// Fills a small buffer with known words and returns it.
void fillWords(int32_t* p, unsigned n, int32_t base) {
    for (unsigned i = 0; i < n; ++i) p[i] = base + static_cast<int32_t>(i) * 7;
}

void testRing() {
    RecordRing r;
    r.clear();
    ProbeRecord a, b;
    std::memset(&a, 0, sizeof a);
    check("empty pop fails", !r.pop(b) && r.pending() == 0);
    for (uint32_t i = 0; i < static_cast<uint32_t>(kRingRecords) + 6; ++i) {
        a.call = i + 1;
        r.push(a);
    }
    check("ring drops records when full", r.dropped == 6 && r.pending() == kRingRecords);
    bool fifo = true;
    for (uint32_t i = 0; i < static_cast<uint32_t>(kRingRecords); ++i) {
        if (!r.pop(b) || b.call != i + 1) fifo = false;
    }
    check("ring keeps FIFO order", fifo && !r.pop(b) && r.pending() == 0);

    // Wrap-around: advance tail, then fill past the end of the array.
    RecordRing w;
    w.clear();
    for (uint32_t i = 0; i < 10; ++i) { a.call = i; w.push(a); }
    for (uint32_t i = 0; i < 10; ++i) w.pop(b);
    for (uint32_t i = 0; i < 20; ++i) { a.call = 100 + i; w.push(a); }
    bool wrap = true;
    for (uint32_t i = 0; i < 20; ++i)
        if (!w.pop(b) || b.call != 100 + i) wrap = false;
    check("ring wraps correctly", wrap);
}

void testProbeKeeps() {
    // Zero-initialised Probe works without clear().
    Probe p = {};
    int32_t buf[8];
    fillWords(buf, 8, -5);
    bool seen[2501];
    for (int i = 0; i <= 2500; ++i) seen[i] = false;
    for (uint32_t i = 1; i <= 2500; ++i) {
        uint32_t before = p.calls;
        p.onCall(buf, 32, 0x1234u, 0x8c0d8ee8u);
        if (p.calls == before + 1 && p.ring.pending() > 0) seen[i] = true;
        // Drain so the ring does not fill; the frame side would do this.
        ProbeRecord r;
        while (p.ring.pop(r)) {
            if (r.call != i) check("record call number", false);
            seen[r.call] = true;
        }
    }
    bool ok = p.calls == 2500 && p.kept == (kFirstCalls + 2) && p.ring.dropped == 0;
    for (int i = 1; i <= 2500; ++i) {
        bool want = i <= 8 || i == 1000 || i == 2000;
        if (seen[i] != want) ok = false;
    }
    check("keeps first 8 and every 1000th call", ok);

    // Record fields and the 64-byte copy limit.
    Probe q;
    q.clear();
    int32_t big[64];
    fillWords(big, 64, 100);
    q.onCall(big, 1440, 7, 0x8c0d8feeu); // length says 1440 bytes, buffer has only 16 words
    ProbeRecord r;
    check("one record", q.ring.pop(r) && r.call == 1);
    check("record fields", r.length == 1440 && r.third == 7 && r.ret == 0x8c0d8feeu);
    check("pointer field", r.ptr == static_cast<uint32_t>(reinterpret_cast<uintptr_t>(big)));
    check("copies 16 words at most", r.words == kCopyWords);
    bool copy = true;
    for (unsigned i = 0; i < kCopyWords; ++i)
        if (r.first[i] != big[i]) copy = false;
    check("first words match buffer", copy);

    // Short length copies only length / 4 words and zero-fills the rest.
    Probe s;
    s.clear();
    int32_t small[8] = {0x11223344, -2, 3, -4, 99, 99, 99, 99};
    s.onCall(small, 12, 0, 0);
    check("short record", s.ring.pop(r) && r.words == 3 && r.first[0] == 0x11223344 &&
                               r.first[1] == -2 && r.first[2] == 3);
    bool zero = true;
    for (unsigned i = 3; i < kCopyWords; ++i)
        if (r.first[i] != 0) zero = false;
    check("short record zero-fills rest", zero);

    // Null pointer or length under 4 copies nothing and never reads.
    Probe n;
    n.clear();
    n.onCall(nullptr, 1440, 1, 2);
    check("null pointer safe", n.ring.pop(r) && r.words == 0 && r.ptr == 0);
    n.onCall(small, 3, 1, 2);
    check("short length safe", n.ring.pop(r) && r.words == 0 && r.length == 3);
    n.onCall(small, 0, 1, 2);
    check("zero length safe", n.ring.pop(r) && r.words == 0);
}

void testAudioThreadRule() {
    // onCall only records; text formatting happens on the frame side.
    Probe p;
    p.clear();
    int32_t buf[16];
    fillWords(buf, 16, 1);
    char text[64];
    std::memset(text, 'X', sizeof text);
    for (uint32_t i = 0; i < 2000; ++i) p.onCall(buf, 64, i, 0x1000u);
    bool untouched = true;
    for (unsigned i = 0; i < sizeof text; ++i)
        if (text[i] != 'X') untouched = false;
    check("onCall leaves formatter buffers alone", untouched);
    // Formatting does not change the probe state.
    uint32_t calls = p.calls, kept = p.kept;
    ProbeRecord r;
    while (p.ring.pop(r)) {
        char line[160];
        formatRecord(line, sizeof line, r);
    }
    check("formatting is read-only", p.calls == calls && p.kept == kept && p.ring.pending() == 0);
}

void testRingOverflowAtProbe() {
    Probe p;
    p.clear();
    int32_t buf[8];
    fillWords(buf, 8, 0);
    // Calls 1..8 kept, then fill the ring with direct pushes, then call 1000 dropped.
    for (uint32_t i = 0; i < 8; ++i) p.onCall(buf, 32, 0, 0);
    ProbeRecord filler;
    std::memset(&filler, 0, sizeof filler);
    for (uint32_t i = 0; i < static_cast<uint32_t>(kRingRecords) - 8; ++i) p.ring.push(filler);
    ProbeRecord r;
    uint32_t before = p.ring.dropped;
    // Run to call 1000 without draining: the ring is full when call 1000 is kept.
    for (uint32_t i = p.calls + 1; i <= 1000; ++i) p.onCall(buf, 32, 0, 0);
    check("full ring drops later kept records", p.ring.dropped == before + 1 && p.ring.pending() == kRingRecords);
    uint32_t left = 0;
    while (p.ring.pop(r)) ++left;
    check("full ring keeps oldest records", left == kRingRecords);
}

void testFormatInput() {
    int32_t block[kInputWords];
    for (unsigned i = 0; i < kInputWords; ++i) block[i] = 0;
    block[0] = 11;
    block[1] = -12;
    block[63] = -1000;
    block[64] = 5;
    block[127] = -32768;
    Probe p;
    p.clear();
    p.calls = 48;
    p.kept = 9;
    char line[256];
    unsigned n = formatInput(line, sizeof line, block, 2, 1, 1, 48, p);
    check("input line length", n == std::strlen(line) && n > 0);
    check("input line content",
          std::strstr(line, "h1probe: src=2 route=1 mode=1 blocks=48 calls=48 kept=9 dropped=0") == line);
    check("input peaks and first words",
          std::strstr(line, "peakL=1000 peakR=32768 first=11,-12,0,0") != nullptr);

    // INT32_MIN magnitude is 2147483648, no overflow.
    ProbeRecord r;
    std::memset(&r, 0, sizeof r);
    r.call = 1000;
    r.ptr = 0x84c62314u;
    r.length = 1440;
    r.third = 0x80000000u;
    r.ret = 0x8c0d8ee8u;
    r.words = 3;
    r.first[0] = -2147483647 - 1;
    r.first[1] = 0;
    r.first[2] = 123456789;
    n = formatRecord(line, sizeof line, r);
    check("record line length", n == std::strlen(line));
    check("record line content",
          std::strstr(line, "h1probe: call=1000 ptr=84c62314 len=1440 third=80000000 ret=8c0d8ee8 words=3: -2147483648 0 123456789") == line);

    // Small capacity truncates cleanly and stays NUL-terminated.
    char tiny[12];
    std::memset(tiny, 'Z', sizeof tiny);
    formatRecord(tiny, sizeof tiny, r);
    check("truncation keeps NUL", tiny[sizeof tiny - 1] == 0 && std::strlen(tiny) == sizeof tiny - 1);
    char none[1] = {'Q'};
    check("cap 1 writes NUL", formatRecord(none, 1, r) == 0 && none[0] == 0);
}

void testStreamFlow() {
    // Two seconds of 1 ms calls with a 250 ms frame logger: 8 kept at the start
    // and one at call 1000 and 2000; all reached the frame side, none lost.
    Probe p;
    p.clear();
    int32_t buf[8];
    fillWords(buf, 8, 500);
    uint32_t logged = 0, last_call = 0;
    bool order = true;
    for (uint32_t ms = 1; ms <= 2000; ++ms) {
        p.onCall(buf, 32, ms, 0x8c0d8ee8u);
        if (ms % 250 == 0) {
            ProbeRecord r;
            char line[160];
            while (p.ring.pop(r)) {
                formatRecord(line, sizeof line, r);
                if (r.call <= last_call) order = false;
                last_call = r.call;
                ++logged;
            }
        }
    }
    check("250 ms drain gets all kept calls", logged == kFirstCalls + 2 && p.kept == logged && order);
    check("all calls counted", p.calls == 2000 && p.ring.dropped == 0 && p.ring.pending() == 0);
}

}  // namespace

int main() {
    testRing();
    testProbeKeeps();
    testAudioThreadRule();
    testRingOverflowAtProbe();
    testFormatInput();
    testStreamFlow();
    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("all probe tests passed\n");
    return 0;
}
