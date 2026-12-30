# EL89 S40 icon packs

`el89.s40base.7cicons` and `el89.classic.menu.7cicons` are the legacy EL89 menu icon
packs converted to the 7cmOS `.7cicons` format:

- `el89.s40base` is the 12-icon S40v3 base set (`s40base.el89icons`), with its old
  `app.org.7cmos.*` keys and aliases for the app ids FW89 0.104 uses (`messages`,
  `agave`, `gallery`, `calendar`, `apps`, `j2me`, `shortcuts`). Its fallback is
  `el89.classic.menu`.
- `el89.classic.menu` is the Classic menu set (`el89.classic.menu.el89icons`), with
  aliases such as `messages`, `market`, `simmenu`, `speeddial`, `archives` and
  `telegram`/`naticq`. Its fallback is `fw89.tango.apps`.

Both packs carry sizes 12 through 40 and use the RGB565A8 artwork of the legacy packs. The
EL89 firmware's icons package bundles them and sets `el89.s40base` as the default application
icon pack, so the fallback chain is S40v3, then Classic, then Tango for icons neither old set
has. The format is described in [doc/ui/icon-packs.md](../../../../doc/ui/icon-packs.md).

The legacy `.el89icons` runtime reader, the `.el89icons` status packs and the old pack tools
are not part of the 0.88.0 firmware; they remain in EL89 0.87.0. The icon artwork and the old
pack metadata are from the EL89 legacy pack set and are labelled as Siemens S40v3/S40 stock
in the manifests.
