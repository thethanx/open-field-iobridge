# Packs to install (28 December 2026 build)

Copy these to the Field's pack folder, replacing older copies. Back up your tapes first. Field OS must be 1.7.3+0 (never 1.7.6). Copy the files in disk mode or with the Field off, then reboot the Field: the 24 December 2026 logs show a crash right after `base.pack` was replaced over MTP while the Field was running.

| File | What it is | SHA-256 |
| --- | --- | --- |
| `base.pack` | open-field base pack with the bridge code (base version 85, release 0.56) | `aaad7318c417ca44ffe4ac2f8b2ebd9f4f35f14e5ad86b6f94a80ac283c5c0d7` |
| `iobridge.pack` | IOBRIDGE USB-to-tape control pack v1 (formerly `xybridge.pack`; 1/8" line monitor on, USB monitor off by default) | `fe43cf7f3c722f73b2bdbdca1e2f3db779c731baa9f006bf7f4cf00cc9989889` |
| `8 tracks.pack` | open-field-packs `8 tracks` v27 (adds `op1f_cache_tracks`; needed for tape tracks 5–8) | `16d994336a579a07a31ef4cf76f397200d446ebe69912b2fae0c224a785c5d54` |

- Remove `s3test.pack`, the old `xybridge.pack`, or any other bridge pack when `iobridge.pack` is installed. Only one bridge pack can hold the bridge. If the page shows `BRIDGE BUSY: REMOVE s3test.pack`, remove the other pack and reboot.
- `iobridge.pack` replaced `xybridge.pack`. The old map (`user/pf/xybridge/xybridge.bin`) and old options are not read; the pack starts with the default map (track 1..8 = mono USB 1..8) and USB monitor off.
- Check the boot log: it must show the `iobridge.pack` loader line (`15296 bytes read ... checksum 05c2275b`) and `iobridge: joined the bridge`. If it shows `xybridge` or `13644 bytes read ... checksum 966579b5`, the Field still has the old pack. The base line must show check CRC `0e600307` (`base.pack` file 807,277 bytes); the old base showed `47e21a82` (783,296 bytes read).
- `base.pack` replaces the unit's existing `base.pack`. A copy named `base-bridge.pack` is the same file for units that keep the stock base as `base.pack`.
- `8 tracks.pack` is the unmodified open-field-packs v27 build. Build it yourself from the patch in `../open-field-packs/` if you prefer. Its license is in `LICENSE-8-tracks.txt` (MIT, open-field contributors).
- Packs contain compiled pack code only, no stock firmware bytes.
