# H1 bridge level test pack

Test pack for stage 2 of [`../PATCH_MAP.md`](../PATCH_MAP.md). It joins the base's bridge audio place (`op1f_bridge_audio_join`, base 86) and logs the peak of each of the eight USB host audio channels every 250 ms.

The base pushes the 8 interleaved 32-bit channels from the H1 site (`0x8d4e4a00`) into its ring and calls the pack once per 64-frame audio block. The pack measures one peak for each channel (`ch1` to `ch8`) on the audio thread and writes single words only. The frame function joins and logs. No logging runs on the audio thread, and the pack changes no place of the firmware.

## Files

- `recipe.json` — pack metadata and level 1 card (frame function only).
- `h1levels.cpp` — block callback (peaks), frame function (join and log), weak bridge imports.
- `local.env` — absolute paths for this computer; change them on another machine.
- `build.sh` — builds `out/h1levels.pack` with the open-field tools and the open-xy toolchain; writes the card; refuses a library routine (`___`).

## Requirements

- Base with mark `op1f_bridge_1` (base 86 source in `repos/open-field`, stage 2; the next base release after 0.56). On an older base the pack loads and logs `h1levels: needs a base with op1f_bridge_1 (base 86 source): no levels shown`.
- Do not install this pack with `h1probe.pack` on the same unit: both use the call at `0x8d4e4a00`. Remove `h1probe.pack` first.
- OP-XY as USB device in 8-channel USB audio mode, Field as USB host (same setup as the H1 probe run).

## Build

```sh
cd bridge/h1levels
./build.sh
```

## Install and use

Copy `out/h1levels.pack` and the base with the bridge to `user/pk` in disk mode, then reboot. Play a test signal on the XY (a different level on each output is best). The log shows two lines every 250 ms:

```
h1levels: joined the bridge audio place; 8 channel peaks are logged every 250 ms
h1levels: ch1=<peak> ch2=<peak> ch3=<peak> ch4=<peak> blocks=<n> flags=<bits>
h1levels: ch5=<peak> ch6=<peak> ch7=<peak> ch8=<peak>
```

- Peaks are magnitudes in Q1.31, from 0 to 2147483648 (`0x80000000`).
- `blocks` counts the blocks delivered to this pack since it joined (the base's own count is `op1f_bridge_blocks`). `flags` is the bit set of the last block: 1 overrun, 2 restart, 4 underrun, 8 servo drop, 16 servo duplicate (`PATCH_MAP.md` section 4.1).
- On stream open (or after a join or an end) the base clears the ring and waits for 512 frames before the first block.

## Status

The base source and this pack build for the Field (OS 1.7.3+0), and the host bridge tests pass. On 22 December 2026 the base and this pack ran on the Field (OS 1.7.3+0): the host opened 8 channels at 32 bits and 44.1 kHz, channels 1–4 carried audio, and flags stayed 0 while the stream ran. Start offset and cycle cost were not measured in that run.
