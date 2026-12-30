# IOBRIDGE — USB host audio → OP-1 field tape

IOBRIDGE (formerly `xybridge`) sends the audio of an OP-XY — or any class-compliant USB host audio device the OP-1 field opens, up to 8 channels — into the OP-1 field tape tracks over USB. It has three parts:

- **`base.pack`** (open-field base 86 sources + patch): receives the USB host audio, decodes it, and writes the armed tape tracks during a take (tracks 1–4, and 5–8 with `8 tracks` v27).
- **`iobridge.pack`** (formerly `xybridge.pack`): a settings page that maps each Field tape track to OFF, MONO 1..8, ST 1+2 / 3+4 / 5+6 / 7+8, or MIDI; selects the USB latency target; and keeps the Field's 1/8" input on direct input monitoring.
- **`8 tracks.pack` v27**: the existing open-field `8 tracks` pack, with one export (`op1f_cache_tracks`) added so the bridge can write tracks 5–8.

**No firmware bytes are in this repository.** The patches contain code and hook addresses for OS 1.7.3+0 only. Use the field on OS 1.7.3+0; do not update it to 1.7.6.

## What is new (29 December 2026)

- **Lock MIDI to Tape is removed.** The `T2` toggle, base option `lockmidi`, base API (`op1f_bridge_midi_lock`, `op1f_bridge_lock_on`, `op1f_bridge_lock_fixes`) and the tempo-screen input interception are cut. All MIDI sync settings are manual. An old saved `lockmidi` value in `.options` is ignored.
- **Tape sync: the Field sends the clock.** The recommended setup is the Field as the one clock master, with the OP-XY and other devices as followers. Field `Shift + COM > T1 (sys) > midi`: `clock` = `out`, `other` = `out`, `notes` = `off` or `out`; Field `Shift + COM > T3 (list)` entry for each device the same (`out`, not `both`); tempo screen sync mode **`beat match`** (link ochre), tape speed 1:1. Follower (OP-XY): `COM > M1 (midi)` `clock`/`other`/`notes` = `in`, `midi echo` = `off`; `COM > M3 (devices)` Field entry `in`. Avoid MIDI loopback (tempo doubling): one master only; use `out`, not `both`, on the Field in both the global and per-device screens; use `in`, not `both`/`out`, on followers; MIDI echo/thru/DAW sync output off; no physical loop; keep the Field on `beat match`, not `midi sync` (in `midi sync` the Field listens to external clock, link orange/EXT, and a looped or second clock doubles the tempo). Full steps and check list: [`bridge/iobridge/README.md#tape-sync-let-the-op-1-field-send-the-clock-recommended`](bridge/iobridge/README.md#tape-sync-let-the-op-1-field-send-the-clock-recommended). The base tempo follow now acts only in the alternative external-master `midi sync` setup; it does nothing in `beat match`.
- **USB monitoring is on by default for USB 1+2.** The `usbmon` option default changed from `off` to `1+2`, and base 86 now calls the pack's monitor callback every audio block (the old base never called it: logs showed `mon_calls=0`). No page change is needed: with a live USB stream and audio on channels 1 and 2, the Field output carries that pair. Turn ochre to `off` to stop it, or pick `3+4`, `5+6`, `7+8`. An old saved `iobridge/usbmon=0` in `.options` stays off until you turn ochre to `1+2` or delete that line. New diagnostics in the 2 s status line: `mon_calls` (monitor callback calls; about 689 a second whenever the pack holds the bridge, even with no stream or monitor off), `mon_stage` (`master_out` stage calls; same rate), `mon_blocks` (output blocks with a nonzero monitor pair), `mon_sel` (selected pair; `100` = USB 1+2, `ffffffff` = off) and `mon_peak` (largest absolute sample in the callback block; 0 = digital silence or monitor off).
- **29 December build hashes and boot lines:** `base.pack` is 807,277 bytes (check CRC `0x0e600307`); `iobridge.pack` is 15,648 bytes (loader line `15552 bytes read ... checksum f2fb4452`). Copy both to `user/pk` and reboot as below. Not yet tested on hardware.

## What is new (28 December 2026)

- **Renamed to IOBRIDGE.** The pack is now `iobridge.pack`, the saved map is `user/pf/iobridge/iobridge.bin` (magic `IOBI`), the page header is `IOBRIDGE`, and the log lines start with `iobridge:`. Remove the old `xybridge.pack` from the Field; the old map is not read, so the pack starts with the default map (track 1..8 = mono USB 1..8).
- **Better USB monitor diagnostics.** The 2 s status line now includes `mon_sel` (the base's monitor selection: `ffffffff` off, or `right<<8 | left` zero-based) and `mon_blocks` (output blocks that carried a nonzero monitor pair). The pack logs `USB monitor pair 1+2 is set in the base` when the base accepts a pair, and the join line shows the saved map count, monitor pair and latency.
- **Field logs from 28 December 2026:** the Field was still loading the older packs, so those runs did not test the 28 Dec build. The boot log shows `base.pack` at `783296 bytes read ... checksum 47e21a82` and `xybridge.pack` at `13644 bytes read ... checksum 966579b5`; every 2 s status line showed `mon_calls=0`, even with `fills=19859 takes=7` in the 17:52 run. The 28 December base pack check CRC was `0x0e600307` (807,277 bytes) and its `iobridge.pack` read as `15296 bytes read ... checksum 05c2275b`; the 29 December build keeps the same base (807,277 bytes, check CRC `0x0e600307`) and has a new `iobridge.pack` (15,648 bytes, `15552 bytes read ... checksum f2fb4452`). Copy `base.pack` and `iobridge.pack` to `user/pk`, reboot, and check the boot log for `checksum f2fb4452` and `iobridge: joined the bridge`. Copy the files in disk mode or with the Field off, then reboot; do not replace pack files over MTP while the Field is running (the 24 Dec logs show a crash right after `base.pack` was replaced that way).
- **Crash record (28 December 2026):** the 17:58 session (OP-XY removed at 235.8 s, reinserted at 238.0 s, removed at 241.3 s; `update channels 0 0 0 0` both times, no exception lines) ends abruptly at 306.7 s. The next boot (18:03:28) crashed 15.9 s after boot: `bitmapfont[193]: exception caught iid: 0x00130026`, `exc reason: ADI_EXC_DATA_CPLB_MISS`, `DCPLB_FAULT_ADDR: 0xfffffffc`, `RETX: 0x8c0aa1ca`, next frame `0x11a08fbe`. The bridge's last status line at 15.7 s was normal; no key input was logged; no base or pack address is in the trace (the fault is in stock UI code at `0x8c0aa194`, called from `0x8c0a96b8`). The same fault type occurred twice on 24 December, about 0.1 s after `base.pack` was replaced over MTP while the Field was running. A bridge cause is not proven, and no MIDI clock or bridge tempo line appears in these logs. If it repeats, send the log.
- **1/8" direct input monitoring.** While `iobridge` holds the bridge, the base turns on the Field's line input (1/8" jack) with direct input monitoring on. Plug any physical output into the 1/8" input to hear it directly with no added latency. The jack input is **not recorded**: the base gives the stock record step zero input on every path while the monitor is held, so only the USB channels chosen in the menu are tracked.
- **Smooth servo (crackle fix).** The ring-fill servo used to skip or hold one sample when the two USB clocks drifted; each correction now spreads the one-frame slip across a block by linear resampling, so there is no one-sample step or click.
- **USB monitor pair option.** The USB direct monitor (latency compensated, aligned with the tape) is selected by the `usbmon` option (`off`, `1+2`, `3+4`, `5+6`, `7+8`). It was off by default on 28 December; the 29 December build defaults it to `1+2` on.
- **LIFT/DROP diagnostic.** No bridge-side cause was found in code for the owner's LIFT/DROP report. A stock tape snapshot's clip store holds 512 records and stock clip add fails when it is full; each 8-track take uses up to 8 records. The page footer shows free records as `CLIPS n` (red under 32) and the log warns when low. This is a hypothesis from the firmware, not confirmed on hardware.

## Tape sync: let the OP-1 field send the clock (recommended)

The bridge carries USB audio only. Tempo and transport are stock USB MIDI, and all MIDI settings are manual.

- **OP-1 Field (the one master):** `Shift + COM > T1 (sys) > midi`: `clock` = `out`, `other` = `out`, `notes` = `off` or `out`; `Shift + COM > T3 (list)`: each device entry the same (`out`, not `both`); tempo screen sync mode **`beat match`** (link ochre), tape speed 1:1.
- **Follower (OP-XY or synth):** `COM > M1 (midi)`: `clock` = `in`, `other` = `in`, `notes` = `in` (or `off`); `midi echo` = `off`; `COM > M3 (devices)`: Field entry `in`. Other devices: clock/transport `in`.
- **Avoid a MIDI loopback (tempo doubling):** one master only; Field `out` (never `both`) in both `T1 (sys)` and `T3 (list)`; followers `in` (never `both`/`out`) in both `M1` and `M3`; MIDI echo/thru and DAW/router sync output to the Field off; no physical loop; keep the Field sync mode on `beat match`, not `midi sync`. In `midi sync` the Field listens to external clock (link orange/EXT), so a loop or a second master clock makes the tempo double. Full steps, test plan and the alternative external-master setup: [`bridge/iobridge/README.md`](bridge/iobridge/README.md#tape-sync-let-the-op-1-field-send-the-clock-recommended).

## Try it on a Field

1. Back up your tapes. Use OS 1.7.3+0 (not 1.7.6).
2. Copy these files to the Field's pack folder:
   - `packs/base.pack` (replaces `base.pack`)
   - `packs/iobridge.pack`
   - `packs/8 tracks.pack` (v27, needed for tracks 5–8)
3. Remove `s3test.pack`, the old `xybridge.pack`, or any other bridge pack. Only one bridge pack can hold the bridge at a time. Reboot the Field after copying.
4. Connect the USB audio device through a powered hub or OTG adapter, as host.
5. `shift + COM` (settings) → `PACKS` → highlight `iobridge` → press the ochre knob.

| Control | Action |
| --- | --- |
| Blue knob | Select track 1..8 |
| Red knob | Source: OFF, MONO 1..8, ST 1+2, ST 3+4, ST 5+6, ST 7+8, MIDI (notes only, no USB audio) |
| Ochre knob | USB monitor pair: 1+2 (default), off, 3+4, 5+6, 7+8 |
| Grey knob | Latency: low (192 frames, about 4.4 ms) or safe (512 frames, about 11.6 ms) |
| T1 | Close the page (settings returns) |

The default map is track 1 = USB mono 1 … track 8 = USB mono 8. The footer shows `USB MON`, latency, armed tracks, take count, `LINE MON ON`, and `CLIPS n` free clip records. Plug a source into the 1/8" input to monitor it directly; set the Field input gain to suit it. The line monitor stays on while `iobridge` is installed and active — remove the pack to record from the Field's own inputs again. Changes on the Field input screen are overridden at the next frame while the pack is active.

**To check USB monitoring:** with the default `USB MON 1+2`, play a signal on USB channels 1 and 2. The log should show `iobridge: USB monitor pair 1+2 is set in the base` and `bridge: 'iobridge' direct monitor USB channels 1 and 2 (same block as the tape record; latency compensated, ring target 192 frames)`. The 2 s status line should show `mon_sel=100`, rising `mon_calls` and `mon_stage`, rising `mon_blocks` (about 689 a second at 44.1/48 kHz), and `mon_peak` above 0. If `mon_calls` stays 0, the old base is loaded; if `mon_calls` rises but `mon_blocks` stays 0, monitoring is off (`mon_sel=ffffffff`, or an old saved `iobridge/usbmon=0`) or no audio is on USB 1+2 (check the USB stream and the source device); if `mon_blocks` rises but you hear nothing, check the Field volume and turn ochre once (off, then 1+2). If the log shows `xybridge`, the Field still runs the old pack.

See [`bridge/iobridge/README.md`](bridge/iobridge/README.md) for the full test plan, and [`open-field-iobridge` issues](https://github.com/thethanx/open-field-iobridge/issues) to report results (include the log lines `iobridge:` and `bridge:`, the `CLIPS` value, and whether LIFT/DROP worked).

## Larger interfaces and outputs

The Field's USB host driver already opens both directions: the logs for the OP-XY show `usbh rec open with 8 channels, 32 bits, 44100Hz` and `usbh playback open with 2 channels, 32 bits, 44100Hz`. The bridge uses the record stream (channels 1 to 8). It does not use the playback stream (Field to device) yet, and the stock path that sends Field audio to a computer in USB-device mode returns early in host mode, so Field audio is not sent to a console or interface outputs today.

- **More inputs:** inputs 1 to 8 work now. The base decodes up to 32 channels but uses the first 8 because the tape has 8 tracks. An interface with more inputs would need a channel-offset or submix option (a small change once testable); the stock driver's behavior with 12- or 16-input interfaces and UAC2 clock selectors is not tested. The bridge decoder handles 44.1 kHz direct and 48 kHz resampled; 96 kHz is not handled. Use a powered hub or a self-powered interface (whether the Field host port can power a larger interface is untested).
- **Using the outputs:** the playback stream and its 2-channel open exist, but no base API writes it. A realistic first addition is a base hook that feeds the stock host playback buffer with a stereo mix of the Field's master output, so an interface or console can record or amplify the Field over USB. Separate channels to multiple outputs depend on the device's OUT channel count and more firmware work; that is untested and not available today. A no-firmware alternative is the Field's 1/8" output into a console or sound card line input.

These are assessments from the firmware code and logs, not tested on hardware. See sections 8 and 9 of [`BRIDGE.md`](BRIDGE.md).

## Status: what was checked, and what was not

Checked here (29 December 2026):

- `make -C bridge test`: host core tests pass, including the smooth-servo seam tests.
- `base.pack` builds for OS 1.7.3+0 with release 0.56, no `___` library calls, base pack check passes; table check passes.
- `iobridge.pack` builds with `usbmon` default `1+2`, `latency` low default and no `lockmidi` option (two options: `usbmon`, `latency`); the removed lock base names (`op1f_bridge_midi_lock`, `op1f_bridge_lock_on`, `op1f_bridge_lock_fixes`) are not imported; pack check passes.
- The base patch applies cleanly to the upstream commit listed below.

**Not checked on hardware in this build:** USB monitor output and diagnostics, the menu page, the 1/8" line monitor and zero-input recording, the smooth servo and crackle fix, `CLIPS` and LIFT/DROP, tape sync with the Field as clock master, and the 29 Dec build as a whole. The Field logs of 28 December 2026 show the older packs were loaded, so those runs did not test this code. Earlier hardware runs (22–24 December 2026) showed the bridge recording 8 tracks from the OP-XY through `8 tracks` v27, with takes 5–7 passing at 1:1 and MIDI-sync tempo follow added after that. The recorded tracks were clean; live stock input monitoring was distorted.

## Repository layout

- `packs/` — built packs to install (`base.pack`, `iobridge.pack`, `8 tracks.pack` v27) and their hashes. See [`packs/README.md`](packs/README.md).
- `bridge/` — host-tested core (`bridge.cpp/.hpp`, `Makefile`, `tests.cpp`, `probe.*`), the control pack source (`bridge/iobridge/`), test packs (`bridge/s3test/`, `bridge/h1levels/`, `bridge/h1probe/`), and design notes (`bridge/README.md`, `bridge/PATCH_MAP.md`).
- `BRIDGE.md` — the bridge design, hardware check list, and the larger-interface and output assessment.
- `open-field/base86.patch` — the base 86 changes to apply to [LaP0573/open-field](https://github.com/LaP0573/open-field) at commit `b742eab1e7ba47b4e4e327907cb6f33d653ea8af`. See [`open-field/README.md`](open-field/README.md).
- `open-field-packs/8tracks-v27.patch` — the one-export change for `8 tracks` v27 on [LaP0573/open-field-packs](https://github.com/LaP0573/open-field-packs) at commit `40ee24794a44fae7fa7d11a73648df768442c08e`. See [`open-field-packs/README.md`](open-field-packs/README.md).

## Build from source

You need the open-field toolchain in `open-xy/` beside your checkouts (see open-field's `docs/build.md`).

```sh
# 1. open-field with the base 86 bridge
git clone https://github.com/LaP0573/open-field.git
git clone https://github.com/thethanx/open-field-iobridge.git
cd open-field && git checkout b742eab1e7ba47b4e4e327907cb6f33d653ea8af
git apply ../open-field-iobridge/open-field/base86.patch
python3 -I tools/pack_build.py build3 --recipe packs/base.json \
  --profile profiles/op1f-1.7.3.json --out /tmp/base.pack

# 2. iobridge (paths in local.env point at open-field and open-xy)
cd ../open-field-iobridge/bridge/iobridge
cp local.env.example local.env        # edit the three paths
./build.sh                            # writes out/iobridge.pack

# 3. 8 tracks v27 (optional, for tracks 5-8)
git clone https://github.com/LaP0573/open-field-packs.git
cd open-field-packs && git checkout 40ee24794a44fae7fa7d11a73648df768442c08e
git apply ../open-field-iobridge/open-field-packs/8tracks-v27.patch
python3 -I build.py --open-field ../open-field   # see BUILDING.md; output in out/
```

Host tests: `make -C bridge test`.

## Credits and licenses

- Base and pack framework: [open-field](https://github.com/LaP0573/open-field) and [open-field-packs](https://github.com/LaP0573/open-field-packs), MIT License. The `8 tracks` pack in `packs/` is the open-field-packs v27 build; its license is in `packs/LICENSE-8-tracks.txt`.
- Bridge, IOBRIDGE and test packs: written for this project, MIT License (see [`LICENSE`](LICENSE)).
- This project is not affiliated with teenage engineering. Use it at your own risk; back up your tapes.
