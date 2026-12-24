# Theme packs

The 0.85 source tree (firmware 0.85.1) does not include third-party Siemens `.sdt` themes or
converted `.el89theme` packs. The base's theme list works with built-in color schemes, user
`.7cscheme` files from `/card`, and theme packs installed from phone memory or the memory
card.

To convert a Siemens `.sdt` ZIP you own or are allowed to use, use either the Windows GUI
`tools/el89theme/EL89ThemeTool.exe` (.NET Framework 4.x) or the Python command line:

```sh
python3 tools/el89theme/el89theme.py out/ path/to/themes/*.sdt
```

Install a generated pack from **Settings → Display → Theme → Install theme pack** and choose
**Phone memory** or **Memory card**. The Theme screen's **Delete theme** row removes an
installed pack and its files, or a standalone `.7cscheme`; user files are not migrated or
deleted automatically. A converted pack appears once as a fixed theme; standalone
`.7cscheme` files with Dark/Light variants keep both rows.
