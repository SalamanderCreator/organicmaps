#!/usr/bin/env python3
"""Tests of watersport.py: python3 tools/python/watersport_test.py"""

import json
import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import watersport as ws  # noqa: E402


def node(tags, lat=52.5, lon=13.4, id=1):
    return {"type": "node", "id": id, "lat": lat, "lon": lon, "tags": tags}


def way(tags, points, id=2):
    return {"type": "way", "id": id, "geometry": [{"lat": a, "lon": b} for a, b in points], "tags": tags}


class WatersportTest(unittest.TestCase):
    def test_grades(self):
        self.assertEqual(ws.parse_grade("III"), 3)
        self.assertEqual(ws.parse_grade("II-III"), 3)
        self.assertEqual(ws.parse_grade("4+"), 4)
        self.assertEqual(ws.parse_grade("VI"), 6)
        self.assertEqual(ws.parse_grade(None), 0)
        self.assertEqual(ws.parse_grade("unknown"), 0)

    def test_closures(self):
        self.assertTrue(ws.is_closed_for_canoes({"canoe": "no"}))
        self.assertTrue(ws.is_closed_for_canoes({"boat": "no"}))
        self.assertFalse(ws.is_closed_for_canoes({"boat": "no", "canoe": "yes"}))
        self.assertTrue(ws.is_closed_for_canoes({"canoe:conditional": "no @ (Mar 01-Jun 30)"}))
        self.assertFalse(ws.is_closed_for_canoes({"canoe": "yes"}))

        places, lines = ws.classify(way({"waterway": "river", "canoe": "no"}, [(52.0, 13.0), (52.0, 13.2)]))
        self.assertEqual([p[0] for p in places], [ws.CLOSED])
        self.assertAlmostEqual(places[0][4], 13.1)
        self.assertEqual([(t, len(pts)) for t, _, pts in lines], [(ws.LINE_CLOSED, 2)])
        self.assertIn("canoe=no", places[0][7])

    def test_access_points_until_the_maps_show_them(self):
        places, _ = ws.classify(node({"waterway": "access_point", "name": "Einstieg"}))
        self.assertEqual(places[0][:3], (ws.ACCESS, 11, 16))
        self.assertEqual(places[0][5], "Einstieg")
        places, _ = ws.classify(node({"canoe": "put_in"}))
        self.assertEqual(places[0][:3], (ws.ACCESS, 11, 0))

    def test_rest_places(self):
        places, _ = ws.classify(node({"tourism": "camp_site", "name": "Wasserwanderrastplatz Zeuthen"}))
        self.assertEqual(places[0][:3], (ws.REST, 11, 13))
        places, _ = ws.classify(node({"tourism": "picnic_site", "canoe": "yes"}))
        self.assertEqual(places[0][:3], (ws.REST, 11, 0))

    def test_weirs_and_dams(self):
        self.assertEqual(ws.classify(node({"waterway": "weir"}))[0][0][:3], (ws.WEIR, 11, 14))
        self.assertEqual(ws.classify(way({"waterway": "weir"}, [(1, 1), (1, 2)]))[0][0][:3], (ws.WEIR, 11, 0))
        closed = [(1, 1), (1, 2), (2, 2), (1, 1)]
        self.assertEqual(ws.classify(way({"waterway": "dam"}, closed))[0][0][:3], (ws.DAM, 11, 14))

    def test_whitewater_and_portages(self):
        places, lines = ws.classify(way({"whitewater": "section", "whitewater:section_grade": "II-III"},
                                        [(47, 11), (47, 11.1)]))
        self.assertEqual(places[0][0], ws.RAPIDS)
        self.assertEqual(places[0][6], "III")
        self.assertEqual(lines[0][:2], (ws.LINE_WHITEWATER, 3))
        places, lines = ws.classify(way({"canoe": "portage", "highway": "path"}, [(47, 11), (47, 11.01)]))
        self.assertEqual(places[0][0], ws.PORTAGE)
        self.assertEqual(lines[0][0], ws.LINE_PORTAGE)
        places, _ = ws.classify(node({"whitewater": "rapid", "whitewater:rapid_grade": "4"}))
        self.assertEqual((places[0][0], places[0][6]), (ws.RAPIDS, "IV"))

    def test_kilometers_and_clearances(self):
        self.assertEqual(ws.classify(node({"waterway": "milestone", "distance": "12"}))[0][0][1:3], (13, 0))
        km = ws.classify(node({"waterway": "milestone", "distance": "12,5"}))[0][0]
        self.assertEqual((km[1], km[6]), (15, "km 12.5"))
        self.assertEqual(ws.classify(node({"waterway": "milestone", "distance": "x"})), ([], []))
        km = ws.classify(node({"seamark:type": "distance_mark", "seamark:distance_mark:distance": "16.0"}))[0][0]
        self.assertEqual((km[0], km[6]), (ws.KM, "km 16"))
        places, _ = ws.classify(way({"bridge": "yes", "seamark:bridge:clearance_height": "3,20"}, [(1, 1), (1, 2)]))
        self.assertEqual((places[0][0], places[0][6]), (ws.CLEARANCE, "3.2 m"))

    def test_buoys(self):
        red = node({"seamark:type": "buoy_lateral", "seamark:buoy_lateral:colour": "red"})
        green = node({"seamark:type": "buoy_lateral", "seamark:buoy_lateral:category": "starboard"})
        cardinal = node({"seamark:type": "beacon_cardinal"})
        self.assertEqual(ws.classify(red)[0][0][0], ws.BUOY_RED)
        self.assertEqual(ws.classify(green)[0][0][0], ws.BUOY_GREEN)
        self.assertEqual(ws.classify(cardinal)[0][0][0], ws.BUOY_CARDINAL)

    def test_notices_and_lights(self):
        notice = node({"seamark:type": "notice", "seamark:notice:category": "speed_limit",
                       "seamark:notice:information": "12 km/h"})
        place = ws.classify(notice)[0][0]
        self.assertEqual((place[0], place[1]), (ws.NOTICE, 13))
        self.assertIn("seamark:notice:category=speed_limit", place[7])
        self.assertEqual(ws.classify(node({"seamark:type": "light_minor"}))[0][0][0], ws.LIGHT)

    def test_notice_boards(self):
        def board(tags):
            found = ws.board_of(ws.info(tags))
            return found and (ws.SIGNS[found[0]], found[1])

        self.assertEqual(board({"seamark:notice:category": "speed_limit", "seamark:notice:information": "12 km/h"}),
                         ("speed", "12"))
        self.assertEqual(board({"seamark:notice:category": "no_motor_craft;no_waterskiing"}), ("no-motor", ""))
        self.assertEqual(board({"seamark:notice:category": "keep_to_starboard"}), ("keep-right", ""))
        self.assertEqual(board({"seamark:notice:category": "main_waterway_ahead_right"}), ("junction", ""))
        self.assertEqual(board({"seamark:notice:category": "berthing_marked_pushing_2"}), ("berthing", ""))
        self.assertEqual(board({"seamark:notice:category": "berthing_lateral_limits",
                                "seamark:notice:information": "30 - 60 m"}), ("berthing-limits", "30-60"))
        self.assertEqual(board({"seamark:notice:category": "berth_rafting_limit",
                                "seamark:notice:information": "IV"}), ("rafting", "IV"))
        self.assertEqual(board({"seamark:notice:category": "something_new"}), ("", ""))
        # Several boards on one post, as on node 4152246690: the first one, its value with a comma.
        self.assertEqual(board({"seamark:type": "notice", "seamark:notice:1:category": "limited_depth",
                                "seamark:notice:1:information": "limited depth: 0.9 m",
                                "seamark:notice:2:category": "no_anchoring"}), ("depth", "0,9"))
        # A board without a kind says nothing and is left out of the file.
        self.assertIsNone(ws.board_of(ws.info({"seamark:type": "notice"})))
        empty = ws.classify(node({"seamark:type": "notice"}))[0]
        speed = ws.classify(node({"seamark:type": "notice", "seamark:notice:category": "speed_limit"}))[0]
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "w.bin")
            ws.write_file(path, empty + speed, [])
            with open(path, "rb") as f:
                data = f.read()
        self.assertEqual(struct.unpack("<I", data[4:8])[0], 1)
        self.assertEqual(data[11], ws.SIGNS.index("speed"))
        # Every sign has its icon.
        icons = os.path.join(os.path.dirname(os.path.abspath(__file__)), "maps_fly")
        sys.path.insert(0, icons)
        try:
            import watersport_icons
        finally:
            sys.path.remove(icons)
        self.assertEqual(set(ws.SIGNS[1:]), set(watersport_icons.SIGN_ICONS))
        self.assertTrue(set(ws.CATEGORY_SIGNS.values()) <= set(ws.SIGNS))
        self.assertTrue(set(ws.VALUE_SIGNS) <= set(ws.SIGNS))

    def test_fairways_are_lines_only(self):
        places, lines = ws.classify(way({"seamark:type": "fairway"}, [(54, 10), (54, 10.1)]))
        self.assertEqual(places, [])
        self.assertEqual(lines[0][0], ws.LINE_FAIRWAY)

    def test_file(self):
        answer = json.dumps({"elements": [node({"waterway": "access_point"}),
                                          node({"waterway": "access_point"}),
                                          way({"waterway": "river", "boat": "no"}, [(52, 13), (52.1, 13)])]})
        places, lines = ws.parse_overpass(answer)
        self.assertEqual(len(places), 2)
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "w.bin")
            ws.write_file(path, places, lines)
            with open(path, "rb") as f:
                data = f.read()
        self.assertEqual(data[:4], b"WSP2")
        self.assertEqual(struct.unpack("<I", data[4:8])[0], 2)
        ptype, min_zoom, until_zoom, sign, lat, lon = struct.unpack("<BBBBii", data[8:20])
        self.assertEqual((ptype, min_zoom, until_zoom, sign, lat, lon), (ws.ACCESS, 11, 16, 0, 525000000, 134000000))

    def test_timeout_remark_is_a_failure(self):
        with self.assertRaises(RuntimeError):
            ws.check_answer(json.dumps({"elements": [], "remark": "runtime error: Query timed out"}))
        self.assertEqual(ws.check_answer(json.dumps({"elements": []}))["elements"], [])

    def test_closures_only_on_navigable_waterways(self):
        self.assertEqual(ws.classify(way({"waterway": "ditch", "boat": "no"}, [(1, 1), (1, 2)])), ([], []))

    def test_run_asks_only_for_missing_countries(self):
        asked = []

        def fetch(country, deadline):
            asked.append(country)
            return None if country.startswith("CZ") else ([(ws.ACCESS, 11, 0, 50.0, 14.0, "", "", "", f"n{country}")], [])

        original = ws.fetch_country, ws.fetch_parts
        ws.fetch_country = fetch
        ws.fetch_parts = lambda country, deadline: None
        try:
            with tempfile.TemporaryDirectory() as tmp:
                cache = os.path.join(tmp, "cache")
                os.makedirs(cache)
                with open(ws.cache_file(cache, "AT"), "w") as f:
                    json.dump([[[ws.WEIR, 11, 0, 47.0, 11.0, "", "", "", "nAT"]], []], f)
                # CZ of an older query: asked again, kept while the server fails.
                with open(ws.cache_file(cache, "CZ", version=1), "w") as f:
                    json.dump([[[ws.WEIR, 11, 0, 49.0, 14.0, "", "", "", "nCZ"]], []], f)
                out = os.path.join(tmp, "w.bin")
                sys.argv = ["watersport.py", out, "--countries", "AT,CZ,LU", "--cache", cache]
                self.assertEqual(ws.main(), 0)
                self.assertTrue(os.path.exists(ws.cache_file(cache, "LU")))
                with open(out, "rb") as f:
                    self.assertEqual(struct.unpack("<I", f.read(8)[4:])[0], 3)
        finally:
            ws.fetch_country, ws.fetch_parts = original
        # AT is recent and kept; CZ fails and is left for the next build.
        self.assertEqual(sorted(asked), ws.country_tiles("CZ") + ["LU"])


    def test_big_countries_by_parts(self):
        asked = []

        def fetch(unit, deadline):
            asked.append(unit)
            if unit == "XX-B":
                return None
            return ([(ws.ACCESS, 11, 0, 50.0, 10.0, "", "", "", "n1"), (ws.KM, 13, 0, 50.0, 10.1, "", "", "",
                                                                         f"n{unit}")], [])

        original = ws.fetch_country, ws.fetch_parts, ws.BIG_COUNTRIES
        ws.BIG_COUNTRIES = ws.BIG_COUNTRIES + ("XX",)
        ws.fetch_country = fetch
        ws.fetch_parts = lambda country, deadline: ["XX-A", "XX-B"]
        try:
            with tempfile.TemporaryDirectory() as tmp:
                cache = os.path.join(tmp, "cache")
                out = os.path.join(tmp, "w.bin")
                sys.argv = ["watersport.py", out, "--countries", "XX", "--cache", cache]
                self.assertEqual(ws.main(), 0)
                # XX-A is there already, XX-B is missing: the file has the places of FR-A.
                self.assertFalse(os.path.exists(ws.cache_file(cache, "XX")))
                with open(out, "rb") as f:
                    self.assertEqual(struct.unpack("<I", f.read(8)[4:])[0], 2)
                # The next build asks only for XX-B and then has all of the country, the border place once.
                ws.fetch_country = lambda unit, deadline: asked.append(unit) or ([
                    (ws.ACCESS, 11, 0, 50.0, 10.0, "", "", "", "n1")], [])
                self.assertEqual(ws.main(), 0)
                self.assertTrue(os.path.exists(ws.cache_file(cache, "XX")))
                with open(out, "rb") as f:
                    self.assertEqual(struct.unpack("<I", f.read(8)[4:])[0], 2)
        finally:
            ws.fetch_country, ws.fetch_parts, ws.BIG_COUNTRIES = original
        self.assertEqual(asked, ["XX-A", "XX-B", "XX-B"])

    def test_countries_by_tiles(self):
        tiles = ws.country_tiles("NL")
        self.assertEqual(tiles, ["NL~0", "NL~1"])
        self.assertEqual(ws.PART_BOUNDS["NL~1"], (50.7, 6.3, 53.6, 7.3))
        query = ws.overpass_query("NL~0")
        self.assertIn("[bbox:50.7,3.3,53.6,6.3]", query)
        self.assertIn('area["ISO3166-1"="NL"][admin_level=2]->.c;', query)
        self.assertIn("nwr(area.c)", query)
        asked = []
        original = ws.fetch_country, ws.fetch_parts
        ws.fetch_country = lambda unit, deadline: asked.append(unit) or (
            [(ws.ACCESS, 11, 0, 52.0, 5.0, "", "", "", f"n{unit}")] if unit == "NL~0" else [], [])
        ws.fetch_parts = lambda country, deadline: self.fail("parts query")
        try:
            with tempfile.TemporaryDirectory() as tmp:
                cache = os.path.join(tmp, "cache")
                out = os.path.join(tmp, "w.bin")
                sys.argv = ["watersport.py", out, "--countries", "NL", "--cache", cache]
                self.assertEqual(ws.main(), 0)
                # Tiles of sea only are done too: the country is complete.
                self.assertTrue(os.path.exists(ws.cache_file(cache, "NL")))
                with open(out, "rb") as f:
                    self.assertEqual(struct.unpack("<I", f.read(8)[4:])[0], 1)
        finally:
            ws.fetch_country, ws.fetch_parts = original
        self.assertEqual(asked, tiles)

    def test_known_parts_need_no_parts_query(self):
        asked = []
        original = ws.fetch_country, ws.fetch_parts
        ws.fetch_country = lambda unit, deadline: asked.append(unit) or ([
            (ws.ACCESS, 11, 0, 52.3, 12.9, "", "", "", f"n{unit}")], [])
        ws.fetch_parts = lambda country, deadline: self.fail("parts query")
        try:
            with tempfile.TemporaryDirectory() as tmp:
                sys.argv = ["watersport.py", os.path.join(tmp, "w.bin"), "--countries", "DE", "--cache",
                            os.path.join(tmp, "cache")]
                self.assertEqual(ws.main(), 0)
        finally:
            ws.fetch_country, ws.fetch_parts = original
        self.assertEqual(asked, sorted(p for p in ws.PART_BOUNDS if p.startswith("DE-")))

    def test_parts_are_asked_by_bounds(self):
        ws.PART_BOUNDS["XX-A"] = (51.0, 11.0, 53.0, 14.0)
        try:
            self.assertIn("[bbox:51.0,11.0,53.0,14.0]", ws.overpass_query("XX-A"))
            self.assertNotIn("area", ws.overpass_query("XX-A"))
            self.assertIn('area["ISO3166-1"="SI"]', ws.overpass_query("SI"))
        finally:
            del ws.PART_BOUNDS["XX-A"]

    def test_geofabrik_export(self):
        features = [
            {"type": "Feature", "id": "n7", "geometry": {"type": "Point", "coordinates": [13.5, 52.4]},
             "properties": {"seamark:type": "buoy_lateral", "seamark:buoy_lateral:colour": "green"}},
            # Taken by the osmium filters, but not asked by the query: camp sites without canoes.
            {"type": "Feature", "id": "n8", "geometry": {"type": "Point", "coordinates": [13.6, 52.4]},
             "properties": {"tourism": "camp_site", "name": "Seeblick"}},
            {"type": "Feature", "id": "w9", "geometry": {"type": "LineString", "coordinates": [[13, 52], [13.1, 52]]},
             "properties": {"waterway": "river", "canoe": "no"}},
            {"type": "Feature", "id": "w10", "geometry": {"type": "LineString", "coordinates": [[13, 52], [13.1, 52]]},
             "properties": {"highway": "primary", "maxheight": "3.5"}},
            # Closed way 11 and multipolygon relation 12 as areas.
            {"type": "Feature", "id": "a22", "geometry": {"type": "Polygon", "coordinates": [
                [[13, 52], [13.01, 52], [13.01, 52.01], [13, 52]]]}, "properties": {"leisure": "slipway"}},
            {"type": "Feature", "id": "a25", "geometry": {"type": "MultiPolygon", "coordinates": [
                [[[14, 52], [14.01, 52], [14.01, 52.01], [14, 52]]]]},
             "properties": {"tourism": "camp_site", "name": "Wasserwanderrastplatz"}},
        ]
        lines = ["\x1e" + json.dumps(f) for f in features]
        places, polylines = ws.parse_geojsonseq(lines)
        by_id = {p[8]: p for p in places}
        self.assertEqual(sorted(by_id), ["n7", "r12", "w11", "w9"])
        self.assertEqual(by_id["n7"][0], ws.BUOY_GREEN)
        self.assertAlmostEqual(by_id["n7"][3], 52.4)
        self.assertEqual(by_id["w11"][0], ws.SLIPWAY)
        self.assertEqual(by_id["r12"][0], ws.REST)
        self.assertEqual([line[0] for line in polylines], [ws.LINE_CLOSED])

    def test_extract_mirrors(self):
        ws._osmfr_files = {"czech_republic", "germany", "bosnia-herzegovina"}
        try:
            self.assertEqual(ws.extract_urls("CZ")[1], ws.OSMFR_INDEX + "czech_republic-latest.osm.pbf")
            self.assertEqual(ws.extract_urls("DE")[0], ws.GEOFABRIK_URL.format("germany"))
            self.assertEqual(len(ws.extract_urls("PL")), 1)
        finally:
            ws._osmfr_files = None


if __name__ == "__main__":
    unittest.main()
