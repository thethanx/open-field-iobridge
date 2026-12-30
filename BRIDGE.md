# OP-XY → OP-1 field USB bridge

Research note and build plan. Target firmware: OP-XY OS 1.2.1 (open-xy), OP-1 field OS 1.7.3 or 1.7.3+1 (open-field). Date of this note: 22 December 2026.

> **Warning:** do not update an OP-1 field to stock OS 1.7.6 if you want open-field. OS 1.7.6 installs bootloader 1000.2.5 for good, and a unit that has been on it cannot take open-field. open-field runs only on OS 1.7.3 or 1.7.3+1 with bootloader 1000.1.1 or 1000.2.0, and an official update removes open-field (`repos/open-field/README.md`, `docs/guide.md`).

## Short answer

1. **The two devices already have most of the parts.** OP-XY OS 1.2.0+ sends eight audio channels over USB. OP-1 field can act as a USB audio host and has MIDI clock and transport. The `8 tracks` pack (v26) gives the Field eight tape tracks, and the `miditracks` pack (v58) can make any tape track 1–8 a MIDI track that plays a Field engine.
2. **A real-time bridge cannot be built as two installable extensions today.** The OP-XY extension API has no MIDI output, no tempo or transport action, no USB audio routing, and no isochronous host driver. The OP-1 field pack API has no USB host audio capture, no multi-track recording, and no per-channel access to the USB input. The Field records one selected mono or stereo USB input to one track at a time. The "installed and enabled on both" condition cannot be met either: the Field has no way to see or check an XY extension.
3. **The missing part is firmware-level work in open-field.** It needs a multichannel USB host audio tap and a live eight-track record path. The OP-XY needs no firmware change for the audio path if stock 8-channel routing and stock MIDI are used.
4. **CPU is not the blocker.** The new Field routing logic is about **1–5 % of the 580,498-cycle block (rough estimate)**, and about **4–10 %** including the underlying USB host audio path. The OP-XY's stock 8-channel output cost is not measured and is excluded. The main risks are disk streaming (2.82 MB/s, twice the stock rate) and clock drift between the two devices. None of this is measured on hardware yet.
5. **First hardware check (done 22 December 2026):** the Field (OS 1.7.3+0, as USB host) lists the OP-XY, opens an 8-channel, 32-bit, 44.1 kHz receive stream, and its stock receive call at `0x8d4e4a00` carries the 8 interleaved channels in 44/45-frame packets about 1,000 times a second. See [`bridge/PATCH_MAP.md`](bridge/PATCH_MAP.md) section 3.2.1. The input-page channel list and long-run stability are not checked yet.

## 1. What exists today

| Part | Status | Where |
| --- | --- | --- |
| OP-XY 8-channel USB audio out | Stock, OS 1.2.0+ (15 Oct 2026). Three modes: stereo, custom stereo, 8-channel. 8-channel mode has 4 preset routings and 4 user routings. | TE OP-XY downloads; open-xy targets 1.2.1 |
| OP-XY MIDI track → USB MIDI out | Stock. TE's Field System page describes sequencing OP-1 field synths with an OP-XY MIDI track. | TE |
| OP-XY as USB device to a host | Stock. Probed on OS 1.1.33: UAC1, 2 audio streaming interfaces, MIDI streaming, 32-bit/44.1 kHz. The 1.2.0 8-channel descriptors need a new probe. | `repos/open-xy` docs and web probe |
| OP-1 field as USB audio host | Stock. 1.5.6 added support for USB audio class 2.0 devices and USB input channel selection. 1.6.7 optimised multichannel audio CPU use when acting as USB host. Probed 22 Dec 2026: as host it opens the OP-XY with 8 receive channels, 32 bits, 44.1 kHz. | TE OP-1 field downloads |
| OP-1 field USB input capture | Stock takes one selected mono or stereo USB input at a time. TE support (Jan 2026) said USB input channel selection works only when the Field is host. Users in the same thread report that multichannel receive is not supported (firmware 1.6.5). | OP Forums thread 31310 |
| OP-1 field tape | Stock: 4 stereo tracks, 32-bit, 44.1 kHz, 6 minutes max. Raw storage is 8 bytes per frame per track (16,384-frame, 128 KiB chunks). | `repos/open-field` docs |
| Tracks 5–8 | `8 tracks` pack (v26, LaP0573). Adds recording, storage, undo, mixer and WAV export for tracks 5–8 through its own firmware patches. | `repos/open-field-packs/8 tracks` |
| MIDI tracks | `miditracks` pack (v58, hasis). Any tape track 1–8 can become a MIDI track: notes record against the tape from MIDI in and play to the synth, the drum, MIDI out, both, or PUNCH. Its routing page has CHANNEL, OUTPUT (MIDI, SYNTH, DRUM, BOTH, PUNCH), TO TRACK (off or an audio track) and TRANSPOSE. | `repos/field-packs-releases/packs/miditracks` |
| Transport and BPM sync | Stock MIDI clock and transport between the two devices. Users report it works (OP Forums, 2024–2025), with occasional tempo-sync and hanging-note reports. | OP Forums threads 28257, 28614 |

open-field requires stock OS 1.7.3 or 1.7.3+1 (bootloader 1000.1.1 or 1000.2.0). Never take OS 1.7.6 on a unit you want to keep open-field on: it raises the bootloader to 1000.2.5 permanently, and going back to 1.7.3 does not restore the old bootloader.

### Role check comes first

Each unit has one USB-C port. For the Field to receive the OP-XY's audio, the **Field must be the USB host** and the OP-XY the device.

- 2024–2025 reports: in a direct connection the OP-XY is host. The Field shows up on the OP-XY; the OP-XY does not show up in the Field's device list.
- The Field gained host-side multichannel features in 1.5.6 and 1.6.7, but no report showed the Field hosting an OP-XY before this test.
- **Probe result (22 December 2026, OS 1.7.3+0):** the Field hosts the OP-XY and opens its 8-channel, 32-bit, 44.1 kHz receive stream; the stock call `0x8d4e4a00` carries the 8 interleaved channels ([`bridge/PATCH_MAP.md`](bridge/PATCH_MAP.md) section 3.2.1). The input-page channel list and long-run stability are not checked yet.
- If the Field cannot host the OP-XY, the project stops here. A computer or another USB host is needed in between.

## 2. Why two installable extensions cannot do it now

### OP-XY side (open-xy 1.2.1)

The extension interface ([`docs/extensions.md`](repos/open-xy/docs/extensions.md), [`sdk/include/opxy/extension.hpp`](repos/open-xy/sdk/include/opxy/extension.hpp)) offers:

- Events: `context` (project, pattern, selected track, length, scale, quantization, play state), live note events, `recording_tick`, `input_activity`, `queued_control`, `motion`, `usb_host_ready`.
- Actions: `insert_notes`, `replace_notes`, `checkpoint`, `notify`, `monitor_input`.
- No UI surfaces and no saved state for extensions.
- USB host drivers: at most two, added at `usb_host_ready`. Transfers are control, bulk (type 2) or interrupt (type 3) only ([`usb_host.hpp`](repos/open-xy/sdk/include/opxy/usb_host.hpp)). There is no isochronous transfer, so an extension cannot add a USB audio host.

For this bridge the OP-XY is the **device**, not the host. An XY extension cannot reach the device-mode USB audio routing, cannot send USB MIDI, and has no action to start, stop or change the transport; `Context` reports only the play state and holds no BPM. Stock features cover what the XY must do: 8-channel USB audio output, MIDI track output over USB, and MIDI clock/transport. For the same reason, the "installed and enabled on both" condition cannot be met today: the Field cannot see an XY extension or its state.

An XY extension would only be useful for the "installed and enabled on both" condition: a handshake, a config UI, or routing control. That needs new SDK interfaces:

- an action to send USB MIDI (at least SysEx) from an extension;
- tempo and transport in `Context` (the internal SDK already reads both in `stock.hpp`: `audio_bpm_x10()`, `audio_transport()`);
- saved extension state and a status surface, or an action to set USB audio routing.

### OP-1 field side (open-field 1.7.3)

The pack/base API ([`docs/base.md`](repos/open-field/docs/base.md), levels 5–10) gives packs:

- Audio stages at instrument and master points, and custom engines. An engine or input engine gets **one stereo block** (2 × 64 Q1.31 words) from the source selected on the unit's input page ([`docs/level-9.md`](repos/open-field/docs/level-9.md)). There is no access to the eight raw USB host channels, and no API to change the selected USB pair.
- Tape writers:
  - `op1f_tape_capture` (base 71): captures a running tape (master/tape audio) into a pack buffer in real time, one track range at a time.
  - `op1f_tape_write` (base 72): writes audio into **tracks 1–4 only**, **while the tape is stopped**, one write at a time.
- No API for live recording into tape tracks, no API for tracks 5–8, and no API for the USB host receive path.

Tracks 5–8 and MIDI tracks exist only because `8 tracks` and `miditracks` patch the firmware directly. `8 tracks` replaces stock storage, record-buffer and cache functions, and maps chunks for tracks 5–8 in `op1f_ext_records` (`build_b_storage.cpp`). Stock's per-block recorder reads the GUI-selected track at `0x11905a08` (a 1.7.3 address used in current `8 tracks` patches) and writes into `slot->data + track * 0x20000` (`build_b_record.cpp`, header comment). That comment names the L1 record function at `0x11a07a74`; the comment says its addresses may still be from OS 1.7.0, so the record function address must be re-derived from the 1.7.3 image. A bridge must join this record path, not bypass it.

open-field builds patch an owner-supplied stock OS image (`os.ldr`). The repository has profiles with known addresses and 181 interface functions, but no stock binary, and there is no device here to test on. New hook sites on the USB host and record paths cannot be found or verified from the repository alone. Shipping guessed firmware patches could crash the unit or corrupt a tape, so this work was not written as blind code.

## 3. Design for the real bridge

### Roles and data flow

```
OP-XY (USB device)                              OP-1 field (USB host)
  track 1 -> USB audio ch 1  ---- isoch --->  host audio receive, 8 ch
  track 2 -> USB audio ch 2  ---- isoch --->  ring buffer (>= 8 blocks)
  ...                                          |
  track 8 -> USB audio ch 8  ---- isoch --->  bridge: mode per track (AUDIO/MIDI/OFF)
  MIDI track notes ----------- USB MIDI --->  miditracks (record/play notes)
  MIDI clock/Start/Stop ------ USB MIDI --->  tape transport + BPM sync
```

- The user sets the OP-XY USB audio mode to 8 channels and maps tracks to channels 1–8 once. Channel n feeds Field track n.
- **Recorded tracks are mono.** Each tape track records one OP-XY channel. The frame stays in the stock stereo layout (left and right words per frame), but the bridge copies the same mono channel into both words. It does not mix two channels into one track. Stock OS 1.7.3 has no mono tape-track mode, and `8 tracks` stores all 8 tracks as stereo frames (128 KiB per 16,384-frame chunk per track); a mono on-disk layout is not part of this work.
- For each Field track the bridge stores one mode:
  - **AUDIO**: write incoming channel n into tape track n each block while recording.
  - **MIDI**: ignore channel n. Notes from the XY track on its MIDI channel are recorded against tape track n by `miditracks`, and play to the Field's synth or drum (OUTPUT = SYNTH or DRUM; TO TRACK picks an audio track; MIDI OUT, BOTH and PUNCH also exist). With `miditracks`, "control a Field engine" means the MIDI track plays its notes to the synth or drum, as that pack documents.
  - **OFF**: leave the track alone.
- All-MIDI setups need no audio path; all-audio setups need no MIDI notes; mixed setups use both.

### Host-tested core (no firmware hooks)

[`bridge/`](bridge/README.md) holds the logic that does not need firmware addresses, as a small C++ module with host unit tests (`make -C bridge test`): the 8-channel Q1.31 frame ring, the ring-fill drift servo, the AUDIO/MIDI/OFF mode and channel map (mono track write), and the transport state with MIDI Start/Continue/Stop and BPM from MIDI clock. The firmware hooks below stay separate and unwritten until an OS image and hardware are available. [`bridge/PATCH_MAP.md`](bridge/PATCH_MAP.md) maps this core onto the open-field patch layer: hook sites, base calls and the order of implementation.

### What open-field must add

This is new base capability plus firmware patch sites, 1.7.3 first. The proposed C names and their rules are in [`bridge/PATCH_MAP.md`](bridge/PATCH_MAP.md) section 4.1 (mark `op1f_bridge_1`, `Op1fBridgeAudio`, `Op1fBridgeRecord`, `op1f_bridge_audio_join`, `op1f_bridge_record_join`, `op1f_bridge_arm`, `op1f_bridge_end`). The six points below are the design:

1. **Host audio sink.** Hook the stock USB host audio class driver: on each completed isochronous IN transfer, copy the eight channels into a ring of 16 blocks (32 KiB; one block is 2 KiB). After stream open or restart, prime the ring to half full (512 frames), then drain one block per audio block. On overrun, drop the oldest block and set `OVERRUN`; on underrun, zero-fill and set `UNDERRUN`; on stream restart, set `RESTART`. One claimant card (the bridge pack) holds both joins; a second card's join is refused. While a take is armed and no stream is open, the base passes zero channels with `UNDERRUN`, so no stale audio is written; with no take armed and no stream, no `block` calls.
2. **Live record join.** Call `fill` from the stock per-block recorder, only while the tape records and a bridge take is active. `armed` holds the tracks the bridge armed at take start. While a bridge take is active, stock's single-track record step is bypassed: an unset bit in the returned mask means the bridge writes nothing to that track, so MIDI and OFF tracks stay untouched. The base keeps dirty bits, crossfade marks and clip creation; stock and the `8 tracks` chunk service write the chunks and maps. Tracks 1–4 write through stock's buffers (`slot->data + track * 0x20000`); tracks 5–8 use the `8 tracks` eight-track slots, so the bridge does not touch chunk storage itself. On the audio thread: no locks, allocation, I/O or logging in `block` or `fill`.
3. **Arm, start and stop.** The bridge pack sets tracks, modes and the arm mask; the base latches the take when the tape records (on MIDI Start, or stock's REC key), at a block boundary, and stops when the tape stops. The take gate follows the tape: recording forward at the tape's speeds (0.25x to 2x, including the speed `midi sync` sets from the XY clock), on or between frames. Each block covers as many tape frames as its start frame advances past the stock block start place, and the base resamples the block's 64 USB frames to that count. A reverse tape, a stop or a place jump closes the gate. At take start the base records one fixed offset (ring fill at the latch block plus the USB path delay) so samples line up with the tape head.
4. **Clocking.** The XY is the USB audio clock master; the Field host receives asynchronously and the bridge drains the ring at the tape clock. The core runs a ring-fill servo: above the band it resamples 65 frames to 64 and consumes 65, below the band it resamples 63 fresh frames to 64 and consumes 63, so the one-frame slip is spread smoothly across the block and has no one-sample click. Verify on hardware that drift stays under 1 ms over 6 minutes with no audible click, and check whether the Field host stack uses the XY's feedback endpoint. MIDI clock sets BPM only; it does not lock samples. At 50 ppm, two free clocks drift about 18 ms over 6 minutes.
5. **Pack layer (IOBRIDGE).** Base pack with a page for the track map, modes, MIDI channels and status; settings stored in the pack's own file (`user/...`) or with the tape. If the audio stream is absent, the page says so and stock recording continues; MIDI-mode tracks still work through `miditracks`.
6. **Ownership.** Base owns the USB ring, the record callbacks, dirty state and clip creation. `8 tracks` keeps tracks 5–8 storage, the chunk service, chunk maps and mixer. `miditracks` keeps MIDI-note recording and playback. The bridge pack owns the mode map, arm state, channel map and UI, and is the only claimant card of both joins. Stock firmware on the XY owns its 8-channel routing, MIDI tracks and clock.

### What open-xy needs

Nothing for audio, if the stock features above hold:

- OS 1.2.1, USB audio mode 8-channel, user routing with track n on channel n (or any map the user prefers).
- MIDI tracks routed to USB MIDI out with their own channels, plus MIDI clock and transport in the chosen direction.

Only add an XY extension if the feature must be gated by "enabled on both". That needs an SDK update (outbound MIDI action, transport/BPM, saved state) and a handshake message. Until then, a Field-only pack cannot check whether the XY is ready; it can only check for incoming audio and MIDI.

## 4. CPU estimate

Constants:

| Item | Value |
| --- | --- |
| Sample rate / block | 44,100 Hz, 64 frames = 1.451 ms |
| Block budget | 580,498 cycles (≈ 400 MHz), per base logs and open-xy profiling |
| XY audio to receive | 8 ch × 4 B × 44,100 = 1,411,200 B/s = 2,048 B/block |
| Tape write (8 stereo 32-bit tracks) | 8 × 8 B × 44,100 = 2,822,400 B/s = 4,096 B = 1,024 words/block |
| USB 1 ms frame at 8 ch | 45 frames × 8 × 4 = 1,440 B max |
| Full tape storage (6 min) | 15,876,000 frames; 8 tracks ≈ 1.02 GB (stock 4 tracks ≈ 508 MB) |

Estimates for the Field's audio thread, per 64-frame block. These are cycle-count estimates from operation counts and known block-budget figures, **not device measurements**. The USB host receive row is the least certain:

| Work | Cycles per block (est.) | Share of 580k | Notes |
| --- | --- | --- | --- |
| USB host receive 8 ch + ring store (incremental) | 3,000–15,000 | 0.5–2.6 % | DMA or word copy of 512 words plus packet/ISR handling; stock already receives multichannel USB audio as host (1.6.7) |
| Channel split + write 8 tracks (mono to L and R) | 3,000–10,000 | 0.5–1.7 % | 512 loads + 1,024 stores + 8 small loops, with the 2 KiB staging copy in the pack (about 0.5–1.5k cycles) included; wait states or cache misses can triple it |
| Chunk bookkeeping, dirty flags, pointer advance | 200–1,500 | < 0.3 % | chunk flush and eMMC I/O run on the service task |
| MIDI clock/notes + ring control | < 200 | < 0.1 % | tens of messages per second |
| **New bridge logic, total** | **≈ 6,000–27,000** | **≈ 1–5 %** | design target |
| USB audio open, measured anchor on Field | +15,000–30,000 peak | +2.6–5.2 % | measured on Field by a pack author when a computer holds USB audio open (device mode); host-mode multichannel cost is not measured |
| **Expected total with USB path** | **≈ 21,000–57,000** | **≈ 4–10 %** | plan for up to 15 % worst case |

- **OP-XY:** 0 % added by a bridge. The eight-channel USB device output is stock OS 1.2.0+, but its CPU cost is not measured here and is excluded from this estimate. Stock MIDI tracks and clock are already there. If a status/handshake extension is added later, expect well under 0.1 %.
- **Field engines on MIDI tracks are not bridge overhead.** They are normal engine cost. Extra engines declare 1–40,000 cycles per voice per block (level 9), and stock engines have their own cost, so a few voices can easily exceed the bridge overhead. The base's load guard switches off pack parts above 90 % block use; the bridge hooks sit outside that guard and need their own measurement.
- **Disk is the larger risk, not CPU.** All eight tracks recording at once write 2.82 MB/s, twice the stock four-track rate: about 22 × 128 KiB chunks per second, and a 1.02 GB tape if full. The eMMC and chunk cache must sustain this without long stalls on the audio service. This must be tested; no repository data covers it.
- **Memory:** USB ring 16 KiB; tape chunk cache and record state dominate. `8 tracks` already provides the extended chunk cache and maps for tracks 5–8.
- **Confidence:** low to medium. The device-mode anchor may not transfer to host mode; the host receive row depends on how stock's driver moves the samples. Measure with `cycles()` around each new hook and the base's PERFS log on a real unit before relying on these figures.

## 5. Checks to run before writing firmware code

1. **Host enumeration (Field on OS 1.7.3 or 1.7.3+1 only).** Do not install OS 1.7.6 on a Field you want to run open-field on. With the Field as host and the OP-XY 1.2.1 as device in 8-channel USB mode: the Field must list the XY, open an 8-channel stream, and show USB 1+2 … 7+8 in the input page. **Done 22 December 2026 (OS 1.7.3+0):** the Field listed the OP-XY and opened an 8-channel stream; the 8 channels appear in the receive call `0x8d4e4a00` ([`bridge/PATCH_MAP.md`](bridge/PATCH_MAP.md) section 3.2.1). The input-page channel list was not recorded. The full probe steps are in [`bridge/PATCH_MAP.md`](bridge/PATCH_MAP.md) section 3.2.1.
2. **Channel map.** On a computer, confirm which XY tracks land on channels 1–8 in each routing preset, and that MIDI tracks still send notes and clock to USB MIDI.
3. **MIDI with the Field as host.** Confirm that XY MIDI tracks send notes and that clock and transport pass in the chosen direction to the Field. Older reports used the XY as host, so this direction is unverified. Settings for XY master to Field host: [`bridge/s3test/README.md`](bridge/s3test/README.md#tape-sync-with-the-op-xy-tempo-and-transport).
4. **Clock drift.** Record the same one-minute click pulse from XY into Field and into a computer; measure difference and drift at the end.
5. **Disk write.** Sustained 2.82 MB/s in 128 KiB chunks on the Field while the audio path runs; check for cache stalls and tape-map saves.
6. **Transport offset.** Measure samples between MIDI Start and the first recorded block; keep it constant.
7. **Power and hub.** Field as host may need a powered hub or OTG adapter; confirm both units stay powered and do not drop the link.

## 6. Work plan (when an OS image and hardware are available)

0. Run the checks in section 5. If check 1 fails, stop: the Field cannot receive the XY's eight channels without a different host (for example a computer).
1. open-field base: add the host audio sink and a test pack that shows eight channel levels. Verify stability and measure the per-block cost.
2. open-field base + `8 tracks`: add the live record join for eight tracks, chunk/undo integration, and MIDI Start/Stop alignment. Test on tracks 1–4 first, then 5–8.
3. Field pack IOBRIDGE: track modes, MIDI-channel map, config page, status, handshake.
4. Integrate `miditracks` for MIDI-mode tracks and test `OUTPUT = SYNTH`/`DRUM` with MIDI in from the XY.
5. Optional: open-xy SDK additions (USB MIDI send action, transport/BPM in context, saved state) plus a small XY extension for the "enabled on both" gate. This step needs a new SDK release; it is not possible with the current public API.

## 7. Other USB audio devices (base 86 and IOBRIDGE v1, updated 29 December 2026; not yet run on hardware)

The bridge is not limited to the OP-XY. Any class-compliant USB host audio device the Field opens can feed the same H1 receive site. Base 86 decodes the stock host record format (16/24/32-bit, 1 to 32 channels with channels 1 to 8 used, 44.1 kHz direct or 48 kHz linearly resampled) into 8 channels, so 8 mono channels, 4 stereo pairs or any mix can be recorded.

The pack [`bridge/iobridge/`](bridge/iobridge/README.md) (v1, formerly `xybridge`) is the menu and routing layer. Open it from the Field settings: `shift + COM`, PACKS, press the ochre knob on `iobridge`. On its page the blue knob selects a track 1 to 8, the red knob sets that track to OFF, MONO 1..8, STEREO 1+2 / 3+4 / 5+6 / 7+8 or MIDI (MIDI only excludes the track from USB audio; `miditracks` still supplies notes), the ochre knob sets the USB monitor pair (1+2 by default, off, 3+4, 5+6, 7+8), the grey knob sets latency (low 192 frames, about 4.4 ms, default; safe 512 frames, about 11.6 ms), and T1 closes the page. Track assignments are saved in `iobridge.bin`; USB monitor pair and latency are saved as base options (`usbmon`, `latency`). When the pack joins the bridge it turns on 1/8" input direct monitoring: the base saves the Field's input route/source/flag words, selects line (1/8" jack) with direct input monitoring on, and gives the stock record step zero input on every path while it is held. The jack input is heard directly with no latency and is never tracked; only the USB channels chosen by the map are recorded. The pack re-applies the line monitor every frame while joined, so a change of the Field's input source is overridden; the saved input words go back on `op1f_bridge_end` or `op1f_bridge_input_monitor(card, 0)`. The stock input-screen icon is not refreshed by the base. The pack page shows `LINE MON ON` and the free clip-store records (`CLIPS n`, red under 32). `op1f_bridge_clip_free()` is a read-only diagnostic: stock clip add, and so LIFT and DROP, fail when the 512-record clip store is full (a possible cause of the owner's 28 December LIFT/DROP report, not confirmed).

Latency: the servo target is configurable from 192 to 512 frames (3 to 8 audio blocks). Host tests show the 192-frame target absorbs a 2–3 ms USB stall without underrun, while 4 ms can underrun; the `safe` option uses 512 frames for hubs or devices with irregular packet timing. The servo spreads a one-frame correction across its block by linear resampling (65 to 64 or 63 to 64 frames), so there is no one-sample click; the 24 December logs showed about one correction every 9 s at target 192 (about 2.5 ppm clock difference; the servo rests at the band edge and removes one frame per correction). A target change clears and re-primes the ring at the new target between takes. The latency target is the only added buffering; the USB packet path and the 64-frame block size stay as they are. Formats: 16/24/32-bit with 2/3/4-byte samples; 24-bit works packed in 3-byte subframes or left-justified in a 4-byte subframe (UAC2 PCM), chosen from the packet length and the 1 ms frame count.

USB direct monitoring: the base passes the selected stereo pair from the same drained block that the pack writes to tape (latency compensated: it has the ring target's delay and aligns with the tape and the other tracks) to the pack's monitor callback; the pack's `master_out` stage adds it to the output. **USB 1+2 monitoring is on by default** (`usbmon` first choice `1+2`, changed 29 December 2026 from off); turn ochre to `off` on the page to stop it. It is silence with no stream, while priming, or when off. The stock USB input path is not used by the line monitor; the pack forces the Field input source to line, so USB monitoring goes through `USB MON` (the field input page USB input monitor is not used). Only one bridge pack can hold the bridge: remove `s3test.pack` and the old `xybridge.pack` when `iobridge.pack` is installed. The page header and log line help diagnose a silent monitor: `USB ...CH` must show the stream, `USB MON 1+2` the pair, `mon_sel=100` in the 2 s log the pair in the base (`ffffffff` off), `mon_calls` and `mon_stage` rise whenever the pack holds the bridge (even with no stream or monitor off), and `mon_blocks`/`mon_peak` rise only when the selected pair carries nonzero samples.

**Tape sync: the Field sends clock (manual; Lock MIDI to Tape removed 29 December 2026).** The recommended setup is the Field as the one clock master: Field `Shift + COM > T1 (sys) > midi` `clock` = `out`, `other` = `out`, `notes` = `off` or `out`; Field `T3 (list)` per-device entries the same (`out`, not `both`); Field tempo screen sync mode **`beat match`** (link ochre = master clock sent), tape speed 1:1. Each follower (OP-XY: `COM > M1 (midi)` `clock`/`other`/`notes` = `in`, `midi echo` = `off`; `COM > M3 (devices)` Field entry `in`) receives clock and transport and never sends clock back. Other synths, DAWs and MIDI routers: clock/other `in`, MIDI echo/thru off, DAW sync output to the Field port off. Do not use `both` on either side, do not create a physical MIDI loop, and keep Field sync on `beat match` (not `midi sync`): `midi sync` makes the Field listen to incoming clock, so a loopback or second master can double the tempo. The full settings table, loopback checks and test steps are in [`bridge/iobridge/README.md`](bridge/iobridge/README.md#tape-sync-let-the-op-1-field-send-the-clock-recommended). `op1f_bridge_tempo_follow` only acts when the Field is in `midi sync` following an external clock and does nothing in `beat match`; the bridge records 64 frames per block at 1:1.

These additions build and pass host tests, but no other USB device, the menu page, USB direct monitoring or latency compensation has been tested on a Field yet.

## 8. Larger interfaces and outputs (assessment, 28 December 2026)

The Field's USB host driver already opens both directions to a connected device. The 28 December 2026 logs for the OP-XY show `usbh rec open with 8 channels, 32 bits, 44100Hz` and `usbh playback open with 2 channels, 32 bits, 44100Hz`, then `update channels 8 2 2367 21`; after unplug it logs `update channels 0 0 0 0`. The record stream goes into the bridge through the H1 hook. The playback stream (Field to device) is filled by the stock host driver from an internal staging buffer; the base has no API to write it. The stock path that sends the Field's audio to a computer when the Field is a USB device (`0x8d4e75c4`) returns at once in host mode (USB mode word `0x8401bd68` is 0), so today the Field sends no Field audio to the device's outputs while it hosts it.

**More inputs.** The bridge decodes packets for up to 32 channels but uses channels 1 to 8, because the tape has 8 tracks (`8 tracks` v27 gives all 8). The bridge decoder handles 16/24/32-bit PCM at 44.1 kHz direct or 48 kHz resampled; other rates are counted as format errors. The stock driver negotiates sample bits, channel count and rate from the device; its behavior with other devices and rates is untested. A device with more than 8 inputs would work only through inputs 1 to 8 unless a channel-offset or submix option is added. A channel offset is a small base/pack change once a unit with a larger interface can be tested; how stock enumerates 12- or 16-input interfaces (UAC1/UAC2, alternate settings, clock selectors) is not tested. Larger interfaces may need their own power supply or a powered hub; whether the Field host port can power them is untested.

**Using the outputs.** The playback path and its 2-channel open prove the plumbing exists, but feeding it needs new base work: a hook in the stock host playback feed that writes a stereo Q1.31 mix into the driver's buffer (with the device's negotiated bits and rate). A first step that is realistic is a stereo send of the Field's master output (or a chosen mix) to an interface or console, so the console or sound card can record or amplify the Field. More than two outputs, or separate tape tracks on separate outputs, depends on the device offering more OUT channels and on how the stock driver opens and fills them; that is untested, needs more firmware work, and is not available from a pack today. The simple no-firmware alternative for a console or external sound card is the Field's 1/8" output into a line input. These are assessments from the code and logs, not tested on hardware.

## 9. Field logs of 28 December 2026

The Field logs in `Logs latest` (`log_2026-12-28_17.35.00_0.txt` to `..._18.04.33_0.txt`) show that the Field ran the older packs, not the 28 December build:

- Boot line: `user/pk/base.pack 'base' version 85` with `783296 bytes read ... checksum 47e21a82`; the published base pack has check CRC `0x0e600307` and is 807,277 bytes.
- Boot line: `user/pk/xybridge.pack 'xybridge' version 1` with `13644 bytes read ... checksum 966579b5`; the 28 December `iobridge.pack` (15,392 bytes) reads as `15296 bytes read ... checksum 05c2275b`. The 29 December 2026 build (Lock MIDI to Tape removed, USB monitor default 1+2) is `iobridge.pack` 15648 bytes (loader line `15552 bytes read ... checksum f2fb4452`) and base 807,277 bytes (check CRC `0x0e600307`; boot line shows the base release 0.56).
- Every `xybridge: usb=...` status line shows `mon_calls=0`, including the 17:52 run with `fills=19859 takes=7`, so the old base never called the pack monitor callback.

USB removal and reinsertion in the 17:58 run: `usb device removed` at 235.8 s and `usb device inserted` at 238.0 s, removed again at 241.3 s; each removal logs `update channels 0 0 0 0`, and the next insert logs `usbh rec open with 8 channels, 32 bits, 44100Hz`. No exception lines appear in that log; it ends abruptly at 306.7 s while the mixer saved its parameters.

The next boot (`log_2026-12-28_18.03.28_0.txt`) crashed 15.94 s after boot:

```
bitmapfont[193]: exception caught iid: 0x00130026, arg: 0x00000000
bitmapfont[193]: exc reason: ADI_EXC_DATA_CPLB_MISS
bitmapfont[193]: DCPLB_FAULT_ADDR: 0xfffffffc.
callstack[59]: RETX: 0x8c0aa1ca
callstack[62]: 0x11a08fbe
```

The fault address is in a stock graphics/text function at `0x8c0aa194`, called from `0x8c0a96b8` (stock OS 1.7.3+0 disassembly); neither frame is in the base or pack ranges (packs load at `0x85000000`). The last bridge status line at 15.74 s was normal, the OP-XY was enumerated at 7.7 s and stayed connected, no key input is logged, and there is no MIDI clock or bridge tempo line in any of the 28 December logs. The same exception class (`ADI_EXC_DATA_CPLB_MISS`, `RETX: 0x8c0972c0`) appears twice in the 24 December logs, about 0.1 s after the computer replaced `/packs/base.pack` over MTP while the Field was running.

Conclusion: the recorded exception is in stock firmware code. A bridge or pack cause is not proven; the aborted 17:58 run has no exception trace. Copy packs in disk mode or with the Field off, then reboot; do not replace pack files over MTP while the Field runs. If the crash repeats on the new packs, keep the log and the exact steps.

## Sources

Local repositories and documents:

- `repos/open-xy/docs/extensions.md`, `repos/open-xy/sdk/include/opxy/extension.hpp`, `repos/open-xy/sdk/include/opxy/usb_host.hpp`, `repos/open-xy/sdk/platform/opxy-1.2.1/stock.hpp`, `repos/open-xy/docs/profiling.md`
- `repos/open-field/README.md`, `repos/open-field/docs/guide.md` (OS 1.7.6 bootloader warning), `repos/open-field/docs/base.md` (bases 71, 72), `repos/open-field/docs/level-6.md`, `repos/open-field/docs/level-9.md` (input engines), `repos/open-field/profiles/op1f-1.7.3-interfaces.json`
- `repos/open-field-packs/8 tracks/README.md`, `build_b_record.cpp`, `build_b_storage.cpp`
- `repos/field-packs-releases/packs/miditracks/README.md`
- `repos/loopback-op1f/` (pattern for hooking stock USB audio paths)

Web:

- TE OP-XY downloads and OS 1.2.0 notes: https://teenage.engineering/downloads/op-xy , https://teenage.engineering/now
- TE OP-1 field downloads (1.5.6, 1.6.0, 1.6.7, 1.7.6): https://teenage.engineering/downloads/op-1/field
- TE Field System page (OP-XY MIDI track into Field): https://teenage.engineering/products/field-system
- TE support reply on Field USB input channels (OP Forums, Jan 2026): https://op-forums.com/t/how-to-select-channel-of-multi-channel-usb-input-source/31310
- Direct-connection reports (OP Forums, 2024–2025): https://op-forums.com/t/opxy-in-out/28257 , https://op-forums.com/t/using-op-1-fields-tape-to-transition-between-op-xy-songs/28614
