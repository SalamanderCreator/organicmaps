#!/usr/bin/env python3
"""Maps&Fly: writes the icons of the "Wassersport" overlay, in the look of the trekking icons.

Locks, weirs, dams and canoe access points keep the trekking icons. Buoys and beacons are small plain
marks in their colors, the flow arrows a blue chevron. Run from the repository root, then
tools/unix/generate_symbols.sh.
"""

import sys
from pathlib import Path

from trekking_icons import SIZES, SYMBOLS, WHITE, badge

EDGE = '#37474F'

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
    # yellow and black; isolated danger black and red; safe water red and white. No white frame (Marisa,
    # 2026-12-02), a thin dark edge keeps them apart from the water.
    'ws-buoy-red': f'<rect x="5" y="2.5" width="14" height="19" rx="1.5" fill="#D32F2F" stroke="{EDGE}"/>',
    'ws-buoy-green': f'<path d="M12 2 21.5 21.5h-19z" fill="#2E7D32" stroke="{EDGE}" stroke-linejoin="round"/>',
    'ws-buoy-yellow': f'<path d="M12 1.5 22.5 12 12 22.5 1.5 12z" fill="#FBC02D" stroke="{EDGE}"/>',
    'ws-buoy-cardinal': '<path d="M2.5 12a9.5 9.5 0 0 1 19 0z" fill="#212121"/>'
                        f'<path d="M2.5 12a9.5 9.5 0 0 0 19 0z" fill="#FBC02D"/>'
                        f'<circle cx="12" cy="12" r="9.5" fill="none" stroke="{EDGE}"/>',
    'ws-buoy-danger': '<circle cx="12" cy="12" r="10" fill="#212121"/><path d="M2.6 10h18.8v4H2.6z" fill="#D32F2F"/>',
    'ws-buoy-safe': f'<circle cx="12" cy="12" r="10" fill="#D32F2F" stroke="{EDGE}"/>'
                    f'<path d="M10 2.2h4v19.6h-4z" fill="{WHITE}"/>',
    # Notice boards of a kind without a sign of their own: a white board in a dark frame.
    'ws-notice': '<rect x="1.5" y="1.5" width="21" height="21" rx="2" fill="#424242"/>'
                 f'<rect x="3.5" y="3.5" width="17" height="17" fill="{WHITE}"/>'
                 '<path d="M7 9h10M7 12h10M7 15h6" stroke="#424242" stroke-width="1.5"/>',
    # Lights: a magenta flare as on nautical charts.
    'ws-light': f'<path d="M12 1.5c3.2 4.2 5 7.4 5 10.3a5 5 0 0 1-10 0c0-2.9 1.8-6.1 5-10.3z" fill="{WHITE}"'
                f' stroke="{WHITE}" stroke-width="3" stroke-linejoin="round"/>'
                '<path d="M12 3c2.8 3.7 4.2 6.4 4.2 8.8a4.2 4.2 0 0 1-8.4 0c0-2.4 1.4-5.1 4.2-8.8z" fill="#C2185B"/>'
                '<circle cx="12" cy="19.5" r="2.5" fill="#212121"/>',
}

# Notice boards (CEVNI signs, as in BGBl. II Nr. 289/2011), by tools/python/watersport.py SIGNS. Their glyphs
# take the color {c}. Signs with a value leave room for it: the app writes it on them.
ARROW = ' stroke="{c}" stroke-width="2" fill="none" stroke-linecap="round" stroke-linejoin="round"'
GLYPHS = {
    'overtake': '<path d="M9 18V7M6.5 9.5 9 7l2.5 2.5M15 18V7M12.5 9.5 15 7l2.5 2.5"' + ARROW + '/>',
    'meet': '<path d="M9 18V7M6.5 9.5 9 7l2.5 2.5M15 6v11M12.5 14.5 15 17l2.5-2.5"' + ARROW + '/>',
    'p': '<path d="M9.5 18V6.5h3.2a3 3 0 0 1 0 6H9.5" stroke="{c}" stroke-width="2.2" fill="none"/>',
    'anchor': '<circle cx="12" cy="6.8" r="1.4" stroke="{c}" stroke-width="1.3" fill="none"/>'
              '<path d="M12 8.2v9.3M9.5 10.3h5M7 13.5a5 4.5 0 0 0 10 0" stroke="{c}" stroke-width="1.5" fill="none"/>',
    'bollard': '<path d="M8.5 8h7v2.2h-1.6V17h-3.8v-6.8H8.5z" fill="{c}"/>',
    'turn': '<path d="M16.8 13.5A5 5 0 1 1 15.5 8.5"' + ARROW + '/><path d="M13.6 6.8l3.6.6-.9 3.5z" fill="{c}"/>',
    'waves': '<path d="M6 10.5q1.5-1.5 3 0t3 0 3 0 3 0M6 14.5q1.5-1.5 3 0t3 0 3 0 3 0" stroke="{c}" stroke-width="1.6"'
             ' fill="none" stroke-linecap="round"/>',
    'propeller': '<circle cx="12" cy="12" r="1.6" fill="{c}"/>'
                 '<path d="M12 12C10 9 10.2 6 12 5.5s2.6 2.8 0 6.5z" fill="{c}"/>'
                 '<path d="M12 12C10 9 10.2 6 12 5.5s2.6 2.8 0 6.5z" fill="{c}" transform="rotate(120 12 12)"/>'
                 '<path d="M12 12C10 9 10.2 6 12 5.5s2.6 2.8 0 6.5z" fill="{c}" transform="rotate(240 12 12)"/>',
    'sport': '<text x="12" y="14.2" font-family="sans-serif" font-size="6.2" font-weight="bold" text-anchor="middle"'
             ' fill="{c}">SPORT</text>',
    'speed': '<path d="M8 13.5h11l-2 3.5H9.5z" fill="{c}"/><path d="M10.5 13.5V11h4l2 2.5z" fill="{c}"/>'
             '<path d="M4.5 11.5h3.5M4 14.5h3" stroke="{c}" stroke-width="1.3" stroke-linecap="round"/>',
    'ski': '<circle cx="13.5" cy="6.5" r="1.5" fill="{c}"/><path d="M13 8.5 11 13l3 1.5-.5 2.5M11 10.5l-3 1"'
           ' stroke="{c}" stroke-width="1.6" fill="none" stroke-linecap="round"/>'
           '<path d="M8 17.5h9" stroke="{c}" stroke-width="1.6" stroke-linecap="round"/>',
    'sail': '<path d="M12.5 5.5v10M13.3 6 17.5 14.5h-4.2z" stroke="{c}" stroke-width="1" fill="{c}"/>'
            '<path d="M6.5 15.5h11l-1.6 2.2H8.1z" fill="{c}"/>',
    'rowing': '<path d="M5 13.5h14c-1.1 1.8-3.4 2.8-7 2.8s-5.9-1-7-2.8z" fill="{c}"/>'
              '<path d="M8.5 7.5 15.5 17" stroke="{c}" stroke-width="1.4" stroke-linecap="round"/>',
    'board': '<path d="M11.5 5.5v10.5l5-2.5z" fill="{c}"/><path d="M6 17h12" stroke="{c}" stroke-width="1.8"'
             ' stroke-linecap="round"/>',
    'ramp': '<path d="M5.5 8.5 18.5 17" stroke="{c}" stroke-width="1.6"/>'
            '<path d="M7.5 7.5h6.5c-.5 1.4-1.6 2.2-3.2 2.2s-2.8-.8-3.3-2.2z" fill="{c}"/>',
    'waterbike': '<circle cx="12.5" cy="7.5" r="1.5" fill="{c}"/><path d="M12 9.5 10.5 13h4l1.5-2"'
                 ' stroke="{c}" stroke-width="1.5" fill="none" stroke-linecap="round"/>'
                 '<path d="M5.5 14h12.5l-1.5 2.5h-9z" fill="{c}"/>'
                 '<path d="M5 18.5q1.6-1.2 3.25 0t3.25 0 3.25 0 3.25 0" stroke="{c}" stroke-width="1.2" fill="none"/>',
    'swim': '<circle cx="9" cy="8.5" r="1.6" fill="{c}"/><path d="M7.5 13l4-2.3 3.5 2.3" stroke="{c}"'
            ' stroke-width="1.6" fill="none" stroke-linecap="round"/>'
            '<path d="M5.5 16q1.6-1.4 3.25 0t3.25 0 3.25 0 3.25 0" stroke="{c}" stroke-width="1.4" fill="none"/>',
    'left': '<path d="M18 12H6.5M10 8.5 6.5 12l3.5 3.5"' + ARROW.replace('"2"', '"2.4"') + '/>',
    'right': '<path d="M6 12h11.5M14 8.5l3.5 3.5-3.5 3.5"' + ARROW.replace('"2"', '"2.4"') + '/>',
    'bend-left': '<path d="M15 18.5c0-3.5-6-3.5-6-7.5V6M6.7 8.3 9 6l2.3 2.3"' + ARROW + '/>',
    'bend-right': '<path d="M9 18.5c0-3.5 6-3.5 6-7.5V6M12.7 8.3 15 6l2.3 2.3"' + ARROW + '/>',
    'keep-left': '<path d="M14 18.5V6M11.7 8.3 14 6l2.3 2.3"' + ARROW + '/><path d="M8 5.5v13" stroke="{c}"'
                 ' stroke-width="2.4"/>',
    'keep-right': '<path d="M10 18.5V6M7.7 8.3 10 6l2.3 2.3"' + ARROW + '/><path d="M16 5.5v13" stroke="{c}"'
                  ' stroke-width="2.4"/>',
    'cross-left': '<path d="M17 18 7.5 8.5M7 12.5V8h4.5"' + ARROW + '/>',
    'cross-right': '<path d="M7 18l9.5-9.5M12.5 8H17v4.5"' + ARROW + '/>',
    'bar': '<path d="M6 12h12" stroke="{c}" stroke-width="3.2"/>',
    'dot': '<circle cx="12" cy="12" r="3.2" fill="{c}"/>',
    'vbar': '<path d="M12 6v12" stroke="{c}" stroke-width="3.2"/>',
    'cross': '<path d="M12 5.5v13M5.5 12h13" stroke="{c}" stroke-width="2.6"/>',
    # The channel is written below.
    'vhf': '<text x="12" y="9.2" font-family="sans-serif" font-size="6" font-weight="bold" text-anchor="middle"'
           ' fill="{c}">VHF</text>',
    # The limit is written in the free part.
    'depth': '<path d="M4 20h16l-8-6z" fill="{c}"/>',
    'headroom': '<path d="M4 4h16l-8 6z" fill="{c}"/>',
    'width': '<path d="M4 4.5v15l5-7.5zM20 4.5v15l-5-7.5z" fill="{c}"/>',
    'cable': '<path d="M13.5 5 8.5 12.5h3.5L10 19l5.5-8H12z" fill="{c}"/>',
    'weir': '<path d="M4.5 8.5h15v3h-15z" fill="{c}"/>'
            '<path d="M5.5 11v4.5M8.75 11v4.5M12 11v4.5M15.25 11v4.5M18.5 11v4.5" stroke="{c}" stroke-width="1.6"/>',
    'ferry': '<path d="M5 7.5h14M12 7.5v4" stroke="{c}" stroke-width="1.3"/>'
             '<path d="M6 13h12l-1.8 3.5H7.8z" fill="{c}"/>',
    'tap': '<path d="M7 8.5h7v2.5H7zM14 7.5h3v4h-3z" fill="{c}"/><path d="M10.5 11v2" stroke="{c}"'
           ' stroke-width="1.6"/><path d="M10.5 14.2c1 1.3 1.4 2 1.4 2.6a1.4 1.4 0 0 1-2.8 0c0-.6.4-1.3 1.4-2.6z"'
           ' fill="{c}"/>',
    'phone': '<path d="M8.3 6.2h2.4l1 3-1.6 1.1a7 7 0 0 0 3.6 3.6l1.1-1.6 3 1v2.4a1.3 1.3 0 0 1-1.3 1.3'
             'A10.5 10.5 0 0 1 7 7.5a1.3 1.3 0 0 1 1.3-1.3z" fill="{c}"/>',
    'none': '',
}
RED = '#D32F2F'
BLUE = '#1565C0'
BLACK = '#212121'
BOARD = f'<rect x="2" y="2" width="20" height="20" fill="{WHITE}" stroke="{RED}" stroke-width="2.4"/>'
WIDE_BOARD = f'<rect x="1.5" y="5.5" width="21" height="13" fill="{WHITE}" stroke="{RED}" stroke-width="2.2"/>'
BLUE_BOARD = f'<rect x="1.5" y="1.5" width="21" height="21" fill="{BLUE}" stroke="{WHITE}"/>'


def prohibition(glyph):
    """A: a white board, red frame and a red bar over the black symbol."""
    return BOARD + GLYPHS[glyph].format(c=BLACK) + f'<path d="M4.5 4.5 19.5 19.5" stroke="{RED}" stroke-width="2.2"/>'


def regulation(glyph):
    """B and C: a white board with a red frame and a black symbol."""
    return BOARD + GLYPHS[glyph].format(c=BLACK)


def information(glyph):
    """E: a blue board with a white symbol."""
    return BLUE_BOARD + GLYPHS[glyph].format(c=WHITE)


def split(left, right, frame):
    return (f'<rect x="1.5" y="1.5" width="21" height="21" fill="{right}" stroke="{frame}"/>'
            f'<path d="M2 2h10v20H2z" fill="{left}"/>')


SIGN_SIZES = {'m': 20, 's': 15}
SIGN_ICONS = {
    # A.1: red, white, red.
    'no-entry': f'<rect x="1.5" y="1.5" width="21" height="21" fill="{RED}" stroke="{WHITE}"/>'
                f'<path d="M2 9.5h20v5H2z" fill="{WHITE}"/>',
    'no-overtaking': prohibition('overtake'),
    'no-meeting': prohibition('meet'),
    'no-berthing': prohibition('p'),
    # A.5.1: the width in meters.
    'no-berthing-limit': prohibition('none'),
    'no-anchoring': prohibition('anchor'),
    'no-mooring': prohibition('bollard'),
    'no-turning': prohibition('turn'),
    'no-wash': prohibition('waves'),
    # A.10: red on the side where passing is not allowed.
    'no-passage-left': split(RED, WHITE, RED),
    'no-passage-right': split(WHITE, RED, RED),
    'no-motor': prohibition('propeller'),
    'no-sport': prohibition('sport'),
    'no-waterski': prohibition('ski'),
    'no-sailing': prohibition('sail'),
    'no-rowing': prohibition('rowing'),
    'no-sailboard': prohibition('board'),
    'no-speed': prohibition('speed'),
    'no-launching': prohibition('ramp'),
    'no-waterbike': prohibition('waterbike'),
    'no-swimming': prohibition('swim'),
    # B.1 on a wide board.
    'move-left': WIDE_BOARD + GLYPHS['left'].format(c=BLACK),
    'move-right': WIDE_BOARD + GLYPHS['right'].format(c=BLACK),
    'bend-left': regulation('bend-left'),
    'bend-right': regulation('bend-right'),
    'keep-left': regulation('keep-left'),
    'keep-right': regulation('keep-right'),
    'cross-left': regulation('cross-left'),
    'cross-right': regulation('cross-right'),
    'stop': regulation('bar'),
    # B.6: the speed in km/h.
    'speed': regulation('none'),
    'horn': regulation('dot'),
    'lookout': regulation('vbar'),
    'give-way': regulation('cross'),
    'radio': regulation('vhf'),
    'depth': regulation('depth'),
    'headroom': regulation('headroom'),
    'width': regulation('width'),
    # C.4: an empty board, ask for the restrictions.
    'restrictions': regulation('none'),
    'distance': regulation('none'),
    # D: yellow diamonds recommend the passage.
    'recommend': '<path d="M12 1.5 22.5 12 12 22.5 1.5 12z" fill="#FBC02D" stroke="#37474F"/>',
    # E.1: green, white, green.
    'entry': f'<rect x="1.5" y="1.5" width="21" height="21" fill="{WHITE}" stroke="#2E7D32"/>'
             '<path d="M2 2h6.5v20H2zM15.5 2H22v20h-6.5z" fill="#2E7D32"/>',
    'cable': information('cable'),
    'weir': information('weir'),
    'ferry': information('ferry'),
    'berthing': information('p'),
    # E.5.1 to E.5.3: the width, the band or the number of boats side by side.
    'berthing-limit': information('none'),
    'berthing-limits': information('none'),
    'rafting': information('none'),
    'anchoring': information('anchor'),
    'mooring': information('bollard'),
    'turning': information('turn'),
    'junction': information('cross'),
    # E.11: the end of a prohibition, a white board crossed out in blue.
    'prohibition-ends': f'<rect x="1.5" y="1.5" width="21" height="21" fill="{WHITE}" stroke="{BLUE}"/>'
                        f'<path d="M5 19 19 5" stroke="{BLUE}" stroke-width="3"/>',
    'water': information('tap'),
    'phone': information('phone'),
    'motor': information('propeller'),
    'sport': information('sport'),
    'waterski': information('ski'),
    'sailing': information('sail'),
    'rowing': information('rowing'),
    'sailboard': information('board'),
    'speed-ok': information('speed'),
    'launching': information('ramp'),
    'waterbike': information('waterbike'),
    'swimming': information('swim'),
    'radio-info': information('vhf'),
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
        for name, body in SIGN_ICONS.items():
            write(out, f'ws-sign-{name}', body, SIGN_SIZES)
        write(out, 'ws-flow', FLOW.format(**FLOW_THEMES[theme]), FLOW_SIZES)
    print(f'Wrote {len(ICONS) + len(SMALL_ICONS) + len(SIGN_ICONS) + 1} icons for light and dark', file=sys.stderr)


if __name__ == '__main__':
    main()
