#!/usr/bin/env python3
"""Vérifie les écrans YAML d'un firmware contre ses entités, et en engendre les tables C qui partent dans le pilote.

    python3 tools/gen_screen.py check [<firmware>...]                 # screens/<firmware>/, contre ses entités publiées
    python3 tools/gen_screen.py check <firmware> --entities <entities.yaml> --board <carte.json>   # contre les siennes, ici
    python3 tools/gen_screen.py c <sortie.c> <largeur> <hauteur>      # toutes les vues de cette taille

Mêmes règles que gen_click.py : ce qui est faux est refusé, rien n'est interprété dans le boîtier. Format : README.md, « Écrans ».
"""
import argparse
import re
import struct
import sys
import tempfile
import urllib.request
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
FLOAT_MAX = struct.unpack("f", b"\xff\xff\x7f\x7f")[0]
BINARY_WORDS = ["off", "on"]           # OIC_OFF, OIC_ON
MISSING = "missing"                    # dans « when » : l'entité n'a pas de valeur en ce moment
FLOAT = r"(-?\d+(?:\.\d+)?)"
RANGES = (re.compile(r">\s*%s" % FLOAT), re.compile(r"<\s*%s" % FLOAT), re.compile(r"%s\.\.%s" % (FLOAT, FLOAT)))   # « > 22 », « < 18 », « 18..22 »
SCREENS = g.ROOT / "screens"           # un dossier par firmware : display.yaml, et ses vues
DISPLAY = "display.yaml"
FULL = 100                             # la luminosité de départ, en %
RAW = "https://raw.githubusercontent.com/%s/%s/%s"
FORMAT = re.compile(r"^([^%]|%%)*%(\.([0-3]))?f([^%]|%%)*$")
REFERENCE = re.compile(r"\{([a-z0-9_.]+)\}")
DEFAULT_COLOR = "white"
ICON_SIDE = 8                          # OIC_ICON_SIDE
CELL_W, GLYPH_W, GLYPH_H = 6, 5, 8     # OIC_FONT_*, plus une colonne d'espace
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


def words_of(entity):
    """Les mots que peut valoir une entité ; None pour les autres."""
    return {g.KIND_ENUM: entity.get("values"), g.KIND_BINARY: BINARY_WORDS}.get(entity["kind"])


def as_float(x):
    """Le nombre tel que le boîtier le garde, sur 32 bits : deux bornes trop proches s'y confondent."""
    return struct.unpack("f", struct.pack("f", x))[0]


def rule_errors(rules, known):
    """Un « when » : des entités qui existent, et des mots qu'elles peuvent valoir."""
    errors = []
    for name, wanted in rules.items():
        if name not in known or "instances" in known[name]:
            errors.append("entité inconnue « %s »" % name)
            continue
        for value in wanted:
            if value == MISSING:
                continue
            if known[name]["kind"] == g.KIND_NUMBER:
                if not range_of(value):
                    errors.append("« when » : « %s » est un nombre, attendu « > 22 », « < 18 » ou « 18..22 », pas « %s »" % (name, value))
            elif value not in (words_of(known[name]) or ()):
                errors.append("« when » : « %s » ne vaut jamais « %s »" % (name, value))
    return errors


def range_of(text):
    """« > 22 », « < 18 » ou « 18..22 » : les bornes, comprises, sur 32 bits comme dans le boîtier. None : autre chose."""
    over, under, between = (p.fullmatch(text) for p in RANGES)
    found = over or under or between
    if found and any(abs(float(x)) >= FLOAT_MAX for x in found.groups()):
        return None   # le boîtier ne sait pas l'écrire
    if between:
        low, high = map(float, between.groups())
        return (as_float(low), as_float(high)) if low <= high else None
    return (next_float(float(over[1]), 1), FLOAT_MAX) if over else (-FLOAT_MAX, next_float(float(under[1]), -1)) if under else None


def next_float(x, way):
    """Le nombre de 32 bits juste après x, ou juste avant : « > 22 » ne compte pas 22."""
    x = as_float(x)
    if x == 0:
        return way * 2.0 ** -149
    bits = struct.unpack("i", struct.pack("f", x))[0]
    return struct.unpack("f", struct.pack("i", bits + (way if x > 0 else -way)))[0]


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
        if "range" in item and max(map(abs, item["range"])) >= FLOAT_MAX:
            bad("un nombre trop grand dans « range »")
        elif "range" in item and as_float(item["range"][0]) >= as_float(item["range"][1]):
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
        for word in sorted(set(item.get("words", {})) - {w for e in shown for w in words_of(e) or ()}):
            bad("« words » : aucune entité d'ici ne vaut « %s »", word)
        if "empty" in item and not references(item):
            bad("« empty » demande une entité dans le texte")
        for name in item.get("color_if", {}):
            e = find(name)
            if e and e["kind"] != g.KIND_BINARY:
                bad("« color_if » attend une entité binaire, pas « %s »", name)
        for m in rule_errors(item.get("when", {}), known):
            bad("%s", m)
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
        fields += table("words", "oic_word_t", ["{ %s, %s }" % (g.c_str(w), g.c_str(t)) for w, t in (words or {}).items() if w in (words_of(entity) or ())])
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


def c_rules(field, rules):
    """NULL dans la liste : « pas de valeur »."""
    rows = []
    for name, wanted in (rules or {}).items():
        ranges = [r for r in map(range_of, wanted) if r]
        words = ["NULL" if v == MISSING else g.c_str(v) for v in wanted if not range_of(v)]
        rows.append("{ %s }" % ", ".join([".entity = %s" % g.c_str(name)] + (table("values", "char *const", words) if words else [])
                                         + table("ranges", "oic_range_t", ["{ %.9ef, %.9ef }" % r for r in ranges])))
    return table(field, "oic_rule_t", rows)


def c_widget(item, known, colors, icons):
    kind, scale = item["type"], item.get("scale", 1)
    side = ICON_SIDE * scale
    w, h = item.get("size", (side, side) if kind == ICON else (item.get("width", 0), GLYPH_H * scale))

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
    fields += c_rules("when", item.get("when"))
    fields += table("color_if", "oic_tint_t", ["{ %s, 0x%04X }" % (g.c_str(n), colors[v]) for n, v in item.get("color_if", {}).items()])
    return "    { %s }," % ", ".join(fields)


HEAD = "/* ENGENDRÉ par OpenIsnoClick (tools/gen_screen.py). Ne pas modifier, ne pas commettre. */"


def generate(screens, entities, voc, name="SCREENS"):
    """Les vues d'un firmware : une table `name` d'oic_screen_t, terminée par un nom vide."""
    colors, icons = palette()
    known = {e["name"]: {**e, "unit": e.get("unit") or voc["classes"].get(e.get("class"), {}).get("unit", "")} for e in entities}
    out = []
    for n, s in enumerate(screens):
        out += ["static const oic_widget_t %s_%d[] = {" % (name, n)] + [c_widget(i, known, colors, icons) for i in s["items"]] + ["};"]
    out += ["const oic_screen_t %s[] = {" % name]
    out += ["    { %s, %d, %d, %s_%d, %d }," % (g.c_str(s["screen"]), *s["size"], name, n, len(s["items"])) for n, s in enumerate(screens)]
    return "\n".join(out + ["    { NULL, 0, 0, NULL, 0 },   /* la fin */", "};"]) + "\n"


# --- Ce qu'on montre d'un firmware : ses vues, et display.yaml (d'où viennent ses données, la mise en veille) -----

def published(source, folder):
    """Les entités et la carte d'un firmware, prises dans son dépôt au commit déclaré."""
    paths = []
    for key in ("entities", "board"):
        path = Path(folder) / Path(source[key]).name
        with urllib.request.urlopen(RAW % (source["repo"], source["commit"], source[key]), timeout=30) as r:
            path.write_bytes(r.read())
        paths.append(path)
    return paths


def turns_of(screens):
    """Les tours de toutes les vues, dans l'ordre où le pilote les essaie : la priorité 1 d'abord."""
    return sorted(({**t, "screen": s["screen"]} for s in screens for t in s.get("show", [])), key=lambda t: t["priority"])


def display_errors(doc, screens, known):
    """Chaque vue a son tour, un seul est sans condition et vient en dernier, et ce qu'on surveille existe."""
    errors, turns, sleep = [], turns_of(screens), doc["sleep"]
    watched = list(sleep["wake"])
    for i, t in enumerate(turns):
        where = "%s, priorité %d" % (t["screen"], t["priority"])
        errors += ["%s : %s" % (where, m) for m in rule_errors(t.get("when", {}), known)]
        watched += t.get("changed", [])
        if i and turns[i - 1]["priority"] == t["priority"]:
            errors.append("%s : même priorité que %s" % (where, turns[i - 1]["screen"]))
        if "changed" in t and not t.get("for_s"):
            errors.append("%s : « changed » demande « for_s », un changement ne dure pas" % where)
        always = not t.get("when") and not t.get("changed")   # comme oic_choose : un « when » vide ne retient rien
        if always != (i == len(turns) - 1):
            errors.append("%s : %s" % (where, "les vues suivantes ne viendraient jamais" if always else "la dernière vue est sans condition, sinon la dalle reste noire"))
    errors += ["%s : « show » manque, elle ne serait jamais montrée" % s["screen"] for s in screens if not s.get("show")]
    errors += ["entité inconnue « %s »" % n for n in watched if n not in known or "instances" in known[n]]
    for key in ("bright", "lit"):
        errors += ["« %s » : %s" % (key, m) for m in rule_errors(sleep.get(key, {}), known)]
    if sleep["dim_after"] >= sleep["off_after"]:
        errors.append("« dim_after » va avant « off_after »")
    return errors


def load_display(folder, voc, files=None):
    """(display.yaml, ses vues, les entités du firmware). `files` : (entities.yaml, carte), à la place des publiés."""
    folder = Path(folder)
    doc = g.read_yaml(folder / DISPLAY)
    g.against_schema(doc, "display.schema.json", folder / DISPLAY)
    with tempfile.TemporaryDirectory() as d:
        entities_path, board_path = files or published(doc["source"], d)
        declared = g.load_entities(entities_path, voc)
        entities = g.expand(declared["provides"], g.read_board(board_path))
    screens = [load_screen(p, entities) for p in sorted(folder.glob("*.yaml")) if p.name != DISPLAY]
    errors = display_errors(doc, screens, {e["name"]: e for e in entities})
    if not declared["firmware"] == doc["firmware"] == folder.name:
        errors.append("« %s » n'est pas le nom du dossier et du firmware (%s)" % (doc["firmware"], declared["firmware"]))
    if errors:
        raise g.Refused(["%s : %s" % (folder / DISPLAY, m) for m in errors])
    return doc, screens, entities


def names(field, entities):
    return [".%s = (const char *const[]){ %s }, .%s_count = %d" % (field, ", ".join(map(g.c_str, entities)), field, len(entities))] if entities else []


def generate_shows(displays, voc):
    """Toutes les vues d'une taille, firmware par firmware : ce que lit plugin/display/oic_display.c."""
    out, rows = [HEAD, '#include <stddef.h>', '#include "oic_show.h"', ""], []
    for doc, screens, entities in displays:
        table_name, sleep = g.c_name(doc["firmware"]), doc["sleep"]
        out += ["static " + line if line.startswith("const oic_screen_t") else line for line in generate(screens, entities, voc, table_name).splitlines()]
        out += ["static const oic_turn_t %s_TURNS[] = {" % table_name]
        out += ["    { %s }," % ", ".join([".screen = %s, .for_ms = %du" % (g.c_str(t["screen"]), t.get("for_s", 0) * 1000)]
                                          + c_rules("when", t.get("when")) + names("changed", t.get("changed"))) for t in turns_of(screens)]
        out += ["};"]
        rows += ["    { %s }," % ", ".join(
            [".firmware = %s, .screens = %s, .count = %d, .turns = %s_TURNS, .turns_count = %d" % (g.c_str(doc["firmware"]), table_name, len(screens), table_name, len(turns_of(screens))),
             ".defaults = { %d, %d, %d, %d }" % (FULL, sleep["dim_after"], sleep["dim"], sleep["off_after"])]   # ordre d'oic_setting_t
            + names("wake", sleep["wake"]) + c_rules("bright", sleep.get("bright")) + c_rules("lit", sleep.get("lit")))]
    out += ["const oic_show_t OIC_SHOWS[] = {"] + rows + ["};", "const size_t OIC_SHOW_COUNT = %d;" % len(rows)]
    return "\n".join(out) + "\n"


def shows_c(size, voc):
    """Le C des vues de cette taille, pour un pilote. Un firmware sans vue de cette taille n'en a pas ; aucun : refusé."""
    displays = [load_display(d, voc) for d in firmwares()]
    odd = ["%s : une vue d'une autre taille que %d x %d" % (doc["firmware"], *size) for doc, screens, _ in displays if any(s["size"] != list(size) for s in screens)]
    if odd:
        raise g.Refused(odd)   # le jour où une autre dalle arrive : une vue par taille, sous le même nom
    return generate_shows(displays, voc)


def firmwares():
    return sorted(p.parent for p in SCREENS.glob("*/" + DISPLAY))


def main(argv):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("command", choices=("check", "c"))
    p.add_argument("rest", nargs="*")
    p.add_argument("--entities")
    p.add_argument("--board")
    args = p.parse_args(argv)
    if bool(args.entities) != bool(args.board) or args.entities and len(args.rest) != 1:
        p.error("--entities et --board vont ensemble, avec un seul firmware")
    if args.command == "c" and len(args.rest) != 3:
        p.error("c <sortie.c> <largeur> <hauteur>")
    try:
        voc = g.vocabulary()
        if args.command == "c":
            g.write(args.rest[0], shows_c(tuple(map(int, args.rest[1:])), voc))
            return 0
        for folder in [SCREENS / n for n in args.rest] or firmwares():
            doc, screens, _ = load_display(folder, voc, (args.entities, args.board) if args.entities else None)
            print("%s : %d vue(s) valide(s)" % (doc["firmware"], len(screens)))
    except g.Refused as r:
        for m in r.errors:
            print("REFUSÉ " + m, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
