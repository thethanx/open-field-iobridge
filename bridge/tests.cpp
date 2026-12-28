// Host tests for the bridge core. Build and run: make -C bridge test
#include "bridge.hpp"
#include <cstdio>

using namespace bridge;

namespace {

int failures = 0;
void check(const char* what, bool ok) {
    if (!ok) {
        ++failures;
        std::printf("FAIL %s\n", what);
    }
}

const int32_t kSentinel = 0x5a5a5a5a;

struct Buffers {
    int32_t left[kTracks][kFrames + 1];
    int32_t right[kTracks][kFrames + 1];
    int32_t* l[kTracks];
    int32_t* r[kTracks];
    Buffers() {
        for (unsigned t = 0; t < kTracks; ++t) {
            l[t] = left[t];
            r[t] = right[t];
            for (unsigned i = 0; i <= kFrames; ++i) {
                left[t][i] = kSentinel;
                right[t][i] = kSentinel;
            }
        }
    }
    bool untouched(unsigned t) const {
        for (unsigned i = 0; i <= kFrames; ++i)
            if (left[t][i] != kSentinel || right[t][i] != kSentinel) return false;
        return true;
    }
};

// Channel-major test input: in[ch][i] = value.
void makeInput(int32_t in[kChannels][kFrames], int32_t base, int32_t step) {
    for (unsigned ch = 0; ch < kChannels; ++ch)
        for (unsigned i = 0; i < kFrames; ++i)
            in[ch][i] = base + static_cast<int32_t>(ch) * step + static_cast<int32_t>(i);
}

struct ChannelPtrs {
    const int32_t* p[kChannels];
    explicit ChannelPtrs(const int32_t in[kChannels][kFrames]) {
        for (unsigned ch = 0; ch < kChannels; ++ch) p[ch] = in[ch];
    }
};

// Interleaved stream: frame i, channel c = base + c * step + i.
void interleavedBlock(int32_t out[kFrames * kChannels], int32_t base, int32_t step) {
    for (unsigned i = 0; i < kFrames; ++i)
        for (unsigned ch = 0; ch < kChannels; ++ch)
            out[i * kChannels + ch] = base + static_cast<int32_t>(ch) * step + static_cast<int32_t>(i);
}

void pushConstant(Bridge& b, int32_t base) {
    int32_t buf[kFrames * kChannels];
    interleavedBlock(buf, base, 1000);
    b.receive(buf, kFrames);
}

void testRouter() {
    Router r;
    for (unsigned t = 0; t < kTracks; ++t) {
        check("default mode is OFF", r.mode(t) == kOff);
        check("default channel is identity", r.channel(t) == t);
    }
    check("audio mask empty at reset", r.audioMask() == 0);
    check("reject bad track", !r.setMode(kTracks, kAudio) && !r.setChannel(kTracks, 0));
    check("reject bad channel", !r.setChannel(0, kChannels));
    check("reject bad mode", !r.setMode(0, static_cast<Mode>(7)));

    check("mode set", r.setMode(0, kAudio) && r.setMode(1, kMidi) &&
                          r.setMode(2, kAudio) && r.setMode(4, kAudio));
    check("channel remap", r.setChannel(4, 5));
    check("audio mask", r.audioMask() == ((1u << 0) | (1u << 2) | (1u << 4)));
    r.setMode(5, kOff);

    int32_t in[kChannels][kFrames];
    makeInput(in, 10, 1000);
    Buffers b;
    uint32_t filled = r.fill(0x1Fu, ChannelPtrs(in).p, b.l, b.r);
    check("only AUDIO tracks filled", filled == ((1u << 0) | (1u << 2) | (1u << 4)));
    check("track 0 gets channel 0 on both sides",
          b.left[0][0] == in[0][0] && b.left[0][63] == in[0][63] &&
          b.right[0][0] == in[0][0] && b.right[0][63] == in[0][63]);
    check("track 2 gets channel 2 on both sides",
          b.left[2][17] == in[2][17] && b.right[2][17] == in[2][17]);
    check("track 4 gets remapped channel 5",
          b.left[4][0] == in[5][0] && b.right[4][63] == in[5][63]);
    check("MIDI track untouched", b.untouched(1));
    check("OFF track untouched", b.untouched(3));
    check("unarmed AUDIO track untouched", b.untouched(5) && b.untouched(6) && b.untouched(7));

    // Unarmed track is not filled.
    Buffers c;
    filled = r.fill(0x01u, ChannelPtrs(in).p, c.l, c.r);
    check("unarmed tracks not filled", filled == 0x01u && c.untouched(2) && c.untouched(4));

    // Q1.31 full-scale words pass through unchanged.
    int32_t extreme[kChannels][kFrames];
    for (unsigned ch = 0; ch < kChannels; ++ch)
        for (unsigned i = 0; i < kFrames; ++i)
            extreme[ch][i] = ((i + ch) & 1) ? 0x7fffffff : static_cast<int32_t>(0x80000000u);
    Buffers e;
    r.fill(0x04u, ChannelPtrs(extreme).p, e.l, e.r);
    bool exact = true;
    for (unsigned i = 0; i < kFrames; ++i)
        if (e.left[2][i] != extreme[2][i] || e.right[2][i] != extreme[2][i]) exact = false;
    check("Q1.31 extremes unchanged", exact);

    // Null record buffer or null source skips the track cleanly.
    Buffers n;
    n.r[2] = nullptr;
    filled = r.fill(0x07u, ChannelPtrs(in).p, n.l, n.r);
    check("null right buffer skips track", filled == 0x01u && n.untouched(2));
    const int32_t* nullIn[kChannels] = {nullptr, nullptr, nullptr, nullptr,
                                        nullptr, nullptr, nullptr, nullptr};
    Buffers z;
    filled = r.fill(0xFFu, nullIn, z.l, z.r);
    check("null channels skip all", filled == 0 && z.untouched(2));

    // All eight tracks, identity channel map.
    Router all;
    for (unsigned t = 0; t < kTracks; ++t) all.setMode(t, kAudio);
    Buffers a;
    filled = all.fill(0xFFu, ChannelPtrs(in).p, a.l, a.r);
    bool ok = filled == 0xFFu;
    for (unsigned t = 0; t < kTracks; ++t)
        for (unsigned i = 0; i < kFrames; ++i)
            if (a.left[t][i] != in[t][i] || a.right[t][i] != in[t][i]) ok = false;
    check("8 tracks identity map", ok);
    check("reset clears modes", (all.reset(), all.audioMask() == 0 && all.channel(3) == 3));
}

void testRouterStereoMix() {
    Router r;
    int32_t in[kChannels][kFrames];
    makeInput(in, 100, 1000);
    check("stereo pair accepted", r.setStereo(0, 0, 1));
    check("second stereo pair accepted", r.setStereo(2, 2, 3));
    check("mono track accepted", r.setChannel(1, 4) && r.setMode(1, kAudio));
    check("stereo mode rejected bad track", !r.setStereo(kTracks, 0, 1));
    check("stereo mode rejected bad pair", !r.setStereo(0, 8, 0) && !r.setStereo(0, 0, 8));
    check("stereo mode keeps pair", r.mode(0) == kAudioStereo && r.channel(0) == 0 && r.rightChannel(0) == 1);
    check("mix audio mask", r.audioMask() == ((1u << 0) | (1u << 1) | (1u << 2)));
    r.setMode(3, kAudioStereo);
    check("stereo mode defaults right to left", r.mode(3) == kAudioStereo && r.channel(3) == 3 && r.rightChannel(3) == 3);
    check("stereo pair remap", r.setStereo(3, 4, 7));
    Buffers b;
    uint32_t filled = r.fill(0x0Fu, ChannelPtrs(in).p, b.l, b.r);
    check("mixed fill mask", filled == ((1u << 0) | (1u << 1) | (1u << 2) | (1u << 3)));
    bool ok = true;
    for (unsigned i = 0; i < kFrames; ++i) {
        if (b.left[0][i] != in[0][i] || b.right[0][i] != in[1][i]) ok = false;
        if (b.left[1][i] != in[4][i] || b.right[1][i] != in[4][i]) ok = false;
        if (b.left[2][i] != in[2][i] || b.right[2][i] != in[3][i]) ok = false;
        if (b.left[3][i] != in[4][i] || b.right[3][i] != in[7][i]) ok = false;
    }
    check("mono and stereo tracks map to their channels", ok);
    check("mono track right follows left", r.setChannel(1, 5) && r.channel(1) == 5 && r.rightChannel(1) == 5);
    check("stereo track left change keeps right", r.setChannel(2, 6) && r.channel(2) == 6 && r.rightChannel(2) == 3);
    Buffers c;
    r.fill(0xFFu, ChannelPtrs(in).p, c.l, c.r);
    check("unarmed stereo track untouched", c.untouched(5));
    Bridge br;
    check("bridge exposes stereo mapping", br.setStereo(1, 6, 7) && br.setMode(1, kAudioStereo));
}

void testDecoder() {
    // 32-bit, 8 channels, 44.1 kHz direct.
    {
        int32_t pkt[2 * kChannels];
        for (unsigned i = 0; i < 2 * kChannels; ++i) pkt[i] = 1000 + (int32_t)i;
        PacketDecoder d;
        unsigned ok = 0;
        int32_t out[kDecodeMaxFrames * kChannels];
        check("32-8 format accepted", d.setFormat(32, 8, 44100));
        unsigned n = d.decode(pkt, sizeof pkt, out, kDecodeMaxFrames, &ok);
        check("32-8 decodes two frames", ok == 1 && n == 2);
        bool same = true;
        for (unsigned i = 0; i < 2 * kChannels; ++i)
            if (out[i] != pkt[i]) same = false;
        check("32-8 samples and order", same);
    }
    // 16-bit, 2 channels: sign extension, full-scale, zero padding.
    {
        int16_t pkt[2 * 2] = {0x7fff, (int16_t)0x8000, 0, (int16_t)-1};
        PacketDecoder d;
        unsigned ok = 0;
        int32_t out[kDecodeMaxFrames * kChannels];
        check("16-2 format accepted", d.setFormat(16, 2, 44100));
        unsigned n = d.decode(pkt, sizeof pkt, out, kDecodeMaxFrames, &ok);
        check("16-2 decodes two frames", ok == 1 && n == 2);
        check("16-bit sign extension and shift",
              out[0] == 0x7fff0000 && out[1] == (int32_t)0x80000000u &&
              out[8] == 0 && out[9] == (int32_t)0xffff0000u);
        bool pad = true;
        for (unsigned c = 2; c < kChannels; ++c)
            if (out[c] != 0 || out[8 + c] != 0) pad = false;
        check("missing channels zero", pad);
    }
    // 24-bit, 4 channels: sign extension and stride.
    {
        uint8_t pkt[4 * 3];
        // frame 0 channels: +max, -max, -1, 0x123456
        const uint8_t s0[3] = {0xff, 0xff, 0x7f};
        const uint8_t s1[3] = {0x00, 0x00, 0x80};
        const uint8_t s2[3] = {0xff, 0xff, 0xff};
        const uint8_t s3[3] = {0x56, 0x34, 0x12};
        const uint8_t* src[4] = {s0, s1, s2, s3};
        for (unsigned c = 0; c < 4; ++c)
            for (unsigned b = 0; b < 3; ++b) pkt[c * 3 + b] = src[c][b];
        PacketDecoder d;
        unsigned ok = 0;
        int32_t out[kDecodeMaxFrames * kChannels];
        check("24-bit 3-byte 4ch format accepted", d.setFormat(24, 4, 44100));
        unsigned n = d.decode(pkt, sizeof pkt, out, kDecodeMaxFrames, &ok);
        check("24-bit 3-byte 4ch decodes one frame", ok == 1 && n == 1);
        check("24-bit sign extension into Q1.31",
              out[0] == 0x7fffff00 && out[1] == (int32_t)0x80000000u &&
              out[2] == (int32_t)0xffffff00u && out[3] == 0x12345600);
        check("24-bit pads channels", out[4] == 0 && out[7] == 0);
    }
    // 24-bit in 4-byte subframes (UAC2 PCM: left-justified, low padding byte): 4 channels, 45 frames.
    // 45 * 4 * 4 = 720 bytes also fits 60 frames at 3 bytes; the one-millisecond frame count picks 4-byte.
    {
        uint8_t pkt[45 * 4 * 4];
        for (unsigned f = 0; f < 45; ++f) {
            uint32_t w[4] = {0x7fffff00u, 0x80000000u, 0xffffff00u, 0x12345600u + f * 0x100u};
            for (unsigned c = 0; c < 4; ++c)
                for (unsigned b = 0; b < 4; ++b) pkt[(f * 4 + c) * 4 + b] = (uint8_t)(w[c] >> (8 * b));
        }
        PacketDecoder d;
        unsigned ok = 0;
        int32_t out[kDecodeMaxFrames * kChannels];
        check("24-bit 4-byte format accepted", d.setFormat(24, 4, 44100));
        unsigned n0 = d.decode(pkt, 2, out, kDecodeMaxFrames, &ok);
        check("24-bit 4-byte short packet before full keeps container open", ok == 1 && n0 == 0);
        unsigned n_amb = d.decode(pkt, 3 * 4 * 4, out, kDecodeMaxFrames, &ok);
        check("24-bit tiny packet fitting both strides waits", ok == 1 && n_amb == 0);
        unsigned n = d.decode(pkt, sizeof pkt, out, kDecodeMaxFrames, &ok);
        check("24-bit 4-byte decodes 45 frames", ok == 1 && n == 45);
        check("24-bit 4-byte left-justified Q1.31 samples",
              out[0] == 0x7fffff00 && out[1] == (int32_t)0x80000000u &&
              out[2] == (int32_t)0xffffff00u && out[3] == 0x12345600);
        check("24-bit 4-byte stride, last frame and missing channels",
              out[8] == 0x7fffff00 && out[43 * 8 + 3] == 0x12348100 &&
              out[3 * 8 + 4] == 0 && out[44 * 8 + 7] == 0);
    }
    // 24-bit in 4-byte subframes, 8 channels, 44 frames (7,040 bytes): the common 8-channel interface packet.
    {
        uint8_t pkt[44 * 8 * 4];
        for (unsigned f = 0; f < 44; ++f) {
            for (unsigned c = 0; c < 8; ++c) {
                uint32_t w = 0x01020300u + (f * 16u + c) * 0x100u;
                for (unsigned b = 0; b < 4; ++b) pkt[(f * 8 + c) * 4 + b] = (uint8_t)(w >> (8 * b));
            }
        }
        PacketDecoder d;
        unsigned ok = 0;
        int32_t out[kDecodeMaxFrames * kChannels];
        check("24-bit 4-byte 8ch format accepted", d.setFormat(24, 8, 44100));
        unsigned n = d.decode(pkt, sizeof pkt, out, kDecodeMaxFrames, &ok);
        check("24-bit 4-byte 8ch decodes 44 frames", ok == 1 && n == 44 &&
              out[0] == 0x01020300 && out[7] == 0x01020a00 &&
              out[43 * 8 + 7] == (int32_t)(0x01020300u + (43u * 16u + 7u) * 0x100u));
    }
    // 24-bit packed 3-byte, 4 channels, 44 frames: 44 * 4 * 3 = 528 bytes also fits 33 frames at 4 bytes;
    // the one-millisecond frame count picks 3-byte.
    {
        uint8_t pkt[44 * 4 * 3];
        for (unsigned i = 0; i < 44 * 4; ++i) {
            uint32_t v = i < 4 ? (uint32_t)(0x7fffff - i) : 0u;
            pkt[i * 3 + 0] = (uint8_t)(v & 0xff);
            pkt[i * 3 + 1] = (uint8_t)((v >> 8) & 0xff);
            pkt[i * 3 + 2] = (uint8_t)((v >> 16) & 0xff);
        }
        PacketDecoder d;
        unsigned ok = 0;
        int32_t out[kDecodeMaxFrames * kChannels];
        check("24-bit 3-byte ambiguous format accepted", d.setFormat(24, 4, 44100));
        unsigned n = d.decode(pkt, sizeof pkt, out, kDecodeMaxFrames, &ok);
        check("24-bit 3-byte chosen over 4-byte when both fit", ok == 1 && n == 44 &&
              out[0] == 0x7fffff00 && out[1] == 0x7ffffe00 && out[8] == 0 && out[43 * 8] == 0);
    }
    // 10-channel 32-bit: first 8 channels kept, stride uses all 10; 2 frames.
    {
        int32_t pkt[2 * 10];
        for (unsigned i = 0; i < 2 * 10; ++i) pkt[i] = (int32_t)(i + 1);
        PacketDecoder d;
        unsigned ok = 0;
        int32_t out[kDecodeMaxFrames * kChannels];
        check("10 channels accepted", d.setFormat(32, 10, 44100));
        unsigned n = d.decode(pkt, sizeof pkt, out, kDecodeMaxFrames, &ok);
        check("10-channel decodes two frames", ok == 1 && n == 2);
        check("10-channel keeps ch1..8 and stride",
              out[0] == 1 && out[7] == 8 && out[8] == 11 && out[15] == 18);
    }
    // 6 channels 16-bit with a short trailing frame: floor frames, zero pad.
    {
        int16_t pkt[6 * 2 + 4];
        for (unsigned i = 0; i < 6 * 2 + 4; ++i) pkt[i] = 0x1000;
        PacketDecoder d;
        unsigned ok = 0;
        int32_t out[kDecodeMaxFrames * kChannels];
        check("6 channels accepted", d.setFormat(16, 6, 44100));
        unsigned n = d.decode(pkt, sizeof pkt, out, kDecodeMaxFrames, &ok);
        check("short packet floors frames", ok == 1 && n == 2);
        check("6 channels zero pad 7 and 8", out[0] == 0x10000000 && out[5] == 0x10000000 &&
              out[6] == 0 && out[7] == 0 && out[14] == 0 && out[15] == 0);
    }
    // Mono 24-bit and malformed inputs.
    {
        uint8_t pkt[3 * 3] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        PacketDecoder d;
        unsigned ok = 0;
        int32_t out[kDecodeMaxFrames * kChannels];
        check("mono 24 accepted", d.setFormat(24, 1, 44100));
        unsigned n = d.decode(pkt, sizeof pkt, out, kDecodeMaxFrames, &ok);
        check("mono 24 decodes 3 frames on channel 1", ok == 1 && n == 3 &&
              out[0] == 0x100 && out[8] == 0x10000 && out[16] == 0x1000000 && out[1] == 0);
        check("bad rate rejected", !d.setFormat(32, 8, 96000));
        check("bad bits rejected", !d.setFormat(8, 8, 44100));
        check("zero channels rejected", !d.setFormat(32, 0, 44100));
        ok = 1;
        n = d.decode(nullptr, 12, out, kDecodeMaxFrames, &ok);
        check("null buffer refused", n == 0 && ok == 0);
        ok = 1;
        n = d.decode(pkt, 2, out, kDecodeMaxFrames, &ok);
        check("short packet gives zero frames", n == 0 && ok == 1);
    }
    // 24-bit in 4-byte subframes at 48 kHz resample.
    {
        uint8_t pkt[48 * 2 * 4];
        for (unsigned f = 0; f < 48; ++f) {
            uint32_t w[2] = {0x01000000u + f * 0x00010000u, 0xff000000u - f * 0x00010000u};
            for (unsigned c = 0; c < 2; ++c)
                for (unsigned b = 0; b < 4; ++b) pkt[(f * 2 + c) * 4 + b] = (uint8_t)(w[c] >> (8 * b));
        }
        PacketDecoder d;
        unsigned ok = 0;
        int32_t out[kDecodeMaxFrames * kChannels];
        check("24-bit 4-byte 48k format accepted", d.setFormat(24, 2, 48000));
        unsigned n1 = d.decode(pkt, sizeof pkt, out, kDecodeMaxFrames, &ok);
        check("24-bit 4-byte 48k decodes and resamples", ok == 1 && n1 >= 44 && n1 <= 45 &&
              out[0] == 0x01000000 && out[1] == (int32_t)0xff000000u && out[2] == 0);
    }
    // 48 kHz resample to 44.1 kHz: length, continuity and reset.
    {
        PacketDecoder d;
        int32_t out[kDecodeMaxFrames * kChannels];
        int32_t pkt[48 * 2];
        unsigned ok = 0;
        check("48k format accepted", d.setFormat(32, 2, 48000));
        unsigned total = 0;
        int32_t last = 0;
        bool smooth = true;
        bool monotonic = true;
        for (unsigned p = 0; p < 1000; ++p) {
            for (unsigned i = 0; i < 48; ++i) {
                int32_t v = (int32_t)((p * 48 + i) * 400);
                pkt[2 * i] = v;
                pkt[2 * i + 1] = -v;
            }
            unsigned n = d.decode(pkt, sizeof pkt, out, kDecodeMaxFrames, &ok);
            if (ok != 1 || n > 48) smooth = false;
            for (unsigned i = 0; i < n; ++i) {
                int32_t l = out[i * kChannels], r = out[i * kChannels + 1];
                if (i == 0 && p > 0 && l < last) monotonic = false;
                if (i != 0 && l < out[(i - 1) * kChannels]) monotonic = false;
                int32_t sum = l + r;
                if (sum > 0x40000 || sum < -0x40000) smooth = false;   // stereo pair mirrors within low-bit rounding
                last = l;
            }
            total += n;
        }
        check("48k resamples about 44100 frames from 48000", total >= 44095 && total <= 44105);
        check("48k output is smooth and stereo-paired", smooth && monotonic);
        check("48k last output tracks input", last > 19000000 && last < 19200000);
        d.reset();
        check("reset clears format", d.bits() == 0 && d.channels() == 0 && d.rate() == 0);
        check("format can be set again after reset", d.setFormat(32, 2, 48000));
        total = 0;
        for (unsigned p = 0; p < 100; ++p) { unsigned n = d.decode(pkt, sizeof pkt, out, kDecodeMaxFrames, &ok); total += n; }
        check("resampler restarts after reset", total >= 4405 && total <= 4415);
    }
}

void testRing() {
    Ring ring;
    int32_t frames[kFrames * kChannels];
    for (unsigned blk = 0; blk < 20; ++blk) {
        for (unsigned i = 0; i < kFrames * kChannels; ++i)
            frames[i] = static_cast<int32_t>(blk);
        ring.push(frames, kFrames);
    }
    check("ring full after 20 blocks", ring.fill() == kRingFrames);
    check("overrun flag", (ring.takeFlags() & kFlagOverrun) != 0);
    check("oldest four blocks dropped", ring.droppedFrames() == 4u * kFrames);

    int32_t out[kChannels][kFrames];
    int32_t* p[kChannels];
    for (unsigned ch = 0; ch < kChannels; ++ch) p[ch] = out[ch];
    unsigned got = ring.pop(p, kFrames);
    check("pop 64", got == kFrames);
    check("oldest remaining block is block 4", out[0][0] == 4 && out[7][63] == 4);
    check("flags clear after read", ring.takeFlags() == 0);

    ring.clear();
    check("clear empties ring", ring.fill() == 0);
    // Wrap-around: read pointer moves, then a push crosses the end of storage.
    Ring w;
    int32_t blk[kFrames * kChannels];
    for (unsigned b = 0; b < 10; ++b) {
        for (unsigned i = 0; i < kFrames * kChannels; ++i) blk[i] = static_cast<int32_t>(b * 1000 + i);
        w.push(blk, kFrames);
    }
    w.skip(512);  // drop blocks 0..7, keep blocks 8 and 9
    for (unsigned b = 0; b < 14; ++b) {
        for (unsigned i = 0; i < kFrames * kChannels; ++i) blk[i] = static_cast<int32_t>(500000 + b * 100 + i);
        w.push(blk, kFrames);  // first 6 blocks reach the end, 8 wrap to index 0
    }
    check("wrap fill", w.fill() == kRingFrames);
    for (unsigned ch = 0; ch < kChannels; ++ch) p[ch] = out[ch];
    w.pop(p, kFrames);
    check("wrap keeps oldest block first",
          out[0][0] == 8000 && out[7][63] == 8000 + 63 * kChannels + 7);
    w.pop(p, kFrames);
    check("wrap keeps second old block", out[0][0] == 9000);
    w.pop(p, kFrames);
    check("wrap new data at index 0",
          out[0][0] == 500000 && out[7][63] == 500000 + 63 * kChannels + 7);
}

void testServo() {
    // Steady rate: fill stays at target, no corrections.
    {
        Ring ring;
        Servo servo;
        int32_t in[kChannels][kFrames];
        int32_t out[kChannels][kFrames];
        int32_t* o[kChannels];
        for (unsigned ch = 0; ch < kChannels; ++ch) o[ch] = out[ch];
        makeInput(in, 0, 1);
        for (unsigned blk = 0; blk < 8; ++blk) ring.push(reinterpret_cast<const int32_t*>(in), kFrames);
        check("servo target starts at half ring", ring.fill() == servo.target() && servo.target() == kRingFrames / 2);
        for (unsigned blk = 0; blk < 1000; ++blk) {
            ring.push(reinterpret_cast<const int32_t*>(in), kFrames);
            ServoResult r = servo.readBlock(ring, o);
            if (r.underrun || r.dropped || r.duplicated) {
                check("steady rate makes no correction", false);
                break;
            }
        }
        check("steady fill stays at target", ring.fill() == servo.target());
        check("servo counters zero", servo.dropped() == 0 && servo.duplicated() == 0);
    }
    // Receive faster than the tape clock (65 frames per block): drop one frame.
    {
        Ring ring;
        Servo servo;
        int32_t in[kChannels * (kFrames + 1)];
        for (unsigned i = 0; i < kChannels * (kFrames + 1); ++i) in[i] = static_cast<int32_t>(i);
        int32_t out[kChannels][kFrames];
        int32_t* o[kChannels];
        for (unsigned ch = 0; ch < kChannels; ++ch) o[ch] = out[ch];
        for (unsigned blk = 0; blk < 8; ++blk) ring.push(in, 64);
        const unsigned blocks = 5000;
        for (unsigned blk = 0; blk < blocks; ++blk) {
            ring.push(in, 65);
            ServoResult r = servo.readBlock(ring, o);
            if (r.underrun) check("fast stream never underruns", false);
        }
        check("fast stream drops frames", servo.dropped() > 0 && servo.duplicated() == 0);
        check("fast fill stays in band",
              ring.fill() <= servo.target() + kServoBand + 1 &&
              ring.fill() >= servo.target() - kServoBand - 1);
        check("fast fill stays at the upper edge",
              ring.fill() >= servo.target() && ring.fill() <= servo.target() + kServoBand + 1);
        check("fast frame balance",
              8u * 64 + blocks * 65u - blocks * 64u - servo.dropped() == ring.fill());
    }
    // Receive slower than the tape clock (63 frames per block): duplicate a frame.
    {
        Ring ring;
        Servo servo;
        int32_t in[kChannels * kRingFrames];
        for (unsigned i = 0; i < kChannels * kRingFrames; ++i) in[i] = static_cast<int32_t>(i);
        int32_t out[kChannels][kFrames];
        int32_t* o[kChannels];
        for (unsigned ch = 0; ch < kChannels; ++ch) o[ch] = out[ch];
        for (unsigned blk = 0; blk < 8; ++blk) ring.push(in, 64);
        const unsigned blocks = 5000;
        for (unsigned blk = 0; blk < blocks; ++blk) {
            ring.push(in, 63);
            ServoResult r = servo.readBlock(ring, o);
            if (r.underrun) check("slow stream never underruns", false);
        }
        check("slow stream duplicates frames", servo.duplicated() > 0 && servo.dropped() == 0);
        // A sustained drift parks fill at the band edge, within one block of it.
        check("slow fill stays in band",
              ring.fill() <= servo.target() + kServoBand + 1 &&
              ring.fill() >= servo.target() - 2 * kServoBand);
        long long balance = 8 * 64 + static_cast<long long>(blocks) * 63 -
                            static_cast<long long>(blocks) * 64 +
                            static_cast<long long>(servo.duplicated());
        check("slow frame balance", balance == static_cast<long long>(ring.fill()));
    }
    // Duplicate path: 63 fresh frames spread over 64 output frames (smooth slip of 1/64).
    {
        Ring ring;
        Servo servo;
        int32_t inter[kFrames * kChannels];
        int32_t out[kChannels][kFrames];
        int32_t* o[kChannels];
        for (unsigned ch = 0; ch < kChannels; ++ch) o[ch] = out[ch];
        interleavedBlock(inter, 0, 1000);
        ring.push(inter, 64);  // fill 64, below band
        ServoResult r = servo.readBlock(ring, o);
        check("low fill duplicates", r.duplicated && !r.underrun);
        check("duplicate starts on the first frame", out[3][0] == inter[0 * kChannels + 3]);
        check("duplicate spreads the slip",
              out[3][62] < inter[62 * kChannels + 3] && out[3][63] < inter[63 * kChannels + 3] &&
              out[3][63] > out[3][62]);
        check("duplicate keeps the unused frame", ring.fill() == 1);
    }
    // Smooth correction on a ramp: every sample step, inside the block and across both seams, stays near one
    // frame step. A hard skip or hold makes a two-step or zero-step jump (a click).
    {
        const int32_t step = 1 << 20;
        int32_t out[kChannels][kFrames];
        int32_t* o[kChannels];
        for (unsigned ch = 0; ch < kChannels; ++ch) o[ch] = out[ch];
        int32_t buf[800 * kChannels];
        for (unsigned n = 0; n < 800; ++n)
            for (unsigned ch = 0; ch < kChannels; ++ch) buf[n * kChannels + ch] = (int32_t)n * step;
        const int32_t lo = step - (step >> 4);          // 0.9375 step
        const int32_t hi = step + (step >> 4);          // 1.0625 step
        // Drop: two normal blocks, then fill above the band, then the drop block and the next normal block.
        {
            Ring ring;
            Servo servo;
            ring.push(buf, 512);
            ServoResult a = servo.readBlock(ring, o);
            ring.push(buf + 512 * kChannels, 100);          // frames 512..611
            ServoResult b = servo.readBlock(ring, o);
            int32_t prev = out[1][kFrames - 1];            // frame 127
            ring.push(buf + 612 * kChannels, 100);          // frames 612..711, fill 584
            ServoResult c = servo.readBlock(ring, o);
            check("ramp drop is taken", c.dropped && !c.underrun && !a.dropped && !b.dropped);
            check("drop seam from the block before is smooth", out[1][0] - prev >= lo && out[1][0] - prev <= hi);
            bool smooth = true;
            for (unsigned i = 1; i < kFrames; ++i) {
                int32_t d = out[1][i] - out[1][i - 1];
                if (d < lo || d > hi) smooth = false;
            }
            check("drop block steps are smooth", smooth);
            prev = out[1][kFrames - 1];                    // about frame 191.984
            ServoResult d = servo.readBlock(ring, o);      // normal, starts at frame 193
            check("normal block after drop", !d.dropped && !d.duplicated && !d.underrun);
            check("drop seam to the block after is smooth", out[1][0] - prev >= lo && out[1][0] - prev <= hi);
        }
        // Duplicate: normal blocks, then fill below the band, then the duplicate block and the next normal block.
        {
            Ring ring;
            Servo servo;
            ring.push(buf, 512);
            servo.readBlock(ring, o);                      // frames 0..63
            servo.readBlock(ring, o);                      // frames 64..127
            ring.push(buf + 512 * kChannels, 64);           // frames 512..575
            ServoResult a = servo.readBlock(ring, o);      // frames 128..191, fill 384
            int32_t prev = out[1][kFrames - 1];            // frame 191
            ServoResult b = servo.readBlock(ring, o);      // duplicate, fill 384
            check("ramp duplicate is taken", b.duplicated && !b.underrun && !a.duplicated);
            check("duplicate seam from the block before is smooth", out[1][0] - prev >= lo && out[1][0] - prev <= hi);
            bool smooth = true;
            for (unsigned i = 1; i < kFrames; ++i) {
                int32_t d = out[1][i] - out[1][i - 1];
                if (d < lo || d > hi) smooth = false;
            }
            check("duplicate block steps are smooth", smooth);
            prev = out[1][kFrames - 1];                    // about frame 254.016
            ring.push(buf + 576 * kChannels, 128);          // frames 576..703, fill 449
            ServoResult c = servo.readBlock(ring, o);      // normal, starts at frame 255
            check("normal block after duplicate", !c.dropped && !c.duplicated && !c.underrun);
            check("duplicate seam to the block after is smooth", out[1][0] - prev >= lo && out[1][0] - prev <= hi);
        }
    }
    // Underrun: zero fill, short count.
    {
        Ring ring;
        Servo servo;
        int32_t in[kChannels][kFrames];
        int32_t out[kChannels][kFrames];
        int32_t* o[kChannels];
        for (unsigned ch = 0; ch < kChannels; ++ch) o[ch] = out[ch];
        makeInput(in, 7, 1);
        for (unsigned i = 0; i < kFrames; ++i)
            for (unsigned ch = 0; ch < kChannels; ++ch) out[ch][i] = kSentinel;
        ring.push(reinterpret_cast<const int32_t*>(in), 10);
        ServoResult r = servo.readBlock(ring, o);
        check("underrun reported", r.underrun && !r.dropped && !r.duplicated);
        check("underrun keeps first 10 frames", out[0][0] == in[0][0] && out[0][9] == in[0][9]);
        bool zero = true;
        for (unsigned ch = 0; ch < kChannels; ++ch)
            for (unsigned i = 10; i < kFrames; ++i)
                if (out[ch][i] != 0) zero = false;
        check("underrun zero fills the rest", zero);
        check("underrun empties ring", ring.fill() == 0);
    }
    // Low latency targets: 192 frames (3 blocks, about 4.4 ms) and 128 frames.
    {
        Ring ring;
        Servo servo;
        servo.setTarget(192);
        check("target 192 taken", servo.target() == 192);
        int32_t in[kChannels][kFrames];
        int32_t out[kChannels][kFrames];
        int32_t* o[kChannels];
        for (unsigned ch = 0; ch < kChannels; ++ch) o[ch] = out[ch];
        makeInput(in, 0, 1);
        for (unsigned blk = 0; blk < 3; ++blk) ring.push(reinterpret_cast<const int32_t*>(in), kFrames);
        check("fill at 3 blocks", ring.fill() == 192);
        bool clean = true;
        for (unsigned blk = 0; blk < 1000; ++blk) {
            ring.push(reinterpret_cast<const int32_t*>(in), kFrames);
            ServoResult r = servo.readBlock(ring, o);
            if (r.underrun || r.dropped || r.duplicated) clean = false;
        }
        check("target 192 steady clean", clean && ring.fill() == 192);
        // Simulated 10 s of a 1 ms 44.1 kHz stream: blocks of 64 frames (640
        // ticks at 10 ticks a frame) and 44/45-frame packets every 441 ticks.
        // The USB stream stalls for 2 ms at k = 100; a 192-frame (4.4 ms)
        // target must ride over it without an underrun or an overrun.
        Ring r2;
        Servo s2;
        s2.setTarget(192);
        int32_t buf[kFrames * kChannels];
        for (unsigned i = 0; i < kFrames * kChannels; ++i) buf[i] = 0;
        int under = 0, over = 0;
        bool primed = false;
        unsigned k = 0;
        unsigned long long next_block = 640;
        unsigned long long end = 441000ULL * 10ULL;
        while (true) {
            unsigned long long arrival = (unsigned long long)k * 441ULL + (k >= 100u ? 882ULL : 0ULL);
            if (k < 10000u && arrival <= next_block) {
                unsigned frames = (unsigned)((44100ULL * (k + 1ULL)) / 1000ULL - (44100ULL * k) / 1000ULL);
                r2.push(buf, frames);
                if ((r2.takeFlags() & kFlagOverrun) != 0) ++over;
                ++k;
                continue;
            }
            if (next_block >= end) break;
            if (!primed) {
                if (r2.fill() >= 192) primed = true;
            } else {
                ServoResult rr = s2.readBlock(r2, o);
                if (rr.underrun) ++under;
            }
            next_block += 640ULL;
        }
        check("10 s simulated 1 ms stream at target 192: no underrun/overrun", under == 0 && over == 0);
    }
    // Target bounds.
    {
        Servo s;
        s.setTarget(64);
        check("target below 128 refused", s.target() == kRingFrames / 2);
        s.setTarget(192);
        s.setTarget(1024);
        check("target over 512 refused", s.target() == 192);
    }
}

void testTransport() {
    Bridge b;
    b.setMode(0, kAudio);
    b.setArmed(0x01u);
    check("initial stopped", b.state() == Transport::kStopped && b.position() == 0);

    pushConstant(b, 0);
    b.block(nullptr, nullptr);  // no take; left/right may be null when not recording
    check("block without start stays stopped", b.state() == Transport::kStopped && b.position() == 0);

    b.setTapeRecord(true);
    b.midiStart();
    check("start waits for block boundary", b.state() == Transport::kStopped);
    Buffers buf;
    pushConstant(b, 100);
    uint32_t filled = b.block(buf.l, buf.r);
    check("start records at next block", b.state() == Transport::kRecording);
    check("take mask latched", b.takeMask() == 0x01u);
    check("first block filled", filled == 0x01u && b.position() == 64);

    // Stop takes effect at the next block boundary.
    b.midiStop();
    check("stop waits for block boundary", b.state() == Transport::kRecording);
    Buffers stopped;
    pushConstant(b, 500);
    filled = b.block(stopped.l, stopped.r);
    check("stop at block boundary", b.state() == Transport::kStopped);
    check("stop clears take mask", b.takeMask() == 0);
    check("stop writes nothing", filled == 0 && stopped.untouched(0));
    check("position holds on stop", b.position() == 64);

    // Continue resumes from the stopped position.
    b.midiContinue();
    Buffers cont;
    pushConstant(b, 900);
    filled = b.block(cont.l, cont.r);
    check("continue records from position", b.state() == Transport::kRecording &&
                                               filled == 0x01u && b.position() == 128);

    // Start again from zero.
    b.midiStart();
    pushConstant(b, 0);
    b.block(cont.l, cont.r);
    check("start resets position", b.position() == 64);

    // No armed tracks: tape plays, no recording.
    Bridge none;
    none.setMode(0, kAudio);
    none.setTapeRecord(true);
    none.midiStart();
    Buffers keep;
    pushConstant(none, 42);
    filled = none.block(keep.l, keep.r);
    check("no armed tracks means no take",
          none.state() == Transport::kPlaying && filled == 0 && keep.untouched(0));

    // Armed mask is filtered by mode at take start.
    Bridge mixed;
    mixed.setMode(0, kAudio);
    mixed.setMode(1, kMidi);
    mixed.setMode(2, kAudio);
    mixed.setMode(3, kOff);
    mixed.setArmed(0xFFu);
    mixed.setTapeRecord(true);
    mixed.midiStart();
    Buffers m;
    for (int k = 0; k < 8; ++k) pushConstant(mixed, 100);   // fill the ring to the target so the block is not corrected
    filled = mixed.block(m.l, m.r);
    check("take mask is armed AND audio-only", mixed.takeMask() == 0x05u);
    check("mixed fill bits", filled == 0x05u);
    check("mixed mono left equals right",
          m.left[0][10] == m.right[0][10] && m.left[0][10] == 100 + 10 &&
          m.left[2][10] == m.right[2][10] && m.left[2][10] == 100 + 2000 + 10);
    check("mixed MIDI/OFF untouched", m.untouched(1) && m.untouched(3));
}

void testBridgeModesAndFlags() {
    Bridge b;
    check("reject bad track", !b.setMode(kTracks, kAudio) && !b.setChannel(kTracks, 0));
    check("reject bad channel", !b.setChannel(0, kChannels));
    b.setMode(0, kAudio);
    b.setMode(1, kMidi);
    b.setMode(2, kAudio);
    b.setMode(3, kAudio);
    b.setArmed(0x0Fu);
    b.setTapeRecord(true);
    b.midiStart();
    Buffers first;
    pushConstant(b, 0);
    uint32_t filled = b.block(first.l, first.r);
    check("three audio tracks filled", filled == 0x0Du);

    // Mode change during a take stops that track at the next block.
    check("switch track 0 to MIDI", b.setMode(0, kMidi));
    Buffers second;
    pushConstant(b, 700);
    filled = b.block(second.l, second.r);
    check("mode change mid-take", filled == 0x0Cu && second.untouched(0));
    check("take mask unchanged", b.takeMask() == 0x0Du);

    // Switch track 2 back, unarm all: recording stops.
    check("back to AUDIO", b.setMode(0, kAudio));
    b.setArmed(0u);
    Buffers third;
    pushConstant(b, 0);
    filled = b.block(third.l, third.r);
    check("unarm stops take", b.state() == Transport::kPlaying && b.takeMask() == 0 &&
                                  filled == 0 && third.untouched(2));

    // Restart clears the ring and reports RESTART.
    b.restart();
    uint32_t f = b.takeFlags();
    check("restart flag", (f & kFlagRestart) != 0);
    check("flags clear after take", b.takeFlags() == 0);

    // Underrun during a take: zeros written, UNDERUTRUN reported.
    b.setArmed(0x0Fu);
    Buffers under;
    int32_t in[kChannels][kFrames];
    int32_t inter[kFrames * kChannels];
    makeInput(in, 5, 1);
    interleavedBlock(inter, 5, 1);
    b.receive(inter, 10);
    filled = b.block(under.l, under.r);
    f = b.takeFlags();
    check("underrun flag", (f & kFlagUnderrun) != 0);
    check("underrun still fills active tracks", filled == (0x0Du));
    bool zeros = true;
    for (unsigned i = 0; i < 10; ++i) {
        if (under.left[0][i] != inter[i * kChannels + 0] ||
            under.right[0][i] != inter[i * kChannels + 0] ||
            under.left[3][i] != inter[i * kChannels + 3] ||
            under.right[3][i] != inter[i * kChannels + 3])
            zeros = false;
    }
    for (unsigned t = 0; t < kTracks; ++t)
        if ((filled & (1u << t)) != 0)
            for (unsigned i = 10; i < kFrames; ++i)
                if (under.left[t][i] != 0 || under.right[t][i] != 0) zeros = false;
    check("underrun writes fresh frames then silence", zeros && under.untouched(1));
    check("underrun counted", b.stats().underruns > 0);

    // Overrun report through the bridge.
    uint32_t before = static_cast<uint32_t>(b.stats().framesDropped);
    for (unsigned blk = 0; blk < 20; ++blk) b.receive(inter, kFrames);
    f = b.takeFlags();
    check("overrun flag", (f & kFlagOverrun) != 0);
    check("overrun dropped frames", b.stats().framesDropped > before);
    check("steady block sets no flags after clear", (b.takeFlags() == 0));

    // Null buffers in a take are skipped.
    Buffers nullbuf;
    nullbuf.l[0] = nullptr;
    pushConstant(b, 0);
    filled = b.block(nullbuf.l, nullbuf.r);
    check("null buffer skips track", (filled & 0x01u) == 0);
}

void testBridgeContent() {
    Bridge b;
    b.setMode(0, kAudio);
    b.setMode(2, kAudio);
    b.setChannel(2, 5);
    b.setArmed(0x05u);
    b.setTapeRecord(true);
    b.midiStart();
    // A constant-per-channel stream fills the ring and flushes old frames.
    for (unsigned blk = 0; blk < 12; ++blk) {
        int32_t flat[kFrames * kChannels];
        for (unsigned i = 0; i < kFrames; ++i)
            for (unsigned ch = 0; ch < kChannels; ++ch)
                flat[i * kChannels + ch] = 100 + static_cast<int32_t>(ch) * 1000;
        b.receive(flat, kFrames);
        Buffers buf;
        uint32_t filled = b.block(buf.l, buf.r);
        if (blk < 11) continue;
        check("content fill bits", filled == 0x05u);
        bool mono = true;
        for (unsigned i = 0; i < kFrames; ++i) {
            if (buf.left[0][i] != 100 || buf.right[0][i] != 100) mono = false;
            if (buf.left[2][i] != 5100 || buf.right[2][i] != 5100) mono = false;
        }
        check("track 0 records mono channel 0", mono);
        check("track 2 records mono channel 5", mono);
        check("MIDI track untouched in content stream", buf.untouched(1));
    }
}

// Q27 ratio that turns Field BPM tenths `field10` into OP-XY BPM tenths `xy10`.
uint32_t ratioQ27(uint32_t field10, uint32_t xy10) {
    uint64_t n = static_cast<uint64_t>(xy10) * (1ULL << 27);
    return static_cast<uint32_t>((n + field10 / 2) / field10);
}

void testTempoConversions() {
    uint32_t rem = 0;
    check("div10 1375", div10(1375, &rem) == 137 && rem == 5);
    check("div10 max", div10(0xffffffffu, &rem) == 429496729u && rem == 5);
    const uint32_t tenths[] = {400, 640, 1000, 1200, 1273, 1375, 1600, 2200};
    bool roundtrip = true;
    for (unsigned i = 0; i < sizeof(tenths) / sizeof(tenths[0]); ++i) {
        uint32_t bits = tempo_tenths_to_bits(tenths[i]);
        if (tempo_bits_to_tenths(bits) != tenths[i]) roundtrip = false;
    }
    check("tempo tenths and bits round trip", roundtrip);
    check("tempo bits 120.0 is 1200", tempo_bits_to_tenths(tempo_tenths_to_bits(1200)) == 1200);
    check("tempo bits zero", tempo_bits_to_tenths(0) == 0);
    check("tempo bits 8.0 out of range", tempo_bits_to_tenths(0x41000000u) == 0);
    check("tempo bits 512.0 out of range", tempo_bits_to_tenths(0x44000000u) == 0);
}

void testTempoStoppedSettle() {
    TempoFollow tf;
    const uint32_t f120 = tempo_tenths_to_bits(1200);
    const uint32_t r160 = ratioQ27(1200, 1600);   // XY 160 over Field 120
    int sets = 0;
    bool source_ratio = true;
    bool early_set = false;
    for (int i = 0; i < 15; ++i) {
        TempoDecision d = tf.step(0, 2, 1, 0, r160, f120);
        if (d.source != kTempoSourceRatio || d.sample != r160) source_ratio = false;
        if (d.set != 0 || d.target10 != 0) early_set = true;
        sets += d.set;
    }
    check("stopped ratio is the sample with speed word 0", source_ratio);
    check("stopped ratio no set before two windows", !early_set && sets == 0);
    TempoDecision d = tf.step(0, 2, 1, 0, r160, f120);
    check("stopped ratio settles at 16 frames",
          d.set == 1 && d.target10 == 1600 && d.field10 == 1200 &&
          d.tempoBits == tempo_tenths_to_bits(1600) && d.source == kTempoSourceRatio);

    // The tempo is now 160 and the stock ratio is 1:1. More stopped frames
    // lock on the same tempo and do not set it again.
    const uint32_t f160 = tempo_tenths_to_bits(1600);
    const uint32_t r100 = 0x08000000u;
    sets = 0;
    early_set = false;
    for (int i = 0; i < 16; ++i) {
        d = tf.step(0, 2, 1, 0, r100, f160);
        sets += d.set;
        if (i < 15 && d.target10 != 0) early_set = true;
    }
    check("stopped after settle no set", sets == 0 && !early_set);
    check("stopped after settle locks on Field tempo",
          d.target10 == 1600 && d.field10 == 1600 && d.set == 0);

    // The tape starts recording at 1:1: the speed word becomes the sample and
    // no tempo change is needed.
    sets = 0;
    bool speed_source = true;
    for (int i = 0; i < 16; ++i) {
        d = tf.step(1, 2, 1, static_cast<int32_t>(r100), r100, f160);
        if (d.source != kTempoSourceSpeed || d.sample != r100) speed_source = false;
        sets += d.set;
    }
    check("moving uses speed source after stopped settle", speed_source);
    check("moving after stopped settle no set", sets == 0 && d.target10 == 1600);
}

void testTempoMoving() {
    TempoFollow tf;
    const uint32_t f120 = tempo_tenths_to_bits(1200);
    const uint32_t r160 = ratioQ27(1200, 1600);
    const int32_t sp160 = static_cast<int32_t>(r160);
    int sets = 0;
    TempoDecision d = {0, 0, 0, 0, 0, 0};
    for (int i = 0; i < 15; ++i) {
        d = tf.step(1, 2, 1, sp160, 0x08000000u, f120);
        sets += d.set;
    }
    check("moving no set before two windows", sets == 0 && d.source == kTempoSourceSpeed);
    d = tf.step(1, 2, 1, sp160, 0x08000000u, f120);
    check("moving settles XY tempo", d.set == 1 && d.target10 == 1600 && d.tempoBits == tempo_tenths_to_bits(1600));

    // Playing (transport 2) and a reverse speed word use the same magnitude.
    TempoFollow rev;
    sets = 0;
    for (int i = 0; i < 16; ++i) {
        d = rev.step(2, 4, 1, -sp160, 0, f120);
        sets += d.set;
    }
    check("reverse speed uses magnitude and sync 4", sets == 1 && d.target10 == 1600);

    // Rounding to the nearest tenth: 127.3 x 1.2498 = 159.1.
    TempoFollow frac;
    d = frac.step(0, 2, 1, 0, 0, 0);
    check("no sample gives no decision", d.source == kTempoSourceNone && d.set == 0);
    const uint32_t f1273 = tempo_tenths_to_bits(1273);
    const uint32_t r1591 = ratioQ27(1273, 1591);
    for (int i = 0; i < 16; ++i) d = frac.step(0, 2, 1, 0, r1591, f1273);
    check("tenth rounding", d.set == 1 && d.target10 == 1591 && d.field10 == 1273);
}

void testTempoSourceChoice() {
    const uint32_t f120 = tempo_tenths_to_bits(1200);
    // Stopped: the ratio wins over a valid speed word (0.75x -> 90.0, not 1.5x -> 180.0).
    TempoFollow tf;
    const uint32_t r075 = ratioQ27(1200, 900);
    TempoDecision d = {0, 0, 0, 0, 0, 0};
    for (int i = 0; i < 16; ++i) d = tf.step(0, 2, 1, static_cast<int32_t>(ratioQ27(1200, 1800)), r075, f120);
    check("stopped ratio wins over speed word",
          d.source == kTempoSourceRatio && d.set == 1 && d.target10 == 900 && d.sample == r075);

    // Stopped with an unusable ratio (0 or out of range) falls back to the speed word.
    TempoFollow fb;
    d = fb.step(0, 2, 1, static_cast<int32_t>(0x08000000u), 0, f120);
    check("stopped zero ratio falls back to speed", d.source == kTempoSourceSpeed && d.sample == 0x08000000u);
    TempoFollow fb2;
    d = fb2.step(0, 2, 1, 0, 0x40000000, f120);   // 8x ratio: out of range
    check("stopped high ratio and zero speed give nothing", d.source == kTempoSourceNone && d.sample == 0);

    // Ratio unavailable while stopped: a clean reset, then two full windows.
    TempoFollow u;
    const uint32_t r160 = ratioQ27(1200, 1600);
    for (int i = 0; i < 8; ++i) {
        d = u.step(0, 2, 1, 0, 0, f120);
        check("unavailable ratio no source", d.source == kTempoSourceNone);
    }
    int sets = 0;
    for (int i = 0; i < 15; ++i) {
        d = u.step(0, 2, 1, 0, r160, f120);
        sets += d.set;
    }
    check("after gap no early set", sets == 0 && d.target10 == 0);
    d = u.step(0, 2, 1, 0, r160, f120);
    check("after gap set at 16 valid frames", d.set == 1 && d.target10 == 1600);
}

void testTempoStaleRatio() {
    const uint32_t f120 = tempo_tenths_to_bits(1200);
    const uint32_t stale = ratioQ27(1200, 1500);   // 1.25x in range, but from an old clock
    TempoFollow tf;
    TempoDecision d = {0, 0, 0, 0, 0, 0};
    int sets = 0;
    bool no_source = true;
    for (int i = 0; i < 16; ++i) {
        d = tf.step(0, 2, 1, 0, static_cast<int32_t>(stale), f120, 0u);
        sets += d.set;
        if (d.source != kTempoSourceNone) no_source = false;
    }
    check("stale stopped ratio is not sampled", sets == 0 && no_source && d.target10 == 0);

    // The tempo is changed while the clock is still absent: a stale ratio must
    // not walk the tempo up again.
    const uint32_t f150 = tempo_tenths_to_bits(1500);
    for (int i = 0; i < 16; ++i) {
        d = tf.step(0, 2, 1, 0, static_cast<int32_t>(stale), f150, 0u);
        sets += d.set;
    }
    check("stale ratio never sets after a tempo change", sets == 0 && d.target10 == 0);

    // A stale ratio with a valid speed word falls back to the speed word.
    TempoFollow fb;
    d = fb.step(0, 2, 1, 0x08000000, static_cast<int32_t>(stale), f120, 0u);
    check("stale ratio falls back to speed word",
          d.source == kTempoSourceSpeed && d.sample == 0x08000000u);

    // A fresh ratio then settles normally.
    for (int i = 0; i < 16; ++i)
        d = tf.step(0, 2, 1, 0, static_cast<int32_t>(stale), f120, 1u);
    check("fresh ratio after stale settles", d.set == 1 && d.target10 == 1500 && d.field10 == 1200);
}

void testTempoTransitions() {
    const uint32_t f120 = tempo_tenths_to_bits(1200);
    const uint32_t r160 = ratioQ27(1200, 1600);
    const int32_t sp160 = static_cast<int32_t>(r160);

    // A speed word out of range mid-window clears the window and stability.
    TempoFollow tf;
    TempoDecision d = {0, 0, 0, 0, 0, 0};
    for (int i = 0; i < 8; ++i) d = tf.step(1, 2, 1, sp160, 0, f120);   // one window, stable 1
    d = tf.step(1, 2, 1, 0, 0, f120);
    check("speed loss gives no source", d.source == kTempoSourceNone && d.sample == 0);
    int sets = 0;
    for (int i = 0; i < 15; ++i) {
        d = tf.step(1, 2, 1, sp160, 0, f120);
        sets += d.set;
    }
    check("after speed loss needs two windows", sets == 0 && d.target10 == 0);
    d = tf.step(1, 2, 1, sp160, 0, f120);
    check("after speed loss set at 16 frames", d.set == 1 && d.target10 == 1600);

    // A window that spans stopped ratio samples and moving speed samples
    // averages both and still settles (no sample is lost at the start).
    TempoFollow mix;
    for (int i = 0; i < 4; ++i) d = mix.step(0, 2, 1, 0, r160, f120);
    check("first half uses stopped ratio", d.source == kTempoSourceRatio);
    for (int i = 0; i < 4; ++i) d = mix.step(1, 2, 1, sp160, 0, f120);
    check("second half uses moving speed", d.source == kTempoSourceSpeed && d.target10 == 0);
    for (int i = 0; i < 8; ++i) d = mix.step(1, 2, 1, sp160, 0, f120);
    check("window across source change sets", d.set == 1 && d.target10 == 1600);

    // A negative ratio word uses its magnitude while stopped.
    TempoFollow neg;
    for (int i = 0; i < 16; ++i) d = neg.step(0, 2, 1, 0, -sp160, f120);
    check("negative ratio uses magnitude", d.set == 1 && d.target10 == 1600 && d.sample == r160);
}

void testTempoStabilityAndReset() {
    const uint32_t f120 = tempo_tenths_to_bits(1200);
    const uint32_t r1600 = ratioQ27(1200, 1600);
    const uint32_t r1550 = ratioQ27(1200, 1550);
    TempoFollow tf;
    TempoDecision d = {0, 0, 0, 0, 0, 0};
    for (int i = 0; i < 8; ++i) d = tf.step(0, 2, 1, 0, r1600, f120);
    check("first window not yet locked", d.set == 0 && d.target10 == 0);
    for (int i = 0; i < 8; ++i) d = tf.step(0, 2, 1, 0, r1550, f120);
    check("changed tenth restarts stability", d.set == 0 && d.target10 == 0);
    for (int i = 0; i < 8; ++i) d = tf.step(0, 2, 1, 0, r1600, f120);
    check("changed back needs two windows", d.set == 0 && d.target10 == 0);
    for (int i = 0; i < 8; ++i) d = tf.step(0, 2, 1, 0, r1600, f120);
    check("two equal windows set", d.set == 1 && d.target10 == 1600);
    // A set clears the stability state: the next window alone does not set again.
    for (int i = 0; i < 8; ++i) d = tf.step(0, 2, 1, 0, r1600, f120);
    check("set clears stability", d.set == 0 && d.target10 == 0);

    // Sync mode, external-clock flag and winding clear the state.
    for (int c = 0; c < 3; ++c) {
        TempoFollow rx;
        for (int i = 0; i < 8; ++i) d = rx.step(0, 2, 1, 0, r1600, f120);
        if (c == 0) d = rx.step(0, 0, 1, 0, r1600, f120);
        else if (c == 1) d = rx.step(0, 2, 0, 0, r1600, f120);
        else d = rx.step(3, 2, 1, 0, r1600, f120);
        check("inactive source none", d.source == kTempoSourceNone);
        for (int i = 0; i < 8; ++i) d = rx.step(0, 2, 1, 0, r1600, f120);
        check("reset needs two new windows", d.set == 0 && d.target10 == 0);
        int after = 0;
        for (int i = 0; i < 8; ++i) {
            d = rx.step(0, 2, 1, 0, r1600, f120);
            after += d.set;
        }
        check("reset then two windows set", after == 1 && d.target10 == 1600);
    }

    // Out-of-range field or target BPM does not set.
    TempoFollow bad;
    const uint32_t f30 = 0x41f00000u;   // 30.0 BPM float
    for (int i = 0; i < 16; ++i) d = bad.step(0, 2, 1, 0, 0x08000000u, f30);
    check("field BPM under 40 ignored", d.set == 0 && d.target10 == 0);
    TempoFollow hi;
    const uint32_t f220 = tempo_tenths_to_bits(2200);
    const uint32_t r242 = ratioQ27(2200, 2420);
    for (int i = 0; i < 16; ++i) d = hi.step(0, 2, 1, 0, r242, f220);
    check("target BPM over 220 ignored", d.set == 0 && d.target10 == 0);
    TempoFollow lo;
    const uint32_t f40 = tempo_tenths_to_bits(400);
    const uint32_t r36 = ratioQ27(400, 360);
    for (int i = 0; i < 16; ++i) d = lo.step(0, 2, 1, 0, r36, f40);
    check("target BPM under 40 ignored", d.set == 0 && d.target10 == 0);
    TempoFollow edge;
    for (int i = 0; i < 16; ++i) d = edge.step(0, 2, 1, 0, 0x08000000u, f220);
    check("220.0 BPM locks without change", d.set == 0 && d.target10 == 2200 && d.field10 == 2200);
}

void testBpm() {
    Bridge b;
    check("bpm unknown at start", b.bpmX100() == 0);
    b.midiClock();  // first clock sets the beat origin at time 0
    // 120 BPM: 44100 * 60 / (120 * 24) = 918.75 frames per clock.
    // Use quarter-frames: clock k threshold = k * 3675 / 4 frames, k = 1..24.
    unsigned next = 1;
    unsigned blocks = 0;
    while (next <= 24 && blocks < 1000) {
        b.block(nullptr, nullptr);
        ++blocks;
        uint64_t now = static_cast<uint64_t>(blocks) * kFrames;
        while (next <= 24 && now * 4 >= static_cast<uint64_t>(next) * 3675) {
            b.midiClock();
            ++next;
        }
    }
    check("24 clock intervals seen", next == 25);
    uint32_t bpm = b.bpmX100();
    check("120 BPM within block resolution", bpm >= 11900 && bpm <= 12100);
    std::printf("  bpmX100 at 120 BPM = %u\n", bpm);
}

}  // namespace

int main() {
    testRouter();
    testRouterStereoMix();
    testDecoder();
    testRing();
    testServo();
    testTransport();
    testBridgeModesAndFlags();
    testBridgeContent();
    testTempoConversions();
    testTempoStoppedSettle();
    testTempoMoving();
    testTempoSourceChoice();
    testTempoStaleRatio();
    testTempoTransitions();
    testTempoStabilityAndReset();
    testBpm();
    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("all bridge tests passed\n");
    return 0;
}
