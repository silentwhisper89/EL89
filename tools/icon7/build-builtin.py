#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Regenerate ui/theme/icon7_builtin.c from the packs in assets/icons/packs/builtin/."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PACKS = [
    ('fw89.tango.apps', 'fw89.tango.apps.7cicons'),
    ('fw89.tango.system', 'fw89.tango.system.7cicons'),
    ('fw89.fluent-emoji.apps', 'fw89.fluent-emoji.apps.7cicons'),
    ('fw89.lucide.apps', 'fw89.lucide.apps.7cicons'),
    ('fw89.lucide.system', 'fw89.lucide.system.7cicons'),
    ('fw89.lucide.status', 'fw89.lucide.status.7cicons'),
    ('fw89.pixelarticons.apps', 'fw89.pixelarticons.apps.7cicons'),
    ('fw89.pixelarticons.system', 'fw89.pixelarticons.system.7cicons'),
    ('fw89.pixelarticons.status', 'fw89.pixelarticons.status.7cicons'),
]
lines = [
    '/* SPDX-License-Identifier: MIT */',
    '/* Generated from the free icon packs (Tango, Fluent Emoji, Lucide, Pixelarticons). */',
    '#include "ui/icon7_builtin.h"',
    '',
]
names = []
for i, (ident, filename) in enumerate(PACKS):
    data = (ROOT / 'assets/icons/packs/builtin' / filename).read_bytes()
    sym = f'icon7_{i}'
    names.append((ident, sym))
    lines.append(f'static const uint8_t {sym}[] = {{')
    for off in range(0, len(data), 16):
        chunk = data[off:off + 16]
        lines.append('\t' + ','.join(f'0x{b:02x}' for b in chunk) + ',')
    lines.append('};')
    lines.append('')
lines.append('const struct icon7_default icon7_defaults[] = {')
for ident, sym in names:
    lines.append(f'\t{{"{ident}", {sym}, sizeof({sym})}},')
lines.append('\t{NULL, NULL, 0},')
lines.append('};')
lines.append('')
(ROOT / 'ui/theme/icon7_builtin.c').write_text('\n'.join(lines))
print(f'{ROOT / "ui/theme/icon7_builtin.c"}: {(ROOT / "ui/theme/icon7_builtin.c").stat().st_size} bytes')
