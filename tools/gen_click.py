#!/usr/bin/env python3
"""Vérifie les déclarations d'OpenIsnoClick, les croise avec une carte, et engendre les tables C.

    python3 tools/gen_click.py check                                   # vocabulaire et toutes les Click
    python3 tools/gen_click.py entities <entities.yaml> [<carte.json>] # les entités d'un firmware
    python3 tools/gen_click.py screen <ecran.yaml> <entities.yaml> <carte.json> [<click-id>]
    python3 tools/gen_click.py c <entities.yaml> <carte.json> <sortie.h>
    python3 tools/gen_click.py ts <sortie.ts>                          # le vocabulaire, pour les interfaces

Une déclaration fausse est REFUSÉE (sortie 1, tous les défauts d'un coup), jamais corrigée ni devinée.
Rien d'engendré n'est commis. Ne dépend que de PyYAML, présent dans l'environnement d'ESP-IDF.
"""
import json
import re
import sys
from pathlib import Path

import yaml

sys.path.insert(0, str(Path(__file__).resolve().parent))
import mini_schema  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
SCHEMA = ROOT / "schema"
CLICKS = ROOT / "clicks"

KIND_NUMBER, KIND_TEXT, KIND_ENUM, KIND_BINARY, KIND_TIMESTAMP = "number", "text", "enum", "binary", "timestamp"
KIND_SWITCH, KIND_LEVEL, KIND_LIGHT = "switch", "level", "light"
# Même ordre qu'oic_kind_t (plugin/oic_types.h).
KINDS = (KIND_NUMBER, KIND_TEXT, KIND_ENUM, KIND_BINARY, KIND_TIMESTAMP, KIND_SWITCH, KIND_LEVEL, KIND_LIGHT)
LEVELS = {KIND_LEVEL, KIND_LIGHT}            # de 0 à 100 %
ORDERS = LEVELS | {KIND_SWITCH}              # se commandent ; les autres se lisent
VALUE = "VALUE"                              # l'argument qui reçoit le niveau (driver.write)
FROM_RADIOS = "board.radios"
BUS_I2C, BUS_SPI, BUS_UART = "i2c", "spi", "uart"
BUS_PINS_ONLY = "pins"   # ni bus ni adresse : des broches, déclarées dans `pins`
# Les champs que le bloc d'un bus porte dans la déclaration de carte.
BUS_FIELDS = {BUS_I2C: ("sda", "scl"), BUS_UART: ("tx", "rx")}
SPI_PINS = ("sck", "miso", "mosi", "cs")
BUS_PINS = {BUS_I2C: BUS_FIELDS[BUS_I2C], BUS_SPI: SPI_PINS, BUS_UART: BUS_FIELDS[BUS_UART], BUS_PINS_ONLY: ()}
# L'ordre d'oic_pin_t (plugin/oic_plugin.h), que test/test_plugin_tools.py compare.
PINS = ("an", "rst", "cs", "sck", "miso", "mosi", "pwm", "int", "rx", "tx", "scl", "sda")
INDEX_SEPARATOR = "|"
# Le nom d'une mesure tient dans OIC_SLUG_MAX (openisnoclick/include/oic_ha.h), zéro final compris.
SLUG_MAX = 23
SLUG_RESERVED = "status"   # la disponibilité de la Click (oic_ha_topic)
# De même pour ses libellés, en octets (oic_measure_t).
LABEL_MAX = 47
RAIL_BUDGET = {"3v3": "max_ma_3v3", "5v": "max_ma_5v"}
# Le préfixe sous lequel les entités d'une Click rejoignent celles du firmware.
CLICK_PREFIX = "click."
ITEM_TEXT, ITEM_ENTITY, ITEM_GRAPH, ITEM_GAUGE, ITEM_BAR, ITEM_SHUTTER, ITEM_ICON = (
    "text", "entity", "graph", "gauge", "bar", "shutter", "icon")
# Ce que chaque élément d'écran exige en plus de `type` et `at`, et la nature d'entité qu'il sait dessiner.
ITEM_NEEDS = {
    ITEM_TEXT: ("text",), ITEM_ENTITY: ("entity",), ITEM_GRAPH: ("entity", "size", "range"),
    ITEM_GAUGE: ("entity", "size", "range"), ITEM_BAR: ("entity", "size", "range"),
    ITEM_SHUTTER: ("entity", "size"), ITEM_ICON: ("icon",),
}
ITEM_NUMERIC = {ITEM_GRAPH, ITEM_GAUGE, ITEM_BAR, ITEM_SHUTTER}
ITEM_ALLOWS = {
    ITEM_TEXT: {"text", "color"}, ITEM_ENTITY: {"entity", "format", "color", "color_if"},
    ITEM_GRAPH: {"entity", "size", "range", "color"}, ITEM_GAUGE: {"entity", "size", "range", "color", "color_if"},
    ITEM_BAR: {"entity", "size", "range", "color", "color_if"}, ITEM_SHUTTER: {"entity", "size"},
    ITEM_ICON: {"icon", "color", "color_if"},
}
FORMAT = re.compile(r"^[^%]*%(\.[0-3])?f([^%]|%%)*$")
PLACEHOLDER = re.compile(r"\{([a-z]+)\}")
REFERENCE = re.compile(r"\{([a-z0-9_.]+)\}")


class Refused(Exception):
    def __init__(self, errors):
        super().__init__("\n".join(errors))
        self.errors = errors


class UniqueLoader(yaml.SafeLoader):
    """Deux pièges de PyYAML corrigés : il garde en silence la DERNIÈRE de deux clés identiques (ici, un
    défaut), et lit « off », « on », « yes », « no » comme des booléens (ici, du texte, comme en YAML 1.2 :
    l'état « off » d'un poêle est un mot)."""


def _unique_mapping(loader, node, deep=False):
    seen = set()
    for key_node, _ in node.value:
        key = loader.construct_object(key_node, deep=deep)
        if key in seen:
            raise yaml.constructor.ConstructorError(None, None, "clé en double : %s" % key, key_node.start_mark)
        seen.add(key)
    return yaml.SafeLoader.construct_mapping(loader, node, deep)


BOOL_TAG = "tag:yaml.org,2002:bool"
UniqueLoader.yaml_implicit_resolvers = {
    first: [(tag, rx) for tag, rx in rules if tag != BOOL_TAG]
    for first, rules in yaml.SafeLoader.yaml_implicit_resolvers.items()}
UniqueLoader.add_implicit_resolver(BOOL_TAG, re.compile(r"^(true|false)$"), list("tf"))
UniqueLoader.add_constructor(yaml.resolver.BaseResolver.DEFAULT_MAPPING_TAG, _unique_mapping)


def read_yaml(path):
    try:
        return yaml.load(Path(path).read_text(encoding="utf-8"), Loader=UniqueLoader)
    except (OSError, yaml.YAMLError) as e:
        raise Refused(["%s : %s" % (path, e)])


def vocabulary():
    return read_yaml(SCHEMA / "vocabulary.yaml")


def against_schema(value, name, path):
    errors = mini_schema.validate(value, mini_schema.load(SCHEMA / name), SCHEMA)
    if errors:
        raise Refused(["%s : %s" % (path, e) for e in errors])


# --- Entités ------------------------------------------------------------------------------------------

def entity_errors(e, voc):
    """Les règles que le schéma ne peut pas dire : classe connue, unité canonique, champs selon la nature."""
    kind, cls, unit, name = e["kind"], e.get("class"), e.get("unit"), e["name"]
    errors = []
    if kind == KIND_NUMBER:
        if cls is not None and cls not in voc["classes"]:
            errors.append("%s : classe inconnue « %s »" % (name, cls))
        elif cls is not None and unit is not None and unit != voc["classes"][cls]["unit"]:
            errors.append("%s : unité %s refusée, la classe %s impose %s" % (name, unit, cls, voc["classes"][cls]["unit"]))
        elif cls is None and unit is not None and unit not in voc["plain_units"]:
            errors.append("%s : unité %s inconnue sans classe" % (name, unit))
    elif kind == KIND_BINARY:
        if cls is not None and cls not in voc["binary_classes"]:
            errors.append("%s : classe binaire inconnue « %s »" % (name, cls))
    elif cls is not None:
        errors.append("%s : une entité %s n'a pas de classe" % (name, kind))
    if kind != KIND_NUMBER:
        errors += ["%s : « %s » n'a de sens que pour un nombre" % (name, k) for k in ("unit", "precision", "state_class") if k in e]
    elif "state_class" in e and e["state_class"] not in voc["state_classes"]:
        errors.append("%s : state_class inconnu « %s »" % (name, e["state_class"]))
    if (kind == KIND_ENUM) != ("values" in e):
        errors.append("%s : « values » va avec la nature enum, et seulement elle" % name)
    if bool(PLACEHOLDER.search(name)) != (("instances" in e) + ("ids" in e) == 1) or ("instances" in e and "ids" in e):
        errors.append("%s : un nom à {…} déclare « instances » ou « ids », et seulement lui" % name)
    if len(PLACEHOLDER.findall(name)) > 1:
        errors.append("%s : un seul {…} par nom" % name)
    return errors


def duplicates(names):
    return sorted({n for n in names if names.count(n) > 1})


def load_entities(path, voc):
    doc = read_yaml(path)
    against_schema(doc, "entities.schema.json", path)
    errors = [m for e in doc["provides"] for m in entity_errors(e, voc)]
    errors += ["%s : préfixe réservé aux Click" % e["name"] for e in doc["provides"] if e["name"].startswith(CLICK_PREFIX)]
    errors += ["entrée %s : classe inconnue « %s »" % (i["name"], i["class"])
               for i in doc.get("consumes", []) if i["class"] not in voc["classes"]]
    for group in ("provides", "consumes"):
        errors += ["%s : nom en double" % n for n in duplicates([e["name"] for e in doc.get(group, [])])]
    if errors:
        raise Refused(["%s : %s" % (path, m) for m in errors])
    return doc


def expand(entities, board):
    """Les entités par radio, une par bande que la CARTE déclare, et celles dont les exemplaires sont listés
    (`ids`). Celles créées à l'exécution (volets) restent des modèles : on ne peut pas les énumérer ici."""
    out = []
    for e in entities:
        if e.get("instances") == FROM_RADIOS:
            ids = [str(radio["band"]) for radio in board.get("radios", [])]
        elif "ids" in e:
            ids = e["ids"]
        else:
            out.append(e)
            continue
        out += [{**{k: v for k, v in e.items() if k not in ("instances", "ids")},
                 "name": PLACEHOLDER.sub(i, e["name"]),
                 "label": {lang: "%s %s" % (text, i) for lang, text in e["label"].items()}} for i in ids]
    twice = duplicates([e["name"] for e in out])
    if twice:   # deux modèles différents peuvent donner le même nom une fois remplis
        raise Refused(["%s : nom en double une fois rempli" % n for n in twice])
    return out


# --- Click ----------------------------------------------------------------------------------------------

def load_click(path, voc):
    click = read_yaml(path)
    against_schema(click, "click.schema.json", path)
    errors = [m for e in click.get("provides", []) for m in entity_errors(e, voc)]
    errors += ["%s : nom en double" % n for n in duplicates([e["name"] for e in click.get("provides", [])])]
    errors += ["%s : une Click ne fournit pas d'entité à {…}" % e["name"] for e in click.get("provides", []) if "instances" in e or "ids" in e]
    slugs = [e["name"].replace(".", "_") for e in click.get("provides", [])]   # oic_slug, dans oic_ha.c
    errors += ["%s : nom de plus de %d caractères" % (s, SLUG_MAX) for s in slugs if len(s) > SLUG_MAX]
    errors += ["%s : nom réservé" % s for s in slugs if s == SLUG_RESERVED]
    errors += ["%s : libellé de plus de %d octets" % (e["name"], LABEL_MAX) for e in click.get("provides", []) for t in e["label"].values() if len(t.encode()) > LABEL_MAX]
    errors += ["%s : deux mesures auraient le même topic" % s for s in duplicates(slugs)]
    errors += ["%s : une Click rend des nombres et reçoit des ordres, pas une entité %s" % (e["name"], e["kind"]) for e in click.get("provides", []) if e["kind"] not in ORDERS | {KIND_NUMBER}]
    if click["id"] != Path(path).stem:
        errors.append("l'id « %s » n'est pas le nom du fichier" % click["id"])
    for chip in click["chips"]:
        if (chip["bus"] == BUS_I2C) != ("address" in chip):
            errors.append("%s : « address » va avec le bus I2C, et seulement lui" % chip["compatible"])
        sign = chip.get("signature")
        if sign and chip["bus"] != BUS_I2C:
            errors.append("%s : une signature se lit sur l'I2C" % chip["compatible"])
        if sign and sign["value"] & ~sign["mask"]:
            errors.append("%s : signature impossible, « value » a des bits hors de « mask »" % chip["compatible"])
    if ("provides" in click) == ("display" in click):
        errors.append("une Click fournit des mesures (« provides ») ou un écran (« display »), l'un des deux")
    by_name = {e["name"]: e["kind"] for e in click.get("provides", [])}
    readable = [n for n, k in by_name.items() if k not in ORDERS]
    if bool(readable) != ("period_s" in click):
        errors.append("« period_s » va avec les mesures : le rythme de leur lecture")
    if any(k in ORDERS for k in by_name.values()) and any("signature" in c for c in click["chips"]):
        errors.append("une Click qui reçoit des ordres se choisit à la main : pas de « signature »")
    if "read" in click["driver"]:
        given = [n for r in click["driver"]["read"] for n in r["gives"]]
        if sorted(given) != sorted(readable):
            errors.append("« driver.read » doit rendre chaque mesure de « provides », une fois")
    if "write" in click["driver"]:
        orders = click["driver"]["write"]
        if sorted(o["sets"] for o in orders) != sorted(n for n, k in by_name.items() if k in ORDERS):
            errors.append("« driver.write » doit régler chaque entité qui se commande, une fois")
        for o in orders:
            level = by_name.get(o["sets"]) in LEVELS
            if set(o) - {"sets"} != ({"level", "max"} if level else {"on", "off"}):
                errors.append("%s : %s" % (o["sets"], "« level » et « max », rien d'autre" if level else "« on » et « off », rien d'autre"))
            elif level and o["level"].get("args", []).count(VALUE) != 1:
                errors.append("%s : VALUE doit être un des arguments de « level »" % o["sets"])
            elif not level and any(VALUE in o[k].get("args", []) for k in ("on", "off")):
                errors.append("%s : VALUE n'a de sens que pour un niveau" % o["sets"])
    if chip["bus"] == BUS_PINS_ONLY and not click.get("pins"):
        errors.append("%s : sans bus, « pins » dit ses broches" % chip["compatible"])
    if "read" in click["driver"] or "write" in click["driver"]:
        if chip["bus"] not in (BUS_I2C, BUS_SPI, BUS_PINS_ONLY):
            errors.append("%s : pas encore de pilote sur ce bus" % chip["compatible"])
    if errors:
        raise Refused(["%s : %s" % (path, m) for m in errors])
    return click


def ambiguous(clicks):
    """Deux Click qu'une même puce ferait reconnaître : la détection choisirait au hasard."""
    signed = [(c["id"], c["chips"][0]) for c in clicks if "signature" in c["chips"][0]]
    errors = []
    for i, (a, ca) in enumerate(signed):
        for b, cb in signed[i + 1:]:
            sa, sb = ca["signature"], cb["signature"]
            common = sa["mask"] & sb["mask"]
            if ca["address"] == cb["address"] and sa["register"] == sb["register"] and (sa["value"] ^ sb["value"]) & common == 0:
                errors.append("%s et %s : même signature, la détection ne saurait pas choisir" % (a, b))
    return errors


def load_clicks(voc):
    clicks, errors = [], []
    for path in sorted(CLICKS.glob("*.yaml")):
        try:
            clicks.append(load_click(path, voc))
        except Refused as r:
            errors += r.errors
    if errors:
        raise Refused(errors)
    errors = ambiguous(clicks)
    if errors:
        raise Refused(errors)
    return clicks


def linked_bus(board, bus):
    """Le bloc du bus câblé jusqu'au mikroBUS, ou None s'il n'existe pas ou décrit autre chose."""
    block = board.get((board.get("mikrobus_link") or {}).get(bus))
    fits = isinstance(block, dict) and all(isinstance(block.get(f), int) for f in BUS_FIELDS[bus])
    return block if fits else None


def connector_errors(click, board):
    """Ce qui empêche cette Click de marcher sur le mikroBUS de cette carte."""
    who = "%s sur %s" % (click["id"], board.get("id", "?"))
    pins, link = board.get("mikrobus"), board.get("mikrobus_link")
    if not pins:
        return ["%s : la carte n'a pas de mikroBUS" % who]
    if not link:
        return ["%s : la carte ne déclare pas « mikrobus_link » (bus câblés et courant disponible)" % who]
    errors = []
    needed = set(click.get("pins", {}))
    for chip in click["chips"]:
        if chip["bus"] == BUS_SPI:
            needed |= set(SPI_PINS)
        elif chip["bus"] == BUS_PINS_ONLY:
            pass
        elif link.get(chip["bus"]) is None:
            errors.append("%s : bus %s non câblé jusqu'au mikroBUS" % (who, chip["bus"]))
        elif linked_bus(board, chip["bus"]) is None:
            errors.append("%s : « %s » n'est pas un bus %s déclaré par la carte" % (who, link[chip["bus"]], chip["bus"]))
    errors += ["%s : broche %s absente du connecteur" % (who, p.upper()) for p in sorted(needed - set(pins))]
    rail = click["power"]["rail"]
    budget = link.get(RAIL_BUDGET[rail])
    if budget is None:
        errors.append("%s : rail %s non fourni" % (who, rail))
    elif click["power"]["max_ma"] > budget:
        errors.append("%s : %d mA demandés, %d mA disponibles en %s" % (who, click["power"]["max_ma"], budget, rail))
    return errors


# --- Écrans ---------------------------------------------------------------------------------------------

def screen_errors(screen, entities):
    """Un élément désigne une entité qui existe et qu'il sait dessiner, et tient dans l'écran."""
    known = {e["name"]: e for e in entities}
    width, height = screen["size"]
    errors = []

    def find(name, where):
        if name not in known or "instances" in known[name]:
            errors.append("%s : entité inconnue « %s »" % (where, name))
            return None
        return known[name]

    for i, item in enumerate(screen["items"]):
        kind = item["type"]
        where = "élément %d (%s)" % (i + 1, kind)
        errors += ["%s : « %s » manque" % (where, k) for k in ITEM_NEEDS[kind] if k not in item]
        errors += ["%s : « %s » sans effet ici" % (where, k) for k in sorted(set(item) - ITEM_ALLOWS[kind] - {"type", "at"})]
        x, y = item["at"]
        w, h = item.get("size", (1, 1))
        if w < 1 or h < 1 or x + w > width or y + h > height:
            errors.append("%s : sort de l'écran de %d x %d" % (where, width, height))
        if "range" in item and item["range"][0] >= item["range"][1]:
            errors.append("%s : « range » va du plus petit au plus grand" % where)
        if "entity" in item:
            e = find(item["entity"], where)
            if e and kind in ITEM_NUMERIC and e["kind"] != KIND_NUMBER:
                errors.append("%s : « %s » n'est pas un nombre" % (where, item["entity"]))
            if e and "format" in item and (e["kind"] != KIND_NUMBER or not FORMAT.match(item["format"])):
                errors.append("%s : format refusé « %s » (attendu %%.0f à %%.3f, sur un nombre)" % (where, item["format"]))
        if "text" in item:
            for ref in REFERENCE.findall(item["text"]):
                find(ref, where)
            if re.search(r"[{}]", REFERENCE.sub("", item["text"])):
                errors.append("%s : accolade mal fermée dans « %s »" % (where, item["text"]))
        for ref in item.get("color_if", {}):
            e = find(ref, where)
            if e and e["kind"] != KIND_BINARY:
                errors.append("%s : « color_if » attend une entité binaire, pas « %s »" % (where, ref))
    return errors


def load_screen(path, entities):
    screen = read_yaml(path)
    against_schema(screen, "screen.schema.json", path)
    errors = screen_errors(screen, entities)
    if errors:
        raise Refused(["%s : %s" % (path, m) for m in errors])
    return screen


# --- Génération -----------------------------------------------------------------------------------------

def c_name(text):
    return re.sub(r"[^A-Z0-9]+", "_", text.upper()).strip("_")


def c_str(text):
    """Une chaîne C en UTF-8. json.dumps échappe guillemets et barres ; ses \\u n'existent pas ici."""
    return json.dumps(text, ensure_ascii=False)


def c_entity(e, voc, prefix=""):
    cls = e.get("class", "")
    rule = voc["classes"][cls] if e["kind"] == KIND_NUMBER and cls else {}
    values = e.get("values", [])
    table = "(const char *const[]){ %s }" % ", ".join(map(c_str, values)) if values else "NULL"
    return "    { %s, OIC_KIND_%s, %s, %s, %s, %d, %d, %d, %s, %s, %s }," % (
        c_str(prefix + e["name"]), c_name(e["kind"]), c_str(cls),
        c_str(rule.get("unit", e.get("unit", ""))), c_str(e.get("state_class", rule.get("state_class", ""))),
        e.get("precision", 0), "category" in e, len(values), table, c_str(e["label"]["fr"]), c_str(e["label"]["en"]))


def needed_pins(click):
    """Les broches mikroBUS que la Click emploie, bus compris."""
    return set(click.get("pins", {})) | {p for chip in click["chips"] for p in BUS_PINS[chip["bus"]]}


def pin_mask(pins):
    return sum(1 << PINS.index(p) for p in pins)


def generate_c(doc, board, voc):
    """Ce que le firmware sait de lui-même et de sa carte. Aucune Click : chacune arrive avec son pilote."""
    pins, link = board.get("mikrobus") or {}, board.get("mikrobus_link") or {}
    out = [
        "/* ENGENDRÉ par OpenIsnoClick (tools/gen_click.py c). Ne pas modifier, ne pas commettre. */",
        "#pragma once", '#include "oic_types.h"', "",
        "/* Classes de Home Assistant (device_class). */"]
    out += ["#define OIC_CLASS_%s %s" % (c_name(c), c_str(c)) for c in list(voc["classes"]) + voc["binary_classes"]]
    out += ["", "/* Ce que le firmware expose, sur cette carte. */", "static const oic_entity_t OIC_FIRMWARE_ENTITIES[] = {"]
    out += [c_entity(e, voc) for e in expand(doc["provides"], board)]
    out += ["};", "#define OIC_FIRMWARE_ENTITY_COUNT (sizeof OIC_FIRMWARE_ENTITIES / sizeof OIC_FIRMWARE_ENTITIES[0])", "",
            "typedef struct { const char *name, *device_class, *label_fr, *label_en; } oic_input_t;",
            "#define OIC_INPUT_COUNT %d" % len(doc.get("consumes", []))]
    if doc.get("consumes"):
        out += ["/* Ce que le firmware sait utiliser. Jamais branché d'office : l'utilisateur choisit. */",
                "static const oic_input_t OIC_INPUTS[OIC_INPUT_COUNT] = {"]
        out += ["    { %s, OIC_CLASS_%s, %s, %s }," % (c_str(i["name"]), c_name(i["class"]), c_str(i["label"]["fr"]), c_str(i["label"]["en"])) for i in doc["consumes"]]
        out += ["};"]
    wired = {p for p in PINS if isinstance(pins.get(p), int)}
    bus = linked_bus(board, BUS_I2C)
    gpio = {p: pins[p] for p in wired}
    if bus:
        gpio.update({p: bus[p] for p in BUS_FIELDS[BUS_I2C]})
    out += ["", "/* Le connecteur mikroBUS de cette carte : GPIO de chaque broche (ordre d'oic_pin_t, -1 : absente), les",
            " * broches présentes, un bit chacune, et le courant disponible. */",
            "#define OIC_PIN_GPIOS { %s }" % ", ".join(str(gpio.get(p, -1)) for p in PINS),
            "#define OIC_BOARD_PINS 0x%03X" % pin_mask(gpio)]
    out += ["#define OIC_MAX_MA_%s %d" % (rail.upper(), link.get(key) or 0) for rail, key in RAIL_BUDGET.items()]
    if bus:
        out += ["#define OIC_I2C_SDA %d" % bus["sda"], "#define OIC_I2C_SCL %d" % bus["scl"]]
    return "\n".join(out) + "\n"


def generate_click_c(click, voc):
    """La déclaration d'une Click, en C : compilée dans son pilote."""
    chip, provides = click["chips"][0], click.get("provides", [])
    sign, screen = chip.get("signature", {"register": 0, "mask": 0, "value": 0}), click.get("display", {"width": 0, "height": 0})
    out = ["/* ENGENDRÉ depuis clicks/%s.yaml (tools/gen_click.py). */" % click["id"], '#include "oic_types.h"', ""]
    if provides:
        out += ["static const oic_entity_t ENTITIES[] = {"] + [c_entity(e, voc, CLICK_PREFIX) for e in provides] + ["};"]
    out += ["const oic_click_t OIC_CLICK = {",
            "    %s, %s, %s, %s, 0x%02X, 0x%02X, 0x%04X, 0x%04X, %d, %d, %d, %s, %d," % (
                *(c_str(t) for t in (click["id"], click["name"], click["mpn"], chip["compatible"])), chip.get("address", 0),
                sign["register"], sign["mask"], sign["value"], click.get("period_s", 0), screen["width"], screen["height"],
                "ENTITIES" if provides else "NULL", len(provides)), "};"]
    return "\n".join(out) + "\n"


def index_line(click, abi, size):
    """Une Click dans l'index que lisent les firmwares : une ligne, pour être lue au fil de l'eau (oic_index.h)."""
    chip = click["chips"][0]
    sign = chip.get("signature", {"register": 0, "mask": 0, "value": 0})
    return INDEX_SEPARATOR.join(map(str, (
        click["id"], click["driver"]["version"], abi, size, "display" if "display" in click else "entities", chip.get("address", 0),
        sign["register"], sign["mask"], sign["value"], click["power"]["rail"], click["power"]["max_ma"], pin_mask(needed_pins(click)), click["name"])))


def generate_ts(voc):
    lines = ["// ENGENDRÉ par OpenIsnoClick (tools/gen_click.py ts). Ne pas modifier.", "export const ENTITY_CLASS = {"]
    lines += ["  %s: '%s'," % (c, c) for c in list(voc["classes"]) + voc["binary_classes"]]
    lines += ["} as const;", "export type EntityClass = (typeof ENTITY_CLASS)[keyof typeof ENTITY_CLASS];", "",
              "/** L'unité imposée par classe ; une classe binaire n'en a pas. */", "export const CLASS_UNIT = {"]
    lines += ["  %s: %s," % (c, json.dumps(v["unit"], ensure_ascii=False)) for c, v in voc["classes"].items()]
    lines += ["} as const satisfies Partial<Record<EntityClass, string>>;"]
    return "\n".join(lines) + "\n"


def read_board(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def write(path, text):
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    Path(path).write_text(text, encoding="utf-8")


def cmd_check(_args, voc):
    print("%d Click valide(s)" % len(load_clicks(voc)))


def cmd_entities(args, voc):
    doc = load_entities(args[0], voc)
    entities = expand(doc["provides"], read_board(args[1])) if len(args) > 1 else doc["provides"]
    for e in entities:
        print("%-28s %-7s %s" % (e["name"], e["kind"], e.get("class", "")))


def cmd_screen(args, voc):
    board = read_board(args[2])
    entities = expand(load_entities(args[1], voc)["provides"], board)
    if len(args) > 3:
        click = next((c for c in load_clicks(voc) if c["id"] == args[3]), None)
        if click is None:
            raise Refused(["Click inconnue : %s" % args[3]])
        misfit = connector_errors(click, board)
        if misfit:
            raise Refused(misfit)
        entities += [{**e, "name": CLICK_PREFIX + e["name"]} for e in click.get("provides", [])]
    print("%s : valide" % load_screen(args[0], entities)["screen"])


def cmd_c(args, voc):
    write(args[2], generate_c(load_entities(args[0], voc), read_board(args[1]), voc))


def cmd_ts(args, voc):
    write(args[0], generate_ts(voc))


COMMANDS = {"check": (cmd_check, 0, 0), "entities": (cmd_entities, 1, 2), "screen": (cmd_screen, 3, 4), "c": (cmd_c, 3, 3), "ts": (cmd_ts, 1, 1)}


def main(argv):
    name, args = (argv[0] if argv else ""), argv[1:]
    if name not in COMMANDS or not COMMANDS[name][1] <= len(args) <= COMMANDS[name][2]:
        print(__doc__, file=sys.stderr)
        return 2
    try:
        COMMANDS[name][0](args, vocabulary())
    except Refused as r:
        for m in r.errors:
            print("REFUSÉ " + m, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
