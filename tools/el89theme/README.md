# EL89 Siemens `.sdt` → `.el89theme` converter

## Windows tool

`EL89ThemeTool.exe` is a WinForms converter for Windows and **.NET Framework 4.x**. Add
one or more `.sdt` files, choose the target **Платформа**, the output folder and press
«Конвертировать». The platform choices are **EL89 240×320**, **SGOLD 132×176** and
**SGOLD 130×130**. The packs are written as `el89.theme.<slug>.el89theme` for EL89 and
`el89.sg132.<slug>.el89theme` / `el89.sg130.<slug>.el89theme` for the SGOLD screens.
The tool is unsigned like the icon builders; Windows SmartScreen may ask once. It uses
System.Drawing/GDI+ for image fitting, so its image bytes and some derived colours can
differ slightly from the Python path, but the resulting packs are compatible.

Batch mode (no GUI, writes `batch.log` in the output folder); the platform defaults to
EL89 and can be selected with `--platform el89|sgold132|sgold130`:

```powershell
tools\el89theme\EL89ThemeTool.exe --batch OUTDIR theme1.sdt theme2.sdt
tools\el89theme\EL89ThemeTool.exe --platform sgold132 --batch OUTDIR theme1.sdt
```

Rebuild from `EL89ThemeTool.cs` with:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\el89theme\build.ps1
```

## Python command line

`el89theme.py` reads Siemens EL71 `.sdt` ZIP themes and writes EL89 theme packs. It needs
Python 3 and Pillow.

```sh
python3 tools/el89theme/el89theme.py out/ path/to/*.sdt
python3 tools/el89theme/el89theme.py --platform sgold132 out/ path/to/*.sdt
python3 tools/el89theme/el89theme.py --platform sgold130 out/ path/to/*.sdt
```

--platform is `el89` (default, 240×320), `sgold132` (132×176) or `sgold130` (130×130).
The SGOLD profiles use the compact FW89 UI metrics: header 18, status bar 14, soft bar 16,
and selection rows 21/32/40 pixels. Their packs get distinct ids (`el89.sg132.<slug>`,
`el89.sg130.<slug>`) and scheme ids (`user.<slug>.sg132`, `user.<slug>.sg130`), so the
240×320 and SGOLD packs can coexist.

The Python converter reads `config.spc` (the `<res name=... src=...>` roles) and the 60-row
`SkinScheme.col` table (the first three non-numeric header lines are skipped), then writes:

- `theme.7cscheme` — the user palette; id `user.<slug>` (or its SGOLD variant), inherits `builtin.fw89`;
- `body` and `wallpaper` — the platform screen size RGB565;
- `header`, `statusbar`, `softbar` — 240×28/20/26 for EL89, 132×18/14/16 for SGOLD 132×176, 130×18/14/16 for SGOLD 130×130;
- `selection1/2/3` — the platform row heights RGB565A8, from the 1/2/3-line selection images.

The `.el89theme` container uses magic `EL89THEM`, 160-byte header, 64-byte records and the
same key/width/height/format/data-size layout as the other content packs (format 1 RGB565,
2 RGB565A8, 3 text). Install from **Settings → Display → Theme → Install theme pack** and
choose **Phone memory** or **Memory card**; the extracted `theme.7cscheme` makes the pack
appear in the normal theme list. A converted pack is one fixed style, so it appears once;
standalone `.7cscheme` files with Dark/Light variants keep both rows. The same screen has
**Delete theme** for installed packs and standalone `.7cscheme` files.

Status colours are derived from the Siemens table; the primary text colour is contrast-checked
against the body image and chrome text gets a contrasting outline. The converter uses the
`.sdt` Title as the display name, or the file stem when several files share a title. The `.sdt`
files and converted packs are third-party artwork and are not part of this repository; only
convert themes you have the right to use.
