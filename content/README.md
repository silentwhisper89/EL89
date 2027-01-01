# EL89 content packs

These are the first-party `.el89icons` and font packs. The firmware image links S40v3 plus
the four free `.7cicons` application packs; the other legacy sets are installed from the
memory card as `.el89icons` packs.

## Icon packs

`icons/` contains the seven sets exported from the retained legacy UI artwork:

- `el89.classic.menu.el89icons` — 7cmOS Classic main-menu icons (72 images: 12 slots, both
  sizes plus the folder aliases used by the launcher);
- `el89.siemens.menu.el89icons` — Siemens SGOLD2 main-menu icons (64 images, 32 keys);
- `el89.status.sx1.el89icons`, `el89.status.nokia.el89icons`, `el89.status.sony.el89icons`,
  `el89.status.7cmos.el89icons`, `el89.status.sgold2.el89icons` — five status-bar sets
  (76 images each: 10 signal levels and 66 battery levels).

Copy a pack to the memory card and install it from **Settings → Appearance → Icons**, by
opening the pack in **Files**, or from **Main menu → Options → Settings → Menu icon pack** for
menu packs, and from **Settings → Appearance → Status bar → Icon set → Install icon pack** for
status packs. Missing images use the S40v3 fallback. The same files can be regenerated from
source with:

```sh
python3 tools/el89icons/build-legacy.py build/el89icons-legacy
```

`icons/manifest.json` records the generator's image counts and byte sizes. The packs are
built from the legacy artwork that is still kept in `ui/theme/` for this exporter; that
artwork is not linked into the firmware.

## 7cmOS icon packs

The four free application packs (Tango, Fluent Emoji, Lucide, Pixelarticons) are embedded in
the image from [`assets/icons/packs/`](../assets/icons/packs/README.md). The raw app `.7cicons`
files and their licences are there too. They are application-icon packs only; the
system-icons and status-bar groups of the format are not consumed yet.

## Font pack

`fonts/el89.fonts.el89font` is the standard 0.84 pack (982 888 bytes, seven TTF files). Install it
from **Settings → Appearance → Typography → Font → Install font pack** or by opening it in
**Files**. Without it the bitmap fonts remain the fallback. `tools/el89fonts/EL89FontTool.exe` is the Windows pack builder
and `tools/el89fonts/el89fontpack.py` is the Python CLI; both rebuild the standard pack from
`assets/fonts/ui`.

## Theme packs

The repository does not ship third-party Siemens `.sdt` files or converted `.el89theme`
packs. Use `tools/el89theme/el89theme.py` with themes you are allowed to convert, then
install the result from **Settings → Appearance → Color scheme → Options → Install from file**
or by opening it in **Files**. The converter is Python 3 + Pillow.

## Colour scheme files

7cmOS `.7cscheme` files are installed with **Settings → Display → Theme → Import theme**.
A user scheme (or theme pack) is trialled for 15 s; Keep saves the choice, while Cancel, END
or timeout restores the previous scheme. A new version of the scheme in use is held in RAM
and replaces its file only on Keep. **Export theme** writes the original file to a chosen
folder; **Theme information** lists the metadata, unknown tokens and a low-contrast warning.
The built-in schemes, including the 13 7cmOS schemes, are part of the firmware; **Reset
settings** returns to FW89 and leaves installed schemes in place.

The checksums for the included files are in [SHA256SUMS.txt](SHA256SUMS.txt).
