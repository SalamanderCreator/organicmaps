#!/usr/bin/env python3
"""Maps&Fly: writes the icons of the "Wassersport" overlay, in the look of the trekking icons.

Locks, weirs, dams and canoe access points keep the trekking icons. Buoys and beacons are small plain
marks in their colors, the flow arrows a blue chevron. Run from the repository root, then
tools/unix/generate_symbols.sh.
"""

import sys
from pathlib import Path

from trekking_icons import SIZES, SYMBOLS, WHITE, badge

CANOE = (f'<path d="M4.5 12.5h15c-1.2 2-3.6 3-7.5 3s-6.3-1-7.5-3z" fill="{WHITE}"/>'
         f'<path d="M8 6.5 16.5 15" stroke="{WHITE}" stroke-width="1.2" stroke-linecap="round"/>')
WAVES = ('<path d="M5.5 18.3q1.6-1.2 3.25 0t3.25 0 3.25 0 3.25 0" stroke="{c}" stroke-width="1.3" fill="none"'
         ' stroke-linecap="round"/>')

ICONS = {
    # Canoe rest places: a tent above water.
    'ws-rest': badge('#2E7D32') +
               f'<path d="M5.5 15 12 5.5l6.5 9.5z" fill="{WHITE}"/><path d="M10.4 15 12 11.8l1.6 3.2z" fill="#2E7D32"/>' +
               WAVES.format(c=WHITE),
    # Slipways: a ramp into the water with a boat on it.
    'ws-slipway': badge('#0277BD', square=True) +
                  f'<path d="M4.5 8.5 16 16.5h3.5" stroke="{WHITE}" stroke-width="1.6" fill="none"/>'
                  f'<path d="M6.5 6.8h6.5c-.5 1.4-1.6 2.2-3.2 2.2s-2.8-.8-3.3-2.2z" fill="{WHITE}"/>' +
                  WAVES.format(c='#B3E5FC'),
    # Boat rental: a canoe with a key.
    'ws-rental': badge('#EF6C00') + CANOE +
                 f'<circle cx="8" cy="18" r="1.6" stroke="{WHITE}" stroke-width="1.1" fill="none"/>'
                 f'<path d="M9.5 18h7M15 18v1.6M16.5 18v1.6" stroke="{WHITE}" stroke-width="1.1"/>',
    # Canoe clubs and boathouses: a house above water.
    'ws-club': badge('#00695C') + f'<path d="M12 4.8 5.2 10.6h1.8v4.6h10v-4.6h1.8z" fill="{WHITE}"/>'
               '<path d="M7.3 13h9.4" stroke="#00695C" stroke-width="1"/>' + WAVES.format(c=WHITE),
    # Portages: a canoe carried over the land, upside down above an arrow.
    'ws-portage': badge('#F9A825') +
                  '<path d="M4.5 10h15c-1.2-2-3.6-3-7.5-3s-6.3 1-7.5 3z" fill="#3E2723"/>'
                  '<path d="M9 10v3.5M15 10v3.5" stroke="#3E2723" stroke-width="1.4"/>'
                  '<path d="M6 16.8h10.5M14 14.6l2.6 2.2-2.6 2.2" stroke="#3E2723" stroke-width="1.5" fill="none"'
                  ' stroke-linecap="round" stroke-linejoin="round"/>',
    # Rapids: rough water.
    'ws-rapids': badge('#C62828') +
                 f'<path d="M5 9.5l2.3-2 2.3 2 2.4-2 2.3 2 2.4-2 2.3 2M5 13.5l2.3-2 2.3 2 2.4-2 2.3 2 2.4-2 2.3 2'
                 f'M5 17.5l2.3-2 2.3 2 2.4-2 2.3 2 2.4-2 2.3 2" stroke="{WHITE}" stroke-width="1.5" fill="none"'
                 ' stroke-linejoin="round"/>',
    # Closed for canoes and boats: a crossed out canoe.
    'ws-closed': f'<circle cx="12" cy="12" r="12" fill="{WHITE}"/><circle cx="12" cy="12" r="10.5" fill="#D32F2F"/>'
                 f'<circle cx="12" cy="12" r="7.6" fill="{WHITE}"/>'
                 '<path d="M6 12h12c-1 1.6-2.9 2.4-6 2.4S7 13.6 6 12z" fill="#212121"/>'
                 '<path d="M6.6 6.6 17.4 17.4" stroke="#D32F2F" stroke-width="2.2"/>',
    # Bridges with a known clearance: an arch over water.
    'ws-clearance': badge('#37474F', square=True) +
                    f'<path d="M4.5 8.5h15M5.5 8.5v4M18.5 8.5v4M7.5 14a4.5 4.5 0 0 1 9 0" stroke="{WHITE}"'
                    ' stroke-width="1.6" fill="none"/>' + WAVES.format(c='#90CAF9'),
}

# Small marks without a badge, their size in pixels at mdpi: medium and small.
SMALL_SIZES = {'m': 14, 's': 11}
SMALL_ICONS = {
    # River kilometers.
    'ws-km': f'<circle cx="12" cy="12" r="11" fill="{WHITE}"/><circle cx="12" cy="12" r="7.5" fill="#1565C0"/>',
    # Lateral buoys and beacons: red can and green cone (region A); yellow special marks; cardinal marks
    # yellow and black; isolated danger black and red; safe water red and white.
    'ws-buoy-red': f'<rect x="4" y="2" width="16" height="20" rx="2" fill="{WHITE}"/>'
                   '<rect x="6" y="4" width="12" height="16" rx="1" fill="#D32F2F"/>',
    'ws-buoy-green': f'<path d="M12 1 23 22H1z" fill="{WHITE}"/><path d="M12 5.5 19.6 20H4.4z" fill="#2E7D32"/>',
    'ws-buoy-yellow': f'<path d="M12 1 23 12 12 23 1 12z" fill="{WHITE}"/>'
                      '<path d="M12 4 20 12 12 20 4 12z" fill="#FBC02D"/>',
    'ws-buoy-cardinal': f'<circle cx="12" cy="12" r="11" fill="{WHITE}"/>'
                        '<path d="M3 12a9 9 0 0 1 18 0z" fill="#212121"/><path d="M3 12a9 9 0 0 0 18 0z" fill="#FBC02D"/>',
    'ws-buoy-danger': f'<circle cx="12" cy="12" r="11" fill="{WHITE}"/><circle cx="12" cy="12" r="9" fill="#212121"/>'
                      '<path d="M3.5 10h17v4h-17z" fill="#D32F2F"/>',
    'ws-buoy-safe': f'<circle cx="12" cy="12" r="11" fill="{WHITE}"/><circle cx="12" cy="12" r="9" fill="#D32F2F"/>'
                    f'<path d="M10 3.2h4v17.6h-4z" fill="{WHITE}"/>',
    # Notice boards in the water (prohibitions, speed limits): a white board with a red frame and bar.
    'ws-notice': '<rect x="1.5" y="1.5" width="21" height="21" rx="2" fill="#424242"/>'
                 f'<rect x="3.5" y="3.5" width="17" height="17" fill="{WHITE}"/>'
                 '<rect x="5" y="5" width="14" height="14" fill="none" stroke="#D32F2F" stroke-width="2.5"/>'
                 '<path d="M6 18 18 6" stroke="#D32F2F" stroke-width="2.5"/>',
    # Lights: a magenta flare as on nautical charts.
    'ws-light': f'<path d="M12 1.5c3.2 4.2 5 7.4 5 10.3a5 5 0 0 1-10 0c0-2.9 1.8-6.1 5-10.3z" fill="{WHITE}"'
                f' stroke="{WHITE}" stroke-width="3" stroke-linejoin="round"/>'
                '<path d="M12 3c2.8 3.7 4.2 6.4 4.2 8.8a4.2 4.2 0 0 1-8.4 0c0-2.4 1.4-5.1 4.2-8.8z" fill="#C2185B"/>'
                '<circle cx="12" cy="19.5" r="2.5" fill="#212121"/>',
}

# The flow direction along rivers, drawn by the map style: a chevron pointing right, along the line.
FLOW_SIZES = {'m': 12, 's': 9}
FLOW = ('<path d="M6 4.5 15 12 6 19.5" stroke="{halo}" stroke-width="6" fill="none" stroke-linecap="round"'
        ' stroke-linejoin="round"/><path d="M6 4.5 15 12 6 19.5" stroke="{color}" stroke-width="3" fill="none"'
        ' stroke-linecap="round" stroke-linejoin="round"/>')
FLOW_THEMES = {'light': {'color': '#0D47A1', 'halo': WHITE}, 'dark': {'color': '#90CAF9', 'halo': '#263238'}}


def write(out, name, body, sizes):
    for suffix, size in sizes.items():
        svg = (f'<svg version="1.1" viewBox="0 0 24 24" width="{size}" height="{size}"'
               f' xmlns="http://www.w3.org/2000/svg">\n <title>{name}-{suffix}</title>\n {body}\n</svg>\n')
        (out / f'{name}-{suffix}.svg').write_text(svg)


def main():
    for theme in ('light', 'dark'):
        out = Path(str(SYMBOLS).format(theme))
        for old in out.glob('ws-*.svg'):
            old.unlink()
        for name, body in ICONS.items():
            write(out, name, body, SIZES)
        for name, body in SMALL_ICONS.items():
            write(out, name, body, SMALL_SIZES)
        write(out, 'ws-flow', FLOW.format(**FLOW_THEMES[theme]), FLOW_SIZES)
    print(f'Wrote {len(ICONS) + len(SMALL_ICONS) + 1} icons for light and dark', file=sys.stderr)


if __name__ == '__main__':
    main()
