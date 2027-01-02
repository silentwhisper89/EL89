# EL89

EL89 is an early-style EL71 interface and content fork of
[FW89](https://github.com/siemens-mobile-hacks/FW89) on the FW89 / 7cmOS base. It keeps the
desktop feel of the first EL89 builds, the 7cmOS launcher and the legacy
Typography/Selector/chrome, while taking current FW89 base updates. It is not a different
kernel or telephony stack: the fork changes the desktop and content layer, the default
packages, the Store and a few extras.

The current source tree is **API 0.106 / firmware 0.89.1** (413 SDK functions). The EL71 image
is 6,460,160 bytes (82.1 % of the firmware region).

- 0.89.1 makes Store “Update apps” check the app catalog, show external app updates and install them before checking release-managed apps.
- 0.89.0 checks for firmware and app updates in the background every 2 hours by default, shows **screenshots inside Store cards** and adds **SGOLD 132×176 / 130×130** theme targets.
- 0.88.9 adds **Flashlight** and **Screenshot** to Settings → Keyboard → Keys.
- 0.88.8 puts **EL89** in About phone and ships **Telegram 1.1** with the built-in
  Auto/Custom/Off proxy.
- 0.88.7 restores the legacy **Documents** and **Speed Dial** apps.
- 0.88.6 keeps themes, icon packs and fonts on the **memory card**.
- 0.88.5 adds theme and icon-pack previews to the **EL89 Store** and the separate EL89 Browser.
- 0.88.2 restored the **full legacy look** after the 0.88.0 sync to FW89 0.104.

The external application packages — **Telegram 1.1**, **NatICQ**, **FasoleyRadio**,
**ChatFX 2.7** and **EL89 Browser 0.1** — are separate `.pkg89` files and are **not** in
this repository. The release kits and the EL89 Store carry them. Agave Browser 1.17 and the
`icons` package are default packages; Documents and Speed Dial are built into the image.
See [EL89.md](EL89.md) for detailed release notes and API history, and [HANDOVER.md](HANDOVER.md)
for the current development handover.

The shared FW89 base documentation is under [doc/](doc/README.md). EL89's own release kit and
interface here target the EL71; the other boards of the FW89 base are described by FW89.

## Screenshots

All pictures are from the emulator. The first six are the original EL89 interface pictures:
the menu shots use the legacy menu packs, the status bar in them uses the Siemens SX1 pack, and
the Sky picture is an example user `.el89theme` theme. The last six show current 0.88.x
features; some of those were taken with the Russian interface.

| | | |
|---|---|---|
| ![S40v3 home](doc/screenshots/home.png)<br>S40v3 home | ![Classic menu pack](doc/screenshots/menu-classic.png)<br>Classic menu + SX1 status | ![Siemens SGOLD2 menu pack](doc/screenshots/menu-siemens.png)<br>Siemens SGOLD2 menu + SX1 status |
| ![Example theme pack](doc/screenshots/theme-sky.png)<br>Example `.el89theme` user theme | ![Typography](doc/screenshots/typography.png)<br>Typography: hinting choices | ![Icon packs](doc/screenshots/icon-packs.png)<br>Menu icon packs: S40v3, Classic, Siemens |
| ![EL89 Store themes](doc/screenshots/store-themes.png)<br>EL89 Store: theme catalog | ![Memory card install](doc/screenshots/card-storage.png)<br>Theme install: phone memory or memory card | ![Restored old apps](doc/screenshots/old-apps.png)<br>Documents and Speed Dial back in Extras |
| ![About phone](doc/screenshots/about-el89.png)<br>About phone says EL89 | ![Telegram proxy modes](doc/screenshots/telegram-proxy-modes.png)<br>Telegram 1.1: Auto / Custom / Off | ![Key actions](doc/screenshots/keys-actions.png)<br>Flashlight and Screenshot as key actions |

## Why EL89 is different from FW89

EL89 began from FW89 0.69 and was synced to FW89 0.104 in the 0.88.0 release. The base has
FW89's NuttX, telephony, calls, messages, media, Java, Bluetooth, USB and browser plumbing;
EL89 keeps updating that base and then keeps its own desktop and content layer on top.

- **Desktop and look.** The 7cmOS launcher and main menu, the early EL89 relief/panel style,
  the legacy menu, status and colour sets, the old Typography and Selector, and the full
  legacy look restored in 0.88.2. Upstream fixes are taken while this fork's interface stays.
- **Content packs.** `.el89theme`, `.7cscheme`, `.el89icons`, `.7cicons` and `.el89font` are
  EL89's content formats. Settings, Files and the Store install them; themes, icon packs and
  fonts can be kept on the phone or on the memory card.
- **The EL89 Store.** Its default URL is `https://whisper.obeytheobservers.ru/el89`, not
  FW89's store. At 0.89.0 it carries 5 apps, 11 converted themes and 18 icon packs with
  previews, plus system updates.
- **Default packages and apps.** Agave Browser 1.17 and the `icons` package are default app
  packages. EL89 Browser 0.1 is a separate HTTPS browser without JavaScript and does not
  replace Agave. The 0.85 Documents and Speed Dial apps are built in again.
- **Telegram 1.1.** The Telegram package adds **Proxy → Proxy mode** with **Auto (built-in)**,
  **Custom** and **Off**. Auto uses the `kwsN.tgcore.nw-sys.ru` WebSocket gateway and falls
  back to a direct Telegram connection; it starts no local SOCKS or WebSocket listener on the
  phone. Custom is the existing external SOCKS5/HTTP proxy; Off is direct. The gateway is a
  third-party plain-HTTP endpoint and does not hide the phone's IP address. The Telegram
  source is outside Git.
- **About phone and keys.** About phone names EL89, and Settings → Keyboard → Keys can run
  Flashlight and Screenshot from a key press or hold.

The generic phone table, upstream feature set and other boards belong to FW89; this repository
keeps their documentation under `doc/` and describes the fork-specific parts here.

## What is in EL89

- **Early EL89 interface.** The relief/panel style, the 7cmOS main menu/launcher, built-in
  colour schemes and the legacy Typography and Selector look. About phone shows EL89 and the
  release version.
- **Typography.** Text size, main/title/clock fonts, animations, grayscale/monochrome smoothing
  and TrueType hinting (Off/Light/Normal/Full). TTF families are installed as `.el89font` packs;
  the built-in bitmap fonts remain the fallback. User TTF slots live in
  `Settings → Appearance → Fonts`.
- **Themes.** `.el89theme` packs converted from Siemens `.sdt` files and 7cmOS `.7cscheme`
  colour schemes. A new `.7cscheme` is tried for 15 s and kept only with **Keep**; the Theme
  screen also has **Export theme**, **Theme information** and **Delete theme**; resetting
  settings returns to FW89 and keeps installed themes. Theme packs install to
  `/data/Themes/ID` or `/card/Themes/ID`; the small `.7cscheme` index stays in
  `/data/fw89var/settings/themes`.
- **Icon packs.** `.el89icons` menu/status packs and `.7cicons` application/system/status
  packs. The preinstalled `icons` package carries the free Tango, Fluent Emoji, Lucide and
  Pixelarticons sets. Pack lists preview the focused pack, including its fallback chain;
  `.7cicons` files can be opened from Files; user packs can be exported or deleted. The packs
  use `/data/fw89var/settings/icons` or `/card/Icons7`.
- **Memory card.** Themes, icon packs and fonts can be installed to and kept on the memory
  card (0.88.6); the installer asks **Phone memory** or **Memory card** when a card is
  mounted. Copies in `/data` take precedence over a card copy; installing the same item on the
  other storage moves it.
- **Keys.** Settings → Keyboard → Keys lists **Flashlight** and **Screenshot** for a key's
  press and hold, alongside the existing actions (0.88.9). The switcher's `*` screenshot and
  the Phone menu's Flashlight remain available.

## EL89 Store, apps and firmware updates

The Store opens from the Apps left softkey or **Extras → App store**. Its default URL is
`https://whisper.obeytheobservers.ru/el89`. It offers **Browse apps**, **Search**,
**Themes & icons**, **System updates** and **Settings**. The server is static, so **Upload
logs** is not implemented. At 0.88.9 the catalog has 5 apps, 11 converted themes and 18 icon
packs with previews.

The five external packages are distributed by the Store and the release kits, and their
sources are kept outside Git:

- **Telegram 1.1** — its built-in proxy is described above. Old `telegram.conf` proxy settings
  migrate: `proxy=0` → Off, an enabled custom host → Custom, otherwise Auto. API ID, API hash
  and the session stay in the app's files.
- **EL89 Browser 0.1** — a separate HTTPS browser without JavaScript; it does not replace
  Agave Browser 1.17.
- **ChatFX 2.7**, **NatICQ** and **FasoleyRadio** — the other Store apps.

Firmware updates are `.upd89` files: open one in **Files** and choose Install, or use the
Store's **System updates**. The updater writes the firmware and restarts, keeping installed
applications. The app catalog protocol is described in [doc/market.md](doc/market.md) and the
update format in [doc/updates.md](doc/updates.md). If a phone has an older Store URL saved,
reset it in **App store → Settings → Store URL**.

## Installing content

| Pack | Install | Where it appears |
| --- | --- | --- |
| `.el89icons` (menu) | Settings → Appearance → Icons → Apps → Options → Install from file | Icons / menu icon pack |
| `.el89icons` (status bar) | Settings → Appearance → Icons → Status → Options → Install from file, then choose it under Status bar → Icon set | Icon set |
| `.7cicons` (application icons) | Settings → Appearance → Icons → Apps → Options → Install from file | Icons / menu icon pack |
| `.7cicons` (system icons) | Settings → Appearance → Icons → System → Options → Install from file | System icons |
| `.7cicons` (status icons) | Settings → Appearance → Icons → Status → Options → Install from file | Icon set |
| `.el89font` | Settings → Appearance → Typography → Font → Install font pack | Font family list |
| `.7cscheme` | Settings → Appearance → Color scheme → Options → Install from file | Color scheme list (15 s trial; Keep) |
| `.el89theme` | Settings → Appearance → Color scheme → Options → Install from file | Color scheme list |

A `.7cicons` file can also be opened in **Files**: its information, install and selection use
the same installer. When a card is mounted, these installers offer **Phone memory** and
**Memory card**. The first-party `.el89icons` and font packs are in
[content/](content/README.md); the free `.7cicons` packs and their licences are in
[assets/icons/packs/](assets/icons/packs/README.md). Siemens `.sdt` themes and converted
theme packs remain user-supplied (the converter is in `tools/el89theme/`).

The menu and status packs have separate IDs and separate in-memory caches. The theme list
shows only the variants a `.7cscheme` defines, and a converted `.el89theme` pack is shown as
its fixed style. Theme information and Export theme are in the Color scheme screen; Delete
theme removes an installed user pack or a standalone `.7cscheme`. The Theme screen's reset
returns to FW89 while keeping installed themes.

## Build

Use the ARM GNU Toolchain 14.2.1, the Python venv and the FW89 setup in this tree:

```sh
git submodule update --init --recursive
python3 -m venv .venv
.venv/bin/pip install -r tools/requirements.txt
export PATH="$HOME/arm-gnu-toolchain-14.2.rel1-x86_64-arm-none-eabi/bin:$PATH"
export FW89_FULLFLASH_EL71=/path/to/your/EL71_FULLFLASH.bin
.venv/bin/python tools/fw89.py build --board el71
```

The EL89 kit and update images are made from that build with `tools/kit.py` or
`tools/docker-kit.sh`; see [doc/development.md](doc/development.md). **No stock EL71 fullflash
or built base image is included in this repository**; use your own dump. Like FW89, EL89 is
tested primarily in the pmb887x-emu emulator; read [doc/install.md](doc/install.md), keep a
full backup and treat a real-phone install as experimental.

## Tools

- `tools/el89icons/` — the two Windows Forms icon-pack builders, their source, resources and
  `build-legacy.py`, which creates the `.el89icons` packs from the retained artwork.
- `tools/el89icons/EL89IconPackTool.exe` — menu icon-pack builder; `EL89StatusPackTool.exe` —
  status icon-pack builder.
- `tools/el89theme/` — the Windows Forms `.sdt` → `.el89theme` converter (`EL89ThemeTool.exe`,
  source and build script next to it) and `el89theme.py`.
- `tools/el89fonts/` — the Windows Forms `.el89font` builder (`EL89FontTool.exe`) and
  `el89fontpack.py`.
- `tools/icon7/build-builtin.py` — regenerates the list of the image's built-in `.7cicons`
  pack IDs from `assets/icons/packs/builtin/`.
- `tools/el89theme/el89theme.py` converts a Siemens `.sdt` file; the Python pack builders use
  only the standard library (the theme converter needs Python 3 and Pillow where it reads
  images). The Windows builders need Windows and .NET Framework 4.x `csc.exe`.

## Licensing and credits

The source is MIT-licensed; see [LICENSE](LICENSE) and the per-component notices in
[THIRD_PARTY.md](THIRD_PARTY.md). FreeType is used under the FreeType License. The five
external application packages, the Store's converted theme packs and the user-supplied `.sdt`
themes are not part of this repository. The first-party `.el89icons` packs and the font pack
are in [content/](content/README.md); the free `.7cicons` packs and their licences are in
[assets/icons/packs/](assets/icons/packs/README.md). Siemens `.sdt` themes and converted theme
packs remain user-supplied.

Contributors are listed in [CONTRIBUTORS.md](CONTRIBUTORS.md), including the upstream **FW89
contributors** and the **7cmOS** authors (perk11, dm468).
