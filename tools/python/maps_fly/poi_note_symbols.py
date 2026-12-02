#!/usr/bin/env python3
"""Maps&Fly: writes the symbols of own notes on map points: yellow rims drawn over a map icon of the same size
(poi-note-ring-<px>, px at mdpi) and the thumb badges (poi-thumb-up/down).

Run from the repository root, then tools/unix/generate_symbols.sh.
"""

from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SYMBOLS = ROOT / 'data/styles/default/{}/symbols'

# Icon sizes at mdpi the rims are made for, see ApplyPointFeature::AddPoiDecorations.
RING_SIZES = range(8, 33)
YELLOW = '#FFCC00'
BADGE_SIZE = 11
THUMB_UP = ('M1 21h4V9H1v12zm22-11c0-1.1-.9-2-2-2h-6.31l.95-4.57.03-.32c0-.41-.17-.79-.44-1.06L14.17 1 7.59 7.59'
            'C7.22 7.95 7 8.45 7 9v10c0 1.1.9 2 2 2h9c.83 0 1.54-.5 1.84-1.22l3.02-7.05c.09-.23.14-.47.14-.73v-2z')


def svg(name, size, view, body):
    return (f'<svg version="1.1" viewBox="0 0 {view} {view}" width="{size}" height="{size}" '
            f'xmlns="http://www.w3.org/2000/svg">\n <title>{name}</title>\n {body}\n</svg>\n')


def ring(size):
    # The white rim of the Maps&Fly icons is 1.5 of 24 units wide, at least 1.25 px.
    width = max(1.25, size * 1.5 / 24)
    r = size / 2 - width / 2
    c = size / 2
    return svg(f'poi-note-ring-{size}', size, size,
               f'<circle cx="{c:g}" cy="{c:g}" r="{r:.3f}" fill="none" stroke="{YELLOW}" stroke-width="{width:.3f}"/>')


def badge(name, color, down):
    turn = ' rotate(180 12 12)' if down else ''
    return svg(name, BADGE_SIZE, 24,
               f'<circle cx="12" cy="12" r="12" fill="#fff"/><circle cx="12" cy="12" r="10.2" fill="{color}"/>'
               f'<g transform="translate(12 12.3) scale(0.56) translate(-12 -12){turn}">'
               f'<path d="{THUMB_UP}" fill="#fff"/></g>')


def main():
    symbols = {f'poi-note-ring-{s}': ring(s) for s in RING_SIZES}
    symbols['poi-thumb-up'] = badge('poi-thumb-up', '#2E9E3E', False)
    symbols['poi-thumb-down'] = badge('poi-thumb-down', '#D32F2F', True)
    for theme in ('light', 'dark'):
        folder = Path(str(SYMBOLS).format(theme))
        for name, text in symbols.items():
            (folder / f'{name}.svg').write_text(text)


if __name__ == '__main__':
    main()
