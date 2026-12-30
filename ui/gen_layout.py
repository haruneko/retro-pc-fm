#!/usr/bin/env python3
"""ui/mock.html の JSON から plugin/gui/layout_generated.h と plugin/resource/editor.uidesc を作る。

使い方: python3 ui/gen_layout.py
"""
import json
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
HEADER = "plugin/gui/layout_generated.h"
UIDESC = "plugin/resource/editor.uidesc"

NUM, INT, STR, BOOL, COLOR, ALIGN, LAMP, LABELS, CUTS = (
    "double", "int", "const char*", "bool", "Color", "Align", "LampKind", "labels", "cuts")
NEEDED = object()  # 省けない項目。ほかの既定値は、省いた時の値
MAX_LABELS = 3     # スライドスイッチの札

# 種類ごとの項目。並びは生成する構造体の並びでもある。
XY = {"x": (NUM, NEEDED), "y": (NUM, NEEDED)}
BOX = {**XY, "w": (NUM, NEEDED), "h": (NUM, NEEDED)}
PARAM = {"param": (INT, NEEDED)}
SIZE, LABEL = {"size": (NUM, NEEDED)}, {"label": (STR, NEEDED)}
FADER = {"ticks": (INT, NEEDED), "valueX": (NUM, NEEDED), "valueY": (NUM, NEEDED), "valueW": (NUM, NEEDED)}
COMMON_FIELDS = {
    "title": {**XY, **SIZE, "solid": (STR, NEEDED), "striped": (STR, NEEDED)},
    "louver": {**XY, "w": (NUM, NEEDED), "lines": (INT, NEEDED), "pitch": (NUM, NEEDED)},
    "panel": BOX,
    "rule": {**XY, "w": (NUM, NEEDED)},
    "screen": BOX,
    "hint": {**XY, **SIZE, "text": (STR, NEEDED)},
    "text": {**XY, **SIZE, "text": (STR, NEEDED), "color": (COLOR, NEEDED), "align": (ALIGN, "left"),
             "bold": (BOOL, False), "dimColor": (COLOR, "dimText")},
    "speed": {**XY, **SIZE},
    "lamp": {"lamp": (LAMP, NEEDED), **BOX},
    "voice": {**BOX, **SIZE},
    "hfader": {**PARAM, **BOX, **FADER},
    "vfader": {**PARAM, **BOX, **LABEL},
    "slide": {**PARAM, **BOX, "labels": (LABELS, NEEDED), "cuts": (CUTS, NEEDED)},
    "menu": {**PARAM, **BOX},
    "toggle": {**PARAM, **BOX, **LABEL},
    "push": {**PARAM, **BOX, "ledX": (NUM, NEEDED), "ledY": (NUM, NEEDED)},
}
# 操作でパラメータの値を変える部品。1 つのパラメータに 1 つだけ。
COMMON_BOUND = {"hfader", "vfader", "slide", "menu", "toggle", "push"}
# 動かない絵。背景の 1 枚に描く。text は、薄くも消えもしなければここに入る。
COMMON_STILL = {"title", "louver", "panel", "rule", "screen"}


class LayoutError(Exception):
    pass


def is_number(v):
    return isinstance(v, (int, float)) and not isinstance(v, bool)


def is_integer(v):
    return isinstance(v, int) and not isinstance(v, bool)


# ---- ここから下が FM に固有の所。ほかは兄弟の SSG と同じに保つ。
NAMESPACE = "rpf"
LAYOUT_ID = "rpf-layout"
LAMPS = ("stray", "slot", "track")
PROGRAM = 50  # 音色番号のパラメータの下 3 桁
OWN_FIELDS = {
    "tab": {**BOX, **LABEL},
    "selection": {**BOX, "text": (STR, NEEDED), **{k: (NUM, NEEDED) for k in (
        "textX", "textY", "jointX", "jointY", "jointW", "jointH")}},
    "trackChip": BOX,
    "voiceName": {**XY, **SIZE},
    "screenButton": {"action": (STR, NEEDED), **LABEL, **BOX},
    "cell": {**PARAM, **BOX, "soundW": (NUM, 0)},
    "cellMenu": {**PARAM, **BOX},
    "algorithm": {**PARAM, **BOX, "box": (NUM, NEEDED), "pitch": (NUM, NEEDED)},
    "opTag": {"op": (INT, NEEDED), **BOX},
    "soundSample": XY,
    "swatch": {**BOX, "color": (COLOR, NEEDED)},
}
OWN_BOUND = {"cell", "cellMenu"}
OWN_STILL = {"trackChip", "soundSample", "swatch"}
OWN_TOP = {"algorithms"}


def check_own(data):
    """ALG 0〜7 の図。"""
    def is_row(v, test):
        return isinstance(v, list) and len(v) == 2 and all(map(test, v))

    shapes = data["algorithms"]
    if not isinstance(shapes, list) or len(shapes) != 8:
        raise LayoutError("algorithms は ALG 0〜7 の 8 つ")
    for shape in shapes:
        if (not isinstance(shape, dict) or set(shape) != {"at", "links"}
                or len(shape["at"]) != 4 or not all(is_row(v, is_number) for v in shape["at"])
                or len(shape["links"]) > 3
                or not all(is_row(v, lambda n: is_integer(n) and 0 <= n < 4) for v in shape["links"])):
            raise LayoutError(f"algorithms の書き方が違う: {shape}")


def own_constants(data):
    def rows(pairs):
        return braces(braces(map(literal, pair)) for pair in pairs)

    return ["// ALG 0〜7 の図。",
            "struct AlgorithmShape {",
            "    double at[4][2];  // オペレーター 1〜4 の箱の、列と行。行は 0〜1 の割合",
            "    int count;",
            "    int links[3][2];  // つなぐ線の、元と先。0 がオペレーター 1",
            "};",
            "inline constexpr AlgorithmShape kAlgorithmShape[] = {",
            *(f"    {braces([rows(i['at']), literal(len(i['links'])), rows(i['links'])])}," for i in data["algorithms"]),
            "};",
            ""]


# ---- FM に固有の所はここまで。

FIELDS = {**COMMON_FIELDS, **OWN_FIELDS}
BOUND = COMMON_BOUND | OWN_BOUND
STILL = COMMON_STILL | OWN_STILL
SHIFTED = ("x", "valueX", "ledX")  # トラックの列の左端を足す項目。mock.html と同じ
TOP = {"width": NUM, "height": NUM, "lowerY": NUM, "font": STR, "monoFont": STR}
ENTRY = {"h": NUM, "size": NUM}
VOICE_LIST = {
    **{k: INT for k in ("rows",)},
    **{k: NUM for k in ("rowH", "headH", "footH", "backH", "pad", "presetW", "userW", "storeW")},
    **{k: STR for k in ("presetHead", "userHead", "storeHead", "legend")},
}


def list_of(test):
    return lambda v: isinstance(v, list) and 2 <= len(v) <= MAX_LABELS and all(map(test, v))


def fits(value, kind, colors):
    return {
        NUM: is_number,
        INT: is_integer,
        STR: lambda v: isinstance(v, str),
        BOOL: lambda v: isinstance(v, bool),
        COLOR: lambda v: isinstance(v, str) and v in colors,
        ALIGN: lambda v: v in ("left", "center", "right"),
        LAMP: lambda v: v in LAMPS,
        LABELS: list_of(lambda v: isinstance(v, str)),
        CUTS: list_of(is_number),
    }[kind](value)


def check_table(name, table, kinds):
    if not isinstance(table, dict) or set(table) != set(kinds):
        raise LayoutError(f"{name} の項目が違う: {table}")
    for key, kind in kinds.items():
        if not fits(table[key], kind, ()):
            raise LayoutError(f"{name} の {key} の型が違う: {table[key]}")


def check_conditions(conditions, has_track):
    shapes = [{"global", "is"}, {"tracksOff"}] + ([{"param", "is"}] if has_track else [])
    if not isinstance(conditions, list) or not all(
            isinstance(c, dict) and set(c) in shapes and all(map(is_integer, c.values())) for c in conditions):
        raise LayoutError(f"条件の書き方が違う: {conditions}")


def check_item(item, colors, numbers):
    """numbers はトラックの番号。全体の部品では空。"""
    fields = FIELDS.get(item.get("type"))
    if fields is None:
        raise LayoutError(f"知らない種類: {item}")
    extra = {"type", "dim", "show"} | ({"tracks"} if numbers else set())
    needed = {k for k, (_, default) in fields.items() if default is NEEDED}
    if not needed <= set(item) - extra <= set(fields):
        raise LayoutError(f"項目の過不足: {item}")
    for key, (kind, _) in fields.items():
        if key in item and not fits(item[key], kind, colors):
            raise LayoutError(f"{key} の型が違う: {item}")
    for key in ("dim", "show"):
        check_conditions(item.get(key, []), bool(numbers))
    if "show" in item and item["type"] != "text":
        raise LayoutError(f"show が使えるのは text だけ: {item}")
    tracks = item.get("tracks", [])
    if not isinstance(tracks, list) or not set(tracks) <= set(numbers):
        raise LayoutError(f"tracks が違う: {item}")
    if "cuts" in item and (len(item["cuts"]) != len(item["labels"]) or sum(item["cuts"]) != item["w"]):
        raise LayoutError(f"cuts が labels か w に合わない: {item}")


def check(data):
    """書き間違いを黙って通さない。"""
    lists = ("items", "tracks", "trackItems", "detailItems")
    if set(data) != {*TOP, "colors", "entry", "voiceList", *lists, *OWN_TOP}:
        raise LayoutError(f"最上位の項目が違う: {sorted(data)}")
    check_table("最上位", {k: data[k] for k in TOP}, TOP)
    check_table("entry", data["entry"], ENTRY)
    check_table("voiceList", data["voiceList"], VOICE_LIST)
    check_own(data)
    colors = data["colors"]
    for name, value in colors.items():
        if not re.fullmatch(r"#[0-9a-fA-F]{6}", value):
            raise LayoutError(f"色は #rrggbb で書く: {name} = {value}")
    for track in data["tracks"]:
        if set(track) - {"dim"} != {"number", "param", "x"} or not all(
                is_integer(track[k]) for k in ("number", "param", "x")):
            raise LayoutError(f"tracks の項目が違う: {track}")
        check_conditions(track.get("dim", []), True)
    numbers = [t["number"] for t in data["tracks"]]
    if numbers != list(range(1, len(numbers) + 1)):
        raise LayoutError(f"トラックの番号は 1 から順に: {numbers}")
    for item in data["items"]:
        check_item(item, colors, [])
    for item in data["trackItems"] + data["detailItems"]:
        check_item(item, colors, numbers)
    params = [p["param"] for p in expand(data) if p["type"] in BOUND]
    twice = {p for p in params if params.count(p) > 1}
    if twice:
        raise LayoutError(f"同じ param の部品が 2 つある: {sorted(twice)}")
    return data


def read_layout(html):
    found = re.search(rf'<script type="application/json" id="{LAYOUT_ID}">(.*?)</script>', html, re.S)
    if not found:
        raise LayoutError(f"{LAYOUT_ID} の JSON が無い")
    return check(json.loads(found.group(1)))


# ---- 部品の一覧。トラックの部品を列の数だけ広げる(mock.html の parts と同じ広げ方)。

def absolute(conditions, base):
    """条件を (パラメータ, 値, 3 トラックとも 0 か) にする。同じものは 1 つにまとめる。"""
    out = []
    for c in conditions:
        one = ((c["tracksOff"], 0, True) if "tracksOff" in c else
               (c["global"] if "global" in c else base + c["param"], c["is"], False))
        if one not in out:
            out.append(one)
    return tuple(out)


def expand(data):
    parts = []

    def add(item, track, is_detail):
        part = {key: item.get(key, default) for key, (_, default) in FIELDS[item["type"]].items()}
        base = track["param"] if track else 0
        for key in SHIFTED:
            if key in part and track and not is_detail:
                part[key] += track["x"]
        for key in ("text", "label"):
            if key in part and track:
                part[key] = part[key].replace("{track}", str(track["number"]))
        if "param" in part:
            part["param"] += base
        if item["type"] == "voice":
            part["param"] = base + PROGRAM
        columns = track.get("dim", []) if track and not is_detail else []
        part.update(type=item["type"], track=track["number"] if track else 0, isDetail=is_detail,
                    dim=absolute(columns + item.get("dim", []), base), show=absolute(item.get("show", []), base))
        parts.append(part)

    for item in data["items"]:
        add(item, None, False)
    for name, is_detail in (("trackItems", False), ("detailItems", True)):
        for track in data["tracks"]:
            for item in data[name]:
                if track["number"] in item.get("tracks", [track["number"]]):
                    add(item, track, is_detail)
    return parts


def typing_area(part):
    """右クリックで数値の入力欄が開く範囲。mock.html の area と同じ式。"""
    x, y, w, h = (part[k] for k in "xywh")
    if part["type"] == "hfader":
        return x, y, part["valueX"] - x, h
    return (x, y, w, h + 45) if part["type"] == "vfader" else (x, y, w, h)


def entry_rect(part, entry):
    """数値の入力欄が出る場所。mock.html の entryRect と同じ式。"""
    x, y, w, h = (part[k] for k in "xywh")
    if part["type"] == "hfader":
        return part["valueX"] - part["valueW"], part["valueY"] - 13, part["valueW"], entry["h"]
    return (x, y + h + 15, w, entry["h"]) if part["type"] == "vfader" else (x, y + 3, w, entry["h"])


def view_area(part):
    """部品の絵が届く範囲。描画はこの中に切り取られる。ほかの部品と重なってよい。"""
    kind, x, y = part["type"], part["x"], part["y"]
    if kind in ("text", "speed", "voiceName", "hint"):
        # 文字の幅は描くまで分からないので、多めに取る。
        size = part["size"]
        w = size * (.8 * len(part["text"]) if "text" in part else {"speed": 8, "voiceName": 14}[kind])
        align = part.get("align", {"speed": "right", "voiceName": "left", "hint": "center"}.get(kind))
        return x - {"left": 0, "center": w / 2, "right": w}[align] - 2, y - size, w + 4, size + 4
    w, h = part["w"], part["h"]
    if kind == "hfader":
        return x, y, part["valueX"] - x + 2, h
    if kind == "vfader":
        return x - 8, y, w + 16, h + 45  # 名前は、フェーダーの幅より少し長いことがある
    if kind == "push":
        return x, y, part["ledX"] + 14 - x, h
    if kind == "selection":
        return x, y, w, part["jointY"] + part["jointH"] - y
    return x, y, w, h


# ---- C++ の定数。

def literal(value):
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, str):
        return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'
    return f"{value:g}"


def braces(values):
    return "{" + ", ".join(values) + "}"


def of_kind(value, kind):
    if kind == COLOR:
        return f"color::{value}"
    if kind == ALIGN:
        return f"Align::{value.capitalize()}"
    if kind == LAMP:
        return f"LampKind::{value.capitalize()}"
    if kind in (LABELS, CUTS):
        return braces(map(literal, value))
    return literal(value)


def struct_name(kind):
    return {"hfader": "HFader", "vfader": "VFader"}.get(kind, kind[0].upper() + kind[1:])


def declare(key, kind):
    if kind == LABELS:
        return f"    int count;\n    const char* {key}[{MAX_LABELS}];"
    if kind == CUTS:
        return f"    double {key}[{MAX_LABELS}];"
    return f"    {kind} {'isBold' if key == 'bold' else key};"


def make_header(data):
    parts = expand(data)
    rules = []

    def rule(conditions):
        if not conditions:
            return "{}"
        if conditions not in rules:
            rules.append(conditions)
        return f"{{kWhen{rules.index(conditions)}, {len(conditions)}}}"

    body = []
    for kind, fields in FIELDS.items():
        name = struct_name(kind)
        has_entry = kind in ("hfader", "vfader", "cell")
        body += [f"struct {name} {{", "    Part part;"]
        if kind == "voice":
            body.append("    int param;")
        body += [declare(key, field) for key, (field, _) in fields.items()]
        if has_entry:
            body += ["    Rect area;   // 右クリックを受ける範囲", "    Rect entry;  // 数値の入力欄が出る場所"]
        body += ["};", f"inline constexpr {name} k{name}[] = {{"]
        for p in parts:
            if p["type"] != kind:
                continue
            values = [braces([literal(p["track"]), literal(p["isDetail"]), rule(p["dim"]), rule(p["show"])])]
            if kind == "voice":
                values.append(literal(p["param"]))
            for key, (field, _) in fields.items():
                if field == LABELS:
                    values.append(literal(len(p[key])))
                values.append(of_kind(p[key], field))
            if has_entry:
                values += [braces(map(literal, r)) for r in (typing_area(p), entry_rect(p, data["entry"]))]
            body.append(f"    {braces(values)},")
        body += ["};", ""]

    out = [
        "// ui/gen_layout.py が ui/mock.html から作る。手で直さない。",
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        f"namespace {NAMESPACE}::gui::layout {{",
        "",
        "struct Color {",
        "    std::uint8_t r, g, b;",
        "};",
        "struct Rect {",
        "    double x, y, w, h;",
        "};",
        "enum class Align { Left, Center, Right };",
        f"enum class LampKind {braces([' ' + ', '.join(n.capitalize() for n in LAMPS) + ' '])};",
        "",
        "// param の実値が is か。isEveryTrack なら、param は下 3 桁で、3 トラックとも is か。",
        "struct Condition {",
        "    int param;",
        "    int is;",
        "    bool isEveryTrack;",
        "};",
        "struct When {",
        "    const Condition* conditions = nullptr;",
        "    int count = 0;",
        "    constexpr const Condition* begin() const { return conditions; }",
        "    constexpr const Condition* end() const { return conditions + count; }",
        "};",
        "// どの部品にもある項目。",
        "struct Part {",
        "    int track;      // 1〜3。全体の部品は 0",
        "    bool isDetail;  // 詳細の部品か",
        "    When dim;       // どれか 1 つでも当たれば薄く描く",
        "    When show;      // 全部当たる時だけ出す",
        "};",
        "",
    ]
    for key, kind in TOP.items():
        name = "k" + key[0].upper() + key[1:]
        out.append(f"inline constexpr {'char ' + name + '[]' if kind == STR else kind + ' ' + name}"
                   f" = {literal(data[key])};")
    out += [f"inline constexpr double kEntryTextSize = {literal(data['entry']['size'])};",
            "", "// 音色の一覧の寸法と文。", "namespace voice_list {"]
    for key, kind in VOICE_LIST.items():
        name = f"char {key}[]" if kind == STR else f"{kind} {key}"
        out.append(f"inline constexpr {name} = {literal(data['voiceList'][key])};")
    out += ["}  // namespace voice_list", "", "namespace color {"]
    for name, value in data["colors"].items():
        r, g, b = (value[i : i + 2].lower() for i in (1, 3, 5))
        out.append(f"inline constexpr Color {name}{{0x{r}, 0x{g}, 0x{b}}};")
    out += ["}  // namespace color", ""]
    for i, conditions in enumerate(rules):
        out.append(f"inline constexpr Condition kWhen{i}[] = "
                   f"{braces(braces(map(literal, c)) for c in conditions)};")
    return "\n".join(out + [""] + body + own_constants(data) + [f"}}  // namespace {NAMESPACE}::gui::layout", ""])


# ---- 部品の配置。index は、同じ種類の定数(kText など)の中での番号。

def is_still(part):
    return part["type"] in STILL or (part["type"] == "text" and not part["dim"] and not part["show"])


def make_uidesc(data):
    def pair(a, b):
        return f"{literal(a)}, {literal(b)}"

    size = pair(data["width"], data["height"])

    def whole(name, **more):
        return {"attributes": {"custom-view-name": name, **more, "origin": "0, 0", "size": size}}

    parts = expand(data)
    children = {"background": whole("background")}
    # 詳細の部品は、トラックごとの入れ物に入れ、見ているトラックの入れ物だけを出す。
    boxes = {}
    for track in sorted({p["track"] for p in parts if p["isDetail"]}):
        index = str(track - 1)
        boxes[track] = {f"detailBackground.{index}": whole("detailBackground", index=index)}
        children[f"detail.{index}"] = {**whole("detail", index=index), "children": boxes[track]}
    counts, tags = {}, {}
    for part in parts:
        kind = part["type"]
        index = counts.get(kind, 0)
        counts[kind] = index + 1
        if is_still(part):
            continue
        x, y, w, h = view_area(part)
        attributes = {"custom-view-name": kind, "index": str(index)}
        if kind in BOUND or kind == "voice":
            tag = f"param.{part['param']}"
            tags[tag] = str(part["param"])
            attributes["control-tag"] = tag
        attributes.update(origin=pair(x, y), size=pair(w, h))
        box = boxes[part["track"]] if part["isDetail"] else children
        box[f"{kind}.{index}"] = {"attributes": attributes}
    root = {
        "version": "1",
        "control-tags": tags,
        "templates": {
            "view": {
                "attributes": {
                    "class": "CViewContainer",
                    "origin": "0, 0",
                    "size": size,
                    "transparent": "true",
                },
                "children": children,
            }
        },
    }
    return json.dumps({"vstgui-ui-description": root}, indent=2, ensure_ascii=False) + "\n"


def generate(html):
    data = read_layout(html)
    return {HEADER: make_header(data), UIDESC: make_uidesc(data)}


def main():
    try:
        files = generate((REPO / "ui/mock.html").read_text(encoding="utf-8"))
    except LayoutError as e:
        sys.exit(f"mock.html: {e}")
    for path, text in files.items():
        with open(REPO / path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print(path)


if __name__ == "__main__":
    main()
