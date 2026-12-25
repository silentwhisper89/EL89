# 7cmOS-compatible icon packs

The four free icon sets used by FW89 are vendored here as ready `.7cicons` files for the
EL89 image:

| Set | Version | Licence | Pack |
|---|---|---|---|
| Tango Icon Theme | 0.8.90 | Public domain | `builtin/fw89.tango.apps.7cicons` |
| Fluent Emoji (flat) | `1ffb34c` | MIT | `builtin/fw89.fluent-emoji.apps.7cicons` |
| Lucide | 1.96.0 | ISC (Feather icons MIT) | `builtin/fw89.lucide.apps.7cicons` |
| Pixelarticons | 2.4.2 | MIT | `builtin/fw89.pixelarticons.apps.7cicons` |

These files are the **application-icons** groups only. EL89 supports that group; the
system-icons and status-bar groups from the same upstream sets are not yet consumed by
its UI. The complete SVG sources, the sprite sheets and the `tools/ui/icon_packs.py`
generator are in the FW89 repository. The `LICENSE` and `PROVENANCE` files beside each
set record the exact upstream packages.

EL89 embeds the four packs as C arrays in `ui/theme/icon7_builtin.c`. On first use it
writes any missing file into `/data/Icons7`; from there they behave like any installed
`.7cicons` pack. `tools/icon7/build-builtin.py` regenerates the C file from the files in
`builtin/`.
