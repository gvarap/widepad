#!/usr/bin/env python3
"""Draws WidePad's own icons as SVG and writes the raw sprite sheets the app embeds.
Needs rsvg-convert and ImageMagick. Icon order must match enum Icon in ribbon.cpp."""
import subprocess, os, tempfile
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'res')
INK, BLUE, PALE, GREY = '#3B4654', '#1F6FC4', '#CFE3F7', '#7C8896'

def lines(rows, c=INK):  # rows: (x1, x2, y)
    return ''.join(f'<path d="M{a} {y}H{b}" stroke="{c}" stroke-width="1.3"/>' for a, b, y in rows)
def txt(s, x, y, size, c=INK, extra='', fam='Liberation Serif'):
    return f'<text x="{x}" y="{y}" font-family="{fam}" font-size="{size}" fill="{c}" text-anchor="middle" {extra}>{s}</text>'
def arrow(d, c=BLUE, w=1.6):
    return f'<path d="{d}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>'

SMALL = {
 'cut': '<path d="M5 2l5.4 8M11 2L5.6 10" stroke="#5E6B7A" stroke-width="1.4" stroke-linecap="round"/>'
        '<circle cx="4.6" cy="11.9" r="2" fill="none" stroke="#1F6FC4" stroke-width="1.4"/><circle cx="11.4" cy="11.9" r="2" fill="none" stroke="#1F6FC4" stroke-width="1.4"/>',
 'copy': '<path d="M2.5 1.5h6l2 2v7h-8z" fill="#fff" stroke="#5E6B7A"/><path d="M5.5 5.5h5.5l2.5 2.5v6.500h-8z" fill="#CFE3F7" stroke="#1F6FC4"/>',
 'grow': txt('A', 6.2, 14, 14.5, INK, 'font-weight="bold"') + '<path d="M11 5.500l2.200-3 2.200 3z" fill="#1F6FC4"/>',
 'shrink': txt('A', 6.2, 14, 11.5, INK, 'font-weight="bold"') + '<path d="M10.600 2.500l2.200 3 2.200-3z" fill="#1F6FC4"/>',
 'bold': txt('B', 8, 13.2, 15, INK, 'font-weight="bold"'),
 'italic': txt('I', 8, 13.2, 15, INK, 'font-style="italic" font-weight="bold"'),
 'underline': txt('U', 8, 11.8, 13, INK) + lines([(3, 13, 14.2)]),
 'strike': txt('abc', 8, 11.5, 9.500, INK, '', 'Liberation Sans') + lines([(0.5, 15.5, 8.7)]),
 'sub': txt('x', 5.5, 11, 13) + txt('2', 12.3, 14.5, 8.5, BLUE, 'font-weight="bold"'),
 'sup': txt('x', 5.5, 13, 13) + txt('2', 12.3, 7, 8.5, BLUE, 'font-weight="bold"'),
 'color': txt('A', 8, 11, 13.500, INK, 'font-weight="bold"'),
 'hilite': '<path d="M9.500 1.800l4 4-6.300 5.700-3.200.2.200-3.200z" fill="#CFE3F7" stroke="#5E6B7A" stroke-linejoin="round"/>',
 'outdent': lines([(7.5, 14.5, 3), (7.5, 14.5, 6.300), (7.5, 14.5, 9.700), (1.5, 14.5, 13)]) + arrow('M5 6.300H1.500M3.200 4.500L1.400 6.300l1.800 1.800', w=1.3),
 'indent': lines([(7.5, 14.5, 3), (7.5, 14.5, 6.300), (7.5, 14.5, 9.700), (1.5, 14.5, 13)]) + arrow('M1.300 6.300H5M3.300 4.500L5.100 6.300L3.300 8.100', w=1.3),
 'bullets': lines([(6, 14.5, 3.500), (6, 14.5, 8), (6, 14.5, 12.500)]) + ''.join(f'<circle cx="2.700" cy="{y}" r="1.300" fill="{BLUE}"/>' for y in (3.5, 8, 12.5)),
 'spacing': lines([(7, 14.5, 3), (7, 14.5, 6.300), (7, 14.5, 9.700), (7, 14.5, 13)]) + arrow('M3 2.300V13.700M1.300 4L3 2.300 4.700 4M1.300 12L3 13.700 4.700 12', w=1.2),
 'left': lines([(1.5, 14.5, 3), (1.5, 10, 6.300), (1.5, 14.5, 9.700), (1.5, 10, 13)]),
 'center': lines([(1.5, 14.5, 3), (4, 12, 6.300), (1.5, 14.5, 9.700), (4, 12, 13)]),
 'right': lines([(1.5, 14.5, 3), (6, 14.5, 6.300), (1.5, 14.5, 9.700), (6, 14.5, 13)]),
 'justify': lines([(1.5, 14.5, 3), (1.5, 14.5, 6.300), (1.5, 14.5, 9.700), (1.5, 14.5, 13)]),
 'find': '<circle cx="6.800" cy="6.800" r="4.500" fill="#CFE3F7" stroke="#1F6FC4" stroke-width="1.500"/><path d="M10.200 10.200L14 14" stroke="#3B4654" stroke-width="2.100" stroke-linecap="round"/>',
 'replace': txt('a', 3.8, 7, 9, INK, '', 'Liberation Sans') + txt('b', 12, 14.500, 9, BLUE, 'font-weight="bold"', 'Liberation Sans') + arrow('M7.500 4H11.500V7M10 5.600l1.500 1.500L13 5.600', '#5E6B7A', 1.1),
 'selall': '<rect x="1.500" y="1.500" width="13" height="13" fill="none" stroke="#1F6FC4" stroke-dasharray="2 1.250"/><rect x="4" y="4" width="8" height="8" fill="#9CC5EE"/>',
 'save': '<path d="M1.500 2.500a1 1 0 0 1 1-1h9.500l2.500 2.500v9.500a1 1 0 0 1-1 1h-11a1 1 0 0 1-1-1z" fill="#1F6FC4"/><rect x="4" y="1.500" width="7" height="4.500" fill="#fff"/><rect x="8.300" y="2.300" width="1.700" height="2.800" fill="#1F6FC4"/><rect x="3.800" y="8.500" width="8.400" height="6" fill="#fff"/>',
 'undo': arrow('M2.500 6.500H9.500a3.700 3.700 0 0 1 0 7.400H6M5.500 3.300L2.300 6.500l3.200 3.200', w=1.8),
 'redo': arrow('M13.500 6.500H6.500a3.700 3.700 0 0 0 0 7.400H10M10.500 3.300l3.200 3.200-3.200 3.200', w=1.8),
 'narrower': arrow('M1 8H6M4 5.800L6.200 8 4 10.200M15 8H10M12 5.800L9.800 8l2.200 2.200', w=1.4),
 'wider': arrow('M1.200 8H14.800M3.600 5.500L1.100 8l2.500 2.500M12.400 5.500L14.900 8l-2.500 2.500', w=1.4),
 'savedef': '<path d="M2.500 1.500h7l3 3v3" fill="none" stroke="#5E6B7A"/><path d="M2.500 1.500v13h4.500" fill="none" stroke="#5E6B7A"/><path d="M4.500 6h5M4.500 8.500h3" stroke="#5E6B7A"/>' + '<circle cx="11.300" cy="11.300" r="4.200" fill="#2E9B57"/>' + arrow('M9.300 11.400l1.500 1.500 2.600-2.900', '#fff', 1.400),
 'editdef': '<path d="M2.500 14.500v-13h7l3 3v2" fill="none" stroke="#5E6B7A"/><path d="M2.500 14.500h3" stroke="#5E6B7A"/><path d="M4.500 6h5M4.500 8.500h3" stroke="#5E6B7A"/><path d="M12.500 7.200l2.200 2.200-5 5-2.700.5.500-2.700z" fill="#F3B53F" stroke="#A8741A" stroke-width=".800" stroke-linejoin="round"/>',
}
LARGE = {
 'paste': '<rect x="4.500" y="5" width="19" height="23" rx="1.500" fill="#E3A84B" stroke="#A8741A"/><rect x="9.500" y="2.500" width="9" height="5.500" rx="1.200" fill="#8A95A3" stroke="#5E6B7A"/><path d="M11.500 11.500h12l4.500 4.500v13.500h-16.500z" fill="#fff" stroke="#5E6B7A"/><path d="M14.500 18h10M14.500 21.500h10M14.500 25h7" stroke="#1F6FC4" stroke-width="1.300"/>',
 'picture': '<rect x="2.500" y="5.500" width="27" height="21" rx="1" fill="#fff" stroke="#5E6B7A"/><rect x="4.500" y="7.500" width="23" height="17" fill="#A9D4F5"/><circle cx="22" cy="12" r="2.400" fill="#FFD75E"/><path d="M4.500 24.500v-4l6.500-7 6 7 3.500-3.500 7 6v1.500z" fill="#3C9A5F"/>',
 'datetime': '<rect x="3.500" y="5.500" width="22" height="20" rx="1.500" fill="#fff" stroke="#5E6B7A"/><path d="M3.500 7a1.500 1.500 0 0 1 1.500-1.500h19a1.500 1.500 0 0 1 1.500 1.500v3.500h-22z" fill="#1F6FC4"/><path d="M9 3v4.500M20 3v4.500" stroke="#3B4654" stroke-width="1.800" stroke-linecap="round"/><path d="M7 14.500h3M13 14.500h3M7 18.500h3M13 18.500h3M7 22h3" stroke="#7C8896" stroke-width="1.800"/><circle cx="23" cy="22.500" r="6.500" fill="#EAF3FC" stroke="#1F6FC4" stroke-width="1.400"/><path d="M23 18.800v3.900l2.700 1.700" fill="none" stroke="#3B4654" stroke-width="1.400" stroke-linecap="round"/>',
}
def zoom(sign):
    return '<path d="M20.500 20.500L27.500 27.500" stroke="#3B4654" stroke-width="3.800" stroke-linecap="round"/><circle cx="13.500" cy="13.500" r="9.500" fill="#EAF3FC" stroke="#1F6FC4" stroke-width="2.200"/>' + sign
LARGE['zoomin'] = zoom('<path d="M9 13.500h9M13.500 9v9" stroke="#1F6FC4" stroke-width="2.200"/>')
LARGE['zoomout'] = zoom('<path d="M9 13.500h9" stroke="#1F6FC4" stroke-width="2.200"/>')
LARGE['zoom100'] = '<path d="M6.500 2.500h13l6 6v21h-19z" fill="#fff" stroke="#5E6B7A" stroke-linejoin="round"/><path d="M19.500 2.500v6h6" fill="none" stroke="#5E6B7A"/>' + txt('100', 16, 21.5, 9.5, BLUE, 'font-weight="bold"', 'Liberation Sans')
LARGE['table'] = '<rect x="3.500" y="5.500" width="25" height="21" fill="#fff" stroke="#5E6B7A"/><path d="M4 6h24v5H4z" fill="#1F6FC4"/><path d="M4 16.200h24M4 21.400h24M12 11v15.500M20 11v15.500" stroke="#7C8896" stroke-width="1.200"/>'
APP = ('<rect x="6" y="2" width="36" height="44" rx="3" fill="#fff" stroke="#1F6FC4" stroke-width="2.500"/>'
       '<path d="M6 5a3 3 0 0 1 3-3h30a3 3 0 0 1 3 3v8H6z" fill="#1F6FC4"/>'
       '<path d="M13 20h22M13 26h22M13 32h14" stroke="#3B4654" stroke-width="2.600" stroke-linecap="round"/>'
       '<path d="M9 40H39M13.500 36L9 40l4.500 4M34.500 36L39 40l-4.500 4" fill="none" stroke="#E07A1F" stroke-width="2.800" stroke-linecap="round" stroke-linejoin="round"/>')

def png(body, box, px, path):
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {box[0]} {box[1]}" width="{px[0]}" height="{px[1]}" fill="none">{body}</svg>'
    subprocess.run(['rsvg-convert', '-w', str(px[0]), '-h', str(px[1]), '-o', path], input=svg.encode(), check=True)

def sheet(icons, cell, name, tmp):
    n = len(icons)
    body = ''.join(f'<g transform="translate({i*cell} 0)">{b}</g>' for i, b in enumerate(icons.values()))
    for scale in (100, 125, 150, 175, 200, 300):
        px = cell * scale // 100
        p = os.path.join(tmp, 's.png')
        png(body, (n * cell, cell), (n * px, px), p)
        raw = subprocess.run(['convert', p, '-depth', '8', 'BGRA:-'], stdout=subprocess.PIPE, check=True).stdout
        b = bytearray(raw)
        assert len(b) == n * px * px * 4
        for i in range(0, len(b), 4):            # premultiply for AlphaBlend
            a = b[i + 3]
            if a != 255:
                b[i], b[i+1], b[i+2] = b[i]*a//255, b[i+1]*a//255, b[i+2]*a//255
        open(os.path.join(OUT, f'{name}_{scale}.bin'), 'wb').write(b)

with tempfile.TemporaryDirectory() as t:
    os.makedirs(OUT, exist_ok=True)
    sheet(SMALL, 16, 'small', t)
    sheet(LARGE, 32, 'large', t)
    files = []
    for s in (16, 20, 24, 32, 40, 48, 64, 256):
        f = os.path.join(t, f'a{s}.png'); png(APP, (48, 48), (s, s), f); files.append(f)
    subprocess.run(['convert', *files, os.path.join(OUT, 'app.ico')], check=True)
print('small:', ', '.join(SMALL)); print('large:', ', '.join(LARGE))
