#include "bridge.hpp"

namespace bridge {

static unsigned popcount(uint32_t v) {
    unsigned n = 0;
    while (v) { v &= v - 1; ++n; }
    return n;
}

// ---------------------------------------------------------------- Ring

void Ring::clear() {
    read_ = 0;
    count_ = 0;
    flags_ = 0;
    dropped_ = 0;
}

unsigned Ring::push(const int32_t* interleaved, unsigned frames) {
    if (!interleaved) return 0;
    unsigned stored = 0;
    while (frames > 0) {
        if (count_ == kRingFrames) {
            raise(kFlagOverrun);
            skip(kFrames);
            dropped_ += kFrames;
        }
        unsigned room = kRingFrames - count_;
        unsigned n = frames < room ? frames : room;
        unsigned wr = (read_ + count_) % kRingFrames;
        unsigned first = kRingFrames - wr;
        if (first > n) first = n;
        for (unsigned i = 0; i < first; ++i) {
            const int32_t* src = interleaved + (stored + i) * kChannels;
            for (unsigned ch = 0; ch < kChannels; ++ch)
                data_[ch][wr + i] = src[ch];
        }
        for (unsigned i = 0; i < n - first; ++i) {
            const int32_t* src = interleaved + (stored + first + i) * kChannels;
            for (unsigned ch = 0; ch < kChannels; ++ch)
                data_[ch][i] = src[ch];
        }
        count_ += n;
        stored += n;
        frames -= n;
    }
    return stored;
}

unsigned Ring::pop(int32_t* const out[kChannels], unsigned frames) {
    if (!out) return 0;
    unsigned n = frames < count_ ? frames : count_;
    unsigned first = kRingFrames - read_;
    if (first > n) first = n;
    for (unsigned ch = 0; ch < kChannels; ++ch) {
        if (!out[ch]) continue;
        for (unsigned i = 0; i < first; ++i)
            out[ch][i] = data_[ch][read_ + i];
        for (unsigned i = 0; i < n - first; ++i)
            out[ch][first + i] = data_[ch][i];
    }
    read_ = (read_ + n) % kRingFrames;
    count_ -= n;
    return n;
}

void Ring::skip(unsigned frames) {
    unsigned n = frames < count_ ? frames : count_;
    read_ = (read_ + n) % kRingFrames;
    count_ -= n;
}

uint32_t Ring::takeFlags() {
    uint32_t f = flags_;
    flags_ = 0;
    return f;
}

// ---------------------------------------------------------------- Servo

Servo::Action Servo::plan(unsigned fill) const {
    if (fill > target() + kServoBand) return kDropOldest;
    if (fill < target() - kServoBand) return kDuplicateLast;
    return kNormal;
}

// One linearly interpolated sample between frames a and b, frac in 0..63 (1/64 frame units). The high 16 bits are
// interpolated and the low 16 bits come from a (error under the 16-bit floor, as block_sample in the base).
static inline int32_t interp64(int32_t a, int32_t b, unsigned frac) {
    int32_t ah = a >> 16;
    int32_t d = (b >> 16) - ah;
    int32_t h = ah + ((d * static_cast<int32_t>(frac)) >> 6);
    return static_cast<int32_t>((static_cast<uint32_t>(h) << 16) | (static_cast<uint32_t>(a) & 0xffffu));
}

ServoResult Servo::readBlock(Ring& ring, int32_t* const out[kChannels]) {
    ServoResult result = {false, false, false};
    unsigned avail = ring.fill();
    if (avail < kFrames) {
        unsigned got = ring.pop(out, avail);
        for (unsigned ch = 0; ch < kChannels; ++ch) {
            if (!out[ch]) continue;
            for (unsigned i = got; i < kFrames; ++i) out[ch][i] = 0;
        }
        result.underrun = true;
        return result;
    }
    Action action = plan(avail);
    if (action == kDropOldest) {
        // Resample 65 frames to 64: output i is input position i * 65 / 64. Consume 65 frames. The grid step is
        // continuous across the block seams, so the one-frame slip is a smooth 1/64 pitch shift for one block.
        for (unsigned ch = 0; ch < kChannels; ++ch) {
            int32_t* dst = out[ch];
            if (!dst) continue;
            for (unsigned i = 0; i < kFrames; ++i) {
                unsigned pos = i * (kFrames + 1u);
                unsigned idx = pos >> 6;
                unsigned frac = pos & 63u;
                dst[i] = interp64(ring.at(ch, idx), ring.at(ch, idx + 1u), frac);
            }
        }
        ring.skip(kFrames + 1u);
        ++dropped_;
        result.dropped = true;
    } else if (action == kDuplicateLast) {
        // Resample 63 fresh frames to 64: output i is input position i * 63 / 64. Consume 63 frames; the next
        // frame stays in the ring for the following block. Same smooth slip as the drop path.
        for (unsigned ch = 0; ch < kChannels; ++ch) {
            int32_t* dst = out[ch];
            if (!dst) continue;
            for (unsigned i = 0; i < kFrames; ++i) {
                unsigned pos = i * (kFrames - 1u);
                unsigned idx = pos >> 6;
                unsigned frac = pos & 63u;
                dst[i] = interp64(ring.at(ch, idx), ring.at(ch, idx + 1u), frac);
            }
        }
        ring.skip(kFrames - 1u);
        ++duplicated_;
        result.duplicated = true;
    } else {
        ring.pop(out, kFrames);
    }
    return result;
}

// ---------------------------------------------------------------- Packet decoder

void PacketDecoder::reset() {
    bits_ = 0;
    channels_ = 0;
    rate_ = 0;
    started_ = 0;
    subframe_ = 0;
    phase_ = 0;
    for (unsigned c = 0; c < kChannels; ++c) prev_[c] = 0;
}

bool PacketDecoder::setFormat(unsigned bits, unsigned channels, unsigned rate) {
    if (bits != 16 && bits != 24 && bits != 32) return false;
    if (channels < 1 || channels > 32) return false;
    if (rate != 44100 && rate != 48000) return false;
    if (bits != bits_ || channels != channels_ || rate != rate_) {
        bits_ = bits;
        channels_ = channels;
        rate_ = rate;
        started_ = 0;
        subframe_ = 0;
        phase_ = 0;
        for (unsigned c = 0; c < kChannels; ++c) prev_[c] = 0;
    }
    return true;
}

// 16-bit: 2 bytes; 32-bit: 4 bytes. 24-bit samples use either packed 3-byte subframes or, per USB Audio 2.0 PCM, a
// left-justified sample in a 4-byte subframe (the 32-bit little-endian word is already Q1.31). The packet byte count
// tells the two apart: test both strides for 1 to 64 frames and pick the frame count closest to one millisecond at
// the stream rate (44 at 44.1 kHz, 48 at 48 kHz). No division.
static inline uint32_t decode_sample(const uint8_t* s, unsigned bits, unsigned bps) {
    if (bits == 16) {
        uint32_t v = (uint32_t)s[0] | ((uint32_t)s[1] << 8);
        return (uint32_t)(int32_t)(int16_t)v << 16;
    }
    if (bits == 24 && bps == 3) {
        uint32_t v = (uint32_t)s[0] | ((uint32_t)s[1] << 8) | ((uint32_t)s[2] << 16);
        return v << 8;
    }
    return (uint32_t)s[0] | ((uint32_t)s[1] << 8) | ((uint32_t)s[2] << 16) | ((uint32_t)s[3] << 24);
}

static inline unsigned detect_subframe_24(unsigned bytes, unsigned channels, unsigned rate, unsigned* confident) {
    unsigned expected = rate == 48000u ? 48u : 44u;
    unsigned best = 0u;
    unsigned best_dist = 0xffffffffu;
    unsigned has3 = 0u, has4 = 0u;
    for (unsigned f = 1u; f <= kDecodeMaxFrames; ++f) {
        if (bytes == f * channels * 3u) {
            has3 = 1u;
            unsigned dist = f > expected ? f - expected : expected - f;
            if (dist < best_dist) { best = 3u; best_dist = dist; }
        }
        if (bytes == f * channels * 4u) {
            has4 = 1u;
            unsigned dist = f > expected ? f - expected : expected - f;
            if (dist < best_dist) { best = 4u; best_dist = dist; }
        }
    }
    *confident = (best != 0u && (has3 == 0u || has4 == 0u || best_dist <= 4u)) ? 1u : 0u;
    return best;
}

unsigned PacketDecoder::decode(const void* buffer, unsigned bytes, int32_t* out,
                               unsigned max_frames, unsigned* ok) {
    if (ok) *ok = 0;
    if (!buffer || !out || max_frames == 0) return 0;
    if (bits_ != 16 && bits_ != 24 && bits_ != 32) return 0;
    if (channels_ < 1 || channels_ > 32) return 0;
    if (rate_ != 44100 && rate_ != 48000) return 0;
    const uint8_t* p = static_cast<const uint8_t*>(buffer);
    unsigned bps = bits_ >> 3;
    if (bits_ == 24) {
        if (subframe_ == 0u) {
            unsigned confident = 0u;
            unsigned sf = detect_subframe_24(bytes, channels_, rate_, &confident);
            if (sf == 0u) {
                bps = 3u;                            // no complete candidate: keep the old short-packet behavior
            } else if (confident == 0u) {
                if (ok) *ok = 1;                     // tiny packet fits both strides: wait for a full 1 ms packet
                return 0;
            } else {
                subframe_ = sf;
                bps = sf;
            }
        } else {
            bps = subframe_;
        }
    }
    unsigned stride = bps * channels_;
    if (stride == 0) return 0;
    unsigned remaining = bytes;
    unsigned frames = 0;
    if (rate_ == 44100) {
        while (remaining >= stride && frames < max_frames) {
            int32_t* o = out + frames * kChannels;
            for (unsigned c = 0; c < kChannels; ++c)
                o[c] = c < channels_ ? (int32_t)decode_sample(p + c * bps, bits_, bps) : 0;
            p += stride;
            remaining -= stride;
            ++frames;
        }
    } else {
        // 48 kHz: linear interpolation to 44.1 kHz; one output step is 48000/44100
        // input frames (Q16). Short packets keep the phase across calls.
        while (remaining >= stride) {
            uint32_t cur[kChannels];
            for (unsigned c = 0; c < kChannels; ++c)
                cur[c] = c < channels_ ? decode_sample(p + c * bps, bits_, bps) : 0;
            if (!started_) {
                for (unsigned c = 0; c < kChannels; ++c) prev_[c] = cur[c];
                started_ = 1;
                phase_ = 0;
            } else {
                while (phase_ < 65536u && frames < max_frames) {
                    int32_t* o = out + frames * kChannels;
                    uint32_t t = phase_ >> 8;              // 8-bit fraction is enough
                    for (unsigned c = 0; c < kChannels; ++c) {
                        int32_t s0 = (int32_t)prev_[c] >> 16;
                        int32_t d = ((int32_t)cur[c] >> 16) - s0;
                        int32_t v16 = s0 + ((d * (int32_t)t) >> 8);
                        o[c] = (int32_t)(((uint32_t)v16 << 16) | (prev_[c] & 0xffffu));
                    }
                    ++frames;
                    phase_ += kDecodeIncrement48;
                }
                phase_ -= 65536u;
                for (unsigned c = 0; c < kChannels; ++c) prev_[c] = cur[c];
            }
            p += stride;
            remaining -= stride;
        }
    }
    if (ok) *ok = 1;
    return frames;
}

// ---------------------------------------------------------------- Router

void Router::reset() {
    for (unsigned t = 0; t < kTracks; ++t) {
        modes_[t] = kOff;
        channels_[t] = static_cast<uint8_t>(t);
        rights_[t] = static_cast<uint8_t>(t);
    }
}

bool Router::setMode(unsigned track, Mode mode) {
    if (track >= kTracks) return false;
    if (mode != kOff && mode != kAudio && mode != kMidi && mode != kAudioStereo) return false;
    modes_[track] = mode;
    if (mode == kAudioStereo) rights_[track] = channels_[track];
    return true;
}

bool Router::setChannel(unsigned track, unsigned channel) {
    if (track >= kTracks || channel >= kChannels) return false;
    channels_[track] = static_cast<uint8_t>(channel);
    if (modes_[track] != kAudioStereo) rights_[track] = static_cast<uint8_t>(channel);
    return true;
}

bool Router::setStereo(unsigned track, unsigned left, unsigned right) {
    if (track >= kTracks || left >= kChannels || right >= kChannels) return false;
    modes_[track] = kAudioStereo;
    channels_[track] = static_cast<uint8_t>(left);
    rights_[track] = static_cast<uint8_t>(right);
    return true;
}

uint32_t Router::audioMask() const {
    uint32_t mask = 0;
    for (unsigned t = 0; t < kTracks; ++t)
        if (modes_[t] == kAudio || modes_[t] == kAudioStereo) mask |= 1u << t;
    return mask;
}

uint32_t Router::fill(uint32_t active, const int32_t* const in[kChannels],
                      int32_t* const left[kTracks],
                      int32_t* const right[kTracks]) const {
    uint32_t filled = 0;
    if (!in || !left || !right) return 0;
    for (unsigned t = 0; t < kTracks; ++t) {
        uint32_t bit = 1u << t;
        if (!(active & bit)) continue;
        Mode m = modes_[t];
        if (m != kAudio && m != kAudioStereo) continue;
        if (!left[t] || !right[t]) continue;
        const int32_t* src_l = in[channels_[t]];
        const int32_t* src_r = (m == kAudioStereo) ? in[rights_[t]] : src_l;
        if (!src_l || !src_r) continue;
        int32_t* l = left[t];
        int32_t* r = right[t];
        for (unsigned i = 0; i < kFrames; ++i) {
            l[i] = src_l[i];
            r[i] = src_r[i];
        }
        filled |= bit;
    }
    return filled;
}

// ---------------------------------------------------------------- Tempo follow

uint32_t div10(uint32_t x, uint32_t* rem) {
    uint32_t q = 0u, r = 0u;
    for (int i = 31; i >= 0; --i) {
        r = (r << 1) | ((x >> i) & 1u);
        if (r >= 10u) { r -= 10u; q |= 1u << i; }
    }
    *rem = r;
    return q;
}

// BPM from a positive float (bits), rounded to tenths; 0 when the exponent is
// outside about 32 to 512 BPM.
uint32_t tempo_bits_to_tenths(uint32_t bits) {
    uint32_t exp = (bits >> 23) & 0xffu;
    if (exp < 132u || exp > 135u) return 0u;
    uint32_t mant = (bits & 0x7fffffu) | 0x800000u;      // value = mant * 2^(exp - 150)
    uint32_t shift = 150u - exp;                         // 15 to 18
    return (mant * 10u + (1u << (shift - 1u))) >> shift;
}

// Positive float (bits) from BPM in tenths, 40.0 to 220.0, rounded to nearest.
uint32_t tempo_tenths_to_bits(uint32_t t10) {
    uint32_t e = 5u;                                     // BPM = mant * 2^(e - 23)
    if (t10 >= 640u) e = 6u;                             // 64 BPM on
    if (t10 >= 1280u) e = 7u;                            // 128 BPM on
    uint32_t rem;
    uint32_t mant = div10((t10 << (23u - e)) + 5u, &rem);
    if (mant >= 0x1000000u) { mant >>= 1; ++e; }          // rounding carried the leading bit
    return ((e + 127u) << 23) | (mant & 0x7fffffu);
}

void TempoFollow::reset() {
    sum_ = 0u;
    count_ = 0u;
    candidate_ = 0u;
    have_ = 0u;
    stable_ = 0u;
}

TempoDecision TempoFollow::step(int32_t transport, int32_t sync, uint32_t extSpeed,
                                int32_t speed, int32_t ratio, uint32_t tempoBits,
                                uint32_t ratioFresh) {
    TempoDecision d = {0u, static_cast<uint8_t>(kTempoSourceNone), 0u, 0u, 0u, 0u};
    if ((sync != 2 && sync != 4) || extSpeed == 0u || transport == 3) {
        reset();
        return d;
    }
    // While stopped, the stock clock ratio word is the sample when it is fresh
    // and in range; otherwise (and while the tape moves) use the tape speed word.
    uint32_t sample = 0u;
    uint8_t source = static_cast<uint8_t>(kTempoSourceNone);
    if (transport == 0 && ratioFresh != 0u) {
        uint32_t r = ratio < 0 ? 0u - static_cast<uint32_t>(ratio) : static_cast<uint32_t>(ratio);
        if (r >= kTempoSpeedMin && r <= kTempoSpeedMax) {
            sample = r;
            source = static_cast<uint8_t>(kTempoSourceRatio);
        }
    }
    if (source == kTempoSourceNone) {
        uint32_t s = speed < 0 ? 0u - static_cast<uint32_t>(speed) : static_cast<uint32_t>(speed);
        if (s >= kTempoSpeedMin && s <= kTempoSpeedMax) {
            sample = s;
            source = static_cast<uint8_t>(kTempoSourceSpeed);
        }
    }
    if (source == kTempoSourceNone) {
        reset();
        return d;
    }
    d.source = source;
    d.sample = sample;
    sum_ += sample >> 3;                                 // Q24 per sample: the 8-sample sum stays in 32 bits
    ++count_;
    if (count_ < kTempoWindow) return d;
    uint32_t avg = sum_ >> 3;                            // Q24 mean of the window
    sum_ = 0u;
    count_ = 0u;
    uint32_t field10 = tempo_bits_to_tenths(tempoBits);
    if (field10 < kTempoMin10 || field10 > kTempoMax10) {
        have_ = 0u;
        stable_ = 0u;
        return d;
    }
    uint32_t ext10 = (field10 * (avg >> 8) + 0x8000u) >> 16;   // round(Field BPM x ratio), nearest tenth
    if (ext10 < kTempoMin10 || ext10 > kTempoMax10) {
        have_ = 0u;
        stable_ = 0u;
        return d;
    }
    if (have_ != 0u && candidate_ == ext10) {
        if (stable_ < 0xffu) ++stable_;
    } else {
        candidate_ = ext10;
        have_ = 1u;
        stable_ = 1u;
    }
    if (stable_ < kTempoStable) return d;
    d.target10 = ext10;
    d.field10 = field10;
    if (ext10 == field10) return d;
    d.set = 1u;
    d.tempoBits = tempo_tenths_to_bits(ext10);
    have_ = 0u;
    stable_ = 0u;
    return d;
}

// ---------------------------------------------------------------- Transport

void Transport::reset() {
    state_ = kStopped;
    running_ = false;
    recordArm_ = false;
    pendingRun_ = -1;
    pendingRestart_ = false;
    armed_ = 0;
    frame_ = 0;
    time_ = 0;
    blocks_ = 0;
    beatStart_ = 0;
    clockIntervals_ = 0;
    haveBeat_ = false;
    bpmX100_ = 0;
}

void Transport::midiStart() {
    pendingRun_ = 1;
    pendingRestart_ = true;
}

void Transport::midiContinue() {
    pendingRun_ = 1;
}

void Transport::midiStop() {
    pendingRun_ = 0;
}

void Transport::midiClock() {
    if (!haveBeat_) {
        beatStart_ = time_;
        haveBeat_ = true;
        clockIntervals_ = 0;
        return;
    }
    ++clockIntervals_;
    if (clockIntervals_ == 24) {
        uint64_t d = time_ - beatStart_;
        // BPM x 100 = 60 * 44100 * 100 / framesPerBeat.
        if (d > 0) bpmX100_ = static_cast<uint32_t>((264600000ULL + d / 2) / d);
        beatStart_ = time_;
        clockIntervals_ = 0;
    }
}

void Transport::advance() {
    if (pendingRun_ >= 0) {
        running_ = pendingRun_ == 1;
        pendingRun_ = -1;
    }
    if (pendingRestart_) {
        frame_ = 0;
        pendingRestart_ = false;
    }
    bool recording = running_ && recordArm_ && armed_ != 0;
    state_ = !running_ ? kStopped : (recording ? kRecording : kPlaying);
    if (running_) frame_ += kFrames;
    time_ += kFrames;
    ++blocks_;
}

// ---------------------------------------------------------------- Bridge

void Bridge::reset() {
    ring_.clear();
    servo_ = Servo();
    router_.reset();
    transport_.reset();
    takeMask_ = 0;
    flags_ = 0;
    stats_ = Stats();
    for (unsigned ch = 0; ch < kChannels; ++ch)
        for (unsigned i = 0; i < kFrames; ++i) block_[ch][i] = 0;
}

unsigned Bridge::receive(const int32_t* interleaved, unsigned frames) {
    unsigned stored = ring_.push(interleaved, frames);
    stats_.framesReceived += stored;
    stats_.framesDropped = ring_.droppedFrames();
    flags_ |= ring_.takeFlags();
    return stored;
}

void Bridge::restart() {
    ring_.clear();
    flags_ |= kFlagRestart;
}

bool Bridge::setMode(unsigned track, Mode mode) {
    return router_.setMode(track, mode);
}

bool Bridge::setChannel(unsigned track, unsigned channel) {
    return router_.setChannel(track, channel);
}

bool Bridge::setStereo(unsigned track, unsigned left, unsigned right) {
    return router_.setStereo(track, left, right);
}

uint32_t Bridge::takeFlags() {
    uint32_t f = flags_;
    flags_ = 0;
    return f;
}

uint32_t Bridge::block(int32_t* const left[kTracks],
                       int32_t* const right[kTracks]) {
    bool wasRecording = transport_.state() == Transport::kRecording;
    transport_.advance();
    bool nowRecording = transport_.state() == Transport::kRecording;
    if (nowRecording && !wasRecording)
        takeMask_ = transport_.armed() & router_.audioMask();
    if (!nowRecording) takeMask_ = 0;

    int32_t* channels[kChannels];
    for (unsigned ch = 0; ch < kChannels; ++ch) channels[ch] = block_[ch];
    ServoResult r = servo_.readBlock(ring_, channels);
    if (r.underrun) ++stats_.underruns;
    if (r.dropped) {
        ++stats_.servoDropped;
        flags_ |= kFlagServoDrop;
    }
    if (r.duplicated) {
        ++stats_.servoDuplicated;
        flags_ |= kFlagServoDup;
    }
    ++stats_.blocks;

    uint32_t filled = 0;
    if (nowRecording && takeMask_ != 0) {
        // Mode changes during a take take effect at once: Router::fill checks
        // the current mode. On underrun the scratch block is zero, so active
        // tracks receive silence instead of stale data.
        uint32_t active = takeMask_ & router_.audioMask();
        filled = router_.fill(active, channels, left, right);
        stats_.tracksWritten += popcount(filled);
        if (r.underrun) flags_ |= kFlagUnderrun;
    }
    return filled;
}

}  // namespace bridge
