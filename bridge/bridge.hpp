// Host-tested core of the OP-XY -> OP-1 field bridge (BRIDGE.md section 3).
// Plain C++11, no allocation, no locks, no firmware addresses, no SDK calls.
//
// The core covers the parts that do not depend on unverified firmware hooks:
//   Ring      - 8-channel frame ring between USB host receive and the audio block.
//   Servo     - ring-fill drift servo (one-frame slip spread smoothly over a block).
//   Router    - AUDIO / MIDI / OFF mode map and per-track channel map.
//   Transport - tape transport state, MIDI Start/Continue/Stop/Clock, BPM.
//   Bridge    - ties the four together for one 64-frame tape block.
//
// Recording: each Field tape track receives ONE mono channel (copied to both
// sides of the stereo frame) or ONE stereo pair from any class-compliant USB
// audio device up to 8 channels. PacketDecoder turns raw host packets of 1 to
// 32 channels, 16/24/32-bit samples, 44.1 kHz or 48 kHz into 8 interleaved
// Q1.31 channels (48 kHz linear resampled; extra channels skipped, missing ones
// zero). The router never mixes two channels into one mono track.
//
// Audio-thread rule: receive(), block() and the transport calls do no I/O,
// allocation or logging. All storage is fixed-size member data.
#ifndef BRIDGE_HPP
#define BRIDGE_HPP

#include <stdint.h>

namespace bridge {

enum : unsigned {
    kFrames = 64,                      // frames per tape block
    kTracks = 8,                       // tape tracks 1..8 (index 0..7)
    kChannels = 8,                     // OP-XY USB audio channels 1..8
    kRingBlocks = 16,                  // ring capacity in 64-frame blocks
    kRingFrames = kRingBlocks * kFrames,
    kServoBand = kFrames,              // +/- one block around the servo target
    kDecodeMaxFrames = 64,             // most frames one packet decode holds
    kDecodeIncrement48 = 71332u        // 48000 / 44100 in Q16 for the 48 kHz resampler
};

enum Mode : uint8_t {
    kOff = 0,                          // leave the track alone
    kAudio = 1,                        // record the mapped mono channel into the track
    kMidi = 2,                         // ignore the channel; miditracks uses the track
    kAudioStereo = 3                   // record the mapped stereo pair into the track
};

enum Flag : uint32_t {
    kFlagOverrun = 1u << 0,            // receive side dropped the oldest block
    kFlagRestart = 1u << 1,            // USB stream restarted, ring cleared
    kFlagUnderrun = 1u << 2,           // take got fewer than 64 frames, zero fill
    kFlagServoDrop = 1u << 3,          // one frame of slip removed, spread across the block
    kFlagServoDup = 1u << 4            // one frame of slip added, spread across the block
};

// 8-channel frame ring. Storage is channel-major so the router can read one
// channel as 64 mono Q1.31 words. receive() enters interleaved: f0c0..f0c7.
class Ring {
public:
    Ring() { clear(); }
    void clear();
    unsigned fill() const { return count_; }
    // Push `frames` interleaved frames. On a full ring the oldest block is
    // dropped (64 frames) and kFlagOverrun is set. Returns frames stored.
    unsigned push(const int32_t* interleaved, unsigned frames);
    // Pop up to `frames` frames into channel-major out[ch][0..n-1]. Null
    // channel pointers are skipped. Returns frames popped.
    unsigned pop(int32_t* const out[kChannels], unsigned frames);
    void skip(unsigned frames);
    uint32_t takeFlags();
    uint64_t droppedFrames() const { return dropped_; }
private:
    void raise(uint32_t flags) { flags_ |= flags; }
    friend class Servo;
    // Frame `offset` after the read position, 0 to kFrames. kRingFrames is a power of two.
    int32_t at(unsigned ch, unsigned offset) const {
        return data_[ch][(read_ + offset) & (kRingFrames - 1u)];
    }
    int32_t data_[kChannels][kRingFrames];
    unsigned read_;
    unsigned count_;
    uint32_t flags_;
    uint64_t dropped_;
};

struct ServoResult {
    bool underrun;
    bool dropped;
    bool duplicated;
};

// Keeps the ring near its target fill. If fill is above the target band, the
// block is read from 65 frames resampled to 64 (one frame removed as a smooth
// slip of 1/64 across the block). If fill is below the target band, the block
// is read from 63 fresh frames resampled to 64 (one frame added as a smooth
// slip of 1/64; the next frame stays in the ring). The slip is linear
// interpolation, so there is no one-sample step (click) at the correction. At
// most one frame is corrected per 64-frame block. The target starts at 512
// frames (8 blocks, about 12 ms) and may be lowered to 128 frames (2 blocks,
// about 2.9 ms; 192 frames is 4.4 ms and rides over a 2 ms packet delay). In
// steady state fill stays within one block of the target. After an overrun
// fills the ring to 1024, fill drains back one frame per block.
class Servo {
public:
    Servo() : dropped_(0), duplicated_(0), target_(kRingFrames / 2) {}
    enum Action { kNormal = 0, kDropOldest = 1, kDuplicateLast = 2 };
    unsigned target() const { return target_; }
    void setTarget(unsigned frames) {
        if (frames >= kFrames * 2 && frames <= kRingFrames / 2) target_ = frames;
    }
    Action plan(unsigned fill) const;
    // Read one 64-frame block. On underrun, the missing frames are zero.
    ServoResult readBlock(Ring& ring, int32_t* const out[kChannels]);
    uint64_t dropped() const { return dropped_; }
    uint64_t duplicated() const { return duplicated_; }
private:
    uint64_t dropped_;
    uint64_t duplicated_;
    unsigned target_;
};

static_assert((kRingFrames & (kRingFrames - 1u)) == 0u, "kRingFrames must be a power of two");

// Decodes raw USB host audio packets of any format the Field host driver opens
// with 1 to 32 channels (channels 1..8 used, the rest skipped), 16, 24 or
// 32-bit samples, 44.1 kHz direct or 48 kHz linear resampled. 24-bit samples
// are packed in 3-byte subframes or left-justified in 4-byte subframes (UAC2
// PCM), chosen from the packet length. Output is 8 interleaved Q1.31 channels
// per frame; missing channels are zero. No division.
class PacketDecoder {
public:
    PacketDecoder() { reset(); }
    void reset();
    // False for an unsupported format (bits not 16/24/32, channels 0 or over 32,
    // rate not 44100/48000); the current format stays. A change of format
    // resets the resampler state.
    bool setFormat(unsigned bits, unsigned channels, unsigned rate);
    unsigned bits() const { return bits_; }
    unsigned channels() const { return channels_; }
    unsigned rate() const { return rate_; }
    // Decode one packet into out (max_frames * kChannels words). Sets *ok to 1
    // when the format is supported and the packet was decoded (0 frames is a
    // short packet), 0 for an unsupported format or null buffer. Returns the
    // output frames written.
    unsigned decode(const void* buffer, unsigned bytes, int32_t* out,
                    unsigned max_frames, unsigned* ok);
private:
    uint32_t prev_[kChannels];
    uint32_t phase_;                  // Q16 position of the next output after prev_
    unsigned bits_, channels_, rate_;
    unsigned started_;
    unsigned subframe_;               // 24-bit bytes per sample: 0 unknown, 3 packed, 4 in a 4-byte slot
};

// Track mode map and channel map. Mode defaults to OFF; channel defaults to
// track index. fill() writes only tracks in `active` whose mode is AUDIO
// (mono, one channel to both sides) or AUDIO_STEREO (left and right channels).
// A track left with its bit unset is not touched by the caller (during a bridge
// take the stock single-track record is bypassed, so it gets no write).
class Router {
public:
    Router() { reset(); }
    void reset();
    bool setMode(unsigned track, Mode mode);
    Mode mode(unsigned track) const {
        return track < kTracks ? modes_[track] : kOff;
    }
    // Mono channel map (left and right both use this channel unless the track
    // is in AUDIO_STEREO mode).
    bool setChannel(unsigned track, unsigned channel);
    // Stereo pair map: sets AUDIO_STEREO mode and left/right channels.
    bool setStereo(unsigned track, unsigned left, unsigned right);
    unsigned channel(unsigned track) const {
        return track < kTracks ? channels_[track] : 0;
    }
    unsigned rightChannel(unsigned track) const {
        return track < kTracks ? rights_[track] : 0;
    }
    uint32_t audioMask() const;
    // Copy each active AUDIO track's mono channel into both sides, or each
    // AUDIO_STEREO track's left/right pair, into its record buffer (64 words
    // each). Returns the tracks written. Buffers of other tracks and all words
    // past 64 stay unchanged.
    uint32_t fill(uint32_t active, const int32_t* const in[kChannels],
                  int32_t* const left[kTracks],
                  int32_t* const right[kTracks]) const;
private:
    Mode modes_[kTracks];
    uint8_t channels_[kTracks];
    uint8_t rights_[kTracks];
};

// Tempo follow: decides when the Field tape tempo must change to the OP-XY
// clock tempo. The caller reads the stock words and applies the decision;
// this class holds the window averaging and stability rules. A speed or ratio
// word is Q27 (0x08000000 = 1:1); tempoBits is the Field tape tempo as an
// IEEE-754 float.
enum : uint32_t {
    kTempoMin10 = 400,               // 40.0 BPM
    kTempoMax10 = 2200,              // 220.0 BPM
    kTempoWindow = 8,                // display frames per ratio window
    kTempoStable = 2,                // same tenth in this many windows in a row
    kTempoSpeedMin = 0x00800000u,    // 0.0625x
    kTempoSpeedMax = 0x30000000u     // 6x
};

enum : uint8_t {
    kTempoSourceNone = 0,
    kTempoSourceSpeed = 1,           // tape speed word while moving
    kTempoSourceRatio = 2            // stock clock ratio word while stopped
};

struct TempoDecision {
    uint8_t set;          // 1: set the Field tempo to tempoBits
    uint8_t source;       // 0 none, kTempoSourceSpeed or kTempoSourceRatio
    uint32_t sample;      // valid sample used this frame (Q27), 0 when none
    uint32_t target10;    // stable OP-XY BPM matched, tenths (0 when none)
    uint32_t field10;     // Field BPM tenths of the decision
    uint32_t tempoBits;   // Field tempo float bits to set (valid when set)
};

uint32_t div10(uint32_t x, uint32_t* rem);
uint32_t tempo_bits_to_tenths(uint32_t bits);
uint32_t tempo_tenths_to_bits(uint32_t t10);

class TempoFollow {
public:
    TempoFollow() { reset(); }
    void reset();
    // One display frame. transport: 0 stopped, 1 recording, 2 playing,
    // 3 winding. sync: 2 or 4 external MIDI clock. extSpeed: not 0 while the
    // external clock drives the tape. ratio: stock clock ratio word.
    // ratioFresh: 0 when the stock ratio word is stale and must not be used
    // (default 1 for callers that only pass a fresh ratio).
    TempoDecision step(int32_t transport, int32_t sync, uint32_t extSpeed,
                       int32_t speed, int32_t ratio, uint32_t tempoBits,
                       uint32_t ratioFresh = 1u);
private:
    uint32_t sum_;        // sum of sample >> 3 (Q24) in the current window
    uint32_t count_;      // samples in the current window
    uint32_t candidate_;  // last window's OP-XY BPM tenths
    uint32_t have_;       // candidate_ is valid
    uint32_t stable_;     // windows in a row with the same candidate_
};

// Tape transport. MIDI and REC inputs are latched and take effect at the next
// block boundary only. A take records when the tape runs, REC is on and at
// least one track is armed. MIDI clock sets BPM; it does not lock samples.
class Transport {
public:
    enum State : uint8_t { kStopped = 0, kPlaying = 1, kRecording = 2 };
    Transport() { reset(); }
    void reset();
    void setArmed(uint32_t mask) { armed_ = mask & 0xFFu; }
    uint32_t armed() const { return armed_; }
    void midiStart();                  // 0xFA: play from zero
    void midiContinue();               // 0xFB: play from current position
    void midiStop();                   // 0xFC: stop
    void midiClock();                  // 0xF8: 24 clocks per quarter note
    void setTapeRecord(bool on) { recordArm_ = on; }
    // Apply pending inputs at a block boundary and advance one 64-frame block.
    void advance();
    State state() const { return state_; }
    bool recording() const { return state_ == kRecording; }
    uint64_t frame() const { return frame_; }      // tape frames since Start
    uint32_t bpmX100() const { return bpmX100_; }  // 0 until one beat is seen
    uint64_t blockCount() const { return blocks_; }
private:
    State state_;
    bool running_;
    bool recordArm_;
    int8_t pendingRun_;                // -1 none, 0 stop, 1 play
    bool pendingRestart_;
    uint32_t armed_;
    uint64_t frame_;                   // tape position
    uint64_t time_;                    // free-running frame timeline
    uint64_t blocks_;
    uint64_t beatStart_;
    unsigned clockIntervals_;
    bool haveBeat_;
    uint32_t bpmX100_;
};

struct Stats {
    uint64_t framesReceived;
    uint64_t framesDropped;
    uint64_t blocks;
    uint64_t underruns;
    uint64_t servoDropped;
    uint64_t servoDuplicated;
    uint64_t tracksWritten;
};

class Bridge {
public:
    Bridge() { reset(); }
    void reset();
    // --- receive side (USB host audio thread) ---
    unsigned receive(const int32_t* interleaved, unsigned frames);
    void restart();                    // stream restart: clear ring, set RESTART
    // --- setup (frame thread) ---
    bool setMode(unsigned track, Mode mode);
    bool setChannel(unsigned track, unsigned channel);
    bool setStereo(unsigned track, unsigned left, unsigned right);
    void setArmed(uint32_t mask) { transport_.setArmed(mask); }
    // --- transport inputs ---
    void midiStart() { transport_.midiStart(); }
    void midiContinue() { transport_.midiContinue(); }
    void midiStop() { transport_.midiStop(); }
    void midiClock() { transport_.midiClock(); }
    void setTapeRecord(bool on) { transport_.setTapeRecord(on); }
    // --- audio thread, once per 64-frame tape block ---
    // Drains one block from the ring (servo applies always), then writes the
    // active AUDIO tracks into left/right when a take is active. Returns the
    // mask of tracks written. Tracks not in the mask are left unchanged.
    uint32_t block(int32_t* const left[kTracks],
                   int32_t* const right[kTracks]);
    // --- state and status ---
    Transport::State state() const { return transport_.state(); }
    uint32_t takeMask() const { return takeMask_; }
    uint64_t position() const { return transport_.frame(); }
    uint32_t bpmX100() const { return transport_.bpmX100(); }
    uint32_t takeFlags();              // returns and clears sticky flags
    const Stats& stats() const { return stats_; }
private:
    Ring ring_;
    Servo servo_;
    Router router_;
    Transport transport_;
    uint32_t takeMask_;
    uint32_t flags_;
    Stats stats_;
    int32_t block_[kChannels][kFrames];  // 2 KiB scratch for one block
};

}  // namespace bridge

#endif
