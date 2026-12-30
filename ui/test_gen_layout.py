"""gen_layout.py のテスト。使い方: python3 ui/test_gen_layout.py"""
import json
import re
import unittest
from pathlib import Path

import gen_layout

REPO = Path(__file__).resolve().parent.parent
MOCK = (REPO / "ui/mock.html").read_text(encoding="utf-8")


def layout():
    return gen_layout.read_layout(MOCK)


def description(data):
    return json.loads(gen_layout.make_uidesc(data))["vstgui-ui-description"]


def views(data):
    """部品の名前 → 属性。"""
    found = {}

    def walk(children):
        for name, child in children.items():
            found[name] = child["attributes"]
            walk(child.get("children", {}))

    walk(description(data)["templates"]["view"]["children"])
    return found


def numbers(text):
    return [float(v) for v in text.split(",")]


def rows(header, name):
    """定数の並びの、1 行ずつ。"""
    found = re.search(rf"k{name}\[\] = {{\n(.*?)}};", header, re.S)
    return [line.strip().rstrip(",") for line in found.group(1).splitlines()]


def integers(text):
    return [int(v) for v in re.findall(r"-?\d+", re.sub(r"//.*", "", text))]


def core_presets():
    """中核の用意した音色。(名前, 42 個)の並び。DT は 0〜6。"""
    source = "".join((REPO / "core" / path).read_text(encoding="utf-8") for path in ("include/rpf/tones.h", "src/tones.cpp"))
    tones = dict(re.findall(r"constexpr Tone (k\w+)\{\{(.*?)\}", source, re.S))
    return [(name, integers(tones[tone])) for name, tone in re.findall(r'\{"([^"]+)", &(k\w+)\}', source)]


def mock_presets():
    """mock.html の用意した音色。DT は -3〜+3 で書いてあるので、中核の 0〜6 に直す。"""
    first = re.search(r"^const E = \[(.*)\];$", MOCK, re.M).group(1)
    bank = re.search(r"^const BANK = \[(.*?)\];$", MOCK, re.M | re.S).group(1)
    found = []
    for name, tone in re.findall(r"\['([^']+)', (E|mk\(.*\))\]", bank):
        values = integers(first if tone == "E" else tone)
        found.append((name, [v + 3 if i >= 2 and (i - 2) % 10 == 8 else v for i, v in enumerate(values)]))
    return found


class GenLayoutTest(unittest.TestCase):
    def test_committed_files_are_up_to_date(self):
        for path, text in gen_layout.generate(MOCK).items():
            self.assertEqual((REPO / path).read_text(encoding="utf-8"), text, path)

    def test_colors_come_from_mock(self):
        before = gen_layout.make_header(layout())
        self.assertIn("body{0xd8, 0xd0, 0xc0}", before)
        after = gen_layout.make_header(gen_layout.read_layout(MOCK.replace("#d8d0c0", "#123aBC")))
        self.assertIn("body{0x12, 0x3a, 0xbc}", after)
        self.assertEqual(len(re.findall(r"constexpr Color \w+\{", after)), len(layout()["colors"]))

    def test_header_has_the_common_sizes(self):
        header = gen_layout.make_header(layout())
        for line in ("double kWidth = 1072;", "double kHeight = 776;", "double kLowerY = 742;",
                     'char kFont[] = "Tahoma";', 'char kMonoFont[] = "Consolas";', "double kEntryTextSize = 12;",
                     "int rows = 16;", 'char storeHead[] = "STORE TO  65-128";'):
            self.assertIn("inline constexpr " + line, header)

    def test_header_has_every_part_of_every_track(self):
        data = layout()
        header = gen_layout.make_header(data)
        for kind in gen_layout.FIELDS:
            def count(name):
                return sum(len(i.get("tracks", [1, 2, 3])) for i in data[name] if i["type"] == kind)
            want = sum(i["type"] == kind for i in data["items"]) + count("trackItems") + count("detailItems")
            self.assertEqual(len(rows(header, gen_layout.struct_name(kind))), want, kind)
        self.assertEqual(len(rows(header, "VFader")), 27)
        self.assertEqual(len(rows(header, "HFader")), 6)
        self.assertEqual(len(rows(header, "Cell")), 118)
        self.assertEqual(len(rows(header, "CellMenu")), 12)

    def test_track_parts_are_moved_to_their_column(self):
        header = gen_layout.make_header(layout())
        for volume in ("1001, 78, 138, 152, 26, 16, 272, 155, 42", "2001, 352, 138, 152, 26, 16, 546, 155, 42",
                       "3001, 626, 138, 152, 26, 16, 820, 155, 42"):
            self.assertIn("}, " + volume, header)
        self.assertIn('{{2, false, {kWhen0, 1}, {}}, 294, 70, 100, 24, "TRACK 2"}', header)
        self.assertEqual(len(rows(header, "Lamp")), 2)  # CH 4-16 と、Track 3 だけの SLOT DT
        self.assertIn("LampKind::Slot, 676, 78, 14, 8}", header)
        self.assertEqual([r.split("}, ")[-1].split(",")[0] for r in rows(header, "Voice")], ["1050", "2050", "3050"])

    def test_detail_parts_stay_in_place(self):
        header = gen_layout.make_header(layout())
        cells = [r for r in rows(header, "Cell") if re.search(r"\}, [123]200, ", r)]
        self.assertEqual(len(cells), 3)
        for row in cells:
            self.assertIn("200, 292, 607, 53, 27, 25, {292, 607, 53, 27}, {292, 610, 53, 18}}", row)

    def test_dim_conditions(self):
        parts = gen_layout.expand(layout())

        def dim(kind, track, **want):
            found = [p for p in parts if p["type"] == kind and p["track"] == track and not p["isDetail"]
                     and all(p[k] == v for k, v in want.items())]
            self.assertEqual(len(found), 1)
            return set(found[0]["dim"])

        poly = (100, 1, False)
        self.assertEqual(dim("vfader", 1, param=1002), {(1100, 7, False)})
        self.assertEqual(dim("vfader", 2, param=2002), {poly, (2100, 7, False)})
        self.assertEqual(dim("vfader", 1, param=1021), {(1020, 0, False)})
        self.assertEqual(dim("toggle", 1, param=1040), {poly})
        self.assertEqual(dim("toggle", 3, param=3040), {poly})  # 列と部品の同じ条件は 1 つ
        self.assertEqual(dim("text", 0, text="ARP SPEED"), {poly, (40, 0, True)})
        self.assertEqual(dim("text", 0, text="BEND RANGE"), set())

    def test_entries_and_typing_areas(self):
        # mock.html の entryRect と area と同じ場所
        header = gen_layout.make_header(layout())
        self.assertIn("{848, 263, 198, 24}, {970, 267, 76, 18}}", header)  # Arp Time
        self.assertIn('"Release", {172, 209, 48, 137}, {172, 316, 48, 18}}', header)

    def test_slide_labels(self):
        self.assertIn('848, 86, 198, 24, 2, {"Track", "Poly"}, {99, 99}}', gen_layout.make_header(layout()))

    def test_uidesc_has_one_view_per_moving_part(self):
        data = layout()
        got = views(data)
        self.assertEqual(list(got)[0], "background")
        tags = description(data)["control-tags"]
        bound = sorted(int(tags[a["control-tag"]]) for a in got.values() if "control-tag" in a)
        track = [1, 2, 3, 4, 5, 20, 21, 22, 23, 30, 31, 40, 50, 60, 61]
        want = [100, 110, 111, 112, 113, 120, 141, 150, 170, 171]
        tone = [100, 101] + [200 + 20 * op + k for op in range(4) for k in range(10)]
        self.assertEqual(bound, sorted(want + [t + p for t in (1000, 2000, 3000) for p in track + tone]
                                       + [3900, 3901, 3902, 3903]))
        kinds = {a["custom-view-name"] for a in got.values()}
        self.assertEqual(kinds, {"background", "text", "speed", "lamp", "voice", "hfader", "vfader", "slide", "menu",
                                 "toggle", "push", "tab", "selection", "detail", "detailBackground", "cell", "cellMenu",
                                 "opTag", "voiceName", "algorithm", "screenButton", "hint"})
        # 同じパラメータの数の欄が別にあるので、図には結び付けない
        self.assertFalse([n for n, a in got.items() if a["custom-view-name"] == "algorithm" and "control-tag" in a])

    def test_uidesc_index_points_at_the_constant(self):
        data = layout()
        of = {}
        for part in gen_layout.expand(data):
            of.setdefault(part["type"], []).append(part)
        for name, a in views(data).items():
            if a["custom-view-name"] in ("background", "detail", "detailBackground"):
                continue
            part = of[a["custom-view-name"]][int(a["index"])]
            if "control-tag" in a:
                self.assertEqual(a["control-tag"], f"param.{part['param']}")
            if part["type"] == "text":
                self.assertTrue(part["dim"] or part["show"], name)  # 動かない文字は背景に描く

    def test_detail_parts_are_in_the_box_of_their_track(self):
        data = layout()
        of = {}
        for part in gen_layout.expand(data):
            of.setdefault(part["type"], []).append(part)
        root = description(data)["templates"]["view"]["children"]
        boxes = [c for c in root.values() if c["attributes"]["custom-view-name"] == "detail"]
        self.assertEqual([b["attributes"]["index"] for b in boxes], ["0", "1", "2"])
        for track, box in enumerate(boxes, 1):
            self.assertEqual(numbers(box["attributes"]["origin"]), [0, 0])  # 中の座標が画面の座標のまま
            inner = [c["attributes"] for c in box["children"].values()]
            self.assertEqual((inner[0]["custom-view-name"], inner[0]["index"]), ("detailBackground", str(track - 1)))
            for a in inner[1:]:
                part = of[a["custom-view-name"]][int(a["index"])]
                self.assertTrue(part["isDetail"] and part["track"] == track, a)
        for name, child in root.items():
            kind = child["attributes"]["custom-view-name"]
            if kind in of:
                self.assertFalse(of[kind][int(child["attributes"]["index"])]["isDetail"], name)

    def test_view_areas_contain_the_part(self):
        for part in gen_layout.expand(layout()):
            if gen_layout.is_still(part) or part["type"] in ("text", "speed", "voiceName", "hint"):
                continue
            x, y, w, h = gen_layout.view_area(part)
            self.assertTrue(x <= part["x"] and y <= part["y"], part)
            self.assertTrue(x + w >= part["x"] + part["w"] and y + h >= part["y"] + part["h"], part)

    def test_typing_areas_do_not_overlap(self):
        for detail in (False, True):
            for track in (1, 2, 3):
                areas = [gen_layout.typing_area(p) for p in gen_layout.expand(layout())
                         if p["type"] in ("hfader", "vfader", "cell") and p["isDetail"] == detail
                         and (p["track"] in (0, track))]
                for i, (x, y, w, h) in enumerate(areas):
                    for u, v, s, t in areas[:i]:
                        self.assertFalse(x < u + s and u < x + w and y < v + t and v < y + h, (x, y, u, v))

    def test_algorithm_shapes_come_from_mock(self):
        data = layout()
        got = rows(gen_layout.make_header(data), "AlgorithmShape")
        self.assertEqual(len(got), 8)
        self.assertEqual(got[2], "{{{1, 0.2}, {0, 0.8}, {1, 0.8}, {2, 0.5}}, 3, {{0, 3}, {1, 2}, {2, 3}}}")
        self.assertEqual(got[7], "{{{0, 0}, {0, 0.333}, {0, 0.667}, {0, 1}}, 0, {}}")

    def test_show_makes_a_text_a_view(self):
        data = layout()
        text = next(i for i in data["items"] if i.get("text") == "BEND RANGE")
        before = len(views(data))
        text["show"] = [{"global": 100, "is": 1}]
        self.assertEqual(len(views(gen_layout.check(data))), before + 1)
        self.assertIn("{{0, false, {}, {kWhen", gen_layout.make_header(data))

    def test_mistakes_are_errors(self):
        def first(data, name, kind):
            return next(i for i in data[name] if i["type"] == kind)

        def vfader(data):
            return first(data, "trackItems", "vfader")

        for change in (
            lambda d: d.pop("width"),
            lambda d: d.pop("tracks"),
            lambda d: d.update(more=1),
            lambda d: d.update(entry=76),
            lambda d: d["entry"].pop("size"),
            lambda d: d["entry"].update(h="18"),
            lambda d: d["voiceList"].pop("pad"),
            lambda d: d["voiceList"].update(rows=16.5),
            lambda d: d["colors"].update(body="red"),
            lambda d: d["tracks"][1].update(number=3),
            lambda d: d["tracks"][1].update(y=1),
            lambda d: vfader(d).pop("label"),
            lambda d: vfader(d).update(lable="x"),
            lambda d: vfader(d).update(type="dial"),
            lambda d: vfader(d).update(x="9"),
            lambda d: vfader(d).update(x=True),
            lambda d: vfader(d).update(param=2.5),
            lambda d: vfader(d).update(tracks=[4]),
            lambda d: vfader(d).update(dim={"param": 1, "is": 0}),
            lambda d: vfader(d).update(dim=[{"param": 1}]),
            lambda d: vfader(d).update(dim=[{"param": 1, "is": "0"}]),
            lambda d: vfader(d).update(show=[{"param": 1, "is": 0}]),
            lambda d: d["trackItems"].append(dict(vfader(d))),
            lambda d: d["items"].append(dict(first(d, "items", "slide"), param=1001)),
            lambda d: first(d, "items", "slide").update(tracks=[1]),
            lambda d: first(d, "items", "slide").update(dim=[{"param": 20, "is": 0}]),
            lambda d: first(d, "items", "slide").update(labels=["Track"]),
            lambda d: first(d, "items", "slide").update(cuts=[99, 98]),
            lambda d: first(d, "items", "slide").update(labels=["A", "B", "C"]),
            lambda d: first(d, "items", "text").update(color="purple"),
            lambda d: first(d, "items", "text").update(align="middle"),
            lambda d: first(d, "items", "text").update(bold=1),
            lambda d: first(d, "items", "lamp").update(lamp="drum"),
            lambda d: first(d, "items", "hint").pop("text"),
            lambda d: d["algorithms"].pop(),
            lambda d: d["algorithms"][0]["at"].pop(),
            lambda d: d["algorithms"][0]["at"][0].pop(),
            lambda d: d["algorithms"][0].update(more=1),
            lambda d: d["algorithms"][0]["links"].append([0, 3]),
            lambda d: d["algorithms"][7]["links"].append([0, 4]),
            lambda d: d["algorithms"][7]["links"].append([0, 1.5]),
        ):
            data = layout()
            change(data)
            with self.assertRaises(gen_layout.LayoutError):
                gen_layout.check(data)
        with self.assertRaises(gen_layout.LayoutError):
            gen_layout.read_layout("<html></html>")

    def test_mock_has_the_voices_of_the_core(self):
        core, mock = core_presets(), mock_presets()
        self.assertEqual(len(core), 32)
        self.assertEqual([len(tone) for _, tone in core], [42] * 32)
        self.assertEqual([name for name, _ in mock], [name for name, _ in core])
        for number, (got, want) in enumerate(zip(mock, core), 1):
            self.assertEqual(got, want, number)

    def test_strings_are_escaped(self):
        self.assertEqual(gen_layout.literal('a"b\\\u00b1'), '"a\\"b\\\\\u00b1"')


if __name__ == "__main__":
    unittest.main()
