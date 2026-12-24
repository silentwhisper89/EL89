# EL89 icon pack tool

A small Windows WinForms utility that builds `.el89icons` packages for EL89. It starts from the
built-in **S40v3** main-menu set (12 icons) and lets you replace any slot with your own image.
The package keeps 40×40 and 28×28 versions of every icon, with an RGB565A8 alpha channel.
It does not contain or use the Siemens menu packs.

## Build and run

Requirements: Windows with .NET Framework 4.x (`csc.exe` is in
`C:\Windows\Microsoft.NET\Framework64\v4.0.30319`).

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\el89icons\build.ps1
```

Run `EL89IconPackTool.exe`. The executable is a single file; the 24 S40 base PNGs are embedded
as resources. The `resources` folder is only needed to rebuild it. The base icons were extracted
from `ui/theme/launcher_packs.c` (the `s40v3` pack), not from the Siemens/SGOLD2 packs.

## Using the tool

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
| header | 160 | magic `EL89ICON`, format 1, kind 1, id 32 B, UTF-8 name 96 B, version 16 B, icon count u16, reserved u16 |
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

## Status-bar packs

The same container can later carry status-bar image groups (kind 2), but the status-bar editor
and runtime loader are the second stage. This tool currently edits the main-menu group only.
