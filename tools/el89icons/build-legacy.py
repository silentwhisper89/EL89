#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Build .el89icons packs for the legacy compiled icon sets.

The 0.84 firmware image links only S40v3.  The old Classic/Siemens menu artwork and
SX1/Nokia/Sony/7cmOS/SGOLD2 status artwork are kept in the UI source as reference and
converted to installable packs by this script.

    python3 tools/el89icons/build-legacy.py [OUTDIR]

The output directory defaults to build/el89icons-legacy.  No third-party libraries are
needed; the PNG/TTF tools are separate.
"""
from pathlib import Path
import argparse
import json
import re
import struct

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'ui/theme'

MENU = [
    ('el89.classic.menu', 'Classic', 'classic'),
    ('el89.siemens.menu', 'Siemens SGOLD2', 'siemens'),
]

STATUS = [
    (0, 'el89.status.sx1', 'Siemens SX1'),
    (1, 'el89.status.nokia', 'Nokia Classic'),
    (2, 'el89.status.sony', 'Sony Ericsson Classic'),
    (3, 'el89.status.7cmos', '7cmOS Legacy'),
    (4, 'el89.status.sgold2', 'Siemens SGOLD2'),
]


def fixed(b, n):
    b = b[:n - 1] if len(b) >= n else b
    return b + bytes(n - len(b))


def parse_array(text, name):
    m = re.search(r'static const uint8_t ' + re.escape(name) + r'\[\][^{]*=\s*\{(.*?)\};', text, re.S)
    if not m:
        raise SystemExit('array not found: ' + name)
    return bytes(int(x) for x in re.findall(r'\d+', m.group(1)))


def parse_desc(text, name):
    m = re.search(r'static const lv_image_dsc_t ' + re.escape(name) +
                  r'\s*=\s*\{\.header = \{\.magic = LV_IMAGE_HEADER_MAGIC, \.cf = LV_COLOR_FORMAT_RGB565A8, '
                  r'\.w = (\d+), \.h = (\d+), \.stride = (\d+)\}, \.data_size = sizeof\((px_\w+)\), '
                  r'\.data = (px_\w+)\};', text)
    if not m:
        raise SystemExit('descriptor not found: ' + name)
    w, h, stride, _, arr = m.groups()
    data = parse_array(text, arr)
    need = int(w) * int(h) * 3
    if len(data) != need:
        raise SystemExit(f'{name}: data {len(data)} != image {need} ({w}x{h})')
    return int(w), int(h), data


def menu_table(text, name):
    m = re.search(r'static const struct launcher_pack_row ' + name + r'\[\] = \{(.*?)\n\};', text, re.S)
    if not m:
        raise SystemExit('table not found: ' + name)
    return re.findall(r'\{"([^"]+)", \{&(\w+), &(\w+)\}\}', m.group(1))


def build_pack(path, kind, pack_id, name, version, entries):
    buf = bytearray()
    buf += b'EL89ICON'
    buf += struct.pack('<HH', 1, kind)
    buf += fixed(pack_id.encode('ascii'), 32)
    buf += fixed(name.encode('utf-8'), 96)
    buf += fixed(version.encode('ascii'), 16)
    buf += struct.pack('<HH', len(entries), 0)
    assert len(buf) == 160, len(buf)
    for key, w, h, data in entries:
        kb = key.encode('ascii')
        if len(kb) > 47:
            raise SystemExit('key too long: ' + key)
        buf += fixed(kb, 48)
        buf += struct.pack('<HHBxHII', w, h, 1, 0, len(data), 0)
        buf += data
        buf += b'\0' * ((-len(data)) & 3)
    path.write_bytes(buf)
    return len(buf), len(entries)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('outdir', nargs='?', type=Path, default=ROOT / 'build/el89icons-legacy')
    args = ap.parse_args()
    args.outdir.mkdir(parents=True, exist_ok=True)
    manifest = {}

    launcher_text = (SRC / 'launcher_packs.c').read_text(encoding='utf-8', errors='replace')
    entries = []
    for key, a, b in menu_table(launcher_text, 'siemens_apps'):
        for desc in (a, b):
            w, h, data = parse_desc(launcher_text, desc)
            entries.append((key, w, h, data))
    size, count = build_pack(args.outdir / 'el89.siemens.menu.el89icons', 1,
                             'el89.siemens.menu', 'Siemens SGOLD2', '1.0', entries)
    manifest['el89.siemens.menu'] = {'kind': 1, 'images': count, 'bytes': size}

    icons_text = (SRC / 'launcher_icons.c').read_text(encoding='utf-8', errors='replace')
    classic = {}
    for cid, small, big in re.findall(
            r'if \(!strcmp\(id,"([^"]+)"\)\) return compact \? &(\w+) : &(\w+);', icons_text):
        classic[cid] = (small, big)
    folder_alias = {
        'menu.organizer': 'calendar',
        'menu.installed': 'package',
        'menu.games': 'games',
        'menu.extras': 'extras',
        'menu.folder': 'files',
    }
    entries = []
    for cid in sorted(classic):
        for key in ('app.org.7cmos.' + cid,):
            for desc in classic[cid]:
                w, h, data = parse_desc(icons_text, desc)
                entries.append((key, w, h, data))
    for key, cid in folder_alias.items():
        for desc in classic[cid]:
            w, h, data = parse_desc(icons_text, desc)
            entries.append((key, w, h, data))
    size, count = build_pack(args.outdir / 'el89.classic.menu.el89icons', 1,
                             'el89.classic.menu', 'Classic', '1.0', entries)
    manifest['el89.classic.menu'] = {'kind': 1, 'images': count, 'bytes': size}

    status_text = (SRC / 'status_icons.c').read_text(encoding='utf-8', errors='replace')

    def find_array(name):
        m = re.search(r'static const lv_image_dsc_t \*const ' + name + r'[^=]*=\s*', status_text)
        if not m:
            raise SystemExit('status array not found: ' + name)
        rest = status_text[m.end():]
        depth = 0
        started = False
        for i, ch in enumerate(rest):
            if ch == '{':
                depth += 1
                started = True
            elif ch == '}':
                depth -= 1
                if started and depth == 0:
                    return rest[:i + 1]
        raise SystemExit('unclosed: ' + name)

    def parse(s, i=0):
        while i < len(s) and s[i] in ' \t\r\n,':
            i += 1
        if s[i] == '{':
            i += 1
            out = []
            while True:
                while i < len(s) and s[i] in ' \t\r\n,':
                    i += 1
                if s[i] == '}':
                    return out, i + 1
                v, i = parse(s, i)
                out.append(v)
        start = i
        while i < len(s) and s[i] not in ' \t\r\n,}':
            i += 1
        return s[start:i], i

    def tok(v):
        return v[1:] if isinstance(v, str) and v.startswith('&') else v

    aliases = {}
    for a, b in re.findall(r'^#define\s+(\w+)\s+(\w+)\s*$', status_text, re.M):
        aliases[a] = b

    def resolve(name):
        while name in aliases:
            name = aliases[name]
        return name

    signals = parse(find_array('status_signals'))[0]
    batteries = parse(find_array('status_batteries'))[0]
    s40_signals = parse(find_array('status_s40'))[0]

    for pack, pack_id, label in STATUS:
        entries = []
        for light in range(2):
            for level in range(5):
                raw = signals[pack][light][level] if pack < len(signals) else 'NULL'
                if raw == 'NULL':
                    raw = s40_signals[light][level]
                w, h, data = parse_desc(status_text, resolve(tok(raw)))
                entries.append((f'sig.{light}.{level}', w, h, data))
        for light in range(2):
            for color in range(3):
                for level in range(11):
                    raw = batteries[pack][light][color][level]
                    if raw == 'NULL':
                        continue
                    w, h, data = parse_desc(status_text, resolve(tok(raw)))
                    entries.append((f'bat.{light}.{color}.{level}', w, h, data))
        size, count = build_pack(args.outdir / (pack_id + '.el89icons'), 2, pack_id, label, '1.0', entries)
        manifest[pack_id] = {'kind': 2, 'images': count, 'bytes': size}

    (args.outdir / 'manifest.json').write_text(json.dumps(manifest, indent=2), encoding='utf-8')
    for pid, info in manifest.items():
        print(f'{pid}: {info["images"]} images, {info["bytes"]} bytes')


if __name__ == '__main__':
    main()
