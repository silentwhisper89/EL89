# EL89

EL89 is an early-style EL71 interface and content system on the **FW89 / 7cmOS** base. It keeps
the stock desktop feel of the first EL89 builds, adds external content packs and restores a
real typography screen.

The current source tree is **API 0.84 / firmware 0.84.0** (361 SDK functions). The EL71 image
is 7 184 668 bytes (91.4 % of the firmware region). The three old applications
(NatICQ, FasoleyRadio and Telegram) are separate `.pkg89` packages and are **not** part of
this repository; they are distributed by the project author.

See [EL89.md](EL89.md) for the fork notes and API history, and
[HANDOVER.md](HANDOVER.md) for the current development handover.

## What is in the base

- Early EL89 relief/panel style, the 7cmOS main menu/launcher, built-in schemes and the
  S40v3 default icon set. Built-in Siemens/S40/status icon sets remain compiled fallbacks.
- External `.el89icons` packs:
  - main menu: 12 slots, 40×40 and 28×28 RGB565A8, S40v3 fallback;
  - status bar: 2 themes × 5 signal levels and 2 themes × 3 battery colours × 11 levels,
    S40v3 fallback.
- A separate **Typography** screen: text size, main font, title font, clock font, animations,
  grayscale/monochrome smoothing and real TrueType hinting (Off/Light/Normal/Full).
- TTF families are no longer embedded in the firmware. They are installed as `.el89font`
  packs into `/data/Fonts`; the built-in bitmap fonts remain the fallback.
- Siemens `.sdt` themes can be converted to `.el89theme` packs: palette, wallpaper, app body,
  header, status bar, softkey bar and selection backgrounds. The converter is in
  `tools/el89theme/`; the runtime loads packs from `/data/Themes`.

## Installing content

| Pack | Install | Where it appears |
| --- | --- | --- |
| `.el89icons` (menu) | Settings → Display → Icons, or Main menu → Options → Settings → Menu icon pack | Icons / Menu icon pack |
| `.el89icons` (status bar) | Settings → Display → Status bar → Icon set → Install icon pack | Icon set |
| `.el89font` | Settings → Display → Typography → Font → Install font pack | Font family list |
| `.el89theme` | Settings → Display → Theme → Install theme pack | Theme list |

The menu and status packs have separate ids and separate in-memory caches. Font packs install
the seven TTF files under `/data/Fonts`. Theme packs extract to `/data/Themes/<user-id>/` and
the regular user-theme list picks them up. Content packs are supplied separately; this
repository contains their builders, not the third-party `.sdt` themes.

## Tools

- `tools/el89icons/` — the two Windows Forms icon-pack builders, plus their S40 resources.
  They are C# applications built against **.NET Framework 4.x** (yes, still).
- `tools/el89fonts/el89fontpack.py` — builds a `.el89font` from the UI TTF files.
- `tools/el89theme/el89theme.py` — converts a Siemens `.sdt` to an `.el89theme` pack.

Both Python tools need Python 3 with Pillow. The icon builders need Windows and the .NET
Framework 4.x `csc.exe`; prebuilt EXEs and build scripts live in `tools/el89icons/`.

## Build

Use the ARM GNU Toolchain 14.2.1, the Python venv and the upstream FW89 setup:

```sh
git submodule update --init --recursive
python3 -m venv .venv
.venv/bin/pip install -r tools/requirements.txt
export PATH="$HOME/arm-gnu-toolchain-14.2.rel1-x86_64-arm-none-eabi/bin:$PATH"
export FW89_FULLFLASH_EL71=/path/to/your/EL71_FULLFLASH.bin
.venv/bin/python tools/fw89.py build --board el71
```

The first build downloads the pinned FreeType 2.14 source package from the Ubuntu archive
(`third_party/freetype`). See [doc/development.md](doc/development.md) and [EL89.md](EL89.md)
for the full emulator/firmware workflow. **No stock EL71 fullflash or built base image is
included in this repository**; you need your own dump of your phone.

## Licensing and credits

The source is MIT-licensed; see [LICENSE](LICENSE) and the per-component notices in
[THIRD_PARTY.md](THIRD_PARTY.md). FreeType is used under the FreeType License. The uploaded
`.sdt` themes, converted theme packs and the three application packages are not part of this
repository. The built-in icon sets are the upstream FW89 sets; the new external icon, font
and theme content is distributed separately.

Contributors are listed in [CONTRIBUTORS.md](CONTRIBUTORS.md), including the upstream
**FW89 contributors** and the **7cmOS** authors (perk11, dm468).
