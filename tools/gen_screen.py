#!/usr/bin/env python3
"""Vérifie les écrans YAML d'un firmware contre ses entités et sa carte, et en engendre les tables C.

    python3 tools/gen_screen.py check <entities.yaml> <carte.json> <ecran.yaml>... [--click <id>]
    python3 tools/gen_screen.py c <sortie.c> <entities.yaml> <carte.json> [<ecran.yaml>...] [--click <id>]

--click ajoute les mesures d'une Click branchée en même temps que l'écran. Mêmes règles que gen_click.py : ce qui est
faux est refusé, rien n'est interprété dans le boîtier. Format : README.md, « Écrans ».
"""
import argparse
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_click as g  # noqa: E402

TEXT, ENTITY, GRAPH, GAUGE, BAR, SHUTTER, ICON, BOX = "text", "entity", "graph", "gauge", "bar", "shutter", "icon", "box"
# Ce que chaque élément exige en plus de `type` et `at`, et ce qu'il accepte en plus. `when` va avec tous.
NEEDS = {
    TEXT: {"text"}, ENTITY: {"entity"}, GRAPH: {"entity", "size", "range"}, GAUGE: {"entity", "size", "range"},
    BAR: {"entity", "size", "range"}, SHUTTER: {"entity", "size"}, ICON: {"icon"}, BOX: {"size"},
}
WRITING = {"color", "color_if", "words", "empty", "align", "width", "scale"}
TAKES = {
    TEXT: WRITING, ENTITY: WRITING | {"format"}, GRAPH: {"color", "span_s"}, GAUGE: {"color", "color_if"},
    BAR: {"color", "color_if"}, SHUTTER: set(), ICON: {"color", "color_if", "scale"}, BOX: {"color"},
}
COMMON = {"type", "at", "when"}
NUMERIC = {GRAPH, GAUGE, BAR, SHUTTER}
OPENING_UNIT = "%"
BINARY_WORDS = ["off", "on"]           # le rang est la valeur
FORMAT = re.compile(r"^([^%]|%%)*%(\.([0-3]))?f([^%]|%%)*$")
REFERENCE = re.compile(r"\{([a-z0-9_.]+)\}")
DEFAULT_COLOR = "white"
ICON_SIDE = 8                          # OIC_ICON_SIDE
CELL_W, GLYPH_W, GLYPH_H = 6, 5, 7     # OIC_FONT_*, plus une colonne d'espace
TEXT_MAX = 63                          # OIC_VIEW_TEXT_MAX, sans le zéro final
GRAPH_H_MAX = 254                      # une hauteur tient dans un octet, 255 dit « rien »
COLUMN_MS = 500                        # OIC_VIEW_TICK_MS : le rythme de l'hôte, une colonne ne va pas plus vite


def palette():
    """Les couleurs en RGB565 et les icônes en octets, de schema/screen.yaml."""
    doc = g.read_yaml(g.SCHEMA / "screen.yaml")
    colors, icons, errors = {}, {}, []
    for name, text in doc["colors"].items():
        if not re.fullmatch(r"#[0-9A-F]{6}", str(text)):
            errors.append("couleur %s : « %s » n'est pas #RRVVBB" % (name, text))
            continue
        r, v, b = bytes.fromhex(text[1:])
        colors[name] = (r >> 3) << 11 | (v >> 2) << 5 | b >> 3
    for name, rows in doc["icons"].items():
        if len(rows) != ICON_SIDE or any(not re.fullmatch(r"[#.]{%d}" % ICON_SIDE, r) for r in rows):
            errors.append("icône %s : %d lignes de %d « # » ou « . »" % (name, ICON_SIDE, ICON_SIDE))
            continue
        icons[name] = [int(r.replace("#", "1").replace(".", "0"), 2) for r in rows]
    if errors:
        raise g.Refused(errors)
    return colors, icons


def ranks(entity):
    """Les mots d'une entité dont la valeur est un rang ; None pour les autres."""
    return {g.KIND_ENUM: entity.get("values"), g.KIND_BINARY: BINARY_WORDS}.get(entity["kind"])


def as_float(x):
    """Le nombre tel que le boîtier le garde, sur 32 bits : deux bornes trop proches s'y confondent."""
    return struct.unpack("f", struct.pack("f", x))[0]


def references(item):
    return [item["entity"]] if item["type"] == ENTITY else REFERENCE.findall(item.get("text", ""))


def column_ms(graph):
    """Le temps que montre un point de large."""
    return graph["span_s"] * 1000 // graph["size"][0] if "span_s" in graph else COLUMN_MS


def room(item, width):
    """Les points qu'un texte peut prendre, selon son ancre."""
    x = item["at"][0]
    free = {"left": width - x, "right": x, "center": 2 * min(x, width - x)}[item.get("align", "left")]
    return min(free, item.get("width", free))


def screen_errors(screen, entities):
    """Un élément désigne une entité qui existe et qu'il sait dessiner, et tient dans l'écran."""
    colors, icons = palette()
    known = {e["name"]: e for e in entities}
    width, height = screen["size"]
    errors = []
    for i, item in enumerate(screen["items"]):
        kind = item["type"]
        where = "élément %d (%s)" % (i + 1, kind)

        def bad(text, *values):
            errors.append("%s : %s" % (where, text % values))

        def find(name):
            if name in known and "instances" not in known[name]:
                return known[name]
            bad("entité inconnue « %s »", name)
            return None

        missing, extra = NEEDS[kind] - set(item), set(item) - NEEDS[kind] - TAKES[kind] - COMMON
        for k in sorted(missing):
            bad("« %s » manque", k)
        for k in sorted(extra):
            bad("« %s » sans effet ici", k)
        if missing or extra:
            continue

        (x, y), scale = item["at"], item.get("scale", 1)
        if kind in (TEXT, ENTITY):
            glyph = GLYPH_W * scale
            if y + GLYPH_H * scale > height or x > width or room(item, width) < glyph:
                bad("sort de l'écran de %d x %d", width, height)
            elif kind == TEXT and not REFERENCE.search(item["text"]):
                n = len(item["text"])
                if n > TEXT_MAX or n * CELL_W * scale - scale > room(item, width):
                    bad("« %s » ne tient pas en largeur", item["text"])
        else:
            w, h = item.get("size", (ICON_SIDE * scale, ICON_SIDE * scale))
            if w < 1 or h < 1 or x + w > width or y + h > height:
                bad("sort de l'écran de %d x %d", width, height)
            if kind == GRAPH and h > GRAPH_H_MAX:
                bad("%d points de haut au plus", GRAPH_H_MAX)
            if kind == GRAPH and w and column_ms(item) < COLUMN_MS:
                bad("« span_s » trop court : %d ms par point au moins", COLUMN_MS)
        if "range" in item and as_float(item["range"][0]) >= as_float(item["range"][1]):
            bad("« range » va du plus petit au plus grand")
        for name in [item[k] for k in ("color",) if k in item] + list(item.get("color_if", {}).values()):
            if name not in colors:
                bad("couleur inconnue « %s »", name)
        if "icon" in item and item["icon"] not in icons:
            bad("icône inconnue « %s »", item["icon"])

        if kind in NUMERIC:
            e = find(item["entity"])
            if e and e["kind"] != g.KIND_NUMBER:
                bad("« %s » n'est pas un nombre", item["entity"])
            elif e and kind == SHUTTER and e.get("unit") != OPENING_UNIT:
                bad("« %s » n'est pas une ouverture en %%", item["entity"])
        shown = [e for e in map(find, references(item)) if e]
        if "format" in item and shown and (shown[0]["kind"] != g.KIND_NUMBER or not FORMAT.match(item["format"])):
            bad("format refusé « %s » (attendu %%.0f à %%.3f, sur un nombre)", item["format"])
        if re.search(r"[{}]", REFERENCE.sub("", item.get("text", ""))):
            bad("accolade mal fermée dans « %s »", item["text"])
        for word in sorted(set(item.get("words", {})) - {w for e in shown for w in ranks(e) or ()}):
            bad("« words » : aucune entité d'ici ne vaut « %s »", word)
        if "empty" in item and not references(item):
            bad("« empty » demande une entité dans le texte")
        for name in item.get("color_if", {}):
            e = find(name)
            if e and e["kind"] != g.KIND_BINARY:
                bad("« color_if » attend une entité binaire, pas « %s »", name)
        for name, value in item.get("when", {}).items():
            e = find(name)
            if e and value not in (ranks(e) or ()):
                bad("« when » : « %s » ne vaut jamais « %s »", name, value)
    return errors


def load_screen(path, entities):
    screen = g.read_yaml(path)
    g.against_schema(screen, "screen.schema.json", path)
    errors = screen_errors(screen, entities)
    if screen["screen"] != Path(path).stem:
        errors.append("« %s » n'est pas le nom du fichier" % screen["screen"])
    if errors:
        raise g.Refused(["%s : %s" % (path, m) for m in errors])
    return screen


# --- Les tables C -------------------------------------------------------------------------------------------

def table(field, kind, rows):
    """Un tableau anonyme et sa longueur ; rien s'il est vide."""
    return [".%s = (const %s[]){ %s }, .%s_count = %d" % (field, kind, ", ".join(rows), field, len(rows))] if rows else []


def c_part(text="", entity=None, precision=0, words=None):
    """Un morceau de texte fixe, puis la valeur d'une entité."""
    fields = [".text = %s" % g.c_str(text)]
    if entity:
        fields += [".entity = %s" % g.c_str(entity["name"]), ".kind = OIC_KIND_%s" % entity["kind"].upper(), ".precision = %d" % precision]
        fields += table("words", "char *const", [g.c_str((words or {}).get(w, w)) for w in ranks(entity) or ()])
    return "{ %s }" % ", ".join(fields)


def parts(item, known):
    words = item.get("words")
    if item["type"] == ENTITY:
        e = known[item["entity"]]
        if "format" in item:
            before, digits, after = (t and t.replace("\0", "%") for t in re.split(r"%(?:\.([0-3]))?f", item["format"].replace("%%", "\0")))
            precision = int(digits or 0)
        else:
            before, precision, after = "", e.get("precision", 0), " " + e["unit"] if e["unit"] else ""
        return [c_part(before, e, precision, words)] + ([c_part(after)] if after else [])
    pieces = REFERENCE.split(item["text"])   # texte, entité, texte, entité, …, texte
    rows = [c_part(text, known[name], known[name].get("precision", 0), words) for text, name in zip(pieces[::2], pieces[1::2])]
    return rows + ([c_part(pieces[-1])] if pieces[-1] else [])


def c_widget(item, known, colors, icons):
    kind, scale = item["type"], item.get("scale", 1)
    side = ICON_SIDE * scale
    w, h = item.get("size", (side, side) if kind == ICON else (item.get("width", 0), GLYPH_H * scale))

    def rules(key, value):
        return table(key, "oic_rule_t", ["{ %s, %d }" % (g.c_str(n), value(n, v)) for n, v in item.get(key, {}).items()])

    fields = [
        ".type = OIC_WIDGET_%s" % (TEXT if kind == ENTITY else kind).upper(),
        ".x = %d, .y = %d, .w = %d, .h = %d" % (*item["at"], w, h), ".scale = %d" % scale,
        ".align = OIC_ALIGN_%s" % item.get("align", "left").upper(),
        ".color = 0x%04X" % colors[item.get("color", DEFAULT_COLOR)],
        ".low = %.9ef, .high = %.9ef" % tuple(item.get("range", (0, 100)))]
    if kind in NUMERIC:
        fields.append(".entity = %s" % g.c_str(item["entity"]))
    if "empty" in item:
        fields.append(".empty = %s" % g.c_str(item["empty"]))
    if kind == ICON:
        fields.append(".icon = (const uint8_t[]){ %s }" % ", ".join("0x%02X" % b for b in icons[item["icon"]]))
    if kind == GRAPH:
        fields.append(".column_ms = %d" % column_ms(item))
    if kind in (TEXT, ENTITY):
        fields += table("parts", "oic_part_t", parts(item, known))
    fields += rules("when", lambda n, v: ranks(known[n]).index(v)) + rules("color_if", lambda n, v: colors[v])
    return "    { %s }," % ", ".join(fields)


def generate(screens, entities, voc):
    colors, icons = palette()
    known = {e["name"]: {**e, "unit": e.get("unit") or voc["classes"].get(e.get("class"), {}).get("unit", "")} for e in entities}
    out = ["/* ENGENDRÉ par OpenIsnoClick (tools/gen_screen.py). Ne pas modifier, ne pas commettre. */", '#include "oic_view.h"', ""]
    for n, s in enumerate(screens):
        out += ["static const oic_widget_t WIDGETS_%d[] = {" % n] + [c_widget(i, known, colors, icons) for i in s["items"]] + ["};"]
    out += ["const oic_screen_t OIC_SCREENS[] = {"]
    out += ["    { %s, %d, %d, WIDGETS_%d, %d }," % (g.c_str(s["screen"]), *s["size"], n, len(s["items"])) for n, s in enumerate(screens)]
    out += ["    { NULL, 0, 0, NULL, 0 },   /* la fin */", "};", "const size_t OIC_SCREEN_COUNT = %d;" % len(screens)]
    return "\n".join(out) + "\n"


def main(argv):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("command", choices=("check", "c"))
    p.add_argument("files", nargs="+")
    p.add_argument("--click")
    args = p.parse_args(argv)
    out = args.files.pop(0) if args.command == "c" else None
    if len(args.files) < 2:
        p.error("il manque entities.yaml ou la carte")
    entities_path, board_path, *paths = args.files
    try:
        voc, board = g.vocabulary(), g.read_board(board_path)
        entities = g.expand(g.load_entities(entities_path, voc)["provides"], board)
        if args.click:
            click = next((c for c in g.load_clicks(voc) if c["id"] == args.click), None)
            misfit = g.connector_errors(click, board) if click else ["Click inconnue : %s" % args.click]
            if misfit:
                raise g.Refused(misfit)
            entities += [{**e, "name": g.CLICK_PREFIX + e["name"]} for e in click.get("provides", [])]
        screens = [load_screen(path, entities) for path in paths]
        twice = g.duplicates([s["screen"] for s in screens])
        if twice:
            raise g.Refused(["%s : écran en double" % n for n in twice])
        if out:
            g.write(out, generate(screens, entities, voc))
        else:
            print("%d écran(s) valide(s)" % len(screens))
    except g.Refused as r:
        for m in r.errors:
            print("REFUSÉ " + m, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
