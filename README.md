# OP-XY / USB host audio → OP-1 field bridge (`xybridge`)

This project sends the audio of an OP-XY — or any class-compliant USB host audio device the OP-1 field opens, up to 8 channels — into the OP-1 field tape tracks over USB. It has three parts:

- **`base.pack`** (open-field base 86 sources + patch): receives the USB host audio, decodes it, and writes the armed tape tracks during a take (tracks 1–4, and 5–8 with `8 tracks` v27).
- **`xybridge.pack`**: a settings page that maps each Field tape track to OFF, MONO 1..8, ST 1+2 / 3+4 / 5+6 / 7+8, or MIDI; sets the USB latency target; and keeps the Field's 1/8" input on direct input monitoring.
- **`8 tracks.pack` v27**: the existing open-field `8 tracks` pack, with one export (`op1f_cache_tracks`) added so the bridge can write tracks 5–8.

**No firmware bytes are in this repository.** The patches contain code and hook addresses for OS 1.7.3+0 only. Use the field on OS 1.7.3+0; do not update it to 1.7.6.

## What is new (28 December 2026)

- **1/8" direct input monitoring.** While `xybridge` holds the bridge, the base turns on the Field's line input (1/8" jack) with direct input monitoring on. Plug any physical output into the 1/8" input to hear it directly with no added latency. The jack input is **not recorded**: the base gives the stock record step zero input on every path while the monitor is held, so only the USB channels chosen in the menu are tracked.
- **Smooth servo (crackle fix).** The ring-fill servo used to skip or hold one sample when the two USB clocks drifted; that made a click about every 9 s on bright material (the 24 Dec 2026 logs show about 2.5 ppm clock difference). Each correction now spreads the one-frame slip across a block by linear resampling, so there is no one-sample step.
- **USB monitor off by default.** The USB direct monitor (latency compensated, aligned with the tape) no longer doubles the 1/8" line monitor. Turn it on in the menu if you want it. Its option is now `usbmon` (was `monitor`), so the new default applies on existing units.
- **LIFT/DROP diagnostic.** The owner reported that LIFT and DROP stopped working. No bridge-side cause was found in code. A stock tape snapshot's clip store holds 512 records and stock clip add fails when it is full (DROP and partial/split LIFT need to add clips); each 8-track take uses up to 8 records. The page footer now shows free records as `CLIPS n` (red under 32) and the log warns when low. This is a hypothesis from the firmware, not yet confirmed on hardware.

## Try it on a Field

1. Back up your tapes. Use OS 1.7.3+0 (not 1.7.6).
2. Copy these files to the Field's pack folder:
   - `packs/base.pack` (replaces `base.pack`)
   - `packs/xybridge.pack`
   - `packs/8 tracks.pack` (v27, needed for tracks 5–8)
3. Remove `s3test.pack` or any other bridge pack. Only one bridge pack can hold the bridge at a time.
4. Connect the USB audio device through a powered hub or OTG adapter, as host.
5. `shift + COM` (settings) → `PACKS` → highlight `xybridge` → press the ochre knob.

| Control | Action |
| --- | --- |
| Blue knob | Select track 1..8 |
| Red knob | Source: OFF, MONO 1..8, ST 1+2, ST 3+4, ST 5+6, ST 7+8, MIDI (notes only, no USB audio) |
| Ochre knob | USB monitor pair: off (default), 1+2, 3+4, 5+6, 7+8 |
| Grey knob | Latency: low (192 frames, about 4.4 ms) or safe (512 frames, about 11.6 ms) |
| T1 | Close the page (settings returns) |

The default map is track 1 = USB mono 1 … track 8 = USB mono 8. The footer shows `USB MON`, latency, armed tracks, take count, `LINE MON ON`, and `CLIPS n` free clip records. Plug a source into the 1/8" input to monitor it directly; set the Field input gain to suit it. The line monitor stays on while `xybridge` is installed and active — remove the pack to record from the Field's own inputs again. Changes on the Field input screen are overridden at the next frame while the pack is active.

See [`bridge/xybridge/README.md`](bridge/xybridge/README.md) for the full test plan, and [`open-field-xybridge` issues](https://github.com/thethanx/open-field-xybridge/issues) to report results (include the log lines `xybridge:` and `bridge:`, the `CLIPS` value, and whether LIFT/DROP worked).

## Status: what was checked, and what was not

Checked here (28 December 2026):

- `make -C bridge test`: host core tests pass, including the new smooth-servo seam tests.
- `base.pack` builds for OS 1.7.3+0 with release 0.56, no `___` library calls, base pack check passes; table and publish form checks pass.
- `xybridge.pack` builds with `usbmon` default off, `op1f_bridge_input_monitor` and `op1f_bridge_clip_free` as optional weak imports.
- Both patches apply cleanly to the upstream commits listed below.

**Not checked on hardware in this build:** the 1/8" line monitor and zero-input recording, the smooth servo and crackle fix, the `usbmon` option rename, the `CLIPS` footer and LIFT/DROP, the menu page and the 28 Dec build as a whole. Earlier hardware runs (22–24 December 2026) showed the bridge recording 8 tracks from the OP-XY through `8 tracks` v27, with takes 5–7 passing at 1:1 and MIDI-sync tempo follow added after that. The recorded tracks were clean; live stock input monitoring was distorted.

## Repository layout

- `packs/` — built packs to install (`base.pack`, `xybridge.pack`, `8 tracks.pack` v27) and their hashes. See [`packs/README.md`](packs/README.md).
- `bridge/` — host-tested core (`bridge.cpp/.hpp`, `Makefile`, `tests.cpp`, `probe.*`), the control pack source (`bridge/xybridge/`), test packs (`bridge/s3test/`, `bridge/h1levels/`, `bridge/h1probe/`), and design notes (`bridge/README.md`, `bridge/PATCH_MAP.md`).
- `BRIDGE.md` — the bridge design and hardware check list.
- `open-field/base86.patch` — the base 86 changes to apply to [LaP0573/open-field](https://github.com/LaP0573/open-field) at commit `b742eab1e7ba47b4e4e327907cb6f33d653ea8af`. See [`open-field/README.md`](open-field/README.md).
- `open-field-packs/8tracks-v27.patch` — the one-export change for `8 tracks` v27 on [LaP0573/open-field-packs](https://github.com/LaP0573/open-field-packs) at commit `40ee24794a44fae7fa7d11a73648df768442c08e`. See [`open-field-packs/README.md`](open-field-packs/README.md).

## Build from source

You need the open-field toolchain in `open-xy/` beside your checkouts (see open-field's `docs/build.md`).

```sh
# 1. open-field with the base 86 bridge
git clone https://github.com/LaP0573/open-field.git
git clone https://github.com/thethanx/open-field-xybridge.git
cd open-field && git checkout b742eab1e7ba47b4e4e327907cb6f33d653ea8af
git apply ../open-field-xybridge/open-field/base86.patch
python3 -I tools/pack_build.py build3 --recipe packs/base.json \
  --profile profiles/op1f-1.7.3.json --out /tmp/base.pack

# 2. xybridge (paths in local.env point at open-field and open-xy)
cd ../open-field-xybridge/bridge/xybridge
cp local.env.example local.env        # edit the three paths
./build.sh                            # writes out/xybridge.pack

# 3. 8 tracks v27 (optional, for tracks 5-8)
git clone https://github.com/LaP0573/open-field-packs.git
cd open-field-packs && git checkout 40ee24794a44fae7fa7d11a73648df768442c08e
git apply ../open-field-xybridge/open-field-packs/8tracks-v27.patch
python3 -I build.py --open-field ../open-field   # see BUILDING.md; output in out/
```

Host tests: `make -C bridge test`.

## Credits and licenses

- Base and pack framework: [open-field](https://github.com/LaP0573/open-field) and [open-field-packs](https://github.com/LaP0573/open-field-packs), MIT License. The `8 tracks` pack in `packs/` is the open-field-packs v27 build; its license is in `packs/LICENSE-8-tracks.txt`.
- Bridge, `xybridge` and test packs: written for this project, MIT License (see [`LICENSE`](LICENSE)).
- This project is not affiliated with teenage engineering. Use it at your own risk; back up your tapes.
