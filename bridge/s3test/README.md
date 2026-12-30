# Bridge record test pack (v6)

Test pack for stages 3 and 4 of [`../PATCH_MAP.md`](../PATCH_MAP.md). It joins the base's bridge audio place and record place, stages all 8 USB channels, arms tracks 1–4, or tracks 1–8 when `8 tracks` v27 is installed (`op1f_cache_tracks == 8`), writes each armed USB channel mono into its track during a bridge take, and writes a self-checking `REPORT` line with a `PASS` or `FAIL` verdict in the saved log after each take. Base 86 follows the tape's speed: the bridge writes each block resampled to the tape advance, so a take records at any forward tape speed the tape uses (0.25x to 2x), including the speed changes of `midi sync`. Base 86 also follows the OP-XY clock tempo: each frame the pack calls `op1f_bridge_tempo_follow`, which moves the Field tape BPM to the OP-XY BPM so `midi sync` holds the tape at 1:1. While the tape is stopped it samples the stock clock ratio word when the stock freshness check `0x8f01fac0` says it is current (clock running), so the Field tempo settles before the tape moves.

Version 4 adds live red recording bars: during a bridge take, every track written so far shows a red bar from the take start to the current written end on the stock tape screen, in that track's lane (the selected track keeps the stock screen's own red recording bar). After the take stops, the stock clips of all 8 tracks take over as before.

Version 5: the pack arms the tracks in **normal** mode after boot and stays in that mode after each report, so every take records. Version 3 had moved the mode by itself after each report, in a ring **normal** → **split-test** → **off** → **normal**; a take that ended in split or off stopped recording. `Shift + Help` still steps the ring when this pack receives the key: **split-test** sets `op1f_bridge_latch_split` on (every take latches on a block that crosses a 16,384-frame chunk boundary), and **off** releases the arm. In **off** mode the pack watches the stock recording byte: after a stock take it logs an off check report and returns to **normal** (or after 30 s without stock recording). On a unit with the `meter` pack installed, `meter` takes `Shift + Help` first (packs are offered the key in list order); the pack then stays in **normal** mode.

Version 6: the pack calls the base's tempo follow each frame. While the Field is in `midi sync`, the external clock drives the tape and the tape is not winding, the base samples one speed ratio each frame and reads the Field tape tempo. While the tape is stopped it samples the stock clock ratio word (`0x11905a5c`, in range 0.0625x to 6x) when it is fresh (stock check `0x8f01fac0`) and in range, so the Field tempo settles before the tape moves; while the tape plays or records it samples the tape speed word (`0x11905a0c`, in range 0.0625x to 6x), and while stopped it falls back to that word when the ratio is not fresh or not in range. It computes the OP-XY tempo (Field tempo × ratio) and sets the Field tempo to the closest tenth of a BPM (40.0 to 220.0) once it holds steady for two 8-frame windows (about 0.27 s at 60 frames a second). The tape then runs at 1:1 and the bridge writes each 64-frame block as it is (no resampling). The 500 ms `probe` line ends with `bpm=<n.n> sets=<n> spd=<n>`: `bpm` is the last OP-XY BPM matched, `sets` the number of Field tempo changes, and `spd` the last ratio sample × 1000 (stock clock ratio while stopped, tape speed while moving; 1000 is 1:1). On a base without the tempo follow the pack runs as before and these values are 0.

## Files

- `recipe.json` — pack metadata and level 4 card (frame, input function and late paint on the stock tape screen; no page or pictures).
- `s3test.cpp` — block and fill callbacks, input function, frame function, late paint function, weak bridge, late paint and tape view imports, report checks, off check, probe logging.
- `build.sh` — builds `out/s3test.pack` with the open-field tools and the open-xy toolchain; writes the card; refuses a library routine (`___`).

## Requirements

- Base with the bridge API and counters (`op1f_bridge_1`, `op1f_bridge_takes`, `op1f_bridge_track_blocks`, `op1f_bridge_latch_split`, ...): the base built from `repos/open-field` with `module/build_b86_bridge.cpp` (base 86 source, next base release after 0.56). On an older base the pack logs `s3test: needs a base with the bridge API and counters (base 86): no record test`. The cycle probe words, `op1f_bridge_playback_mute` and the live take words (`op1f_bridge_take_active`, `op1f_bridge_live_mask`, `op1f_bridge_live_start`, `op1f_bridge_live_stop`) are optional; the pack logs 0 or `?` when the base has no such word. The live red bars need the base's late paint call and tape view (base 61 on, in this base); without them the pack logs `s3test: live red lines off: ...` and runs the record tests as before. Base 86 takes any forward tape speed and a place between frames, and resamples each block to the tape's advance, so `midi sync` does not close the take gate. The tempo follow names (`op1f_bridge_tempo_follow`, `op1f_bridge_tempo_sets`, `op1f_bridge_bpm10`, `op1f_bridge_speed`) are optional; on a base without them the probe line shows `bpm=0.0 sets=0 spd=0`.
- `8 tracks` v27 for tracks 5–8. Without it, or after the 8 tracks cache fallback, the pack arms and expects tracks 1–4 only, and the base cannot mute tape playback during a take.
- Remove `h1levels.pack` or any other bridge pack: the bridge has one claimant.
- Use a copy tape, not an original. Keep loops off.
- OP-XY as USB device in 8-channel USB audio mode, Field as USB host. The Field input selector need not be USB. Keep the XY connected and playing during a test session: unplugging it stops the stream and adds underruns.

## Build

```sh
cd bridge/s3test
./build.sh
```

## Install

In Field disk mode (OpenMTP), put these in `packs/` and reboot:

- `base-bridge.pack` — the new base with the bridge and counters (built from `repos/open-field`). Copy it into `packs/base.pack`, replacing the old `base.pack`; keep only one base pack. The old `base.pack` in the output folder has been refreshed to the same build.
- `8 tracks.pack` — version 27 (`op1f_cache_tracks` export), for tracks 5–8 and the gain join the base uses to mute armed tracks' playback during a take. Optional; skip it to test tracks 1–4 only.
- `s3test.pack` — this pack.

Remove `h1levels.pack` and any other bridge pack. The boot log shows:

```
bridge: 's3test' joined the audio place
bridge: 's3test' joined the record place
bridge: 's3test' mutes the tape playback of armed tracks during a take
s3test: mode=normal arm=ff latch_split=off tracks=1..8 (boot)
s3test: joined the bridge; tracks=1..8 arm=ff mode=normal latch_split=off base_tracks=8; stays in normal arm, one report per take
s3test: live red lines on: written tracks show during a take
```

(`tracks=1..4 arm=f base_tracks=4` without `8 tracks` v27; without 8 tracks the base logs `bridge: 's3test': no 8 tracks gain join; armed tracks play on tape while recorded` instead of the mute line.)

## One test session (copy tape)

Set tracks 1–8 to AUDIO on the copy tape, select track 1 as the record track, start the XY stream, and check that the XY plays with output on all its channels. Watch the tape screen while the first take runs: the selected track has the stock red recording bar, and the other tracks show their red bars growing from the take start as the bridge writes them (all 8 bars stay after the take stops as stock clips). Then do these takes and stop the session; read the saved log afterwards (no live view needed).

1. **Normal take.** Mode is `normal` after boot (`arm=ff` or `f`). Start recording from a clear place, record about 2 seconds, stop. Wait 2 seconds. The report ends with `verdict=PASS` (or `FAIL` with `fail=`); the next log line is a 500 ms status line, and the mode stays `normal` (`arm=ff` or `f`).
2. **Second normal take.** Start and stop another take. It gets its own report with `mode=normal`; the mode does not change by itself.
3. **Optional split test (only if this pack receives `Shift + Help`).** With no `meter` pack on the unit, press `Shift + Help` once: the log shows `s3test: mode=split ... (shift+help)`. Start and stop a take. On a tape whose latch block crosses a chunk boundary the report has `mode=split split=yes`; at normal speed with all block starts on multiples of 64 frames there is no crossing block (count 64), so the switch waits and no take latches. Press `Shift + Help` again for `mode=off` (`arm=0`): start and stop a stock recording for 1 second; the log shows `s3test: OFF stock recording seen ...`, then `s3test: REPORT offcheck verdict=PASS ...`, and the mode returns to `normal`.
4. **Optional gate test.** In `normal` mode start a take, turn the tape speed to a reverse direction for about 1 second, then return to forward and stop: the log shows `GATED blocks seen`, and that take's `REPORT` has `verdict=FAIL` with `fail=gated` (expected for this test only). Forward speed changes, including `midi sync`, do not gate a take.

Listen while recording in normal mode: the base mutes the tape playback of the armed tracks (`mute=on`), so the Field output should be the live input monitor only; in an off take stock recording runs and the bridge does nothing. If the monitor is still distorted with `mute=on`, the cause is not the playback of the recorded tracks: read the `probe` line (`rec` peak against the stock step and the ~580k block budget) and the `chan`/`flags` lines.

Save the Field `logs/` folder in disk mode and read the newest log.

## Tape sync with the OP-XY (tempo and transport)

The bridge carries USB audio only. Tempo and transport between the OP-XY and the Field are stock USB MIDI, and all settings are manual (the `Lock MIDI to Tape` feature was removed on 29 December 2026). **Use the Field as the one clock master and let the OP-XY follow.** This works with the Field as USB host and the OP-XY as USB device (the same connection as USB audio; USB MIDI and USB audio share the cable). This direction is not yet tested on hardware ([`../../BRIDGE.md`](../../BRIDGE.md) check 3).

- **OP-1 Field (master):** `Shift + COM > T1 (sys) > midi`: set `clock` to `out`, `other` to `out`, `notes` to `off` or `out` (out only if the Field sends notes to the OP-XY), `spp origin` to `tape` or your choice. Use `out`, not `both`. Open `Shift + COM > T3 (list)`, pick the OP-XY entry and set `clock` and `other` to `out` too (`notes` as needed); per-device settings and the global row must both say `out`. Open the tempo screen (metronome key), set sync mode (ochre) to **`beat match`** (internal master clock; the link shows ochre, not orange) and set grey tape speed to 1:1. The blue knob sets the master BPM.
- **OP-XY (follower):** `COM > M1 (midi)`: set `clock` to `in`, `other` to `in`, `notes` to `in` (or `off` if not sending notes to the XY) and `midi echo` to `off`. Out of the box `clock` is `in`, so the XY already receives clock and sends none. Check the Field entry under `COM > M3 (devices)`: `clock`, `notes` and `other` enabled for input only (`in`), not `both` or `out`.
- **Other devices:** synth/drum/sequencer `clock` and `other`/transport = `in`, `notes` = `in` if used; DAW/hub/router sync output to the Field port off, MIDI echo/thru off.

With these settings, Play and Stop on the Field start and stop the OP-XY (when `other` is out on the Field and in on the XY), and the OP-XY follows the Field tempo. To record a bridge take, start recording on the Field: the bridge latches its take on the Field's record start, and the OP-XY audio channels arrive at the Field's 1:1 tape speed. Whether a take armed with `Shift + REC` starts from the Field's own MIDI Start without a key press is not verified; start the take from the Field. Exact settings and the loopback check list: [`../iobridge/README.md#tape-sync-let-the-op-1-field-send-the-clock-recommended`](../iobridge/README.md#tape-sync-let-the-op-1-field-send-the-clock-recommended).

**Avoid MIDI loopback (tempo doubling).** Only one device may be clock master: the Field. On the Field use `clock`/`other` = `out` (never `both`) in both the global `T1 (sys) > midi` screen and the per-device `T3 (list)` entry. On the OP-XY and other followers use `in` (never `both` or `out`) in both `COM > M1 (midi)` and `COM > M3 (devices)`, and set `midi echo` off. Turn off MIDI echo, soft thru and clock forwarding on any DAW, hub or router, and make no physical loop (Field out → device → Field in). Keep the Field sync mode on **`beat match`**, not `midi sync`: `midi sync` makes the Field listen to incoming clock (link orange/EXT); a clock echoed back or a second master clocking the same bus then makes the Field follow double clock and the tempo doubles or jumps. If external gear runs at twice the Field tempo, check the Field link and remove the loop before recording.

**Auto BPM (base 86 tempo follow, alternative external-master setup only).** In the recommended Field-master setup the Field sync mode is `beat match`, the tempo follow does nothing, and the tape runs at 1:1. The tempo follow is for the opposite setup: an external device is the one master (`clock`/`other` `out`, echo off), the Field is in `midi sync` with `clock`/`other` `in` (link orange/EXT), and no clock comes back. Then, while the Field sync mode is `midi sync`, the external clock drives the tape and the tape is not winding (stopped, playing or recording), the base samples one speed ratio each display frame. While the tape is stopped (transport 0), it samples the stock clock ratio word `0x11905a5c` (Q27, in range 0.0625x to 6x) when that word is fresh and in range: the stock freshness check `0x8f01fac0` reports the ratio timestamp `0x11905a64` recent, and the stock clock handler updates the ratio from the incoming clock and the Field tempo while clock messages arrive (also while the tape is stopped), so the Field tempo settles before the tape starts moving and a stale ratio is not used. While the tape plays or records, and while stopped when the ratio is not fresh or not in range, it samples the tape speed word `0x11905a0c` (Q27) when that word is in range (0.0625x to 6x). Every 8 samples (about 0.13 s at 60 frames a second) it computes the mean ratio, reads the Field tape tempo, and takes the master tempo as Field BPM × ratio, rounded to the nearest tenth. When the same tenth holds for two windows in a row (about 0.27 s), lies in 40.0 to 220.0 BPM and differs from the Field BPM, the base sets the Field tempo to it through the stock tempo routine and notifies the tape model (the screen and the tape JSON follow). Stopped with clock running, the first lock takes about 0.27 s and the tape then starts at the matched tempo; if the clock only starts when the tape moves, the first lock after the start takes about 0.27 s. The saved log shows:

```
bridge: tape tempo 120.0 -> 137.0 BPM from the OP-XY clock (speed 1432 of 1000); 1 set(s)
```

`speed 1432 of 1000` is the tape speed before the change (1.43x). After the change the stock clock follower reaches speed 1:1, and the next `probe` lines show `bpm=137.0 sets=1 spd=1000`. A `spd` of 998 to 1002 is normal (0.1 BPM rounding). If the external tempo changes again, the base follows it after about 0.27 s. In other sync modes (`free`, `beat match`) the follow does nothing. The moving path measures the actual speed, so it still settles on 1:1 if the Field speed trim is not 1.0; the stopped path uses the stock clock ratio (before the trim). A small mismatch stays when the master tempo is not a tenth of a BPM; the base then resamples for the small remainder.

**Auto BPM (base 86 tempo follow).** While the Field sync mode is `midi sync`, the external clock drives the tape and the tape is not winding (stopped, playing or recording), the base samples one speed ratio each display frame. While the tape is stopped (transport 0), it samples the stock clock ratio word `0x11905a5c` (Q27, in range 0.0625x to 6x) when that word is fresh and in range: the stock freshness check `0x8f01fac0` reports the ratio timestamp `0x11905a64` recent, and the stock clock handler updates the ratio from the incoming clock and the Field tempo while clock messages arrive (also while the tape is stopped), so the Field tempo settles before the tape starts moving and a stale ratio is not used. While the tape plays or records, and while stopped when the ratio is not fresh or not in range, it samples the tape speed word `0x11905a0c` (Q27) when that word is in range (0.0625x to 6x). Every 8 samples (about 0.13 s at 60 frames a second) it computes the mean ratio, reads the Field tape tempo, and takes the OP-XY tempo as Field BPM × ratio, rounded to the nearest tenth. When the same tenth holds for two windows in a row (about 0.27 s), lies in 40.0 to 220.0 BPM and differs from the Field BPM, the base sets the Field tempo to it through the stock tempo routine and notifies the tape model (the screen and the tape JSON follow). Stopped with clock running, the first lock takes about 0.27 s and the tape then starts at the matched tempo; if the clock only starts when the tape moves, the first lock after the start takes about 0.27 s. The saved log shows:

```
bridge: tape tempo 120.0 -> 137.0 BPM from the OP-XY clock (speed 1432 of 1000); 1 set(s)
```

`speed 1432 of 1000` is the tape speed before the change (1.43x). After the change the stock clock follower reaches speed 1:1, and the next `probe` lines show `bpm=137.0 sets=1 spd=1000`. A `spd` of 998 to 1002 is normal (0.1 BPM rounding). If the OP-XY tempo changes again, the base follows it after about 0.27 s. In other sync modes (`free`, `beat match`) the follow does nothing. The moving path measures the actual speed, so it still settles on 1:1 if the Field speed trim is not 1.0; the stopped path uses the stock clock ratio (before the trim). A small mismatch stays when the OP-XY tempo is not a tenth of a BPM; the base then resamples for the small remainder.

**Bridge take gate and tape speed.** The bridge latches and keeps a take while the tape runs forward at one of its speeds (0.25x to 2x) and stands on or between frames. In `midi sync` the Field moves tape speed to follow the XY clock; the base writes each block resampled to the tape's advance, so a take records at the synced tape speed. With the tempo follow the tape holds 1:1, and the base writes the 64 input frames as they are. A reverse tape, a stop or a place jump (block advance outside 1 to 256 frames) closes the gate: `GATED blocks seen` and `fail=gated`.

**Dropouts and `skip` (logs of 24 December 2026, v5).** The logs of a `midi sync` session show two kinds of take:

- Take at 1:1 (Field BPM = XY BPM, count 64 frames a block): `verdict=PASS`, `skip=0`, no `gated`, about 11,100 fills for 2 s (take 5, `start=63 end=711491`).
- Takes above 1:1 (takes 3 and 4, both at about 1.53x, 98 frames a block): `fail=skip` (3480 and 4126 skipped blocks). Take 4 also had `fail=skip,gated`: one gated block at its start after the tape place jumped from frame 1371400 to 1363, and its `DETAIL` range includes that jump (`start=1363 end=1372471` for 10125 fills).

The skips are not USB audio loss: the base skips blocks when the recording slot of the current 16,384-frame chunk is not valid yet. At each new chunk stock loads the chunk's 8 stereo tracks from eMMC into the cache (about 360 ms per slot). At 1:1 a chunk lasts about 371 ms, so the slot is ready in time; at 1.5x it lasts about 247 ms, and the bridge waits. Version 6 with the base tempo follow keeps the tape at 1:1, which removes this cause of dropouts and the resampling of the input.

**Mono tape tracks.** Stock OS 1.7.3 has no mono tape-track mode, and `8 tracks` stores all 8 tracks as stereo frames (left and right words per frame, 128 KiB per 16,384-frame chunk per track). Each bridge track already holds the same mono signal on left and right (`Router::fill`), so nothing is lost in the audio, but the tape file keeps the duplicate stereo words. A mono on-disk layout would halve the chunk I/O (64 KiB per chunk per track, which also gives more time at higher speeds), but it needs a new tape format for 8 tracks, conversion at every tape read and write point and a tape marker; it is not part of this pack or base 86.

**If the live bars do not show.** Check the boot line `s3test: live red lines on: written tracks show during a take`. If it says `live red lines off`, reinstall the new `base-bridge.pack` (an older base has no live take words). Bars show only for tracks written by the bridge and only while the stock tape screen is up; the selected track keeps the stock screen's own red recording bar. After the take stops, the stock clips take over.

## Report and status lines

Every 500 ms the pack writes five status lines:

```
s3test: arm=<hex> mode=<normal|split|off> fills=<n> frame=<n> gated=<n> flags=<bits> now=<bits>
s3test: base blocks=<n> over=<n> under=<n> drop=<n> dup=<n> tracks=<4|8> takes=<n> split=<n> clips=<n> miss=<n> skip=<n>
s3test: probe aud=<last>/<peak> rec=<last>/<peak> stock=<last>/<peak> fill=<last>/<peak> mute=<on|off|?> bpm=<n>.<n> sets=<n> spd=<n>
s3test: chan=<p1>/<p2>/<p3>/<p4>/<p5>/<p6>/<p7>/<p8>
s3test: take=<t1>/<t2>/<t3>/<t4>/<t5>/<t6>/<t7>/<t8>
```

- `chan` is the USB peak of each channel in the last window; `take` is the peak the pack wrote per track since the last take start. Zero with a playing XY means no stream or silence; nonzero proves audio reached the bridge fill buffers for that track.
- `flags` is the sticky OR of block flags; `now` is the last block's flags. Bits: 1 overrun, 2 restart, 4 underrun, 8 servo drop, 16 servo duplicate, 32 gated. Bit 2 at stream start is normal.
- `frame` is the last fill's block start frame. `tracks` is what the base writes (4 or 8).
- `probe` holds the base cycle probes, last block and the most in one block, in core clock cycles: `aud` is the audio place wrapper, `rec` the record place wrapper (pack fill, stock record step and base writes), `stock` the stock record step call, `fill` the pack fill call (it holds the last fill call, so outside a take it keeps the last take's value). A 64-frame block at 44.1 kHz is about 580,500 cycles at 400 MHz. `mute=on` means the base muted the tape playback of armed tracks during a take through the `8 tracks` gain join (the 8 tracks gain list accepted it); `off` means `8 tracks` refused the join; `?` means an older base has no such word. Values are 0/0 and `?` on an older base without the probe words. `bpm`, `sets` and `spd` are the base tempo follow words (v6): the last OP-XY BPM matched in tenths, the number of Field tempo changes, and the last ratio sample times 1000 (stock clock ratio while stopped, tape speed while moving; 1000 is 1:1; 0 before the first sample). They are 0 on a base without the tempo follow.

After a take, the pack waits 1 second with no fill/take/gated change, then writes a report:

```
s3test: REPORT take=<n> verdict=<PASS|FAIL> mode=<normal|split> split=<yes|no> arm=<hex> mask=<hex> fills=<n> clips=<got>/<want> gated=<n> miss=<n> skip=<n> under=<n> over=<n> fail=<tags|none>
s3test: DETAIL take=<n> start=<frame> end=<frame> peaks=<t1>/<t2>/<t3>/<t4>/<t5>/<t6>/<t7>/<t8>
s3test: DETAIL take=<n> blocks=<b1>/<b2>/<b3>/<b4>/<b5>/<b6>/<b7>/<b8> fills_seen=<n> split_takes=<n>
s3test: CLIP take=<n> mask=<hex> expect=<hex> start=<frame> stop=<frame> want=<n> got=<n>
```

A take passes (`verdict=PASS`, `fail=none`) when all checks hold:

- `arm` is the arm mask at take start (`ff` or `f`) and `mask` (tracks written by the base) equals the expected armed mask.
- `takes` delta is 1 and `fills` > 0.
- In `split` mode, `split=yes` (the take latched on a chunk-boundary block). In `normal` mode `split` is `yes` or `no`; either passes.
- `DETAIL` frame range is valid (`end > start`), each expected track has nonzero base block count and nonzero take peak.
- `clips` equals `want` = written tracks minus the selected track (stock adds the selected track's clip; the base adds the others).
- `CLIP` mask equals the expected clip mask (`written & ~(1 << selected track)`), and when at least one clip was added its recorded `start`/`stop` equal the take's `DETAIL` start/end frames.
- `gated`, `miss` (clip adds failed), `skip` (blocks with no usable slot), `under` and `over` are all 0 during the take.

`fail` names the failed checks: `mask`, `takes`, `fills`, `split`, `fillmask`, `range`, `blocks`, `peaks`, `clips`, `clipmask`, `cliprange`, `miss`, `skip`, `gated`, `under`, `over`.

The `CLIP` line shows what the base's R2 wrapper added at record stop:

```
s3test: CLIP take=<n> mask=<hex> expect=<hex> start=<frame> stop=<frame> want=<n> got=<n>
```

In `split` mode stock starts recording the selected track before the bridge take latches, so the stock clip on the selected track starts earlier and ends at the same stop as the bridge clips on the other tracks. That is expected for the split-test switch only; the bridge tracks' clips match each other.

The off check report, written after a stock take in `off` mode:

```
s3test: REPORT offcheck verdict=<PASS|FAIL> mode=off stock=<yes|no> frames=<n> blocks=<n> takes=<n> fills=<n> gated=<n> fail=<tags|none>
```

`stock=yes` and `frames` > 0 mean the stock recording byte was seen; `takes`, `fills` and `gated` are the changes of the base take, pack fill and base gated counters since `off` mode began, and must all be 0. `blocks` is the change of the block callback count since `off` mode began (informational). `fail` tags: `stock`, `takes`, `fills`, `gated`. A stock take passes (`verdict=PASS`, `fail=none`) when stock recording was seen and the bridge took no take, no fill and no gated block.

Other take lines:

- `s3test: take start frame=<n> mod=<n> split=<yes|no> mask=<hex> at block=<n>`: first fill of a new take. `mod` is `frame % 16384`; `split=yes` means the base counted this take as split: its latch block crosses a 16,384-frame chunk boundary (`mod` plus the block's count of 1 to 256 tape frames over 16,384; at normal speed that is `mod` 16,321 to 16,383, 1–63 frames before the boundary). A forced split take latches on the first such block the tape reaches.
- `s3test: fill resume ...`: fill returned after a gate pause inside the same take.
- `s3test: GATED blocks seen (total <n>) ...`: first block with bit 32 of a closed-gate episode.
- `s3test: OFF stock recording seen (takes=<n> fills=<n>); stop it for the off check`: the stock recording byte became nonzero in `off` mode.

## Status

Version 5 builds and passes `pack_build.py check` (level 4 card; stays in normal arm after each report; base 86 follows synced tape speed by resampling each block to the tape advance). Version 5 is not yet run on hardware. On 23 December 2026 the owner ran version 4 with base 86 and `midi sync` working the normal way: the pack armed but no take latched or recorded. Likely cause (from the code; the log of that run was not read): base 86 required normal speed on a whole frame, which `midi sync` moves off, and the version 3/4 mode ring moved to split (waits for a chunk-crossing block) and then off after a report; the fix is the base gate and resampling plus version 5 staying in normal arm.

Version 2 ran on hardware on 22 December 2026 (logs `log_2026-12-23_01.57.17_0.txt` and `log_2026-12-23_02.02.45_0.txt`): takes 5, 6 and 7 logged `verdict=PASS` with 8 tracks, 7/7 base clips and matching clip ranges; takes 1–4 failed only `peaks` (one or two channels silent). All seven takes were `mode=normal split=no`, because the `meter` pack took `Shift + Help` first, so `mode=off` never ran. On hardware the live input monitoring was strongly distorted while recording, and the recorded tracks were clean; version 3 added the base playback mute during a take (`op1f_bridge_playback_mute`) and the cycle probes to tell playback mix from audio-thread load. Version 4 added the base live take words, the level 4 card and the live red bars; the live bars and the split/off checks are not yet verified on hardware.
