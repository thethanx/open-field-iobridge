# H1 probe pack

Test pack for the H1 probe in [`../PATCH_MAP.md`](../PATCH_MAP.md) section 3.2.1. It does two jobs:

1. **Frame logger:** every 250 ms it logs the stock input block at `0x119025a0` (128 words: interleaved left and right, 64 frames), input source `0x11902e48`, input route `0x11902e44`, USB mode words `0x848ce514` and `0x8401bd68`, the peaks of the first and second 64-word halves (printed as `peakL` and `peakR`), the first four input words, and the probe counts.
2. **Candidate hook:** one `call` patch at `0x8d4e4a00`, the stock call of `0x11a0276c` (the smxUSBH audio class driver's host receive handler) in its event-1 path. The patch calls `op1f_h1probe_entry` (`h1probe_pack.s`). It records RETS, R0, R1 and R2 in a fixed ring, then calls `0x11a0276c` with the same arguments.

At the candidate call R0 is the host audio context, R1 the received PCM packet buffer, and R2 (also R3) the byte length. `op1f_h1probe_candidate` (`h1probe.cpp`) maps them to `onCall(buffer, length, context, ret)`.

**No logging on the audio thread.** The hook only copies into the fixed ring (`probe.cpp`). Formatting and `op1f_log` run in `h1probe_frame`, on the display thread.

**Do not load with the base bridge.** Base 86 also patches the call at `0x8d4e4a00`. Remove `h1probe.pack` before you install a base with `op1f_bridge_1`.

Files:
- `recipe.json` — pack metadata and level 1 card (frame function only).
- `profile.json` — the filled candidate `call` patch: address `0x8d4e4a00`, CRC-32 `0x96b01073`, length 8 (no trampoline room needed).
- `h1probe_os.inc` — macro `h1probe_stock` with the stock callee `0x11a0276c` as literal halves: the assembler encodes `P1.H = symbol` as 0.
- `h1probe_pack.s` — call-patch entry and stock-call trampoline.
- `h1probe.cpp` — frame logger and candidate function.
- `local.env` — absolute paths for this computer; change them on another machine.
- `build.sh` — builds with the open-field tools and the open-xy toolchain; refuses zero placeholders and wrong callee halves; fails if the pack wants a library routine (`___`).

The host-tested core is `../probe.hpp` and `../probe.cpp`; `make -C bridge test` runs its tests.

## How the candidate site was found

From the owner's stock OS 1.7.3+0 `os.ldr` (SHA-256 `d134eb1ac7ad88e8370d988329cd5d7419f016005b1d269034f9cf7166fad0ec`); full notes are in `../PATCH_MAP.md` section 3.2.1.

- The image holds the smxUSBH host audio class driver and the `usb_audio.cpp` host open paths. Their log strings take channel count, bit width, sample rate and interval from the device descriptor. The hardware run below confirms that the Field opens the OP-XY with 8 channels, 32 bits, 44.1 kHz.
- L1 completion callbacks `0x11a01204` (set at `0x8c09a8ce`) and `0x11a01288` (set at `0x8c09c750`) both call the host callback at `0x8400aec0` with event 1. `0x11a01204` reads the buffer at request `+0x2c` and the actual length at `+0x18`. Both can reach the same candidate call; the hardware run counted one call per 1 ms packet (1,000 a second).
- Host init (`0x8d4e4f2a`) puts `0x8d4e49d2` at `0x8400aec0`. Its event-1 branch (`0x8d4e49fe`) calls `0x11a0276c` with the buffer in R1 and the byte length in R2.
- `0x11a0276c` computes the frame count and calls `0x11a02110(buffer, frames)`, which accepts 5 to 49 frames per packet and pushes them into the L1 ring at `0x08006480`. The L1 poll `0x11a01f44` reads through `0x8c09b07c` and `0x8c09b0bc` and stages at `0x08007480`.

## Build

The toolchain is in `../../repos/open-xy/local/toolchain`. Run:

```sh
cd bridge/h1probe
./build.sh
```

`build.sh` copies the tools and sources into `.build/`, runs `table_build.py`, writes the card, runs `pack_build.py build3`, and checks `out/h1probe.pack`.

Toolchain setup (already done in this workspace): open-xy's `sdk.py` needs Python 3.11 or newer. If the system `python3` is older, or rejects the download site's TLS certificate (Python 3.14 on this macOS), fetch the pinned archive with `curl` from the workspace root and pass it to a newer Python:

```sh
curl -L --fail -o /tmp/open-xy-toolchain.zip https://github.com/etcetc000/open-xy/releases/download/toolchain-1/open-xy-toolchain-darwin-arm64.zip
/usr/local/bin/python3 repos/open-xy/sdk.py toolchain fetch --archive /tmp/open-xy-toolchain.zip
```

## Install and remove

Copy `out/h1probe.pack` to the Field's `packs/` folder in disk mode (or `user/pk/` in bootloader drive mode) beside `base.pack`, then reboot. To remove it, delete it in disk mode; if a pack stops normal startup, use safe boot (on macOS, with an MTP client). See `repos/open-field/docs/guide.md`.

Change the candidate site by editing `profile.json`, `h1probe_os.inc` and the site constants in `build.sh`, then run `./build.sh` again.

## Log lines

```
h1probe: started; candidate calls are counted on the audio thread and logged every frame
h1probe: call=1 ptr=<buffer> len=<bytes> third=<context> ret=<return address> words=16: ...
h1probe: src=2 route=1 mode=1 blocks=1 calls=48 kept=9 dropped=0 peakL=1000 peakR=32768 first=11,-12,0,0
```

- First 8 calls and every 1000th call are kept. Records stay in the ring until the frame function logs them (at most 8 per frame). Logging stops at 96 lines.
- `blocks` counts status lines written by the frame logger; it is not a USB transfer count. Use the candidate call count for packets.
- `mode` low byte is `0x848ce514`, second byte is `0x8401bd68`. Observed: `mode=512` (low 0, second 2) in USB host mode; `mode=256` (low 0, second 1) in USB device mode.
- In `call=...` records, `ptr` is R1 (the received buffer), `len` is R2 (bytes), and `third` is R0 (the host context word). Observed: `ptr` `11b000b0` or `11b007b8`, `len` 1408 or 1440, `third` 0, `ret` `8d4e4a08`.
- The stock input block at `0x119025a0` is interleaved stereo (left and right in turn, Q1.31). `peakL` and `peakR` are the peaks of its first and second 64-word halves, not separate channel peaks.
- Two completion callbacks can reach the candidate site; the hardware run counted 1,000 calls a second (one call per 1 ms packet).

## Stop condition

Check 1 does not fail: the stock host driver opens 8 channels and the candidate buffer at `0x8d4e4a00` carries them. The stock input block at `0x119025a0` is still stereo; the bridge must hook the candidate receive path, not the input block. The input-page channel list was not recorded by the probe (the input source word was 0 in the run, so the USB input page selection was not checked).

## Hardware status

Ran on the Field (OS 1.7.3+0, open-field loader) on 22 December 2026 with the OP-XY (`XXYXM102`) as USB device in 8-channel USB audio mode. Logs: `log_2026-12-22_12.23.26_0.txt` and `log_2026-12-22_14.10.07_0.txt`. The detailed result and log line names are in [`../PATCH_MAP.md`](../PATCH_MAP.md) section 3.2.1.

- **Host open:** the Field was USB host; the stock driver opened `8 channels, 32 bits, 44100Hz, interval 4` for receive (2 channels for playback).
- **Candidate `0x8d4e4a00`:** about 1,000 calls a second (one per 1 ms packet); length 1,408 bytes (one call at 1,440); `ptr` `11b000b0` or `11b007b8`; `third` 0; `ret` `8d4e4a08`. The buffer carries 8 interleaved 32-bit channels; 0 records were dropped.
- **Device mode:** `calls=0` in all device-mode logs (`mode=256`). The candidate is host-only.
- **Input block:** status lines read `src=0 route=2` (`mode=512` in host mode); the logged pairs were interleaved stereo with equal left and right words. Source word 0 is mic in loopback's source map (USB is 3), so the USB input-page channel list and USB input block were not tested.

**Result:** H1 receive is confirmed. Hook the call at `0x8d4e4a00` (as the probe does) and push the 8 interleaved 32-bit channels from R1 to the bridge ring; do not use the stock stereo input block. Still open: the input page display (`USB 1+2 … 7+8`), a `usbmon` payload/tone-order comparison, and long-run stability.

The file `out/h1probe.pack` (SHA-256 `1b87398af505d868cf4b556504dc0bbe95317d9c00d85183cd2e5092e2d2176c`) is the build that ran on the Field. After the run, only comments about the input-block layout were corrected in the probe sources; a fresh build gives the same code with a different SHA-256.
