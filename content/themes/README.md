# Theme packs

The 0.84 repository does not include third-party Siemens `.sdt` themes or converted
`.el89theme` packs. The base's theme list works with built-in color schemes, user
`.7cscheme` files from `/card`, and theme packs installed from a memory card.

To convert a Siemens `.sdt` ZIP you own or are allowed to use:

```sh
python3 tools/el89theme/el89theme.py out/ path/to/themes/*.sdt
```

Install a generated pack from **Settings → Display → Theme → Install theme pack**.
