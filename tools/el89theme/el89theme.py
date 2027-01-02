#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Convert Siemens .sdt themes into EL89 .el89theme packs.

  el89theme.py OUTDIR THEME.sdt [THEME.sdt ...]

The .sdt is a ZIP with config.spc (resource roles), SkinScheme.col (siemens 60-colour
table) and images. The .el89theme payload is a flat container for the UI: a .7cscheme
palette plus RGB565 chrome/background images and RGB565A8 selection backgrounds.
"""
import argparse
import io
import json
import re
import struct
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

from PIL import Image, ImageOps

PROFILES = {
    'el89': {
        'label': 'EL89 240x320',
        'screen': (240, 320),
        'samples': {
            'wallpaper': (240, 320),
            'body': (240, 320),
            'header': (240, 28),
            'statusbar': (240, 20),
            'softbar': (240, 26),
            'selection1': (240, 35),
            'selection2': (240, 49),
            'selection3': (240, 56),
        },
        'pack_prefix': 'el89.theme.',
        'scheme_suffix': '',
    },
    'sgold132': {
        'label': 'SGOLD 132x176',
        'screen': (132, 176),
        'samples': {
            'wallpaper': (132, 176),
            'body': (132, 176),
            'header': (132, 18),
            'statusbar': (132, 14),
            'softbar': (132, 16),
            'selection1': (132, 21),
            'selection2': (132, 32),
            'selection3': (132, 40),
        },
        'pack_prefix': 'el89.sg132.',
        'scheme_suffix': '.sg132',
    },
    'sgold130': {
        'label': 'SGOLD 130x130',
        'screen': (130, 130),
        'samples': {
            'wallpaper': (130, 130),
            'body': (130, 130),
            'header': (130, 18),
            'statusbar': (130, 14),
            'softbar': (130, 16),
            'selection1': (130, 21),
            'selection2': (130, 32),
            'selection3': (130, 40),
        },
        'pack_prefix': 'el89.sg130.',
        'scheme_suffix': '.sg130',
    },
}
RESAMPLE = getattr(Image, 'Resampling', Image).LANCZOS
ROLE_ALIASES = {
    'header': ('background_picture_headline_default', 'background_picture_headline_fullscreen'),
    'statusbar': ('statusbar_standard', 'statusbar_fullscreen'),
    'softbar': ('background_picture_bottom_default', 'background_picture_bottom_fullscreen'),
    'body': ('background_picture_body_default', 'background_picture_body_tab'),
    'selection1': ('background_picture_selection_list',),
    'selection2': ('background_picture_selection_2lines',),
    'selection3': ('background_picture_selection_3lines',),
    'wallpaper': ('idle_wallpaper', ''),
}


def clamp(v):
    return max(0, min(255, int(round(v))))


def rgba_from_line(parts):
    r, g, b, a = (int(x) for x in parts)
    return (clamp(r), clamp(g), clamp(b), clamp(a * 255.0 / 100.0))


def load_colors(z):
    name = next((n for n in z.namelist() if n.lower().endswith('/skinscheme.col') or n.lower() == 'skinscheme.col'), None)
    if name is None:
        raise SystemExit('SkinScheme.col missing')
    text = z.read(name).decode('utf-8-sig', 'replace')
    colors = []
    for line in text.splitlines():
        parts = line.split()
        if len(parts) == 4 and all(p.isdigit() for p in parts):
            colors.append(rgba_from_line(parts))
    if len(colors) < 60:
        raise SystemExit(f'SkinScheme.col: expected 60 colours, found {len(colors)}')
    return colors[:60]


def parse_roles(z):
    names = {n.lower(): n for n in z.namelist()}
    config = None
    for name in z.namelist():
        if name.lower() == 'config.spc' or name.lower().endswith('/config.spc'):
            config = name
            break
    if not config:
        raise SystemExit('config.spc missing')
    roles = {}
    title = version = author = ''
    try:
        root = ET.fromstring(z.read(config))
        for res in root.iter('res'):
            roles[res.attrib.get('name', '')] = res.attrib.get('src', '')
        for txt in root.iter('txt'):
            name = txt.attrib.get('name', '').strip().rstrip(':').strip().lower()
            if name == 'title':
                title = txt.attrib.get('content', '')
            elif name == 'version':
                version = txt.attrib.get('content', '')
            elif name == 'author':
                author = txt.attrib.get('content', '')
    except ET.ParseError:
        pass
    return roles, names, title, version, author


def read_image(z, roles, names, key):
    for role in ROLE_ALIASES.get(key, (key,)):
        src = roles.get(role, '')
        if not src:
            continue
        src = src.replace('\\', '/')
        name = names.get(src.lower()) or names.get(Path(src).name.lower())
        if name:
            try:
                im = Image.open(io.BytesIO(z.read(name)))
                im.seek(0)
                return im.convert('RGBA')
            except Exception:
                continue
    return None


def fit_rgba(im, size):
    if im is None:
        return None
    return ImageOps.fit(im, size, method=RESAMPLE, centering=(0.5, 0.5))


def flatten(im, size, bg):
    fit = fit_rgba(im, size)
    if fit is None:
        return Image.new('RGB', size, bg)
    out = Image.new('RGBA', size, (bg[0], bg[1], bg[2], 255))
    out.alpha_composite(fit)
    return out.convert('RGB')


def mean_rgb(im):
    from PIL import ImageStat
    st = ImageStat.Stat(im.convert('RGB'))
    return tuple(int(round(v)) for v in st.mean)


def mean_over(im, base, size):
    fit = fit_rgba(im, size)
    if fit is None:
        return base
    out = Image.new('RGBA', fit.size, (base[0], base[1], base[2], 255))
    out.alpha_composite(fit)
    return mean_rgb(out)


def rgb565(data, alpha=False):
    # data: RGB or RGBA image, already fitted. Pixels are little-endian RGB565; optional A8 plane.
    out = bytearray()
    rgb = data.convert('RGB')
    for r, g, b in rgb.getdata():
        v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        out += struct.pack('<H', v)
    if alpha:
        out += bytes(data.convert('RGBA').getchannel('A').getdata())
    return bytes(out)


def color_hex(c, opacity=True):
    r, g, b, a = c
    if opacity and a < 255:
        return f'#{r:02X}{g:02X}{b:02X}{a:02X}'
    return f'#{r:02X}{g:02X}{b:02X}'


def lerp(a, b, t):
    return tuple(clamp(x + (y - x) * t) for x, y in zip(a, b))


def lin(x):
    x = x / 255.0
    return x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4


def luminance(c):
    return 0.2126 * lin(c[0]) + 0.7152 * lin(c[1]) + 0.0722 * lin(c[2])


def contrast(a, b):
    la, lb = luminance(a), luminance(b)
    return (max(la, lb) + 0.05) / (min(la, lb) + 0.05)


def choose_text(src, backgrounds, threshold=2.5):
    rgb = src[:3]
    if min(contrast(rgb, bg) for bg in backgrounds) >= threshold:
        return rgb
    black, white = (0, 0, 0), (255, 255, 255)
    cb = min(contrast(black, bg) for bg in backgrounds)
    cw = min(contrast(white, bg) for bg in backgrounds)
    return black if cb >= cw else white


def slugify(text, fallback):
    import unicodedata
    s = unicodedata.normalize('NFKD', text).encode('ascii', 'ignore').decode()
    s = re.sub(r'[^A-Za-z0-9]+', '_', s).strip('_').lower()
    if not s:
        s = re.sub(r'[^A-Za-z0-9]+', '_', fallback).strip('_').lower()
    if not s:
        s = 'theme'
    return s[:18].strip('_') or 'theme'


def text_bytes(text, limit):
    data = text.encode('utf-8')
    if len(data) <= limit:
        return text
    return data[:limit].decode('utf-8', 'ignore')


def pack_record(key, w, h, fmt, data):
    kb = key.encode('ascii')[:47]
    kb += b'\0' * (48 - len(kb))
    out = bytearray(kb)
    out += struct.pack('<HHBxHII', w, h, fmt, 0, len(data), 0)
    assert len(out) == 64
    return bytes(out) + data + b'\0' * ((-len(data)) & 3)


def convert_one(path, outdir, used_slugs, display_title=None, platform='el89'):
    profile = PROFILES[platform]
    samples = profile['samples']
    W, H = profile['screen']
    with zipfile.ZipFile(path) as z:
        colors = load_colors(z)
        roles, names, title, version, author = parse_roles(z)
        fallback_title = path.stem
        title = (display_title or title or fallback_title).strip()
        slug = slugify(title, path.stem)
        if slug in used_slugs:
            n = 2
            while f'{slug[:16]}_{n}' in used_slugs:
                n += 1
            slug = f'{slug[:16]}_{n}'
        used_slugs.add(slug)
        title = text_bytes(title, 90)
        version = text_bytes((version or '1.0').strip(), 30)
        author = text_bytes(author.strip(), 80)

        # The 7cscheme parser's user ids are user.<slug>.
        def c(i):
            return colors[i - 1]

        c2 = c(2)
        c20 = c(20)
        c16 = c(16)
        c7 = c(7)
        c4 = c(4)
        c12 = c(12)
        c17 = c(17)
        c18 = c(18)
        c19 = c(19)
        c10 = c(10)
        c14 = c(14)
        c26 = c(26)

        bg_base = c2[:3]
        if c2[3] < 128:
            bg_base = (255, 255, 255) if luminance(c2[:3]) > 0.5 else (0, 0, 0)

        images = {}
        for key in ('wallpaper', 'body', 'header', 'statusbar', 'softbar',
                    'selection1', 'selection2', 'selection3'):
            im = read_image(z, roles, names, key)
            if im is not None:
                images[key] = im

        if 'wallpaper' not in images and 'body' in images:
            images['wallpaper'] = images['body']
        if 'body' not in images and 'wallpaper' in images:
            images['body'] = images['wallpaper']

        body_avg = mean_rgb(flatten(images.get('body'), (W, H), bg_base)) \
            if images.get('body') else bg_base
        wall_avg = mean_rgb(flatten(images.get('wallpaper'), (W, H), bg_base)) \
            if images.get('wallpaper') else body_avg

        sel_avg = body_avg
        if images.get('selection1'):
            sel_avg = mean_over(images['selection1'], body_avg, (W, H))

        # Choose the primary text colour against the body image. Several bright Siemens
        # wallpapers pair white text with a shadow; without the stock renderer's shadow,
        # a contrast fallback keeps the converted theme readable. Chrome images still
        # get the runtime's contrasting outline.
        text = choose_text(c20, [body_avg])
        text2 = lerp(text, body_avg, 0.28)
        text3 = lerp(text, body_avg, 0.55)
        surface = c(21)[:3] if c(21)[3] >= 128 else lerp(body_avg, text, 0.12)
        raised = lerp(body_avg, text, 0.20)
        accent = next((c(i) for i in (17, 12, 26, 16) if c(i)[3] >= 128),
                      lerp(text, body_avg, 0.5))
        accent = accent[:3]
        on_accent = choose_text(c16, [accent, sel_avg])
        accent_soft = lerp(accent, body_avg, 0.35)
        bar = c7[:3] if c7[3] >= 128 else (
            mean_rgb(flatten(images.get('header'), (W, samples['header'][1]), body_avg))
            if images.get('header') else body_avg)
        line = c18 if c18[3] > 0 else (*lerp(text, body_avg, 0.5), 160)
        scrim = c19 if c19[3] > 0 else (0, 0, 0, 166)

        common = {
            'bg': color_hex((*body_avg, 255)),
            'surface': color_hex((*surface, 255)),
            'raised': color_hex((*raised, 255)),
            'line': color_hex(line),
            'bar': color_hex((*bar, 255)),
            'text': color_hex((*text, 255)),
            'text2': color_hex((*text2, 255)),
            'text3': color_hex((*text3, 255)),
            'accent': color_hex((*accent, 255)),
            'accent.foreground': color_hex((*on_accent, 255)),
            'accentSoft': color_hex((*accent_soft, 255)),
            'scrim': color_hex(scrim),
            'wallTop': color_hex((*wall_avg, 255)),
            'wallBottom': color_hex((*body_avg, 255)),
            'wallGlow': color_hex((*accent, 255)),
            'bootGlow': color_hex((*accent, 255)),
        }
        # Only danger/warn if the source colours are actually opaque and red-ish/amber-ish.
        if c10[3] >= 128:
            common['danger'] = color_hex((*c10[:3], 255))
        if c14[3] >= 128:
            common['warn'] = color_hex((*c14[:3], 255))

        scheme = {
            'schema_version': 1,
            'id': f'user.{slug}{profile["scheme_suffix"]}',
            'name': title,
            'version': version,
            'author': author,
            'description': 'Converted from a Siemens EL71 .sdt theme',
            'inherits': 'builtin.fw89',
            'common': common,
            'variants': {'dark': {}, 'light': {}},
        }
        scheme_data = (json.dumps(scheme, ensure_ascii=False, indent=2) + '\n').encode('utf-8')
        if len(scheme_data) > 64 * 1024:
            raise SystemExit('generated .7cscheme is too large')

        records = [('theme.7cscheme', 0, 0, 3, scheme_data)]
        for key in ('wallpaper', 'body', 'header', 'statusbar', 'softbar'):
            if key not in images:
                continue
            size = samples[key]
            bw = bar if key in ('header', 'statusbar', 'softbar') else bg_base
            img = flatten(images[key], size, bw)
            records.append((key, size[0], size[1], 1, rgb565(img)))
        for key in ('selection1', 'selection2', 'selection3'):
            if key not in images:
                continue
            size = samples[key]
            fit = fit_rgba(images[key], size)
            records.append((key, size[0], size[1], 2, rgb565(fit, alpha=True)))

        pack_id = f'{profile["pack_prefix"]}{slug}'
        theme_id = f'user.{slug}{profile["scheme_suffix"]}'
        if len(pack_id) >= 32 or len(theme_id) >= 47:
            raise SystemExit(f'generated id is too long: {pack_id} / {theme_id}')
        header = bytearray()
        header += b'EL89THEM'
        header += struct.pack('<HH', 1, 1)
        for value, n in ((pack_id, 32), (title, 96), (version, 16)):
            b = value.encode('utf-8')
            if len(b) >= n:
                b = b[:n - 1]
            header += b + b'\0' * (n - len(b))
        header += struct.pack('<HH', len(records), 0)
        assert len(header) == 160
        out = bytearray(header)
        for key, w, h, fmt, data in records:
            out += pack_record(key, w, h, fmt, data)
        outdir.mkdir(parents=True, exist_ok=True)
        dest = outdir / f'{pack_id}.el89theme'
        dest.write_bytes(out)
        print(f'{path.name}: {dest.name} ({len(out)} bytes), theme={theme_id}, platform={profile["label"]}, colours=bg {common["bg"]} accent {common["accent"]} text {common["text"]}')


def theme_title(path):
    with zipfile.ZipFile(path) as z:
        _, _, title, _, _ = parse_roles(z)
    return (title or path.stem).strip()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--platform', choices=sorted(PROFILES), default='el89',
                    help='target screen: el89 (240x320), sgold132 (132x176), sgold130 (130x130)')
    ap.add_argument('outdir', type=Path)
    ap.add_argument('themes', nargs='+', type=Path)
    args = ap.parse_args()
    from collections import Counter
    titles = [theme_title(t) for t in args.themes]
    counts = Counter(titles)
    used = set()
    for theme, title in zip(args.themes, titles):
        # Several .sdt files share a generic title; keep them distinguishable.
        display = theme.stem if counts[title] > 1 else title
        convert_one(theme, args.outdir, used, display, args.platform)


if __name__ == '__main__':
    main()
