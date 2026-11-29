#!/usr/bin/env python3
"""Maps&Fly: builds the stop and give way signs file of the car navigation.

The Organic Maps maps do not keep the OpenStreetMap highway=stop and highway=give_way nodes, so the APK carries
them in a file of its own (ODbL, OpenStreetMap contributors). The navigation finds them on the route and asks a fast
driver to roll out early.

Format (little endian): "STP1", uint32 count, then per entry int32 lat/lon in 1e-7 degrees and uint8 1 for stop,
0 for give way. See libs/routing/slowdown_warning.hpp.

Usage: stop_signs.py OUTPUT.bin [--countries AT,CZ,DE]
"""

import argparse
import json
import struct
import sys
import time
import urllib.parse

from maxheights import DEFAULT_COUNTRIES, OVERPASS_URLS, download, ipv4_only

SIGNS = {"stop": 1, "give_way": 0}


def log(*args):
    print("stop_signs:", *args, file=sys.stderr)


def overpass_query(country, sign):
    return (f'[out:json][timeout:900];area["ISO3166-1"="{country}"][admin_level=2]->.c;'
            f'node(area.c)[highway={sign}];out skel qt;')


def parse_overpass(text, kind):
    return [(e["lat"], e["lon"], kind) for e in json.loads(text).get("elements", []) if e.get("type") == "node"]


def fetch(country, sign):
    data = urllib.parse.urlencode({"data": overpass_query(country, sign)}).encode()
    for attempt in range(2):
        for url in OVERPASS_URLS:
            try:
                entries = parse_overpass(download(url, data, timeout=960), SIGNS[sign])
                log(country, sign, "from", url, len(entries), "signs")
                return entries
            except Exception as e:  # Any failure of a busy server: try the next one.
                log(country, sign, "failed at", url, e)
        time.sleep(30 * (attempt + 1))
    return None


def write_entries(path, entries):
    entries = sorted(set((round(lat * 1e7), round(lon * 1e7), kind) for lat, lon, kind in entries))
    with open(path, "wb") as f:
        f.write(b"STP1")
        f.write(struct.pack("<I", len(entries)))
        for lat, lon, kind in entries:
            f.write(struct.pack("<iiB", lat, lon, kind))
    return len(entries)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output")
    parser.add_argument("--countries", default=",".join(DEFAULT_COUNTRIES))
    args = parser.parse_args()

    ipv4_only()
    entries = []
    for country in args.countries.split(","):
        for sign in SIGNS:
            fetched = fetch(country.strip(), sign)
            if fetched is None:
                # A partial file would silently drop a country: the build keeps the previous file instead.
                log("no server answered for", country, sign)
                return 1
            entries += fetched
    log("wrote", write_entries(args.output, entries), "signs to", args.output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
