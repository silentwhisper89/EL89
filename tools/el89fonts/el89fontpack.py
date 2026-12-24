#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Build an .el89font pack from the seven UI TTF files.

  el89fontpack.py ROOT OUT [--id ID] [--name NAME] [--version VERSION]

The known file names are the ones the EL89 typeface reads from /data/Fonts:
roboto-400.ttf, roboto-600.ttf, opensans-400.ttf, opensans-600.ttf,
ubuntu-400.ttf, ubuntu-700.ttf, siemens.ttf.
"""
import argparse
import struct
from pathlib import Path

KEYS = [
    'roboto-400.ttf', 'roboto-600.ttf',
    'opensans-400.ttf', 'opensans-600.ttf',
    'ubuntu-400.ttf', 'ubuntu-700.ttf',
    'siemens.ttf',
]
HEADER = 160
ENTRY = 64


def text(value, size):
    data = value.encode('utf-8')
    if len(data) >= size:
        raise SystemExit(f'{value!r} does not fit in {size} bytes')
    return data + b'\0' * (size - len(data))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('root', type=Path)
    ap.add_argument('out', type=Path)
    ap.add_argument('--id', default='el89.fonts')
    ap.add_argument('--name', default='EL89 fonts')
    ap.add_argument('--version', default='1.0')
    args = ap.parse_args()

    files = [(key, (args.root / key).read_bytes()) for key in KEYS
             if (args.root / key).is_file()]
    if not files:
        raise SystemExit('no known TTF files in ' + str(args.root))

    out = bytearray()
    out += b'EL89FONT'
    out += struct.pack('<HH', 1, 1)
    out += text(args.id, 32)
    out += text(args.name, 96)
    out += text(args.version, 16)
    out += struct.pack('<HH', len(files), 0)
    assert len(out) == HEADER
    for key, data in files:
        out += text(key, 48)
        out += struct.pack('<HHBxHII', 0, 0, 1, 0, len(data), 0)
        out += data
        while len(out) & 3:
            out += b'\0'
    args.out.write_bytes(out)
    print(f'{args.out}: {len(out)} bytes, {len(files)} fonts')


if __name__ == '__main__':
    main()
