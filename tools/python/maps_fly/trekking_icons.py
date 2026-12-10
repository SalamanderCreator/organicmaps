#!/usr/bin/env python3
"""Maps&Fly: writes the colored icons of the trekking (layer "Mehrtagestour") and camper (layer "Wohnmobil") styles.

Each icon is a colored badge with a white rim and a white pictogram, some with a second accent color.
Pictograms of train, cart, basket, bakery and marketplace are the Organic Maps ones; the rest are drawn
here. Run from the repository root, then tools/unix/generate_symbols.sh.
"""

import re
import sys
from pathlib import Path

# Pixels at mdpi of the big (-m) and small (-s) variant; the normal Organic Maps icons have 18 and 12-14.
SIZES = {'m': 20, 's': 15}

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
    body = re.sub(r'<rect (x="1" y="1" )?width="2[24]" height="2[24]"[^>]*/>', '', body)
    return body


def om_embed(name, x=4.0, size=16.0, inner=None):
    """An Organic Maps icon of any size placed into a square at (x, x). Its pictogram is made white, or, with
    inner, keeps white parts and takes the inner color for the dark details."""
    svg = (ROOT / 'data/styles/default/light/symbols' / f'{name}.svg').read_text()
    view_box = re.search(r'viewBox="([^"]+)"', svg).group(1)
    body = re.search(r'<svg[^>]*>(.*)</svg>', svg, re.S).group(1)
    body = re.sub(r'<title>.*?</title>', '', body)
    body = re.sub(r'<circle( id="Oval")? cx="(9|12)" cy="(9|12)" r="(8\.25|9|11|12)"[^>]*/>', '', body)
    body = re.sub(r'(fill|stroke)="#(?!fff")[0-9a-fA-F]{3,6}"', rf'\1="{inner or WHITE}"', body)
    body = re.sub(r'opacity="[^"]*"', '', body)
    # A group with a transform instead of a nested <svg>, which the Qt SVG renderer of the skin generator ignores.
    vx, vy, vw, _ = (float(v) for v in view_box.split())
    scale = size / vw
    return f'<g transform="translate({x} {x}) scale({scale:.4f}) translate({-vx} {-vy})">{body}</g>'


def badge(color, square=False):
    if square:
        return (f'<rect width="24" height="24" rx="4" fill="{WHITE}"/>'
                f'<rect x="1.5" y="1.5" width="21" height="21" rx="3" fill="{color}"/>')
    return f'<circle cx="12" cy="12" r="12" fill="{WHITE}"/><circle cx="12" cy="12" r="10.5" fill="{color}"/>'


DROP = 'M12 4.5C10.6 6.6 7.6 10.4 7.6 13.4a4.4 4.4 0 0 0 8.8 0C16.4 10.4 13.4 6.6 12 4.5z'
# A tap with a falling drop, for built water places.
TAP = ('<path d="M5.5 7.2h6.2V5.8h1.6v1.4h1.2a3 3 0 0 1 3 3v2h-2.6v-1.6a.9.9 0 0 0-.9-.9H5.5z" fill="{c}"/>'
       '<path d="M15.8 13.6c-.7 1.1-1.7 2.4-1.7 3.4a1.7 1.7 0 0 0 3.4 0c0-1-1-2.3-1.7-3.4z" fill="{c}"/>')
# A drop over waves, for springs.
SPRING = ('<path d="M12 4.3C11 5.8 8.9 8.4 8.9 10.5a3.1 3.1 0 0 0 6.2 0C15.1 8.4 13 5.8 12 4.3z" fill="{c}"/>'
          '<path d="M6.5 16.2q1.4-1.2 2.75 0t2.75 0 2.75 0 2.75 0M6.5 18.8q1.4-1.2 2.75 0t2.75 0 2.75 0 2.75 0"'
          ' stroke="{c}" stroke-width="1.4" fill="none" stroke-linecap="round"/>')
NOT_DRINKABLE = ('<path d="M6.3 17.7 17.7 6.3" stroke="#78909C" stroke-width="3.6" stroke-linecap="round"/>'
                 '<path d="M6.3 17.7 17.7 6.3" stroke="#E53935" stroke-width="2" stroke-linecap="round"/>')
HOUSE = 'M12 5.2 4.8 11.4h1.9v7.4h10.6v-7.4h1.9z'

ICONS = {
    # Built water: taps, drinking fountains, water points and wells.
    'trek-water': badge('#1565C0') + TAP.format(c=WHITE),
    'trek-water-no': badge('#78909C') + TAP.format(c=WHITE) + NOT_DRINKABLE,
    # Natural water: springs.
    'trek-spring': badge('#00838F') + SPRING.format(c=WHITE),
    'trek-spring-no': badge('#78909C') + SPRING.format(c=WHITE) + NOT_DRINKABLE,
    # Train stations and halts.
    'trek-train': badge('#C62828', square=True) + om_pictogram('train-m'),
    # Bus stops.
    'trek-bus': badge('#2E7D32', square=True) + om_pictogram('bus-m'),
    # Food.
    'trek-supermarket': badge('#2E7D32') + om_pictogram('supermarket-m'),
    'trek-food': badge('#558B2F') + om_pictogram('convenience-m').replace('#8c5f93', '#558B2F'),
    'trek-bakery': badge('#EF6C00') + om_pictogram('bakery-m'),
    'trek-marketplace': badge('#558B2F') + om_pictogram('marketplace-m'),
    'trek-restaurant': badge('#AD1457') + om_pictogram('restaurant-m'),
    'trek-cafe': badge('#795548') + om_pictogram('cafe-m'),
    # Huts and shelters.
    # Staffed mountain hut: house with a red roof.
    'trek-alpine-hut': badge('#B23A1E') + f'<path d="{HOUSE}" fill="{WHITE}"/>'
                       '<path d="M12 5.2 4.8 11.4h2.6L12 7.4l4.6 4h2.6z" fill="#FFCDD2"/>'
                       '<rect x="10.6" y="14.2" width="2.8" height="4.6" fill="#B23A1E"/>',
    # Self-catering hut: house with a fire.
    'trek-wilderness-hut': badge('#6D4C41') + f'<path d="{HOUSE}" fill="{WHITE}"/>'
                           '<path d="M12 11.6c-1 1.2-2 2.4-2 3.8a2 2 0 0 0 4 0c0-.8-.4-1.4-.8-1.9-.2.6-.5.9-.9 1 .3-1'
                           '.1-2-.3-2.9z" fill="#FF8F00"/>',
    # Bivouac hut: a round metal box.
    'trek-bivouac-hut': badge('#E65100') +
                        f'<path d="M5.5 18.5v-5a6.5 6.5 0 0 1 13 0v5z" fill="{WHITE}"/>'
                        '<path d="M8.2 18.5v-5a3.8 3.8 0 0 1 7.6 0v5" stroke="#E65100" stroke-width="1" fill="none"/>'
                        '<rect x="10.8" y="14.5" width="2.4" height="4" fill="#E65100"/>',
    # Boofen (rock overhangs to sleep under, told by their name): a sleeping bag under an overhanging rock.
    'trek-boofe': badge('#8D6E63') +
                  f'<path d="M4.5 11.5C5.2 7.6 8.8 5.2 13.2 5.3c3.7.1 6.3 2.3 6.3 5.6v7.6H17v-6.7c0-1.3-1.1-2-2.6-2'
                  f'H8.2c-1.6 0-2.8.6-3.7 1.7z" fill="{WHITE}"/>'
                  f'<rect x="6" y="15.3" width="8.4" height="2.4" rx="1.2" fill="{WHITE}"/>'
                  f'<circle cx="15.4" cy="16.5" r="1.2" fill="{WHITE}"/>'
                  f'<path d="M4.5 18.8h15" stroke="{WHITE}" stroke-width="1.1"/>',
    # Shelters and lean-tos: a roof on posts.
    'trek-shelter': badge('#546E7A') +
                    f'<path d="M12 5.5 4.5 11.5h2.3L12 7.6l5.2 3.9h2.3z" fill="{WHITE}"/>'
                    f'<path d="M7.8 11v7.5M16.2 11v7.5M5.5 18.8h13" stroke="{WHITE}" stroke-width="1.6"/>',
    # Camp sites.
    'trek-camp': badge('#388E3C') + om_pictogram('campsite-m'),
    # Bivouac places, told by their name: a small tent under a star.
    'trek-bivouac': badge('#1B5E20') +
                    f'<path d="M4.8 18.6 12 9.4l7.2 9.2z" fill="{WHITE}"/>'
                    '<path d="M10.2 18.6 12 15.2l1.8 3.4z" fill="#1B5E20"/>'
                    '<path d="m12 3.6.8 1.7 1.9.2-1.4 1.3.4 1.9L12 7.8l-1.7.9.4-1.9-1.4-1.3 1.9-.2z" fill="#FFD54F"/>',
    # Canoe rest places and access points: a canoe with a paddle over water.
    'trek-canoe': badge('#0277BD') +
                  f'<path d="M4.5 12.5h15c-1.2 2-3.6 3-7.5 3s-6.3-1-7.5-3z" fill="{WHITE}"/>'
                  f'<path d="M8 6.5 16.5 15" stroke="{WHITE}" stroke-width="1.2" stroke-linecap="round"/>'
                  '<path d="m16 14.4 1.9 1.9-.9.9-1.9-1.9z" fill="#FFD54F"/>'
                  f'<path d="M5.5 18.3q1.6-1.2 3.25 0t3.25 0 3.25 0 3.25 0" stroke="{WHITE}" stroke-width="1.3"'
                  ' fill="none" stroke-linecap="round"/>',
    # Fast food.
    'trek-fastfood': badge('#D81B60') + om_pictogram('fastfood-m'),
    # Locks, weirs and dams on rivers.
    'trek-lock': badge('#283593', square=True) +
                 f'<path d="M7 5v14M17 5v14" stroke="{WHITE}" stroke-width="2.2"/>'
                 f'<path d="M7 11h10" stroke="{WHITE}" stroke-width="1.2"/>'
                 '<path d="M8.1 14.5q1 -.8 2 0t2 0 2 0 2 0" stroke="#90CAF9" stroke-width="1.2" fill="none"/>',
    'trek-weir': badge('#283593', square=True) +
                 f'<path d="M4.5 9h7v6h8" stroke="{WHITE}" stroke-width="2" fill="none" stroke-linejoin="round"/>'
                 '<path d="M11.5 9.5q1.6 2.5 0 5.5" stroke="#90CAF9" stroke-width="1.3" fill="none"/>'
                 '<path d="M5 18q1.2-.9 2.4 0t2.4 0 2.4 0 2.4 0 2.4 0" stroke="#90CAF9" stroke-width="1.2" fill="none"/>',
    'trek-dam': badge('#283593', square=True) +
                f'<path d="M9 5h4l4.5 14h-13z" fill="{WHITE}"/>'
                '<path d="M4.5 9q1-.8 2 0t2 0M4.5 12q1-.8 2 0t2 0" stroke="#90CAF9" stroke-width="1.2" fill="none"/>',
    # Churches and chapels: a white cross with a golden middle.
    'trek-church': badge('#6A1B9A') +
                   f'<path d="M10.8 4.5h2.4v3.6h3.6v2.4h-3.6v9h-2.4v-9H7.2V8.1h3.6z" fill="{WHITE}"/>'
                   '<circle cx="12" cy="9.3" r="0.9" fill="#FFC107"/>',
    # Cemeteries: a big grave stone with a cross.
    'trek-cemetery': badge('#455A64') +
                     f'<path d="M6.8 19.5V10a5.2 5.2 0 0 1 10.4 0v9.5z" fill="{WHITE}"/>'
                     '<path d="M11.1 7.6h1.8v2.2h2.2v1.7h-2.2v5h-1.8v-5H8.9V9.8h2.2z" fill="#455A64"/>',
    # Ruins: a broken wall.
    'trek-ruins': badge('#8D6E63') +
                  f'<path d="M5.5 19V11l1.6-1.4V8h1.8v3.5l1.6-1.2V13l1.5-.8 1.3 1.2V9.5l1.7-1.5 1.3 2V7.5h1.8'
                  f'V12l.9 1.5V19z" fill="{WHITE}"/>'
                  '<path d="M5.5 15.5h13M9 15.5v3.5M15 15.5v3.5M12 12.5v3" stroke="#8D6E63" stroke-width=".9"/>',
    # Castles, palaces and forts: two crenellated towers and a wall with a gate, like the OpenStreetMap symbol.
    'trek-castle': badge('#5D4037') +
                   f'<path d="M5 19.5V6.5h1.3v1.1h1.2V6.5h1.3v3.3H10V11h1V9.8h2V11h1V9.8h1.2V6.5h1.3v1.1h1.2V6.5H19'
                   f'v13z" fill="{WHITE}"/>'
                   '<path d="M10.6 19.5v-3a1.4 1.4 0 0 1 2.8 0v3z" fill="#5D4037"/>'
                   '<path d="M6.3 10.2h1.2v2h-1.2zM16.5 10.2h1.2v2h-1.2z" fill="#5D4037"/>',
    # Caves: the arch of the OpenStreetMap / Organic Maps cave symbol.
    'trek-cave': badge('#4E4E4E') + om_embed('cave-m', 2, 20),
}


# Maps&Fly: the icons of the camper style (layer "Wohnmobil"), same look as the trekking icons.
CAMPER_ICONS = {
    'camper-caravan': badge('#00695C') + om_embed('caravan_site-m', 2.5, 19),
    'camper-camp': ICONS['trek-camp'],
    'camper-parking': badge('#1565C0', square=True) +
                      f'<path d="M8.2 18.5V5.5h4.6a4.1 4.1 0 0 1 0 8.2h-2v4.8zm2.6-7.2h1.9a1.7 1.7 0 0 0 0-3.4h-1.9z"'
                      f' fill="{WHITE}"/>',
    'camper-toilets': badge('#455A64') + om_embed('toilets-m', 2.5, 19),
    'camper-supermarket': ICONS['trek-supermarket'],
    'camper-fuel': badge('#424242') + om_embed('fuel-m', 2.5, 19),
    'camper-dump': badge('#6D4C41') + om_embed('dump-station-m', 3, 18),
    'camper-water': ICONS['trek-water'],
    'camper-rest-area': badge('#558B2F') + om_embed('picnic-m', 2.5, 19),
    'camper-shower': badge('#0277BD') + om_embed('shower-m', 2.5, 19),
    'camper-laundry': badge('#7B1FA2') + om_embed('laundry-m', 3, 18, inner='#7B1FA2'),
    'camper-waste': badge('#546E7A') + om_embed('waste-basket-m', 1, 22),
    'camper-recycling': badge('#2E7D32') + om_embed('recycling-m', 2.5, 19),
}
ICONS.update(CAMPER_ICONS)
ICONS['trek-toilets'] = CAMPER_ICONS['camper-toilets']
ICONS['trek-shower'] = CAMPER_ICONS['camper-shower']


def main():
    for theme in ('light', 'dark'):
        out = Path(str(SYMBOLS).format(theme))
        for old in [*out.glob('trek-*.svg'), *out.glob('camper-*.svg')]:
            old.unlink()
        for name, body in ICONS.items():
            for suffix, size in SIZES.items():
                svg = (f'<svg version="1.1" viewBox="0 0 24 24" width="{size}" height="{size}"'
                       f' xmlns="http://www.w3.org/2000/svg">\n <title>{name}-{suffix}</title>\n {body}\n</svg>\n')
                (out / f'{name}-{suffix}.svg').write_text(svg)
    print(f'Wrote {len(ICONS)} icons for light and dark', file=sys.stderr)


if __name__ == '__main__':
    main()
