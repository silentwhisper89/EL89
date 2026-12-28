#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Generates the UI theme constants from the approved design tokens (doc/ui/tokens.json, D21).

  tools/ui/gen_theme.py (--board el71|s75|s68 | --density compact|regular) --out DIR

Writes DIR/ui_tokens.h for one density, the one whose "board" (or "boards") has the given board:
  - UI_DENSITY, the screen size, and every size of the density (bars, rows, icons, spacing,
    radii, tile, covers, boot image, scroll bar, progress bar, segment gap, type sizes and
    lines) as UI_* macros;
  - enum ui_color: the 19 root colours of doc/ui/tokens.json "color", then the 178 semantic
    tokens of 7cmOS Theme Engine 2.0 (doc/ui/themes/tokens.json) in the order of their names;
  - the colour tables: roots, token names and fallbacks, the built-in palettes with every token
    resolved, and the small set of EL89 look overrides;
  - the motion timings as UI_MOTION_*.
ui/theme/ reads only this file; no colour or size is written in the UI code.
"""

import argparse
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# 7cmOS's semantic tokens that EL89 draws in its own first look instead of the 7cmOS fallback.
# The EL89 fallback of each is its old root, so a file that sets that root still changes it;
# setting the token itself always wins.
EL89_OVERRIDES = {
    'header.background': 'bar',
    'menu.icon': 'accent',
    'menu.selection.foreground': 'onAccent',
    'menu.selection.icon': 'onAccent',
}

# A root's associated token: a .7cscheme sets the token to change the old root too.
ROOT_TOKENS = {
    'bg': 'surface.primary', 'surface': 'surface.secondary', 'raised': 'surface.raised',
    'text': 'text.primary', 'text2': 'text.secondary', 'text3': 'text.tertiary',
    'accent': 'accent.primary', 'onAccent': 'accent.foreground',
    'accentSoft': 'accent.muted', 'line': 'border.primary',
    'ok': 'semantic.success', 'warn': 'semantic.warning', 'danger': 'semantic.error',
}

NO_COLOR = 0xFF


def macro(*parts):
    return 'UI_' + '_'.join(re.sub(r'([a-z])([A-Z])', r'\1_\2', p).upper() for p in parts)


def color(name):
    return macro('c', name.replace('.', '_'))


def argb(hexstr):
    h = hexstr.lstrip('#')
    a = int(h[6:8], 16) if len(h) == 8 else 0xFF
    return f'0x{a:02X}{h[0:6].upper()}'


def resolve(name, theme_roots, aliases):
    """The colour of a token in a built-in theme, or the root's own colour."""
    if name in theme_roots:
        return theme_roots[name]
    if name in EL89_OVERRIDES:
        target = EL89_OVERRIDES[name]
        if target.startswith('#'):
            return target
        return resolve(target, theme_roots, aliases)
    if name not in aliases:
        raise SystemExit(f'unknown token fallback {name!r}')
    value = aliases[name]
    if value.startswith('#'):
        return value
    return resolve(value, theme_roots, aliases)


def tables(roots, tokens, aliases, themes):
    names = sorted(aliases)
    out = []
    out += ['#ifdef UI_THEME_TABLES', f'#define NO_COLOR {NO_COLOR}', '']
    out += ['static const char *const root_names[UI_C_ROOTS] = {']
    out += [f'\t"{r}",' for r in roots]
    out += ['};', '', 'static const char *const token_names[UI_C_COUNT - UI_C_ROOTS] = {']
    out += [f'\t"{n}",' for n in names]
    out += ['};', '', '/* The colour a token without a value of its own takes. */',
            'static const uint8_t token_fallbacks[UI_C_COUNT - UI_C_ROOTS] = {']
    for n in names:
        value = EL89_OVERRIDES.get(n, aliases[n])
        if value.startswith('#'):
            out.append(f'\tNO_COLOR, /* {n}: fixed */')
        elif value in roots:
            out.append(f'\t{color(value)}, /* {n} */')
        elif value in aliases:
            out.append(f'\t{color(value)}, /* {n} */')
        else:
            raise SystemExit(f'token {n} falls back to unknown {value!r}')
    out += ['};', '', '/* The token a root follows when a file sets it. */',
            'static const uint8_t root_tokens[UI_C_ROOTS] = {']
    for r in roots:
        t = ROOT_TOKENS.get(r)
        out.append(f'\t{color(t) if t else "NO_COLOR"}, /* {r} */')
    out += ['};', '']
    out += ['static const uint32_t ui_palette[UI_THEME_COUNT][UI_C_COUNT] = {']
    for t in themes:
        r = themes[t]
        vals = [argb(r[x]) for x in roots]
        vals += [argb(resolve(n, r, aliases)) for n in names]
        out.append('\t{' + ', '.join(vals) + f'}}, /* {t} */')
    out += ['};', '#endif', '']
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    g = p.add_mutually_exclusive_group(required=True)
    g.add_argument('--board')
    g.add_argument('--density', choices=['compact', 'regular'])
    p.add_argument('--tokens', type=Path, default=ROOT / 'doc/ui/tokens.json')
    p.add_argument('--out', type=Path, required=True)
    a = p.parse_args()
    tok = json.loads(a.tokens.read_text())
    aliases = json.loads((ROOT / 'doc/ui/themes/tokens.json').read_text())
    if a.board:
        names = [n for n, d in tok['density'].items() if a.board in [d['board'], *d.get('boards', [])]]
        if not names:
            raise SystemExit(f'gen_theme: no density for board {a.board} in {a.tokens}')
        name = names[0]
    else:
        name = a.density
    d = tok['density'][name]

    out = ['/* Generated by tools/ui/gen_theme.py from doc/ui/tokens.json and '
           'doc/ui/themes/tokens.json; do not edit. */',
           '#pragma once', '', '#include <stdint.h>', '',
           f'#define UI_DENSITY "{name}"',
           f'#define UI_DENSITY_COMPACT {1 if name == "compact" else 0}',
           f'#define UI_SCREEN_W {d["screen"]["width"]}',
           f'#define UI_SCREEN_H {d["screen"]["height"]}']
    for key in ('space', 'radius', 'icon', 'bar', 'row', 'cover'):
        for k, v in d[key].items():
            out.append(f'#define {macro(key, k)} {v}')
    for k, v in d['type'].items():
        out.append(f'#define {macro("type", k, "size")} {v["size"]}')
        out.append(f'#define {macro("type", k, "line")} {v["line"]}')
    for key in ('pad', 'tile', 'bootImage', 'scrollbar', 'progress', 'segmentGap'):
        out.append(f'#define {macro(key)} {d[key]}')
    out.append('')
    for k, v in tok['motion'].items():
        out.append(f'#define {macro("motion", k)} {v}')
    out.append('')

    colors = list(tok['color']['dark'])
    themes = list(tok['color'])
    out.append('enum ui_theme_id {')
    out += [f'\t{macro("theme", t)} = {i},' for i, t in enumerate(themes)]
    out += [f'\tUI_THEME_COUNT = {len(themes)},', '};', '', 'enum ui_color {']
    out += [f'\t{macro("c", c)} = {i},' for i, c in enumerate(colors)]
    out += [f'\tUI_C_ROOTS = {len(colors)},']
    token_names = sorted(aliases)
    out += [f'\t{color(n)} = {len(colors) + i},' for i, n in enumerate(token_names)]
    out += [f'\tUI_C_COUNT = {len(colors) + len(token_names)},', '};', '']
    default = themes.index(tok['meta']['defaultTheme'])
    out.append(f'#define UI_THEME_DEFAULT {default}')
    out += tables(colors, token_names, aliases, tok['color'])
    a.out.mkdir(parents=True, exist_ok=True)
    (a.out / 'ui_tokens.h').write_text('\n'.join(out))


if __name__ == '__main__':
    main()
