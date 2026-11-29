#!/usr/bin/env python3
"""Maps&Fly: writes the bigger, colored icons of the trekking style (layer "Mehrtagestour").

Each icon is a colored badge with a white rim and a white pictogram, some with a second accent color.
Pictograms of train, cart, basket, bakery and marketplace are the Organic Maps ones; the rest are drawn
here. Run from the repository root, then tools/unix/generate_symbols.sh.
"""

import re
import sys
from pathlib import Path

SIZE = 24  # Pixels at mdpi; the normal -m icons have 18.

ROOT = Path(__file__).resolve().parents[3]
SYMBOLS = ROOT / 'data/styles/default/{}/symbols'

WHITE = '#fff'


def om_pictogram(name):
    """The white pictogram of an Organic Maps 24x24 icon, without its background circle or square."""
    svg = (ROOT / 'data/styles/default/light/symbols' / f'{name}.svg').read_text()
    body = re.search(r'<svg[^>]*>(.*)</svg>', svg, re.S).group(1)
    body = re.sub(r'<title>.*?</title>', '', body)
    body = re.sub(r'<(circle|rect)[^>]*id="(Oval|Rectangle)"[^>]*/>', '', body)
    body = re.sub(r'<circle cx="12" cy="12" r="1[12]"[^>]*/>', '', body)
    return body


def badge(color, square=False):
    if square:
        return (f'<rect width="24" height="24" rx="4" fill="{WHITE}"/>'
                f'<rect x="1.5" y="1.5" width="21" height="21" rx="3" fill="{color}"/>')
    return f'<circle cx="12" cy="12" r="12" fill="{WHITE}"/><circle cx="12" cy="12" r="10.5" fill="{color}"/>'


DROP = 'M12 4.5C10.6 6.6 7.6 10.4 7.6 13.4a4.4 4.4 0 0 0 8.8 0C16.4 10.4 13.4 6.6 12 4.5z'

ICONS = {
    # Drinking water, taps, water points and wells: a drop with a light highlight.
    'trek-water': badge('#1565C0') + f'<path d="{DROP}" fill="{WHITE}"/>'
                  '<path d="M10.1 13.2a2 2 0 0 0 1.9 2.3" stroke="#64B5F6" stroke-width="1.3" fill="none"'
                  ' stroke-linecap="round"/>',
    # Springs: a smaller drop over waves.
    'trek-spring': badge('#00838F') +
                   '<path d="M12 4.3C11 5.8 8.9 8.4 8.9 10.5a3.1 3.1 0 0 0 6.2 0C15.1 8.4 13 5.8 12 4.3z"'
                   f' fill="{WHITE}"/>'
                   '<path d="M6.5 16.2q1.4-1.2 2.75 0t2.75 0 2.75 0 2.75 0M6.5 18.8q1.4-1.2 2.75 0t2.75 0'
                   f' 2.75 0 2.75 0" stroke="{WHITE}" stroke-width="1.4" fill="none" stroke-linecap="round"/>',
    # Water that is not drinkable: grey drop, crossed out in red.
    'trek-water-no': badge('#78909C') + f'<path d="{DROP}" fill="{WHITE}"/>'
                     '<path d="M6.3 17.7 17.7 6.3" stroke="#78909C" stroke-width="3.6" stroke-linecap="round"/>'
                     '<path d="M6.3 17.7 17.7 6.3" stroke="#E53935" stroke-width="2" stroke-linecap="round"/>',
    # Train stations and halts.
    'trek-train': badge('#C62828', square=True) + om_pictogram('train-m'),
    # Supermarkets.
    'trek-supermarket': badge('#2E7D32') + om_pictogram('supermarket-m'),
    # Small food shops, with an orange accent.
    'trek-food': badge('#558B2F') + om_pictogram('convenience-m').replace('#8c5f93', '#558B2F'),
    'trek-bakery': badge('#EF6C00') + om_pictogram('bakery-m'),
    'trek-marketplace': badge('#558B2F') + om_pictogram('marketplace-m'),
    # Churches and chapels: a white cross with a golden middle.
    'trek-church': badge('#6A1B9A') +
                   f'<path d="M10.8 4.5h2.4v3.6h3.6v2.4h-3.6v9h-2.4v-9H7.2V8.1h3.6z" fill="{WHITE}"/>'
                   '<circle cx="12" cy="9.3" r="0.9" fill="#FFC107"/>',
    # Cemeteries: a grave stone with a cross.
    'trek-cemetery': badge('#455A64') +
                     f'<path d="M8 19V10.5a4 4 0 0 1 8 0V19z" fill="{WHITE}"/>'
                     f'<rect x="6.2" y="18.2" width="11.6" height="1.8" rx=".6" fill="{WHITE}"/>'
                     '<path d="M11.25 9.2h1.5v1.6h1.6v1.4h-1.6v3.8h-1.5v-3.8H9.65v-1.4h1.6z" fill="#455A64"/>',
    # Ruins: a broken wall.
    'trek-ruins': badge('#8D6E63') +
                  f'<path d="M5.5 19V11l1.6-1.4V8h1.8v3.5l1.6-1.2V13l1.5-.8 1.3 1.2V9.5l1.7-1.5 1.3 2V7.5h1.8'
                  f'V12l.9 1.5V19z" fill="{WHITE}"/>'
                  '<path d="M5.5 15.5h13M9 15.5v3.5M15 15.5v3.5M12 12.5v3" stroke="#8D6E63" stroke-width=".9"/>',
    # Castles, palaces and forts: towers with a red flag.
    'trek-castle': badge('#5D4037') +
                   f'<path d="M5.5 19.5V9.5h1.4v1.3h1.2V9.5h1.4v1.3h1.2V9.5h2.6v1.3h1.2V9.5h1.4v1.3h1.2V9.5h1.4'
                   f'v10h-4.6v-3.3a1.9 1.9 0 0 0-3.8 0v3.3z" fill="{WHITE}"/>'
                   f'<path d="M12 9.5V4" stroke="{WHITE}" stroke-width="1.1"/>'
                   '<path d="M12.4 4.1h4l-1.2 1.3 1.2 1.3h-4z" fill="#E53935"/>',
    # Caves: a dark opening in the rock.
    'trek-cave': badge('#4E4E4E') +
                 f'<path d="M4.5 18.5 9.5 7.5l2.5 2.6 2-2.1 5.5 10.5z" fill="{WHITE}"/>'
                 '<path d="M9.2 18.5c0-2.6 1.3-4.6 2.8-4.6s2.8 2 2.8 4.6z" fill="#212121"/>',
}


def main():
    for theme in ('light', 'dark'):
        out = Path(str(SYMBOLS).format(theme))
        for name, body in ICONS.items():
            svg = (f'<svg version="1.1" viewBox="0 0 24 24" width="{SIZE}" height="{SIZE}"'
                   f' xmlns="http://www.w3.org/2000/svg">\n <title>{name}</title>\n {body}\n</svg>\n')
            (out / f'{name}.svg').write_text(svg)
    print(f'Wrote {len(ICONS)} icons for light and dark', file=sys.stderr)


if __name__ == '__main__':
    main()
