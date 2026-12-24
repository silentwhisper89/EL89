# EL89 icon pack tools

Two small Windows WinForms utilities for `.el89icons` packages: the main-menu editor and the
status-bar editor. Both start from the built-in **S40v3** set stock icons and let you replace
slots. The packages use RGB565A8 with an alpha channel, so PNG transparency is kept. Neither
tool uses the Siemens menu packs.

## Build and run

Requirements: Windows with .NET Framework 4.x (`csc.exe` is in
`C:\Windows\Microsoft.NET\Framework64\v4.0.30319`). These are C# WinForms utilities
built against .NET Framework 4.x; prebuilt `EL89IconPackTool.exe` and
`EL89StatusPackTool.exe` are next to the sources, and the build scripts rebuild them.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\el89icons\build.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File tools\el89icons\build-status.ps1
```

Run `EL89IconPackTool.exe` for the main menu or `EL89StatusPackTool.exe` for the status bar.

## Legacy packaged sets

The 0.84 firmware links only S40v3. The former compiled Classic and Siemens SGOLD2 menu
artwork and the Siemens SX1, Nokia Classic, Sony Ericsson Classic, 7cmOS Legacy and Siemens
SGOLD2 status artwork remain in `ui/theme/` as the source for installable packs:

```sh
python3 tools/el89icons/build-legacy.py build/el89icons-legacy
```

This writes `el89.classic.menu`, `el89.siemens.menu`, `el89.status.sx1`,
`el89.status.nokia`, `el89.status.sony`, `el89.status.7cmos` and
`el89.status.sgold2` `.el89icons` files plus a manifest. The generated set is also checked
in under `content/icons/`. It uses only the Python 3
standard library; the two Windows builders above remain the .NET Framework 4.x utilities.
The generated packs install through the normal icon-pack rows and use S40v3 for missing
keys.
Each executable is a single file; the S40 base PNGs are embedded as resources. The
`resources` and `status-resources` folders are only needed to rebuild them. The base icons were
extracted from `ui/theme/launcher_packs.c` (menu) and `ui/theme/status_icons.c` (status),
from the S40v3 stock set, not from the Siemens/SGOLD2 packs.

## Using the main-menu tool

- The 12 cards show the S40 defaults. **Заменить…** or dragging an image onto the large preview
  replaces a slot. Images are center-cropped to a square and resized to 40 and 28 pixels.
- **S40** resets one slot; **Вернуть все S40** resets all slots.
- Pack id must have the form `el89.name` (lowercase Latin letters, digits, `.`, `_`, `-`; up to
  31 bytes). The name is a UTF-8 title up to 95 bytes.
- **Сохранить .el89icons…** writes the package. On the phone, copy it to the memory card, then:
  - **Settings → Display → Icons → Install icon pack** (the pack then appears in that list and
    in the launcher's menu icon list), or
  - **Main menu → Options → Settings → Menu icon pack → Install icon pack**.
- To use it as the launcher icon set, choose it in **Main menu → Options → Settings → Menu
  icon pack**; for the general app-icon setting use **Settings → Display → Icons**.
- Missing slots in a hand-made pack fall back to the built-in S40v3 icon. Packs built by this
  tool contain all 12 slots.

## Package format (`.el89icons`)

Little-endian flat file:

| Part | Size | Contents |
|---|---:|---|
| header | 160 | magic `EL89ICON`, format 1, kind (`1` menu / `2` status bar), id 32 B, UTF-8 name 96 B, version 16 B, icon count u16, reserved u16 |
| record | 64 | key 48 B, width u16, height u16, format u8 (`1` = RGB565A8), reserved, u16 pad, data size u32, reserved u32 |
| data | size | RGB565 plane (`width*height*2`), then A8 plane (`width*height`), padded to 4 bytes |

The 12 keys are the full keys already used by the S40 pack:

`menu.installed`, `app.org.7cmos.sms`, `app.org.7cmos.browser`, `app.org.7cmos.camera`,
`app.org.7cmos.music`, `app.org.7cmos.files`, `menu.organizer`, `menu.games`,
`menu.extras`, `app.org.7cmos.settings`, `app.org.7cmos.pictures`,
`app.org.7cmos.calculator`.

Packages are copied to `/data/Icons/<id>.el89icons` by the phone. The file name and the id
inside it must agree. A selected pack is loaded from `/data/Icons`; S40v3 remains the compiled
fallback for every key that the pack omits.

## Using the status-bar tool

`EL89StatusPackTool.exe` starts from the S40v3 status-bar art:

- signal: 2 themes (dark/light) × 5 levels; keys `sig.<theme>.<level>`;
- battery: 2 themes × 3 colors (normal, low ≤20%, critical ≤10%) × 11 levels; keys
  `bat.<theme>.<color>.<level>`.

The tabs show the stock images; **Заменить…** replaces the selected image and fits it to the
stock image's dimensions, **S40** restores it. Save with a pack id like
`el89.status.custom` (kind 2). Install on the phone via
**Settings → Display → Status bar → Icon set → Install icon pack**. A status pack appears in
the Icon set list; missing keys fall back to the stock S40v3 status art. Menu and status packs
have separate ids and separate in-memory caches. The app menu and status-bar selections are
independent in the launcher, as before.
