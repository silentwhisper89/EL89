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

EL89 embeds the nine packs as C arrays in `ui/theme/icon7_builtin.c`. On first use it writes any
missing file into `/data/Icons7`; from there they behave like installed `.7cicons` packs.
`tools/icon7/build-builtin.py` regenerates the C file from the files in `builtin/`.
