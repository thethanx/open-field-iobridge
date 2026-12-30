# open-field base 86 bridge patch

`base86.patch` adds the USB audio bridge to [LaP0573/open-field](https://github.com/LaP0573/open-field) at commit `b742eab1e7ba47b4e4e327907cb6f33d653ea8af` (28 December 2026 state). It applies cleanly with `git apply`.

## What the patch changes

Modified files:

- `profiles/op1f-1.7.3.json` — H1 USB receive call site, R1 record entry, R2 record-stop clip helper.
- `module/build_r6d_base_table.s` — boot table entries for the three hook sites.
- `module/m2_measure.s` — calls the bridge audio place before the stock audio handler.
- `module/build_r6e_card.h` — base 86 API declarations and notes (input monitor, clip store diagnostic, monitor, target, tempo follow).
- `packs/base.json` — base 86 exports.

New files:

- `module/build_b86_bridge.cpp` — bridge sink, audio place, record place, R2 clip wrapper, take gate, line input monitor, clip store diagnostic, tempo follow.
- `module/build_b86_bridge.s` — hook entry stubs and rooms.
- `module/build_b86_bridge_core.hpp`, `module/build_b86_bridge_core.cpp` — base copy of the host-tested core (`bridge/bridge.hpp`, `bridge/bridge.cpp`) without constructors or library calls.

The base `version` stays 85 and `release` stays 0.56; do not bump them.

## Build

From the patched open-field checkout:

```sh
python3 -I tools/pack_build.py build3 --recipe packs/base.json \
  --profile profiles/op1f-1.7.3.json --out /tmp/base.pack
python3 -I tools/pack_build.py check --pack /tmp/base.pack
python3 -I tools/table_build.py --check --profile profiles/op1f-1.7.3.json
```

Checks run for the 29 Dec 2026 build: build and pack check pass, release 0.56, no `___` wants, table check passes ("3 table(s): all as the profile gives them"), publish form check passes. The built base pack is 807,277 bytes with check CRC `0x0e600307`; boot shows release 0.56.

## Firmware words used (OS 1.7.3+0, derived from the owner's image)

- Line input direct monitoring: input route `0x11902e44` (0 on, 2 off), input source `0x11902e48` (0 mic, 1 line, 2 radio, 3 USB, 4 ear), line-selected UI flag byte `0x8490cc90`.
- Stock clip store: `0x8d4ed944` returns the store pointer; free record count at `+0x3840` (512 when full free); clip add `0x8d4ee574` returns -1 when no record is free; allocator `0x8d4edb68`.
- Input monitor API: `op1f_bridge_input_monitor(card, on)`; clip store diagnostic: `op1f_bridge_clip_free()`; USB monitor callback `op1f_bridge_monitor_channels` (view only; the pack selects the pair with `op1f_bridge_monitor`).
- Tempo follow words: tape speed `0x11905a0c` and stock clock ratio `0x11905a5c` (Q27), clock ratio timestamp `0x11905a64`, freshness check `0x8f01fac0`, external clock flag `0x84c6221c`. These are read only; the base changes the Field tempo through the stock tempo routine. There is no MIDI settings lock and no write to the Field sync mode or MIDI direction words.

No firmware bytes are in the patch or this repository.
