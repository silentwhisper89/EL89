# EL89 handover

This is the public, sanitized handover for the EL89 base and its content-pack tooling. The
private working log contains local test paths, phone identifiers and app-package notes and is
not committed. The separate applications (ChatFX, NatICQ, FasoleyRadio, Telegram and the
EL89 Browser) are `.pkg89` packages and are not part of this repository.

## Current state

- The current 0.88.x tree is documented in [EL89.md](EL89.md): firmware 0.88.9 with Agave Browser 1.17, the EL89 update store and its
  theme/icon-pack catalogs, API 0.106, 413 public SDK functions, with the old
  `.el89theme`/`.el89icons`/`.el89font` engines and the old Typography/Selector/chrome restored.
  Themes, icon packs and fonts can be installed to and kept on the memory card (0.88.6); the
  legacy Documents and Speed Dial from 0.85 are built into the image again (0.88.7); About phone
  names EL89 and the kit/Store ship Telegram 1.1 with the built-in Auto/Custom/Off proxy
  (0.88.8); Flashlight and Screenshot are keyboard Keys actions (0.88.9).
- The detailed sections below are the 0.87.0 base handover; the pack formats, content tooling
  and legacy engine notes are kept here, while the current UI integration is in EL89.md.
- Old `.pkg89` packages: NatICQ and FasoleyRadio are 0.81, built against API 0.81; API
  changes since then are additive. The Telegram package is rebuilt for 0.85 with its
  Storage setting.
- Base binaries/fullflash are not in the repository: they contain stock firmware data and
  are built locally from the owner's EL71 backup.
- The release kit and local Store carry the separate EL89 Browser 0.1 package (HTTPS, no
  JavaScript) and ChatFX 2.7; their sources and packages stay outside Git.

## Build

- ARM GNU Toolchain 14.2.1 (`arm-none-eabi`), Python venv and the upstream FW89 build setup.
- Put the ARM GNU Toolchain 14.2.1 first on `PATH` for NuttX as well as the userland. Without it,
  NuttX falls back to the system `arm-none-eabi-gcc` 10.3.1 while the userland still uses 14.2.1;
  the image compiles but does not boot. The `PATH` export below must be in the same shell as the
  build.
- The first build downloads the pinned FreeType 2.14 Ubuntu source package from
  `security.ubuntu.com`; subsequent builds use the cached tarballs under
  `build/<board>/cmake/freetype/dist`.
- `FW89_FULLFLASH_EL71` must point at a stock EL71 fullflash; no stock flash is bundled.
- `third_party/siegsm` may be dirty during development and must not be committed.
- Add submodules with `git submodule update --init --recursive` on a fresh clone.
- The `.upd89` updater pins `third_party/sieffs` at `f749e27`; NuttX patch
  `0017-sieffs-extents.patch` and the updater build are part of the image. `tools/fw89.py`
  builds `os/updater` before the UI.

```sh
export PATH="$HOME/arm-gnu-toolchain-14.2.rel1-x86_64-arm-none-eabi/bin:$PATH"
export FW89_FULLFLASH_EL71=/path/to/EL71_FULLFLASH.bin
.venv/bin/python tools/fw89.py build --board el71
.venv/bin/python tools/fw89.py flash --board el71 --out build/el71/flash-test.bin
```

## Base features

### Icons

- `.el89icons` is a flat little-endian container: 160-byte header (magic `EL89ICON`) and 64-byte
  records with RGB565A8 data. Kind 1 is the 12-slot main menu (40×40 and 28×28, S40v3 full
  keys); kind 2 is the status bar (`sig.<theme>.<level>` and `bat.<theme>.<color>.<level>`,
  76 images).
- Files live in `/data/Icons/<id>.el89icons`. Menu and status packs have separate limits,
  lists and RAM caches (up to 32 packs, 128 icons each, 512 KiB per file). Duplicate IDs are
  rejected across kinds.
- Menu selection is separate from the general app-icon selection. Status selection is stored
  as an index in the `ui-statusbar` setting; this is a known limitation when an installed pack
  with a lower sorted ID shifts an external entry.
- The two Windows builders are C# WinForms apps built against **.NET Framework 4.x**
  (`tools/el89icons/`). They start from the S40v3 base; C65 and the Siemens menu sets are not
  used as tool bases.
- The base's default **icons** package carries the nine `.7cicons` packs of four free sets
  (Tango, Fluent Emoji, Lucide and Pixelarticons; their application, system and status-bar
  groups) under `/app/share/icons`; S40v3 is linked in the image. The legacy `.el89icons` tables
  are retained in the UI
  source and `tools/el89icons/build-legacy.py` exports them as packs: `el89.classic.menu`,
  `el89.siemens.menu`, `el89.status.sx1`, `el89.status.nokia`, `el89.status.sony`,
  `el89.status.7cmos` and `el89.status.sgold2`. The generated `.el89icons` set remains the
  release content; the firmware itself contains no other `.el89icons` set.
- Old menu selections (`builtin.classic`, `builtin.menu-siemens`) map to the replacement
  pack ids; the old `builtin.glyph` maps to S40v3. The status-bar setting has a schema stamp
  so an old six-pack index is not read as an external-pack index; old built-in status
  selections fall back to S40v3 once.
- The external menu/status pack support is in `ui/theme/icon_pack.c`; the public entry point
  is `fw89_icon_theme_install(group, path)`. The Windows tools and resources are under
  `tools/el89icons/`.
- 7cmOS-compatible `.7cicons` packs are read by `ui/theme/icon7_pack.c` (schema 1/2,
  ZIP/PNG, monochrome, 2-12 frame animations) and managed in `ui/theme/icon7.c`; installed
  files live in `/data/Icons7/<id>.7cicons`. The app lists use the existing
  `fw89_icon_theme_*` API; `ui/theme/icon_theme.c` adds the raw/semantic key candidates.
  The launcher plays application-icon frame animations on focus.
- The nine free packs are files of the default `icons` package, built from
  `assets/icons/packs/builtin/` by the UI's package rule; the stub library
  (`ui/theme/icons_package.c`) exports `fw89_icons` and tells the UI when its files are ready.
  The firmware keeps only their ids in `ui/theme/icon7_builtin.c`, generated by
  `tools/icon7/build-builtin.py`: Tango apps+system, Fluent Emoji apps, Lucide
  apps+system+status and Pixelarticons apps+system+status. The ids cannot be replaced or
  removed by a file (`icon7_install_group`/`icon7_remove_group` return `-EPERM`). `icon7.c`
  scans `/app/share/icons` (the package) before `/data/Icons7`; an old `/data` copy of an id is
  used only when the package is absent. `ui/theme/icon_package.c` pins the package library as a
  fifth store pin (`FW89_STORE_PINS` 5), drops decoded pictures, rescans the packs and rebuilds
  the screens after a store write. The icons package is part of the image's default packages
  and is preinstalled in the base fullflash's apps area by `fw89.py flash`.
- All three `.7cicons` groups are consumed. System packs list under `FW89_SYSTEM_ICONS` (the
  S40v3 glyph default is the first row) and replace `ui_icon` glyphs with `system.<name>`
  pictures; status packs join the legacy status list under `FW89_STATUS_ICONS` and
  `ui_status_icon` draws `status.<name>` pictures in the status bar. Selecting a 7c status pack
  resets the legacy signal/battery art to S40v3. `icon7.c` scans every group,
  `ui/theme/icon7_names.inc` maps the 88 `FW89_ICON_*` names to 7cmOS keys, and Settings →
  Display → Icons → System icons and Display → Status bar → Icon set are list screens.
- Pack fallback: `icon7.c` keeps the manifest's `fallback` id in its metadata.
  `icon7_image_group` and `icon7_animation_group` follow installed same-group packs and stop at
  a 7cmOS `builtin.*` id; a still picture in the pack stops the animation fallback. The final
  fallback remains S40v3 for applications and the system glyph/legacy status art for the other
  groups. Installation checks that a non-builtin fallback is installed, of the same group, and
  not cyclic; a missing fallback returns `-ENOENT` and a cycle `-ELOOP`. `struct icon7_animation`
  carries the mono flag of the pack that supplied the animation, and system pack images may now
  be chosen up to 64 px (`icon_label_size`).
- The `/data` filesystem's `rename` does not replace an existing file (`errno` EEXIST), so
  `icon7.c`'s `replace_file()` unlinks the destination before renaming. User-pack replacement
  uses it; the image's packs are package files now and are no longer copied into `/data`.
- Icon-pack preview: `ui/theme/icon_preview.c` builds a strip under a pack list. Settings calls
  the new public `fw89_icon_theme_preview(screen, group, row_fn)` (API 0.86) after `fw89_list()`;
  the list reserves the strip's height, `ui_icon_preview_follow()` waits 120 ms after the focus
  rests, then one callback decodes and draws the focused pack's icons with the same fallback
  chain. The app, system and status lists use it. The old system/status sheets are now the
  `system-icons` and `status-icons` screens.
- Pack information and options: the pack list screens use **Options** (left softkey) for the
  focused row: Install, Information, Export, and Delete for a user pack. The new public calls
  `fw89_icon_theme_file_info`, `fw89_icon_theme_info`, `fw89_icon_theme_export` and
  `fw89_icon_theme_builtin` (API 0.86) read the manifest, export a file without overwriting, and
  identify built-in ids. Files opens a `.7cicons` through Settings' `icons:PATH` argument; its
  details screen installs and selects the pack and refuses a built-in id. Errors map to specific
  toasts; the pack info prints author, version, licence, fallback and picture/animation counts.

### Fonts and typography

- TTF families are external. The seven files are installed to `/data/Fonts` by a `.el89font`
  pack: `roboto-400.ttf`, `roboto-600.ttf`, `opensans-400.ttf`, `opensans-600.ttf`,
  `ubuntu-400.ttf`, `ubuntu-700.ttf`, `siemens.ttf`.
- Without the font pack the typeface falls back to the generated bitmap fonts; the UI stays
  usable. The font screen shows the installed family count and has an "Install font pack"
  row.
- `tools/el89fonts/el89fontpack.py` builds a pack from the files in `assets/fonts/ui`;
  `tools/el89fonts/EL89FontTool.exe` is the .NET Framework 4.x Windows builder that can load
  a pack, replace individual slots or fill a folder and save a new pack.
- Typography live-options: text size (small/normal/large), main family, title family, clock
  family, animations, grayscale/monochrome smoothing and FreeType hinting
  (Off/Light/Normal/Full).
- Legacy options (no hinting + grayscale) use LVGL TinyTTF; hinting or monochrome smoothing
  uses FreeType through the old `font_render`/`font_lvgl` bridge. FreeType 2.14 is linked into
  the UI from `third_party/freetype`; it is built with the Ubuntu subpixel patches.
- The UI thread stack is 32 KiB. At 16 KiB, FreeType hinting with monochrome smoothing
  overflowed the stack on the emulator (vsprintf/memcpy data abort). Do not lower it without
  retesting hinting.
- Public APIs added for this: title/clock family, text size, smoothing, hinting,
  `fw89_font_pack_install`, `fw89_font_available`, and the animations switch. The API count is
  now 369 (364 in 0.86.2, 361 in 0.84).
- Font files are loaded from `/data/Fonts` into a small RAM cache; installed files work as
  soon as the family is selected. Replacing a family that is already in the cache takes effect
  after a restart (there is no uninstall UI).
- Settings → Display → Typography contains the screen. The animations switch is stored in
  `ui-animation`; it gates boot/charging/marquee/cursor/related motion. The test harness
  `noanim` flag still wins.

### Theme packs

- Tool: `tools/el89theme/el89theme.py` (Python 3 + Pillow). It reads a Siemens `.sdt` ZIP
  (config.spc roles, SkinScheme.col, images) and writes an `.el89theme` file.
- Container: 160-byte header (magic `EL89THEM`) and 64-byte records. Formats: 1 = opaque
  RGB565, 2 = RGB565A8, 3 = UTF-8 text. Keys: `theme.7cscheme`, `wallpaper`, `body`,
  `header`, `statusbar`, `softbar`, `selection1`, `selection2`, `selection3`.
- Installed packs extract to `/data/Themes/<user-id>/` or `/card/Themes/<user-id>/`; the user
  theme scanner looks for `<dir>/theme.7cscheme`, so the existing theme list picks them up.
  Install row: Settings → Display → Theme → Install theme pack, then Phone memory or
  Memory card. Delete row: Settings → Display → Theme → Delete theme (installed packs and
  standalone `.7cscheme` files). `fw89_theme_pack_install_to`, `fw89_theme_user_count` and
  `fw89_theme_user_delete` are the public calls.
- Runtime: `ui/theme/theme_pack.c` loads the images when that user theme is selected.
  Screen backgrounds use the pack body or wallpaper; chrome bars use their images; focused
  rows use the A8 selection images, and their text is black or white chosen from the image
  average so dark bars do not get black text.
- The converter derives the 19 root colours from the 60-entry colour table (the first three
  lines are file headers). Primary text is chosen for contrast against the body image; chrome
  images and an outline keep text readable. Accent foreground is contrast-checked against the
  accent and selection; focused-row text on a pack is chosen from the selection image at
  runtime as above. The converter uses the file stem as a display name when multiple `.sdt`
  files carry the same Title (three of the supplied Vista themes do).
- The `.sdt` files and converted theme packs are not committed; they are third-party artwork.
  The first-party icon and font packs are in `content/`; README screenshots are in
  `doc/screenshots/`.
  A converted pack is a fixed style, so the Theme list shows it once. Standalone `.7cscheme`
  themes show only the variants they provide.
- Known approximation: the current UI uses one root text colour for menu and chrome, so the
  stock Siemens per-bar text colours are not reproduced exactly; the outline makes the chosen
  colour readable. Per-bar text colours remain open work.
- The `.7cscheme` manager (0.86.1) is in `sdk/include/fw89/system/theme.h`,
  `ui/theme/theme.c`, `ui/theme/user_theme.c` and `apps/settings/settings.c`: 15 s trial with
  Keep/Cancel/END, timeout and restart rollback, a new version of the scheme in use held in
  RAM until Keep, byte-identical export, metadata/unknown/low-contrast information, variant-
  aware theme rows, delete-in-use resetting to FW89, and Settings → Reset settings applying
  FW89 while keeping installed themes. Installed `/data` copies take precedence over same-id
  card files, and installed files can be replaced on the data and card filesystems.
- Full token resolver (current tree): 7cmOS Theme Engine 2.0's `doc/ui/themes/tokens.json`
  (178 tokens) is imported. `tools/ui/gen_theme.py` emits the 19 roots plus 178 tokens,
  `token_fallbacks` (the four early-look tokens fall back to their EL89 roots), `root_tokens`
  and a 197-colour `ui_palette` for all 28 built-in variants. `ui/theme/user_theme.c` accepts both semantic
  tokens and the old root names and resolves through the 7cmOS fallback chains; four built-in
  overrides keep the early look (`header.background=bar`, `menu.icon=accent`,
  `menu.selection.foreground=onAccent`, `menu.selection.icon=onAccent`). `ui/theme/theme.c`
  uses the full palette; `relief()` classifies the new selection/panel tokens so the glossy
  selection and bar gradients stay. The core header, status bar, soft bar, list, menu, dialog
  and input widgets use their component tokens. The old `theme_aliases.h` token-to-root table
  is gone. Public API is 0.86 with 369 functions (the preview, pack details/export and built-in
  calls were added).

### Equalizer headroom

- `services/audiod/src/pipeline.c` keeps the Q15 pre-gain table for the built-in presets
  (bass 15496, treble 15493, vocal 20796, rock 19516, pop 17676, jazz 21894, classical
  19482), measured as the highest response over 32/44.1/48 kHz plus 0.5 dB. Custom gains
  use the sum of their positive gains plus 0.5 dB. Flat bypasses the pre-gain.
- The software pipeline scales the input before the filters. The direct DSP path folds the
  same factor into the gain passed to the DSP, which the core applies before EQ.
- `audiod.unit` and `audiod.render` pass; their EQ measurements subtract the preset headroom
  before comparing the band shapes.

### Firmware updates and App Store (0.86.0)

- `.upd89`: `lib/upd89` parses, `os/updater` writes; `platform/power/update.c` and
  `services/powerd` handle the shutdown/update request; `ui/sdk/update.c` provides the
  prompt. Files opens `.upd89` files and the App Store's System updates uses it. The
  `third_party/sieffs` pin is `f749e27`; NuttX patch `0017-sieffs-extents.patch` is applied.
  Emulator test: `test/emu/update_test.py --board el71 --case data` passes.
- App Store: `apps/market/market.c` with `sdk/src/download.c`, the `fw89/system/` catalog,
  download, fetch and url helpers, temporary installs in `sdk/src/store.c` and the strict
  `ui/theme/json.c`. It opens from the Apps left softkey and from **Extras → App store**.
  The host is `https://fw89-store.siepatch.dev`. The development environment could not
  resolve the host, so browsing, downloading and installing from the live catalog were not
  tested; the app opens to Browse apps/Search/System updates, and the updater path was
  tested separately.
- 0.86.2: the catalog request includes the phone's SDK (`sdk=0.85`); the package builder writes
  `sdk-min`/`sdk-max`. Save shows the folder, DNS failure reports "No such host", and a
  screenshot preview waits until the store is in front. The updater program is compressed in the
  image (size plus raw deflate) and inflated into RAM at the handover.

## Version history

- 0.81: separate Selector style and Status bar screens; six built-in status sets; firmware
  version reporting fixed.
- 0.82: `.el89icons` menu packs, S40v3 base and the first Windows builder; API table 346.
- 0.83: `.el89icons` status packs (kind 2) and the second Windows builder; still 346
  functions. The 0.83 base image was 7 803 164 bytes.
- 0.84: external TTF font packs, FreeType hinting, typography screen, animations
  switch, 32 KiB UI stack, Siemens `.el89theme` converter/runtime, and the built-in icon
  reduction to S40v3. API table 361. The final base image is 6 422 812 bytes (81.7 %).
- 0.85: theme packs install to phone memory or the memory card and user themes can be
  deleted from Settings; API table 364. The final base image is 6 426 916 bytes (81.7 %).
- 0.85.1: theme packs show as one fixed entry in the Theme list; focus text on a pack
  selection image is chosen black or white from the image. No API change (still 364
  functions); the image remains 6 426 916 bytes (81.7 %).
- 0.85.2: the equalizer applies recalculated headroom (preset table and the sum
  of positive custom gains) so boosted presets do not clip; flat stays bit-exact. The
  headroom is applied in the software pipeline and folded into the direct DSP gain. No API
  change. Host EQ tests pass.
- 0.85.3: the main menu opens Gallery instead of Pictures; the Pictures viewer
  stays available from Gallery and Files. No API change (still 364 functions); the image
  remains 6 426 916 bytes (81.7 %).
- 0.85.4: the launcher focus motion from the old branch is restored, with the old profiles
  and speed, gated by the global Animations switch and the launcher Animate icons setting.
  Multi-frame icon sequences were still unported in that release. No API change.
- 0.86.0: FW89's `.upd89` updater and App Store, plus `.7cicons` application icon
  packs with focus frame animations and four built-in application packs. The `.upd89`
  update test passes. No public API change (364 functions, API 0.85). Image: 6 689 108 bytes.
- 0.86.1: completed the `.7cscheme` manager described above; image 6 697 300 bytes (85.2 %).
  No public API change.
- 0.86.2: App Store SDK-compatible version selection and package SDK limits, the
  directly applicable App Store fixes, and the compressed updater program. No public API change.
- 0.87.0: public API 0.86 (369 functions), the focused-pack preview, the icon-group list
  screens, pack information/options, opening a `.7cicons` from Files, and the icons package
  split. Image: 6 553 948 bytes (83.3 %).

## Tests done in the emulator

- Menu and status packs: install from card, list, select, active artwork, S40 fallback,
  simultaneous menu+status external packs; C# default pack generation and installation.
- Fonts: direct `/data/Fonts` test, `.el89font` installation from card, font-family selection,
  screenshot checks for Ubuntu/Roboto/other families.
- Hinting: FreeType Off/Light/Normal/Full setting UI, Normal, monochrome smoothing; confirmed
  that FreeType is used for non-legacy options. The 16 KiB stack crash was reproduced and fixed
  by the 32 KiB stack.
- Themes: converted Sky pack, installed from card, selected in the theme list, background and
  chrome/selection images visible, theme selection and installed pack survive a warm reset.
- 0.85 themes: installed the Sky pack to `/card/Themes`, verified the Theme list and the card
  files; installed it again to check replacement; deleted the user theme from Settings and
  confirmed it disappeared from the list. The installer validates the pack from memory and
  leaves no temporary file.
- 0.85 Telegram package: built against SDK 0.85, installed from a test image and launched the
  setup screen. The setup **Storage** row opens the cache/download selection; both folders
  can be switched independently between phone memory and the memory card, and the choice
  survived a warm restart.
- 0.85.1 themes: with all 11 converted packs on the card, the Theme list showed 42 rows
  (28 built-in rows, one row per pack, and the three actions); 1374_Windows_Vi had white
  focus text on its dark blue bar and Coming Spring had black text on its light bar. The
  Display row showed a pack name without a Dark/Light suffix. Adding the standalone Terra
  `.7cscheme` made 44 rows, keeping its Dark and Light rows.
- 0.85.2 audio: `test_audiod.c` passes with the headroom trim, and `audiod.render` passes
  with the preset table; the custom-gain check uses the boost-sum headroom.
- 0.85.3 menu: the main menu Gallery entry received focus as "Gallery" and opened
  `gallery`; the old `pictures` viewer remains available from Gallery and Files.
- 0.85.4 animation: with the global Animations switch on, moving focus ran the icon
  animation: captured frames differed from the rest pose in the selected icon region until
  the profile finished.
- 0.86.0 icons: on a fresh debug image with no card, the four free application packs appeared
  in Menu icon pack (they are the built-in `.7cicons` files written to `/data/Icons7`).
  Tango and the test Shapes pack were installed from the card through the launcher picker
  and selected; absent keys fell back to S40v3. Lucide (monochrome) used the accent and
  selection colours. The Shapes settings animation was captured as growing frames at 40 px.
- 0.86.0 App Store and updater: the App Store opens and shows Browse apps, Search and System
  updates. `test/emu/update_test.py --board el71 --case data` passes (the update wrote two
  blocks, the phone restarted into the new firmware and the untouched flash regions stayed
  intact). The live App Store host was not reachable, so online browsing/download was not
  tested.
- 0.86.1 theme manager (emulator): imported Terra V1 from the card, saw the 15 s trial and
  canceled it; imported again and kept it; the trial countdown and timeout rollback worked;
  selecting a user row and Keep made it current. Importing Terra V2 canceled back to Version
  1.0 and kept to Version 2.0 (the new file replaced only on Keep); Export wrote a
  byte-identical `user.terra.7cscheme`; Information showed author, version, licence,
  variants, parent and unknown tokens. A deliberately unreadable scheme showed the
  low-contrast warning. Reset settings returned to FW89 with the installed theme still
  listed; Delete removed it. The Theme list showed one row for a dark-only scheme.
- 0.86.2: `test/emu/update_test.py --board el71 --case data` passes with the compressed updater
  (2 of 28 blocks). `test/emu/market_test.py` passes. Opening Browse with the host unresolved
  reports `ui: error No such host`. A package built with `--sdk-min 0.85 --sdk-max 0.90` shows
  both limits in `fw89pkg.py info`; reversed limits are refused. The live catalog remains
  unreachable, so the server's version choice was not observed.
- 0.87.0 icon pack management (emulator): Options showed the focused pack's information and
  exported a built-in app pack to the card; a user system pack and a user app pack were deleted;
  Files opened a valid `.7cicons`, installed it into the system group and returned to Files. A
  pack with a missing fallback showed its details and the "Install the fallback icon pack first"
  toast; a file borrowing a built-in id showed the built-in note and no Install action.
- 0.87.0 icons package (emulator): the base flash was built with default packages and carried
  `icons.pkg89`; the Icons and System icons lists showed the package's packs with an empty
  `/data`, and a new firmware on an older flash used the old `/data/Icons7` copies. Installing
  `icons.pkg89` from Files into an image without it made the packs appear after the store
  write; the serial log showed the pinned library open and the UI reload. Installing an
  unrelated package (shout) closed and reopened the library and reloaded the UI without losing
  the packs.
- 0.84 icon reduction: the test image linked only S40v3; generated Classic and Siemens
  SGOLD2 menu packs and the Siemens SX1 status pack were installed from card and selected;
  their artwork and the S40 fallback worked. A warm reset kept both selections. The final
  image shrank from 7 184 668 to 6 422 812 bytes.
- Persistence: font/text-size/title/clock/smoothing/animations settings survived a warm reset
  in an earlier test image.
- Not yet rechecked on the final 0.87.0 image: the NatICQ and FasoleyRadio 0.81 packages and
  the Telegram 0.85 package; no handset test for 0.87.0. The packages are API-additive, but a
  smoke test on a real phone is still recommended.

## Known gaps / next steps

- The base includes S40v3 and the default `icons` package's nine `.7cicons` packs (four free
  sets, all the application, system and status-bar groups they provide); the other legacy
  `.el89icons` tables remain in the source because `build-legacy.py` uses them to regenerate
  packs. The generated
  `.el89icons` packs are checked in at `content/icons/`; the standard font pack is
  `content/fonts/`.
- Application `.7cicons` frame animations, pack fallback chains, the built-in application,
  system and status-bar packs (now the default `icons` package's files with its pinned library),
  the focused-pack preview, the System icons / Icon set list screens, pack
  information/options/export/delete, and opening a `.7cicons` file in Files are ported. The
  newer image-layout/fixed-slot work, the icons package's `large.icons` file (EL89's own hero
  icons remain font glyphs), and opening a `.7cscheme` from Files with the pre-install details
  screen remain open work. The `.7cscheme` manager screens are ported and the full 7cmOS token
  resolver is in use.
- The App Store host could not be resolved in the development environment, so online
  catalog, package downloads and in-store system updates were not tested. The App Store UI
  and the `.upd89` updater were verified separately.
- Theme conversion is available as the Python/Pillow CLI and as the .NET Framework 4.x
  Windows Forms `tools/el89theme/EL89ThemeTool.exe` (batch mode included). Theme preview is
  the 15 s trial; there are no separate preview pages.
- Font packs remain data packs with no uninstall UI; theme packs can now be deleted from
  Settings. The app packages are distributed separately.
- 0.87.0 contains the LVGL long-word fix, the full theme-token resolver, the expanded
  `.7cicons` support (all groups, fallback chains, built-in packs, focused-pack preview, pack
  information/options/export/delete and Files import), the icons package split with its store
  pin, and the new public API 0.86 calls. Still not merged: newer FW89's image-layout/slot
  restructure, the icons package's `large.icons` file, and the large SGOLD/Bluetooth/FFmpeg work.
  The remaining gaps above are unchanged.
- Full handover includes private development notes; only this sanitized version is public.
