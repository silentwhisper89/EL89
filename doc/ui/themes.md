# Colour schemes

EL89 uses the 7cmOS `.7cscheme` colour-scheme format with 7cmOS Theme Engine 2.0's full
token vocabulary: 19 root colours plus 178 semantic tokens. The token data is 7cmOS's
`doc/ui/themes/tokens.json` (MIT), resolved through the same fallback chains. A scheme can set
any token; the early EL89 look is kept by four built-in overrides (`header.background`,
`menu.icon`, `menu.selection.foreground`, `menu.selection.icon`). The 19 roots remain for older
screens and follow their associated tokens (`surface.primary` for `bg`, `text.primary` for
`text`, and so on). Unknown names are reported in the Theme information screen.

## Using them

**Settings → Display → Theme** lists the built-in schemes, the installed `.7cscheme` files
and the `.el89theme` packs. The bottom rows are **Import theme**, **Install theme pack**,
**Delete theme**, **Export theme** and **Theme information**.

- **Trial:** an imported or selected user scheme (also an `.el89theme` pack) is shown for 15
  seconds. *Keep* saves it; timeout, *Cancel* and END put the previous scheme back. The
  countdown is on the trial screen itself, so even an unreadable scheme can be cancelled.
- **New version of the scheme in use:** the file is held in RAM and replaces the installed
  file only on *Keep*. *Cancel* leaves the old file and selection unchanged. A restart
  during a trial also returns to the previous saved scheme.
- **Installed copy:** a new imported scheme goes to `/data/Shared/Downloads/<id>.7cscheme`;
  an existing same-id scheme keeps its current data or card path when it is updated. An
  `.el89theme` pack's file is `/data/Themes/<id>/theme.7cscheme` or
  `/card/Themes/<id>/theme.7cscheme`. A same-id file left on the card does not shadow an
  installed copy.
- **Export** writes the original file, unknown tokens included, as `<id>.7cscheme` to a
  chosen folder; an existing name gets a `-1`, `-2`, ... suffix.
- **Theme information** shows the name, description, author, version, licence, available
  variants, parent, ID and warnings for unknown tokens or low primary-text contrast.
- **Delete** removes an installed scheme or pack. Deleting the scheme in use applies FW89
  first.
- **Settings → Reset settings** applies FW89's scheme and leaves installed themes.
- Only the variants a file actually provides are listed: a dark-only scheme has one row,
  and an `.el89theme` pack has one fixed-style row.

## Built-in schemes

The built-in list has FW89's own look plus the 13 7cmOS colour schemes. The source names are
`fw89`, `mint`, `blue`, `violet`, `amber`, `nordic_mint`, `graphite`, `siemens_ice`,
`benq_silver`, `walkman`, `nokia_ocean`, `amber_terminal`, `bordeaux` and `high_contrast`.
The `ui_palette` table has a dark and a light entry for each of them, with all 19 roots and 178
tokens resolved.

## The file

UTF-8 JSON, at most 64 KiB:

```json
{
  "schema_version": 1,
  "id": "user.terra",
  "name": "Terra",
  "version": "1.0",
  "author": "FW89",
  "license": "MIT",
  "description": "Clay and sand.",
  "inherits": "builtin.nordic_mint",
  "common": { "accent.muted": "#D6ECDB" },
  "variants": {
    "dark": { "text.primary": "#F5EBDD" },
    "light": { "text.primary": "#2E2117" }
  }
}
```

- `id` is `user.` followed by lower-case letters, digits, `-`, `.` or `_`; at most 47 bytes.
- `name` and `version` are required; `author`, `license` and `description` are optional.
- `inherits` is a built-in scheme name (with or without the `builtin.` prefix); an absent
  value or `builtin.base` means `nordic_mint`.
- `common` and each variant map tokens to `#RRGGBB` or `#RRGGBBAA`; at least one of `dark`
  and `light` must exist. The old root names (`bg`, `surface`, `text`, `accent`, ...) are
  accepted as aliases too.
- Unknown tokens are skipped in the palette but counted for the information screen.

## Implementation

| Part | Where |
| --- | --- |
| Parsing, full token resolution, installed list, metadata, export, contrast | `ui/theme/user_theme.c` |
| Scheme selection, trial timer, install/update logic, delete/reset | `ui/theme/theme.c` |
| Built-in manager API (internal, not in the public API table) | `sdk/include/fw89/system/theme.h` |
| Public selection/import API | `sdk/include/fw89/theme.h` |
| Settings screens and trial/information screens | `apps/settings/settings.c` |
| Root colours, 7cmOS token fallbacks and generated palettes | `doc/ui/tokens.json`, `doc/ui/themes/tokens.json`, `tools/ui/gen_theme.py` |
| Windows `.sdt` → `.el89theme` converter | `tools/el89theme/` |

The public API remains 0.85 with 364 functions. The installed list holds at most 32 user
entries (standalone schemes and packs together).

## Known limits

- The token resolver is complete, but some tokens are not drawn by the early EL89 screens
  (for example terminal ANSI colours and most of the player and dialer tokens). The surfaces,
  header, status bar, soft bar, list, menu, dialog and input widgets use their component
  tokens.
- Opening a `.7cscheme` directly from Files and a pre-install details screen are not
  implemented. The Settings file picker and the trial screen are the installer.
- Theme preview is the 15 s trial; there are no separate preview pages.
