# EL89 font pack builder

## Windows tool

`EL89FontTool.exe` is a WinForms .NET Framework 4.x builder. It can open an existing
`.el89font`, replace individual slots (`roboto-400.ttf` … `siemens.ttf`), fill matching
files from a folder, or start from individual `.ttf`, `.otf` or `.ttc` files, then save a
new pack. The files stay mapped to the seven fixed `/data/Fonts` names; the UI family is
chosen in Settings → Display → Typography → Font. It is unsigned like the icon tools;
SmartScreen may ask once.

Batch mode (a font folder or an existing pack):

```powershell
tools\el89fonts\EL89FontTool.exe --batch OUT.el89font FONTFOLDER
tools\el89fonts\EL89FontTool.exe --batch OUT.el89font IN.el89font
```

Rebuild from `EL89FontTool.cs` with:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\el89fonts\build.ps1
```

## Python command line

`el89fontpack.py` builds a `.el89font` package from the UI TTF files. It needs Python 3 only
(no Pillow).

```sh
python3 tools/el89fonts/el89fontpack.py assets/fonts/ui el89.fonts.el89font
```

The seven known file names are `roboto-400.ttf`, `roboto-600.ttf`, `opensans-400.ttf`,
`opensans-600.ttf`, `ubuntu-400.ttf`, `ubuntu-700.ttf` and `siemens.ttf`; every file present
in the directory is packed. The output defaults to pack id `el89.fonts`, name `EL89 fonts`. The standard
generated file is checked in as `content/fonts/el89.fonts.el89font`.
Install it on the phone with **Settings → Display → Typography → Font → Install font pack**.
The pack writes the TTFs to `/data/Fonts`; the default bitmap fonts remain the fallback. A
family becomes available when its files are present. Replacing a family that is already in
the typeface cache takes effect after a restart.

Container: 160-byte header (`EL89FONT`, format 1, kind 1), 64-byte records
(key 48, width/height u16, format 1, data size u32), then the TTF bytes padded to 4 bytes.
The key is the future file name in `/data/Fonts`; no path components are accepted.
