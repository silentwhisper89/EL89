# 7cmOS-compatible icon packs

The four free 7cmOS-compatible icon sets used by EL89 are vendored here as ready `.7cicons` files:

| Set | Version | Licence | Groups |
|---|---|---|---|
| Tango Icon Theme | 0.8.90 | Public domain | application, system |
| Fluent Emoji (flat) | `1ffb34c` | MIT | application |
| Lucide | 1.96.0 | ISC (Feather icons MIT) | application, system, status bar |
| Pixelarticons | 2.4.2 | MIT | application, system, status bar |

The files are `builtin/fw89.<set>.<group>.7cicons`; EL89 now consumes all three groups. They are
generated from the upstream FW89 `assets/icons/packs/packs.toml` and its committed sheets. The
complete SVG sources, the sprite sheets and `tools/ui/icon_packs.py` are in the FW89 repository.
The `LICENSE` and `PROVENANCE` files beside each set record the exact upstream packages.

The nine packs are files of the default **icons** package, installed by the board image as
`/app/share/icons/fw89.*.7cicons`; the firmware keeps only their ids in
`ui/theme/icon7_builtin.c`, so a pack with one of those ids cannot be replaced or deleted by a
file. `tools/icon7/build-builtin.py` regenerates the id list. Installed user packs live in
`/data/Icons7`; a firmware-only update without the package still uses old `/data/Icons7` copies
of the built-in ids.
