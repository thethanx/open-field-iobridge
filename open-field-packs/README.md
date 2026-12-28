# open-field-packs `8 tracks` v27 patch

`8tracks-v27.patch` is the small change that makes `8 tracks` version 27 from [LaP0573/open-field-packs](https://github.com/LaP0573/open-field-packs) at commit `40ee24794a44fae7fa7d11a73648df768442c08e`:

- `recipe.json`: version 26 → 27 and one new export, `op1f_cache_tracks`.
- `build_r4c_8_tracks_card.s`: card version 26 → 27.
- `build_r4c_8_tracks_pictures.s`: art version 26 → 27.

`op1f_cache_tracks` reads 8 when the 8-track cache is active and 4 after the fallback, so the bridge base writes tracks 5–8 only when the cache supports them.

Build (see open-field-packs `BUILDING.md`; needs open-field with its toolchain in `open-xy/`):

```sh
git apply ../open-field-xybridge/open-field-packs/8tracks-v27.patch
python3 -I build.py --open-field ../open-field
```

The prebuilt `../packs/8 tracks.pack` is this v27 build (MIT License, open-field contributors; see `../packs/LICENSE-8-tracks.txt`).
