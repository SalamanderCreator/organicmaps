#!/usr/bin/env python3
"""Maps&Fly: builds the file of the "Wassersport" overlay (ODbL, OpenStreetMap contributors).

The Organic Maps maps lack what canoeists need most: closures, portages, whitewater, river kilometers,
clearances under bridges, buoys and fairways. They also keep access points, slipways and boat rentals only
from zoom 16. One Overpass query per country gets them all; see libs/map/watersport_layer.hpp for the reader.

Format (little endian): "WSP2", uint32 count of places, per place uint8 type, uint8 min zoom, uint8 until zoom
(0: always), uint8 sign (an index into SIGNS, 0 for other places and unknown notices), int32 lat and lon in
1e-7 degrees, then the strings name, label (the value written on a notice board), info and OSM id, each a uint16
byte length and UTF-8. Then uint32 count of lines, per line uint8 type, uint8 whitewater grade, uint32 count of
points and the points.

With --cache, the places of each country are kept in that folder for a month: each run asks Overpass only for
the countries without recent places, as many as fit into --budget, and writes the file with all it has.

Usage: watersport.py OUTPUT.bin [--countries AT,CZ,DE] [--cache DIR] [--budget SECONDS]
"""

import argparse
import json
import math
import os
import re
import socket
import struct
import subprocess
import sys
import time
import urllib.parse
import urllib.request

# Europe without Russia and Belarus (Marisa, 2026-11-30), Marisa's countries and neighbours first; Slovenia
# first of all for its whitewater (Marisa, 2026-11-30).
DEFAULT_COUNTRIES = ["SI", "DE", "AT", "CZ", "CH", "PL", "SK", "HU", "IT", "FR", "NL", "BE", "LU", "DK", "SE", "NO",
                     "FI", "HR", "BA", "RS", "ME", "AL", "MK", "GR", "BG", "RO", "MD", "UA", "LT", "LV", "EE", "GB",
                     "IE", "IS", "ES", "PT", "AD", "MC", "LI", "SM", "MT", "CY", "XK"]
OVERPASS_URLS = [
    "https://overpass-api.de/api/interpreter",
    "https://overpass.private.coffee/api/interpreter",
    "https://overpass.kumi.systems/api/interpreter",
]
QUERY_TIMEOUT_S = 600
# Countries fetched less than this ago keep their places, so each build asks only for the missing or old ones.
CACHE_MAX_AGE_S = 30 * 24 * 3600
# Raised when the query or the kept tags change (2: notices and lights, 3: distance marks, 4: numbered notice
# boards): older places are asked again and kept until then.
CACHE_VERSION = 4


def cache_file(cache, unit, version=CACHE_VERSION):
    return os.path.join(cache, f"{unit}.json" if version == 1 else f"{unit}.v{version}.json")
USER_AGENT = "Maps&Fly watersport builder (github.com/SalamanderCreator/organicmaps)"

# Place types, as WatersportLayer::PointType.
ACCESS, REST, SLIPWAY, RENTAL, CLUB, LOCK, WEIR, DAM, RAPIDS, PORTAGE, CLOSED, KM, CLEARANCE, BUOY_RED, BUOY_GREEN, \
    BUOY_YELLOW, BUOY_CARDINAL, BUOY_DANGER, BUOY_SAFE, NOTICE, LIGHT = range(21)
# Line types, as WatersportLayer::LineType.
LINE_CLOSED, LINE_PORTAGE, LINE_WHITEWATER, LINE_FAIRWAY = range(4)

# Asked state by state.
BIG_COUNTRIES = ("DE", "FR", "IT", "PL", "ES", "GB", "SE", "NO", "FI", "UA", "RO")
# Closures count on these only; ditches and drains closed for boats are no news to canoeists.
NAVIGABLE = ("river", "canal", "stream", "tidal_channel")
BUOYS = "^(buoy|beacon)_(lateral|cardinal|isolated_danger|safe_water|special_purpose)$"
# Tags shown when a place is tapped.
INFO_KEYS = ["canoe", "canoe:conditional", "boat", "boat:conditional", "whitewater", "whitewater:section_grade",
             "whitewater:rapid_grade", "whitewater:section_name", "distance", "maxheight",
             "seamark:bridge:clearance_height", "seamark:type", "seamark:notice:category", "seamark:notice:function",
             "seamark:notice:information", "seamark:light:colour", "seamark:light:character", "seamark:light:period",
             "opening_hours", "fee", "operator", "access", "description", "note", "website", "phone"]
# The symbols of notice boards, as WatersportLayer::kSigns: "ws-sign-" + name. 0 is the plain notice board.
SIGNS = ["", "no-entry", "no-overtaking", "no-meeting", "no-berthing", "no-berthing-limit", "no-anchoring",
         "no-mooring", "no-turning", "no-wash", "no-passage-left", "no-passage-right", "no-motor", "no-sport",
         "no-waterski", "no-sailing", "no-rowing", "no-sailboard", "no-speed", "no-launching", "no-waterbike",
         "no-swimming", "move-left", "move-right", "bend-left", "bend-right", "keep-left", "keep-right", "cross-left",
         "cross-right", "stop", "speed", "horn", "lookout", "give-way", "radio", "depth", "headroom", "width",
         "restrictions", "distance", "recommend", "entry", "cable", "weir", "ferry", "berthing", "berthing-limit",
         "berthing-limits", "rafting", "anchoring", "mooring", "turning", "junction", "prohibition-ends", "water",
         "phone", "motor", "sport", "waterski", "sailing", "rowing", "sailboard", "speed-ok", "launching", "waterbike",
         "swimming", "radio-info"]
# The CEVNI seamark:notice:category values (wiki.openstreetmap.org/wiki/Seamarks/CEVNI_Notice_Marks) and their
# sign; values starting with a key of PREFIX_SIGNS take its sign.
CATEGORY_SIGNS = {
    "no_entry": "no-entry", "closed_area": "no-entry", "no_overtaking": "no-overtaking",
    "no_convoy_overtaking": "no-overtaking", "no_passing": "no-meeting", "no_convoy_passing": "no-meeting",
    "no_berthing": "no-berthing", "no_berthing_lateral_limit": "no-berthing-limit", "no_anchoring": "no-anchoring",
    "no_mooring": "no-mooring", "no_turning": "no-turning", "no_wash": "no-wash",
    "no_passage_left": "no-passage-left", "no_passage_right": "no-passage-right", "no_motor_craft": "no-motor",
    "no_sport_craft": "no-sport", "no_waterskiing": "no-waterski", "no_sailing_craft": "no-sailing",
    "no_unpowered_craft": "no-rowing", "no_sailboards": "no-sailboard", "no_high_speeds": "no-speed",
    "no_waterbikes": "no-waterbike", "no_launching_beaching": "no-launching", "no_swimming": "no-swimming",
    "move_to_left": "move-left", "move_to_right": "move-right", "move_to_port": "bend-left",
    "move_to_starboard": "bend-right", "keep_to_port": "keep-left", "keep_to_starboard": "keep-right",
    "cross_to_port": "cross-left", "cross_to_starboard": "cross-right", "stop": "stop", "speed_limit": "speed",
    "sound_horn": "horn", "keep_lookout": "lookout", "give_way_junction": "give-way",
    "give_way_crossing": "give-way", "make_radio_contact": "radio", "limited_depth": "depth",
    "limited_headroom": "headroom", "limited_width": "width", "navigation_restrictions": "restrictions",
    "channel_distance_left": "distance", "channel_distance_right": "distance", "entry_permitted": "entry",
    "overhead_cable": "cable", "weir": "weir", "ferry_non_independent": "ferry", "ferry_independent": "ferry",
    "berthing_permitted": "berthing", "berthing_lateral_limit": "berthing-limit",
    "berthing_lateral_limits": "berthing-limits", "berth_rafting_limit": "rafting",
    "vehicle_loading_berth": "berthing", "anchoring_permitted": "anchoring", "mooring_permitted": "mooring",
    "turning_area": "turning", "prohibition_ends": "prohibition-ends", "drinking_water": "water",
    "telephone": "phone", "motor_craft_permitted": "motor", "sport_craft_permitted": "sport",
    "waterskiing_permitted": "waterski", "sailing_craft_permitted": "sailing",
    "unpowered_craft_permitted": "rowing", "sailboards_permitted": "sailboard", "kitesurfing_permitted": "sailboard",
    "high_speeds_permitted": "speed-ok", "waterbikes_permitted": "waterbike",
    "launching_beaching_permitted": "launching", "swimming_information": "swimming",
    "radio_information": "radio-info",
}
PREFIX_SIGNS = {"channel_": "recommend", "opening_to_": "recommend", "proceed_to_": "recommend",
                "berthing_": "berthing", "berth_": "berthing", "secondary_waterway_": "junction",
                "main_waterway_": "junction"}


# Signs with a value written on them, as on the real board: limits in meters, km/h or the radio channel.
VALUE_SIGNS = ("no-berthing-limit", "speed", "radio", "radio-info", "depth", "headroom", "width", "distance",
               "berthing-limit", "berthing-limits", "rafting")


def board_of(text):
    """(SIGNS index, value) of the first board of a notice mark from its info lines; None without any board."""
    lines = dict(line.split("=", 1) for line in text.split("\n") if "=" in line)
    for prefix in ["seamark:notice:"] + [f"seamark:notice:{n}:" for n in range(1, 10)]:
        category = lines.get(prefix + "category", "").split(";")[0].strip()
        if not category:
            continue
        name = CATEGORY_SIGNS.get(category) or next(
            (v for k, v in PREFIX_SIGNS.items() if category.startswith(k)), "")
        value = ""
        if name in VALUE_SIGNS:
            information = lines.get(prefix + "information", "")
            if name == "rafting":
                found = re.search(r"\b[IVX]+\b", information)
            else:
                found = re.search(r"\d+(?:[.,]\d+)?(?:\s*-\s*\d+(?:[.,]\d+)?)?", information)
            value = found.group(0).replace(".", ",").replace(" ", "") if found else ""
        return SIGNS.index(name), value
    return None


ROMAN = {1: "I", 2: "II", 3: "III", 4: "IV", 5: "V", 6: "VI"}


def ipv4_only():
    # GitHub runners have no IPv6 route, and Python does not always fall back to IPv4.
    original = socket.getaddrinfo

    def getaddrinfo(host, port, family=0, *args, **kwargs):
        return original(host, port, socket.AF_INET, *args, **kwargs)

    socket.getaddrinfo = getaddrinfo


def log(*args):
    print("watersport:", *args, file=sys.stderr)


def area_filter(unit):
    """The Overpass area of a country ("DE"), of one of its parts ("DE-BY") or of a tile's country ("FR~3")."""
    unit = unit.split("~")[0]
    if "-" in unit:
        return f'area["ISO3166-2"="{unit}"]'
    return f'area["ISO3166-1"="{unit}"][admin_level=2]'


# The bounds of the parts of big countries, (south, west, north, east), filled by fetch_parts. Those of
# Germany are known, so that a busy server cannot hold its states up.
PART_BOUNDS = {
    "DE-BB": (51.35, 11.25, 53.56, 14.77), "DE-BE": (52.33, 13.08, 52.68, 13.77),
    "DE-BW": (47.53, 7.51, 49.80, 10.50), "DE-BY": (47.27, 8.97, 50.57, 13.84),
    "DE-HB": (53.01, 8.48, 53.61, 8.99), "DE-HE": (49.39, 7.77, 51.66, 10.24),
    "DE-HH": (53.39, 8.10, 53.97, 10.33), "DE-MV": (53.10, 10.59, 54.69, 14.42),
    "DE-NI": (51.29, 6.65, 53.90, 11.60), "DE-NW": (50.32, 5.86, 52.53, 9.46),
    "DE-RP": (48.97, 6.11, 50.94, 8.51), "DE-SH": (53.36, 7.86, 55.06, 11.32),
    "DE-SL": (49.11, 6.36, 49.64, 7.41), "DE-SN": (50.17, 11.87, 51.69, 15.04),
    "DE-ST": (50.94, 10.56, 53.04, 13.19), "DE-TH": (50.20, 9.87, 51.65, 12.65),
}


# The bounds of the countries asked tile by tile, (south, west, north, east): the busy servers give up on the
# areas of big countries and of those with many seamarks. Overseas parts are left out.
COUNTRY_BOUNDS = {
    "AT": (46.3, 9.5, 49.1, 17.2), "CZ": (48.5, 12.0, 51.1, 18.9), "CH": (45.8, 5.9, 47.9, 10.5),
    "PL": (49.0, 14.1, 54.9, 24.2), "SK": (47.7, 16.8, 49.7, 22.6), "HU": (45.7, 16.1, 48.6, 22.9),
    "IT": (35.4, 6.6, 47.1, 18.6), "FR": (41.3, -5.2, 51.1, 9.6), "NL": (50.7, 3.3, 53.6, 7.3),
    "BE": (49.5, 2.5, 51.6, 6.4), "DK": (54.5, 8.0, 57.8, 15.2), "SE": (55.3, 11.0, 69.1, 24.2),
    "NO": (57.9, 4.5, 71.2, 31.2), "FI": (59.7, 20.5, 70.1, 31.6), "HR": (42.4, 13.4, 46.6, 19.5),
    "BA": (42.5, 15.7, 45.3, 19.7), "RS": (42.2, 18.8, 46.2, 23.0), "GR": (34.8, 19.3, 41.8, 29.7),
    "BG": (41.2, 22.3, 44.3, 28.7), "RO": (43.6, 20.2, 48.3, 29.8), "UA": (44.3, 22.1, 52.4, 40.3),
    "LT": (53.9, 20.9, 56.5, 26.9), "LV": (55.6, 20.9, 58.1, 28.3), "EE": (57.5, 21.7, 59.7, 28.3),
    "GB": (49.8, -8.7, 60.9, 1.8), "IE": (51.4, -10.7, 55.4, -5.9), "IS": (63.3, -24.6, 66.6, -13.4),
    "ES": (35.9, -9.4, 43.8, 4.4), "PT": (36.9, -9.6, 42.2, -6.1),
}
TILE_DEGREES = 3.0


def country_tiles(country):
    """The tiles "FR~0", "FR~1", ... of a country of COUNTRY_BOUNDS; their bounds go into PART_BOUNDS."""
    south, west, north, east = COUNTRY_BOUNDS[country]
    rows = math.ceil((north - south) / TILE_DEGREES)
    columns = math.ceil((east - west) / TILE_DEGREES)
    tiles = []
    for row in range(rows):
        for column in range(columns):
            name = f"{country}~{len(tiles)}"
            s, w = south + row * TILE_DEGREES, west + column * TILE_DEGREES
            PART_BOUNDS[name] = (round(s, 2), round(w, 2), round(min(s + TILE_DEGREES, north), 2),
                                 round(min(w + TILE_DEGREES, east), 2))
            tiles.append(name)
    return tiles


def overpass_query(unit):
    # Parts are asked by their bounds: the servers answer bounds quickly where areas time out or fail
    # (Brandenburg, Hamburg), and the places of neighbours are dropped as duplicates at the end.
    bounds = PART_BOUNDS.get(unit)
    # Tiles keep to their country, so that no places of Russia or Belarus come in.
    tile = "~" in unit
    a = "" if bounds and not tile else "(area.c)"
    parts = [
        f"nwr{a}[waterway~\"^(access_point|lock_gate|weir|dam|milestone|fairway)$\"];",
        f"nwr{a}[canoe~\"^(put_in|egress|portage)\"];",
        f"nwr{a}[whitewater];",
        f"nwr{a}[portage~\"^(yes|designated)$\"];",
        f"nwr{a}[leisure=slipway];",
        f"nwr{a}[amenity=boat_rental];",
        f"nwr{a}[sport~\"(^|;)(canoe|kayak)(;|$)\"];",
        f"nwr{a}[tourism~\"^(camp_site|picnic_site)$\"][name~\"wasserwander\",i];",
        f"nwr{a}[tourism~\"^(camp_site|picnic_site)$\"][canoe=yes];",
        f"way{a}[waterway][lock=yes];",
        f"way{a}[waterway~\"^(river|canal|stream|tidal_channel)$\"][~\"^(canoe|boat)(:conditional)?$\"~\"^no\"];",
        f"way{a}[waterway][maxheight];",
        f"nwr{a}[\"seamark:type\"~\"{BUOYS}\"];",
        f"nwr{a}[\"seamark:type\"~\"^(bridge|fairway)$\"];",
        f"nwr{a}[\"seamark:type\"~\"^(notice|light|light_minor|light_major|distance_mark)$\"];",
        f"way{a}[bridge][\"seamark:bridge:clearance_height\"];",
    ]
    if bounds:
        area = f"{area_filter(unit)}->.c;" if tile else ""
        return (f'[out:json][timeout:{QUERY_TIMEOUT_S}][bbox:{",".join(map(str, bounds))}];{area}('
                + "".join(parts) + ");out tags geom;")
    return (f'[out:json][timeout:{QUERY_TIMEOUT_S}];{area_filter(unit)}->.c;('
            + "".join(parts) + ");out tags geom;")


def parts_query(country):
    return (f'[out:json][timeout:120];area["ISO3166-1"="{country}"][admin_level=2]->.c;'
            f'rel(area.c)[boundary=administrative][admin_level=4]["ISO3166-2"~"^{country}-"];out tags bb;')


def fetch_parts(country, deadline):
    """The ISO 3166-2 codes of the states or regions of a big |country|, or None."""
    data = urllib.parse.urlencode({"data": parts_query(country)}).encode()
    for url in OVERPASS_URLS:
        if deadline - time.time() < 120:
            break
        try:
            answer = check_answer(download(url, data, timeout=180))
            elements = answer.get("elements", [])
            for e in elements:
                b = e.get("bounds")
                if b:
                    PART_BOUNDS[e["tags"]["ISO3166-2"]] = (b["minlat"], b["minlon"], b["maxlat"], b["maxlon"])
            codes = sorted({e["tags"]["ISO3166-2"] for e in elements})
            if codes:
                log(country, "has the parts", ",".join(codes))
                return codes
        except Exception as e:  # Any failure of a busy server: try the next one.
            log(country, "parts failed at", url, e)
    return None


def polylines(element):
    """The polylines of an element as lists of (lat, lon): one for a way, the ways of a relation."""
    if element["type"] == "way":
        lines = [element.get("geometry", [])]
    elif element["type"] == "relation":
        lines = [m.get("geometry", []) for m in element.get("members", []) if m.get("type") == "way"]
    else:
        return []
    return [pts for pts in ([(p["lat"], p["lon"]) for p in line if p] for line in lines) if len(pts) >= 2]


def point_along(points, fraction):
    """The point at |fraction| of the polyline length, points as (lat, lon)."""
    lengths = []
    for (lat1, lon1), (lat2, lon2) in zip(points, points[1:]):
        scale = math.cos(math.radians((lat1 + lat2) / 2))
        lengths.append(math.hypot(lat2 - lat1, (lon2 - lon1) * scale))
    total = sum(lengths)
    if total == 0:
        return points[0]
    target = total * fraction
    for (start, end), length in zip(zip(points, points[1:]), lengths):
        if target <= length and length > 0:
            t = target / length
            return (start[0] + (end[0] - start[0]) * t, start[1] + (end[1] - start[1]) * t)
        target -= length
    return points[-1]


def position(element):
    if element["type"] == "node":
        return (element["lat"], element["lon"])
    lines = polylines(element)
    if not lines:
        bounds = element.get("bounds")
        if not bounds:
            return None
        return ((bounds["minlat"] + bounds["maxlat"]) / 2, (bounds["minlon"] + bounds["maxlon"]) / 2)
    longest = max(lines, key=len)
    return point_along(longest, 0.5)


def is_closed_way(element):
    geometry = element.get("geometry") or []
    return element["type"] == "way" and len(geometry) > 3 and geometry[0] == geometry[-1]


def parse_grade(value):
    """The whitewater grade 1-6 of "III", "3", "II-III" or "3+" (the higher one), or 0."""
    if not value:
        return 0
    best = 0
    for token in re.findall(r"VI|IV|V|I{1,3}|[1-6]", value.upper()):
        grade = {"I": 1, "II": 2, "III": 3, "IV": 4, "V": 5, "VI": 6}.get(token) or int(token)
        best = max(best, grade)
    return best


def parse_meters(value):
    match = re.match(r"^\s*([0-9]+(?:[.,][0-9]+)?)\s*(m)?\s*$", value or "")
    return float(match.group(1).replace(",", ".")) if match else None


def format_number(value):
    return f"{value:.1f}".rstrip("0").rstrip(".")


def is_closed_for_canoes(tags):
    canoe = tags.get("canoe", "")
    if canoe == "no":
        return True
    if tags.get("boat") == "no" and canoe not in ("yes", "designated", "permissive", "permit"):
        return True
    for key in ("canoe:conditional", "boat:conditional"):
        if tags.get(key, "").strip().startswith("no"):
            return True
    return False


# The boards of a notice mark: "seamark:notice:category" or, for several on one post, "seamark:notice:1:category".
NOTICE_KEY = re.compile(r"^seamark:notice:(\d+:)?(category|function|information)$")


def info(tags):
    boards = sorted(k for k in tags if NOTICE_KEY.match(k) and k not in INFO_KEYS)
    return "\n".join(f"{k}={tags[k]}" for k in INFO_KEYS + boards if tags.get(k))


def classify(element):
    """(places, lines) of one element; a place is (type, min zoom, until zoom, lat, lon, name, label, info, id)."""
    tags = element.get("tags", {})
    kind = element["type"]
    osm_id = kind[0] + str(element["id"])
    name = tags.get("name", "")
    places, lines = [], []
    pos = position(element)
    if pos is None:
        return places, lines

    def place(ptype, min_zoom, until_zoom=0, label="", at=pos):
        places.append((ptype, min_zoom, until_zoom, at[0], at[1], name, label, info(tags), osm_id))

    waterway = tags.get("waterway", "")
    whitewater = tags.get("whitewater", "")
    canoe = tags.get("canoe", "")
    seamark = tags.get("seamark:type", "")

    # Lines first: closures, whitewater sections, portages and fairways.
    if waterway in NAVIGABLE and kind != "node" and is_closed_for_canoes(tags):
        lines += [(LINE_CLOSED, 0, pts) for pts in polylines(element)]
        place(CLOSED, 11)
        return places, lines
    if whitewater == "section":
        grade = parse_grade(tags.get("whitewater:section_grade"))
        lines += [(LINE_WHITEWATER, grade, pts) for pts in polylines(element)]
        place(RAPIDS, 12, label=ROMAN.get(grade, ""))
        return places, lines
    if canoe == "portage" or whitewater == "portage_way" or tags.get("portage") in ("yes", "designated"):
        if kind != "node":
            lines += [(LINE_PORTAGE, 0, pts) for pts in polylines(element)]
        place(PORTAGE, 12)
        return places, lines
    if seamark == "fairway" or waterway == "fairway":
        lines += [(LINE_FAIRWAY, 0, pts) for pts in polylines(element)]
        return places, lines

    if waterway == "access_point" or canoe.startswith(("put_in", "egress")) or \
            whitewater in ("put_in", "egress", "put_in;egress", "portage_put_in", "portage_take_out"):
        # The maps keep access point nodes from z16.
        place(ACCESS, 11, 16 if waterway == "access_point" and kind == "node" else 0)
    elif whitewater in ("rapid", "hazard") or tags.get("whitewater:rapid_grade"):
        grade = parse_grade(tags.get("whitewater:rapid_grade"))
        place(RAPIDS, 11, label=ROMAN.get(grade, ""))
    elif tags.get("tourism") in ("camp_site", "picnic_site"):
        # The map style shows "Wasserwander..." camp sites from z13, picnic sites from z14.
        by_name = "wasserwander" in name.lower()
        until = (13 if tags["tourism"] == "camp_site" else 14) if by_name else 0
        place(REST, 11, until)
    elif tags.get("leisure") == "slipway":
        place(SLIPWAY, 12, 16)
    elif tags.get("amenity") == "boat_rental":
        place(RENTAL, 13, 16)
    elif waterway == "lock_gate":
        place(LOCK, 11, 16 if kind == "node" else 0)
    elif tags.get("lock") == "yes" and waterway:
        place(LOCK, 11)
    elif waterway in ("weir", "dam"):
        # Nodes and dam areas get their icon from the map style from z14, weir and dam lines never.
        styled = kind == "node" or (waterway == "dam" and is_closed_way(element))
        place(WEIR if waterway == "weir" else DAM, 11, 14 if styled else 0)
    elif waterway == "milestone" or seamark == "distance_mark":
        distance = (tags.get("distance") or tags.get("seamark:distance_mark:distance", "")).replace(",", ".")
        try:
            km = float(distance)
        except ValueError:
            return places, lines
        whole = abs(km - round(km)) < 1e-6
        place(KM, 13 if whole else 15, label=f"km {format_number(km)}")
    elif re.match(BUOYS, seamark):
        category = seamark.split("_", 1)[1]
        colour = tags.get(f"seamark:{seamark}:colour", "")
        if category == "lateral":
            ptype = BUOY_GREEN if colour.startswith("green") or \
                tags.get(f"seamark:{seamark}:category") == "starboard" else BUOY_RED
        else:
            ptype = {"cardinal": BUOY_CARDINAL, "isolated_danger": BUOY_DANGER, "safe_water": BUOY_SAFE,
                     "special_purpose": BUOY_YELLOW}[category]
        place(ptype, 13)
    elif seamark == "notice":
        # The sign and the value on it come from the info when the file is written.
        place(NOTICE, 13)
    elif seamark in ("light", "light_minor", "light_major"):
        place(LIGHT, 13)
    elif seamark == "bridge" or tags.get("seamark:bridge:clearance_height") or (waterway and tags.get("maxheight")):
        meters = parse_meters(tags.get("seamark:bridge:clearance_height") or tags.get("maxheight"))
        if meters is not None:
            place(CLEARANCE, 13, label=f"{format_number(meters)} m")
    elif re.search(r"(^|;)(canoe|kayak)(;|$)", tags.get("sport", "")):
        place(CLUB, 13)
    return places, lines


def parse_overpass(text):
    places, lines = [], []
    seen = set()
    for element in json.loads(text).get("elements", []):
        key = (element["type"], element["id"])
        if key in seen:
            continue
        seen.add(key)
        element_places, element_lines = classify(element)
        places += element_places
        lines += element_lines
    return places, lines


def download(url, data, timeout):
    request = urllib.request.Request(url, data=data, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(request, timeout=timeout) as response:
        return response.read().decode("utf-8")


def check_answer(text):
    """The elements of an Overpass answer; a query that ran out of time or memory answers with a remark."""
    answer = json.loads(text)
    remark = answer.get("remark", "")
    if "error" in remark:
        raise RuntimeError(remark)
    return answer


def fetch_country(country, deadline):
    """The places and lines of a country or part, or None if no server answers before |deadline| (time.time())."""
    data = urllib.parse.urlencode({"data": overpass_query(country)}).encode()
    for url in OVERPASS_URLS:
        left = deadline - time.time()
        if left < 120:
            break
        try:
            text = download(url, data, timeout=min(QUERY_TIMEOUT_S + 60, left))
            places, lines = parse_overpass(json.dumps(check_answer(text)))
            log(country, "from", url, len(places), "places", len(lines), "lines")
            return places, lines
        except Exception as e:  # Any failure of a busy server: try the next one.
            log(country, "failed at", url, e)
    return None


# The country extracts of Geofabrik, for --source geofabrik: no busy servers, but a download of each country.
GEOFABRIK_URL = "https://download.geofabrik.de/europe/{}-latest.osm.pbf"
# Geofabrik refuses cloud runners; the extracts of openstreetmap.fr name some countries differently.
OSMFR_INDEX = "https://download.openstreetmap.fr/extracts/europe/"
OSMFR_NAMES = {"GB": ["united_kingdom", "great_britain"], "IE": ["ireland"], "CZ": ["czech_republic", "czechia"],
               "BA": ["bosnia_herzegovina", "bosnia-herzegovina"], "MK": ["macedonia", "north_macedonia"]}
GEOFABRIK = {
    "SI": "slovenia", "DE": "germany", "AT": "austria", "CZ": "czech-republic", "CH": "switzerland",
    "PL": "poland", "SK": "slovakia", "HU": "hungary", "IT": "italy", "FR": "france", "NL": "netherlands",
    "BE": "belgium", "LU": "luxembourg", "DK": "denmark", "SE": "sweden", "NO": "norway", "FI": "finland",
    "HR": "croatia", "BA": "bosnia-herzegovina", "RS": "serbia", "ME": "montenegro", "AL": "albania",
    "MK": "macedonia", "GR": "greece", "BG": "bulgaria", "RO": "romania", "MD": "moldova", "UA": "ukraine",
    "LT": "lithuania", "LV": "latvia", "EE": "estonia", "GB": "great-britain", "IE": "ireland-and-northern-ireland",
    "IS": "iceland", "ES": "spain", "PT": "portugal", "AD": "andorra", "MC": "monaco", "LI": "liechtenstein",
    "MT": "malta", "CY": "cyprus", "XK": "kosovo",
}
# The objects of overpass_query for osmium tags-filter; classify() sorts out the rest.
OSMIUM_FILTERS = [
    "nwr/waterway=access_point,lock_gate,weir,dam,milestone,fairway", "nwr/canoe", "nwr/whitewater", "nwr/portage",
    "nwr/leisure=slipway", "nwr/amenity=boat_rental", "nwr/sport", "nwr/tourism=camp_site,picnic_site", "w/lock=yes",
    "w/boat", "w/canoe:conditional", "w/boat:conditional", "w/maxheight", "nwr/seamark:type",
    "w/seamark:bridge:clearance_height",
]


def query_match(tags, kind):
    """Whether overpass_query asks for an object; the osmium filters take some more."""
    def any_value(key, pattern):
        return re.search(pattern, tags.get(key, "")) is not None

    waterway = tags.get("waterway", "")
    if re.match(r"^(access_point|lock_gate|weir|dam|milestone|fairway)$", waterway):
        return True
    if any_value("canoe", r"^(put_in|egress|portage)") or "whitewater" in tags:
        return True
    if tags.get("portage") in ("yes", "designated") or tags.get("leisure") == "slipway":
        return True
    if tags.get("amenity") == "boat_rental" or any_value("sport", r"(^|;)(canoe|kayak)(;|$)"):
        return True
    if tags.get("tourism") in ("camp_site", "picnic_site") and \
            ("wasserwander" in tags.get("name", "").lower() or tags.get("canoe") == "yes"):
        return True
    if any_value("seamark:type", f"{BUOYS}|^(bridge|fairway|notice|light|light_minor|light_major|distance_mark)$"):
        return True
    if kind == "node":
        return False
    if waterway and (tags.get("lock") == "yes" or "maxheight" in tags):
        return True
    if re.match(r"^(river|canal|stream|tidal_channel)$", waterway) and \
            any(re.match(r"^(canoe|boat)(:conditional)?$", k) and v.startswith("no") for k, v in tags.items()):
        return True
    return "bridge" in tags and "seamark:bridge:clearance_height" in tags


def geojson_element(feature):
    """The Overpass element of an osmium export feature, with id "n1", "w1", "r1" or an area id "a2"."""
    kind, number = feature["id"][0], int(feature["id"][1:])
    if kind == "a":
        kind, number = ("w", number // 2) if number % 2 == 0 else ("r", number // 2)
    geometry = feature["geometry"]
    tags = feature.get("properties") or {}
    if not query_match(tags, "node" if geometry["type"] == "Point" else "way"):
        return None

    def points(coordinates):
        return [{"lat": lat, "lon": lon} for lon, lat in coordinates]

    if geometry["type"] == "Point":
        lon, lat = geometry["coordinates"]
        return {"type": "node", "id": number, "lat": lat, "lon": lon, "tags": tags}
    if geometry["type"] == "LineString":
        rings = [geometry["coordinates"]]
    elif geometry["type"] == "Polygon":
        rings = geometry["coordinates"][:1]
    elif geometry["type"] == "MultiPolygon":
        rings = [polygon[0] for polygon in geometry["coordinates"]]
    else:
        return None
    if kind == "w":
        return {"type": "way", "id": number, "geometry": points(rings[0]), "tags": tags}
    return {"type": "relation", "id": number, "tags": tags,
            "members": [{"type": "way", "role": "outer", "geometry": points(ring)} for ring in rings]}


def parse_geojsonseq(lines):
    elements = []
    for line in lines:
        line = line.strip().lstrip("\x1e")
        if line:
            element = geojson_element(json.loads(line))
            if element:
                elements.append(element)
    return parse_overpass(json.dumps({"elements": elements}))


_osmfr_files = None


def extract_urls(country):
    """The download links of the extract of |country|, best first."""
    global _osmfr_files
    urls = [GEOFABRIK_URL.format(GEOFABRIK[country])]
    if _osmfr_files is None:
        try:
            _osmfr_files = set(re.findall(r'href="([\w-]+)-latest\.osm\.pbf"', download(OSMFR_INDEX, None, 60)))
            log("openstreetmap.fr has", len(_osmfr_files), "extracts")
        except Exception as e:  # Then only Geofabrik.
            log("no extract list of openstreetmap.fr", e)
            _osmfr_files = set()
    name = GEOFABRIK[country]
    for candidate in OSMFR_NAMES.get(country, []) + [name, name.replace("-", "_")]:
        if candidate in _osmfr_files:
            urls.append(f"{OSMFR_INDEX}{candidate}-latest.osm.pbf")
            break
    return urls


def download_extract(country, deadline, path):
    for url in extract_urls(country):
        try:
            request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
            with urllib.request.urlopen(request, timeout=120) as answer, open(path, "wb") as f:
                while chunk := answer.read(1 << 22):
                    if time.time() > deadline - 120:
                        raise TimeoutError("out of time")
                    f.write(chunk)
            return url
        except TimeoutError:
            raise
        except Exception as e:  # The next mirror.
            log(country, "failed at", url, e)
    raise RuntimeError("no mirror")


def fetch_country_extract(country, deadline, workdir):
    """The places and lines of a country from its Geofabrik extract, or None."""
    if country not in GEOFABRIK or deadline - time.time() < 300:
        return None
    pbf = os.path.join(workdir, f"{country}.osm.pbf")
    filtered = os.path.join(workdir, f"{country}.filtered.osm.pbf")
    exported = os.path.join(workdir, f"{country}.geojsonseq")
    try:
        url = download_extract(country, deadline, pbf)
        subprocess.run(["osmium", "tags-filter", "--overwrite", "-o", filtered, pbf] + OSMIUM_FILTERS, check=True)
        os.remove(pbf)
        subprocess.run(["osmium", "export", "--overwrite", "-f", "geojsonseq", "-u", "type_id", "-o", exported,
                        "--geometry-types", "point,linestring,polygon", filtered], check=True,
                       stderr=subprocess.DEVNULL)
        with open(exported) as f:
            places, lines = parse_geojsonseq(f)
        log(country, "from", url, len(places), "places", len(lines), "lines")
        return places, lines
    except Exception as e:  # A failed download or tool: the country stays for the next build.
        log(country, "no extract", e)
        return None
    finally:
        for path in (pbf, filtered, exported):
            if os.path.exists(path):
                os.remove(path)


def write_string(f, s):
    data = s.encode("utf-8")[:65535]
    f.write(struct.pack("<H", len(data)))
    f.write(data)


def write_file(path, places, lines):
    # Notice marks without a board say nothing (Marisa, 2026-12-03).
    places = [p for p in places if p[0] != NOTICE or board_of(p[7])]
    with open(path, "wb") as f:
        f.write(b"WSP2")
        f.write(struct.pack("<I", len(places)))
        for ptype, min_zoom, until_zoom, lat, lon, name, label, text, osm_id in places:
            sign = 0
            if ptype == NOTICE:
                # The board comes from the info, so the cached places of earlier builds get it too.
                sign, label = board_of(text)
            f.write(struct.pack("<BBBBii", ptype, min_zoom, until_zoom, sign, round(lat * 1e7), round(lon * 1e7)))
            for s in (name, label, text, osm_id):
                write_string(f, s)
        f.write(struct.pack("<I", len(lines)))
        for ltype, grade, points in lines:
            f.write(struct.pack("<BBI", ltype, grade, len(points)))
            for lat, lon in points:
                f.write(struct.pack("<ii", round(lat * 1e7), round(lon * 1e7)))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output")
    parser.add_argument("--countries", default=",".join(DEFAULT_COUNTRIES))
    parser.add_argument("--cache", help="folder with the places of each country of earlier builds")
    parser.add_argument("--budget", type=int, default=0, help="seconds for queries, then the file is written")
    parser.add_argument("--source", choices=["overpass", "geofabrik"], default="overpass",
                        help="geofabrik: whole countries from their extracts, needs osmium-tool")
    parser.add_argument("--workdir", default="/tmp", help="room for one country extract with --source geofabrik")
    args = parser.parse_args()

    ipv4_only()
    deadline = time.time() + args.budget if args.budget else float("inf")
    countries = [c.strip() for c in args.countries.split(",")]

    def cache_path(country, version=CACHE_VERSION):
        return cache_file(args.cache, country, version) if args.cache else None

    def cached(country):
        """The newest cache file of |country|, also of an older query, or None."""
        for version in range(CACHE_VERSION, 0, -1):
            path = cache_path(country, version)
            if path and os.path.exists(path):
                return path
        return None

    def age(country):
        path = cache_path(country)
        if not path or not os.path.exists(path):
            return float("inf")
        if "-" in country:
            # An empty part is an area the server did not know (Bremen), not a part without places.
            with open(path) as f:
                if json.load(f) == [[], []]:
                    return float("inf")
        return time.time() - os.path.getmtime(path)

    # Big countries are asked state by state: the busy servers give up on them as a whole.
    def units(country):
        if country in COUNTRY_BOUNDS and args.cache:
            return country_tiles(country)
        if country not in BIG_COUNTRIES or not args.cache:
            return [country]
        path = os.path.join(args.cache, f"{country}.parts.json")
        bounds_path = os.path.join(args.cache, f"{country}.bounds.json")
        if os.path.exists(path):
            if os.path.exists(bounds_path):
                with open(bounds_path) as f:
                    PART_BOUNDS.update({k: tuple(v) for k, v in json.load(f).items()})
            with open(path) as f:
                parts = json.load(f)
            if all(p in PART_BOUNDS for p in parts):
                return parts
        # Known parts need no parts query, which the busy servers often refuse.
        known = sorted(p for p in PART_BOUNDS if p.startswith(country + "-"))
        parts = known or fetch_parts(country, deadline)
        if not parts:
            if os.path.exists(path):
                with open(path) as f:
                    return json.load(f)
            return [country]
        os.makedirs(args.cache, exist_ok=True)
        with open(path, "w") as f:
            json.dump(parts, f)
        with open(bounds_path, "w") as f:
            json.dump({k: v for k, v in PART_BOUNDS.items() if k in parts}, f)
        return parts

    # Countries without places first, then the oldest; recent ones are kept.
    queue = sorted((c for c in countries if age(c) > CACHE_MAX_AGE_S), key=age, reverse=True)
    results = {}
    for country in queue:
        if time.time() > deadline - 120:
            log("out of time, left for the next build:", ",".join(c for c in queue if c not in results))
            break
        if args.source == "geofabrik" and country in GEOFABRIK:
            result = fetch_country_extract(country, deadline, args.workdir)
            if result is not None:
                results[country] = result
                if args.cache:
                    os.makedirs(args.cache, exist_ok=True)
                    with open(cache_path(country), "w") as f:
                        json.dump(result, f)
            continue
        country_units = units(country)
        for unit in country_units:
            if unit != country and age(unit) <= CACHE_MAX_AGE_S:
                continue
            if time.time() > deadline - 120:
                break
            result = fetch_country(unit, deadline)
            if result is None:
                continue
            if args.cache:
                os.makedirs(args.cache, exist_ok=True)
                with open(cache_path(unit), "w") as f:
                    json.dump(result, f)
            if unit == country:
                results[country] = result
        if country not in results and country_units != [country] and args.cache:
            # A country of parts is complete when all its parts are; then it counts as one file.
            if all(os.path.exists(cache_path(u)) for u in country_units):
                merged = [[], []]
                for unit in country_units:
                    with open(cache_path(unit)) as f:
                        part = json.load(f)
                    merged[0] += part[0]
                    merged[1] += part[1]
                results[country] = merged
                with open(cache_path(country), "w") as f:
                    json.dump(merged, f)

    places, lines = [], []
    missing = []
    for country in countries:
        result = results.get(country)
        if result is None and cached(country):
            with open(cached(country)) as f:
                result = json.load(f)
        parts_path = os.path.join(args.cache or "", f"{country}.parts.json")
        if result is None and args.cache and (country in COUNTRY_BOUNDS or os.path.exists(parts_path)):
            # The parts or tiles that are there already, until the country is complete.
            if country in COUNTRY_BOUNDS:
                done = [u for u in country_tiles(country) if cached(u)]
            else:
                with open(parts_path) as f:
                    done = [u for u in json.load(f) if cached(u)]
            if done:
                result = [[], []]
                for unit in done:
                    with open(cached(unit)) as f:
                        part = json.load(f)
                    result[0] += part[0]
                    result[1] += part[1]
        if result is None:
            missing.append(country)
            continue
        places += [tuple(p) for p in result[0]]
        lines += [(ltype, grade, [tuple(p) for p in points]) for ltype, grade, points in result[1]]
    if missing:
        log("no places yet for", ",".join(missing))
    if not places and not lines:
        log("no country answered")
        return 1
    # Countries share border rivers: the same element once.
    places = list(dict.fromkeys(places))
    lines = list(dict.fromkeys((ltype, grade, tuple(points)) for ltype, grade, points in lines))
    write_file(args.output, places, lines)
    log("wrote", len(places), "places and", len(lines), "lines to", args.output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
