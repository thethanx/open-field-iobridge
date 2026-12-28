# Packs to install (28 December 2026 build)

Copy these to the Field's pack folder, replacing older copies. Back up your tapes first. Field OS must be 1.7.3+0 (never 1.7.6).

| File | What it is | SHA-256 |
| --- | --- | --- |
| `base.pack` | open-field base pack with the bridge code (base version 85, release 0.56) | `aaad7318c417ca44ffe4ac2f8b2ebd9f4f35f14e5ad86b6f94a80ac283c5c0d7` |
| `xybridge.pack` | USB bridge menu and control pack v1 (1/8" line monitor on, USB monitor off by default) | `9a812f97dab5d992b54b0d3ad435d2e37cedc40db8d16983a1a68ad95ac01d26` |
| `8 tracks.pack` | open-field-packs `8 tracks` v27 (adds `op1f_cache_tracks`; needed for tape tracks 5–8) | `16d994336a579a07a31ef4cf76f397200d446ebe69912b2fae0c224a785c5d54` |

- Remove `s3test.pack` (or any other bridge pack) when `xybridge.pack` is installed. Only one bridge pack can hold the bridge. If the page shows `BRIDGE BUSY: REMOVE s3test.pack`, remove the other pack and reboot.
- `base.pack` replaces the unit's existing `base.pack`. A copy named `base-bridge.pack` is the same file for units that keep the stock base as `base.pack`.
- `8 tracks.pack` is the unmodified open-field-packs v27 build. Build it yourself from the patch in `../open-field-packs/` if you prefer. Its license is in `LICENSE-8-tracks.txt` (MIT, open-field contributors).
- Packs contain compiled pack code only, no stock firmware bytes.
