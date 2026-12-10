#!/usr/bin/env python3
"""Maps&Fly: builds the camper sites file of the "Wohnmobil" layer.

The Organic Maps maps keep tourism=caravan_site only from zoom 13 on, so the APK carries the sites in a file of its
own (ODbL, OpenStreetMap contributors). The camper layer shows them from far out, near ones as one symbol with their
number, and leaves them to the map from zoom 13 on.

The answers are kept per country in a cache folder and refreshed after a month, so a country that no Overpass server
answers today keeps its sites of an earlier build. After --minutes no new country is asked, the next build continues.

Format (little endian): "CMP1", uint32 count, then per site int32 lat/lon in 1e-7 degrees.
See libs/map/camper_layer.hpp.

Usage: camper_sites.py OUTPUT.bin [--countries AT,CZ,DE] [--cache-dir DIR] [--minutes 15]
"""

import argparse
import json
import struct
import sys
import threading
import time
import urllib.parse

from maxheights import (DEFAULT_COUNTRIES, MAX_AGE_S, OVERPASS_URLS, download, ipv4_only, read_cache,
                        write_cache)


FIRST_COUNTRIES = ("DE", "AT", "CH", "CZ", "IT", "FR", "NL", "DK", "SI", "PL")


def log(*args):
    print("camper_sites:", *args, file=sys.stderr)


def overpass_query(country):
    # Areas by their center; a site mapped as a node and an area is rare and shows as one symbol anyway. The area
    # itself is in the answer too: some servers have no areas and answer an empty country.
    return (f'[out:json][timeout:600];'
            f'area["ISO3166-1"="{country}"][admin_level=2]->.c;.c out ids;'
            f'nwr(area.c)[tourism=caravan_site];out center qt;')


def parse_overpass(text):
    """The (lat, lon) of the sites; raises if the server did not know the country or broke off."""
    answer = json.loads(text)
    if answer.get("remark"):
        raise ValueError(answer["remark"])
    entries = []
    has_area = False
    for element in answer.get("elements", []):
        if element.get("type") == "area":
            has_area = True
            continue
        point = element.get("center", element)
        if "lat" in point and "lon" in point:
            entries.append((float(point["lat"]), float(point["lon"])))
    if not has_area:
        raise ValueError("no country area")
    return entries


def fetch_country(country, deadline, first_server=0):
    data = urllib.parse.urlencode({"data": overpass_query(country)}).encode()
    urls = OVERPASS_URLS[first_server:] + OVERPASS_URLS[:first_server]
    for attempt in range(2):
        for url in urls:
            if time.time() > deadline:
                return None
            try:
                entries = parse_overpass(download(url, data, timeout=660))
                log(country, "from", url, len(entries), "sites")
                return entries
            except Exception as e:  # Any failure of a busy server: try the next one.
                log(country, "failed at", url, e)
        time.sleep(30 * (attempt + 1))
    return None


def write_entries(path, entries):
    entries = sorted(set((round(lat * 1e7), round(lon * 1e7)) for lat, lon in entries))
    with open(path, "wb") as f:
        f.write(b"CMP1")
        f.write(struct.pack("<I", len(entries)))
        for lat, lon in entries:
            f.write(struct.pack("<ii", lat, lon))
    return len(entries)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output")
    parser.add_argument("--countries", default=",".join(DEFAULT_COUNTRIES))
    parser.add_argument("--cache-dir", default="camper-sites-cache")
    parser.add_argument("--minutes", type=float, default=15, help="no new Overpass query after this time")
    args = parser.parse_args()

    ipv4_only()
    deadline = time.time() + args.minutes * 60
    countries = [c.strip() for c in args.countries.split(",")]
    cache = {c: read_cache(args.cache_dir, c) for c in countries}
    # Countries without sites first, then the oldest answers; Overpass rarely answers all in one build, so the
    # countries Marisa travels most come first.
    queue = sorted((c for c in countries if not cache[c] or time.time() - cache[c][0] > MAX_AGE_S),
                   key=lambda c: (cache[c][0] if cache[c] else 0, c not in FIRST_COUNTRIES))
    lock = threading.Lock()
    fetched = []

    def worker(server):
        while time.time() < deadline:
            with lock:
                if not queue:
                    return
                country = queue.pop(0)
            country_entries = fetch_country(country, deadline, server)
            if country_entries is not None:
                write_cache(args.cache_dir, country, country_entries)
                with lock:
                    cache[country] = (time.time(), country_entries)
                    fetched.append(country)
                time.sleep(5)  # Fair use of the public Overpass servers.

    # One query at a time per server, each worker starting at another one.
    threads = [threading.Thread(target=worker, args=(i,)) for i in range(len(OVERPASS_URLS))]
    for t in threads:
        t.start()
    for t in threads:
        t.join()

    entries = []
    missing = []
    for country in countries:
        if cache[country]:
            entries += cache[country][1]
        else:
            missing.append(country)
    if missing:
        log("no sites yet for", ",".join(missing))
        print(f"::warning::Camper sites missing for {','.join(missing)}, the next build tries again.")
    if not entries:
        return 1
    log("wrote", write_entries(args.output, entries), "sites to", args.output, "-", len(fetched), "countries fetched")
    # Exit code 0 tells the workflow to save the cache folder, 3: all from the cache.
    return 0 if fetched else 3


if __name__ == "__main__":
    sys.exit(main())
