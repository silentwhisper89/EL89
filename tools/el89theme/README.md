# EL89 Siemens `.sdt` → `.el89theme` converter

`el89theme.py` reads Siemens EL71 `.sdt` ZIP themes and writes EL89 theme packs. It needs
Python 3 and Pillow.

```sh
python3 tools/el89theme/el89theme.py out/ path/to/*.sdt
```

It reads `config.spc` (the `<res name=... src=...>` roles) and the 60-row
`SkinScheme.col` table (the first three non-numeric header lines are skipped), then writes:

- `theme.7cscheme` — the user palette; id `user.<slug>`, inherits `builtin.fw89`;
- `body` and `wallpaper` — 240×320 RGB565;
- `header`, `statusbar`, `softbar` — 240×28, 240×20, 240×26 RGB565;
- `selection1/2/3` — 240×35/49/56 RGB565A8, from the 1/2/3-line selection images.

The `.el89theme` container uses magic `EL89THEM`, 160-byte header, 64-byte records and the
same key/width/height/format/data-size layout as the other content packs (format 1 RGB565,
2 RGB565A8, 3 text). Install from **Settings → Display → Theme → Install theme pack**; the
extracted `theme.7cscheme` makes the pack appear in the normal theme list.

Status colours are derived from the Siemens table; the primary text colour is contrast-checked
against the body image and chrome text gets a contrasting outline. The converter uses the
`.sdt` Title as the display name, or the file stem when several files share a title. The `.sdt`
files and converted packs are third-party artwork and are not part of this repository; only
convert themes you have the right to use.
