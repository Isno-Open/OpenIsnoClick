"""Chaque règle doit savoir REFUSER : on casse une déclaration juste, et on exige le bon message."""
import copy
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import jsonschema
import referencing
import yaml

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(ROOT / "tools"))
import gen_click as g  # noqa: E402
import mini_schema  # noqa: E402

FIX = HERE / "fixtures"
VEML = ROOT / "clicks" / "ambient6-click.yaml"
load = lambda p: yaml.safe_load(p.read_text(encoding="utf-8"))
SCHEMAS = {p.name: mini_schema.load(p) for p in g.SCHEMA.glob("*.schema.json")}
REGISTRY = referencing.Registry().with_resources(
    [(n, referencing.Resource.from_contents(s)) for n, s in SCHEMAS.items()])


def edit(doc, path, value):
    """Copie `doc` et pose `value` au bout de `path` ; `value` None retire la clé."""
    out = copy.deepcopy(doc)
    node = out
    for k in path[:-1]:
        node = node[k]
    if value is None:
        del node[path[-1]]
    elif isinstance(node, list) and path[-1] == len(node):
        node.append(value)
    else:
        node[path[-1]] = value
    return out


class Base(unittest.TestCase):
    def setUp(self):
        self.voc = g.vocabulary()
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.board = json.loads((FIX / "board.json").read_text())

    def file(self, name, doc):
        p = Path(self.tmp.name) / name
        p.write_text(doc if isinstance(doc, str) else yaml.safe_dump(doc, allow_unicode=True), encoding="utf-8")
        return p

    def refused(self, fn, *needles):
        with self.assertRaises(g.Refused) as ctx:
            fn()
        for n in needles:
            self.assertIn(n, str(ctx.exception))


class Entities(Base):
    def bad(self, path, value, *needles):
        doc = edit(load(FIX / "entities.yaml"), path, value)
        self.refused(lambda: g.load_entities(self.file("e.yaml", doc), self.voc), *needles)

    def test_valid(self):
        doc = g.load_entities(FIX / "entities.yaml", self.voc)
        names = [e["name"] for e in g.expand(doc["provides"], self.board)]
        self.assertEqual(names[:2], ["radio.868.rssi", "radio.433.rssi"])
        self.assertIn("shutter.{id}.opening", names)

    def test_refusals(self):
        self.bad(["provides", 0, "class"], "loudness", "classe inconnue")
        self.bad(["provides", 0, "unit"], "dB", "impose dBm")
        self.bad(["provides", 3, "unit"], "furlong", "inconnue sans classe")
        self.bad(["provides", 2, "class"], "temperature", "classe binaire inconnue")
        self.bad(["provides", 1, "class"], "temperature", "n'a pas de classe")
        self.bad(["provides", 1, "values"], None, "values")
        self.bad(["provides", 2, "precision"], 1, "n'a de sens que pour un nombre")
        self.bad(["provides", 0, "instances"], None, "« instances » ou « ids »")
        self.bad(["provides", 5, "instances"], "runtime", "« instances » ou « ids »")
        self.bad(["provides", 5, "state_class"], "rising", "state_class inconnu")
        self.bad(["provides", 6, "state_class"], "total", "n'a de sens que pour un nombre")
        self.bad(["provides", 1, "instances"], "runtime", "et seulement lui")
        self.bad(["provides", 0, "name"], "radio.{band}.{band}", "un seul {…}")
        self.bad(["provides", 1, "name"], "room.alarm", "nom en double")
        self.bad(["provides", 1, "name"], "click.state", "préfixe réservé")
        self.bad(["provides", 1, "name"], "Room.State", "ne respecte pas")
        self.bad(["provides", 5, "name"], "{n}.hours", "ne respecte pas")   # « click » pourrait remplir {n}
        self.bad(["provides", 1, "label"], {"fr": "État"}, "« en » absent")
        self.bad(["provides", 1, "typo"], 1, "champ inconnu")
        self.bad(["consumes", 0, "class"], "brightness", "classe inconnue")

    def test_filled_names_stay_unique(self):
        doc = edit(load(FIX / "entities.yaml"), ["provides", 6, "name"], "room.hours.p2")
        path = self.file("e.yaml", doc)
        for args in (["entities", str(path), str(FIX / "board.json")], ["c", str(path), str(FIX / "board.json"), str(Path(self.tmp.name) / "o.h")],
                     ["screen", str(FIX / "screen.yaml"), str(path), str(FIX / "board.json"), "ambient6-click"]):
            r = subprocess.run([sys.executable, str(ROOT / "tools" / "gen_click.py"), *args], capture_output=True, text=True)
            self.assertEqual(r.returncode, 1, args[0])
            self.assertIn("une fois rempli", r.stderr)

    def test_duplicate_yaml_key(self):
        self.refused(lambda: g.read_yaml(self.file("d.yaml", "a: 1\na: 2\n")), "clé en double")

    def test_off_is_a_word(self):
        self.assertEqual(g.read_yaml(self.file("o.yaml", "a: [off, on, yes, no, true]\n")), {"a": ["off", "on", "yes", "no", True]})


class Clicks(Base):
    def bad(self, path, value, *needles):
        self.refused(lambda: g.load_click(self.file("ambient6-click.yaml", edit(load(VEML), path, value)), self.voc), *needles)

    def test_all_declared_clicks_are_valid(self):
        self.assertTrue(g.load_clicks(self.voc))

    def test_refusals(self):
        self.bad(["provides", 0, "unit"], "kilolux", "impose lx")
        self.bad(["id"], "autre-click", "n'est pas le nom du fichier")
        self.bad(["chips", 0, "address"], None, "« address »")
        self.bad(["chips", 0, "address"], 0x80, "hors borne")
        self.bad(["chips", 0, "bus"], "spi", "« address »")
        self.bad(["chips", 1], {"compatible": "a,b", "bus": "spi"}, "au plus 1")
        self.bad(["chips", 0, "signature", "mask"], 0x00FF, "signature impossible")
        self.bad(["display"], {"width": 96, "height": 96}, "l'un des deux")
        self.bad(["driver", "commit"], "main", "ne respecte pas")   # une branche bouge : jamais
        self.bad(["period_s"], None, "« period_s »")
        self.bad(["mpn"], "3444", "ne respecte pas")
        self.bad(["provides", 0, "name"], "a" * 24, "plus de 23")
        self.bad(["provides", 0, "name"], "status", "réservé")
        self.bad(["provides", 0, "label", "fr"], "a" * 46 + "é", "plus de 47 octets")
        self.bad(["provides", 0], {"name": "alarm", "kind": "binary", "class": "problem", "label": {"fr": "A", "en": "A"}}, "pas une entité binary")
        two = [{"name": n, "kind": "number", "label": {"fr": "A", "en": "A"}} for n in ("a.b", "a_b")]
        self.bad(["provides"], two, "le même topic")
        for name in ("é" * 10, "A|B", "x" * 40):   # ce que le lecteur d'index du firmware ne prendrait pas
            self.bad(["name"], name, "ne respecte pas")
        self.bad(["power", "rail"], "12v", "n'est pas dans")

    def test_ambiguous_detection(self):
        a = load(VEML)
        b = edit(edit(a, ["id"], "b-click"), ["chips", 0, "signature"], {"register": 7, "mask": 0x00FF, "value": 0x0081})
        self.assertIn("même signature", "\n".join(g.ambiguous([a, b])))
        self.assertEqual(g.ambiguous([a, edit(b, ["chips", 0, "signature", "value"], 0x82)]), [])
        self.assertEqual(g.ambiguous([a, edit(b, ["chips", 0, "address"], 0x11)]), [])
        old, g.CLICKS = g.CLICKS, Path(self.tmp.name)
        self.addCleanup(setattr, g, "CLICKS", old)
        self.file("ambient6-click.yaml", a)
        self.file("b-click.yaml", b)
        self.refused(lambda: g.load_clicks(self.voc), "même signature")

    def test_connector(self):
        click = g.load_click(VEML, self.voc)
        self.assertEqual(g.connector_errors(click, self.board), [])
        for path, value, needle in (
            (["mikrobus"], None, "pas de mikroBUS"),
            (["mikrobus_link"], None, "mikrobus_link"),
            (["mikrobus_link", "i2c"], None, "bus i2c non câblé"),
            (["i2c"], None, "n'est pas un bus i2c"),
            (["mikrobus_link", "i2c"], "mikrobus", "n'est pas un bus i2c"),
            (["mikrobus_link", "max_ma_3v3"], 4, "5 mA demandés, 4 mA disponibles"),
            (["mikrobus_link", "max_ma_3v3"], None, "non fourni"),
        ):
            self.assertIn(needle, "\n".join(g.connector_errors(click, edit(self.board, path, value))))
        spi = edit(click, ["chips", 0], {"compatible": "a,b", "bus": "spi"})
        spi["pins"] = {"pwm": {"role": "dc", "initial": "low"}}
        self.assertEqual(g.connector_errors(spi, self.board), [])
        for pin in ("mosi", "pwm"):
            self.assertIn("broche %s absente" % pin.upper(), "\n".join(g.connector_errors(spi, edit(self.board, ["mikrobus", pin], None))))


class Screens(Base):
    def setUp(self):
        super().setUp()
        self.entities = g.expand(g.load_entities(FIX / "entities.yaml", self.voc)["provides"], self.board)
        self.entities += [{**e, "name": g.CLICK_PREFIX + e["name"]} for e in g.load_click(VEML, self.voc)["provides"]]

    def bad(self, path, value, *needles):
        doc = edit(load(FIX / "screen.yaml"), path, value)
        self.refused(lambda: g.load_screen(self.file("s.yaml", doc), self.entities), *needles)

    def test_valid(self):
        self.assertEqual(g.load_screen(FIX / "screen.yaml", self.entities)["screen"], "demo")

    def test_refusals(self):
        self.bad(["items", 1, "entity"], "radio.915.rssi", "entité inconnue")
        self.bad(["items", 1, "entity"], "room.state", "n'est pas un nombre")
        self.bad(["items", 1, "at"], [1, 16], "sort de l'écran")
        self.bad(["items", 1, "range"], [-30, -110], "du plus petit au plus grand")
        self.bad(["items", 1, "range"], None, "« range » manque")
        self.bad(["items", 1, "format"], "%.1f", "sans effet ici")
        self.bad(["items", 2, "text"], "{room.nothing}", "entité inconnue")
        self.bad(["items", 2, "text"], "{room.state", "accolade mal fermée")
        self.bad(["items", 3, "format"], "%s", "format refusé")
        self.bad(["items", 3, "format"], "%.0f %n", "format refusé")
        self.bad(["items", 3, "color_if"], {"room.state": "red"}, "attend une entité binaire")
        self.bad(["items", 3, "color"], "fuchsia", "n'est pas dans")
        self.bad(["items", 4, "entity"], "shutter.{id}.opening", "entité inconnue")


class Schema(Base):
    """Notre petit validateur rend le même verdict que jsonschema, et refuse un mot-clé qu'il ignore."""

    def test_same_verdict(self):
        cases = [("entities.schema.json", FIX / "entities.yaml"), ("click.schema.json", VEML), ("screen.schema.json", FIX / "screen.yaml")]
        junk = (None, True, 0, -1, 1.5, "", "x", [], {}, [1, 1], {"a": 1})
        seen = 0
        for name, path in cases:
            schema, doc = SCHEMAS[name], load(path)
            check = jsonschema.Draft202012Validator(schema, registry=REGISTRY)
            self.assertTrue(check.is_valid(doc))

            def walk(node, trail=()):
                yield trail
                for k in (node if isinstance(node, dict) else range(len(node)) if isinstance(node, list) else ()):
                    yield from walk(node[k], trail + (k,))
            for trail in list(walk(doc))[1:]:
                for value in junk:
                    broken = edit(doc, trail, "\0") if value is None else edit(doc, trail, value)
                    ours = not mini_schema.validate(broken, schema, g.SCHEMA)
                    self.assertEqual(ours, check.is_valid(broken), "%s %s = %r" % (name, trail, value))
                    seen += 1
        self.assertGreater(seen, 300)

    def test_unknown_keyword(self):
        with self.assertRaises(mini_schema.SchemaError):
            mini_schema.validate(1, {"multipleOf": 2}, g.SCHEMA)


class Index(Base):
    """Écrit en Python, lu en C : le même fichier, sur le poste."""

    def test_the_firmware_reads_what_we_publish(self):
        clicks = g.load_clicks(self.voc)
        text = "\n".join(["OIC-INDEX 2"] + [g.index_line(c, 3, 1000 + i) for i, c in enumerate(clicks)]) + "\n"
        exe = Path(self.tmp.name) / "i"
        subprocess.run(["cc", "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", "-I", str(ROOT / "openisnoclick/include"),
                        str(HERE / "index.c"), str(ROOT / "openisnoclick/src/oic_index.c"), "-o", str(exe)], check=True)
        run = lambda t: subprocess.run([str(exe)], input=t, capture_output=True, text=True)
        r = run(text)
        self.assertEqual(r.returncode, 0, r.stderr)
        want = []
        for i, c in enumerate(clicks):
            chip = c["chips"][0]
            sign = chip.get("signature", {"register": 0, "mask": 0, "value": 0})
            fits = not g.connector_errors(c, self.board)
            want.append("%s %s %d %d %d %d %d %d %d [%s] %d" % (c["id"], c["driver"]["version"], 3, 1000 + i, "display" in c, chip.get("address", 0),
                                                              sign["register"], sign["mask"], sign["value"], c["name"], fits))
        self.assertEqual(r.stdout.splitlines(), want)
        by_id = {l.split("|")[0]: int(l.split("|")[11]) for l in text.splitlines()[1:]}
        self.assertEqual((by_id["ambient6-click"], by_id["oled-c-click"]), (0xC00, 0x0FF))   # SCL et SDA ; SPI et les quatre broches de la dalle
        line = text.splitlines()[1]
        fields = line.split("|")
        for bad in (line + "x" * 200, "|".join(fields[:-1]), "|".join(["../x"] + fields[1:]), "|".join(fields[:3] + ["-1"] + fields[4:]),
                    "|".join(fields[:5] + ["128"] + fields[6:]), "|".join(fields[:4] + ["autre"] + fields[5:]), ""):
            r = run(text.replace(line, bad))
            self.assertEqual((r.returncode, len(r.stdout.splitlines())), (0, len(clicks) - 1), bad)   # sautée, sans perdre les autres
        self.assertEqual(run("<html>\n" + text).returncode, 1)
        self.assertEqual(run(text[:-5]).returncode, 1)   # coupé en route


class Command(Base):
    """Les contrôles sont APPELÉS par la commande, pas seulement justes à part."""

    def run_cmd(self, *args):
        return subprocess.run([sys.executable, str(ROOT / "tools" / "gen_click.py"), *map(str, args)], capture_output=True, text=True)

    def test_generated_c_compiles_and_matches(self):
        header = Path(self.tmp.name) / "oic.h"
        self.assertEqual(self.run_cmd("c", FIX / "entities.yaml", FIX / "board.json", header).returncode, 0)
        exe, click = Path(self.tmp.name) / "t", Path(self.tmp.name) / "click.c"
        click.write_text(g.generate_click_c(g.load_click(VEML, self.voc), self.voc))
        subprocess.run(["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", self.tmp.name, "-I", str(ROOT / "plugin"), str(HERE / "main.c"), str(click), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)

    def test_link_to_a_missing_bus(self):
        board = self.file("b.json", json.dumps(edit(self.board, ["i2c"], None)))
        header = Path(self.tmp.name) / "oic.h"
        self.assertEqual(self.run_cmd("c", FIX / "entities.yaml", board, header).returncode, 0)
        self.assertNotIn("OIC_I2C_SDA", header.read_text())
        self.assertIn("#define OIC_BOARD_PINS 0x0FF", header.read_text())

    def test_screen_refuses_a_click_that_does_not_fit(self):
        board = self.file("b.json", json.dumps(edit(self.board, ["mikrobus_link", "max_ma_3v3"], 1)))
        r = self.run_cmd("screen", FIX / "screen.yaml", FIX / "entities.yaml", board, "ambient6-click")
        self.assertEqual(r.returncode, 1)
        self.assertIn("5 mA demandés", r.stderr)

    def test_refusal_exits_1(self):
        bad = self.file("e.yaml", edit(load(FIX / "entities.yaml"), ["provides", 0, "unit"], "dB"))
        for args in (("entities", bad), ("c", bad, FIX / "board.json", Path(self.tmp.name) / "x.h"), ("screen", FIX / "screen.yaml", bad, FIX / "board.json")):
            r = self.run_cmd(*args)
            self.assertEqual(r.returncode, 1, args[0])
            self.assertIn("REFUSÉ", r.stderr)
        self.assertFalse((Path(self.tmp.name) / "x.h").exists())

    def test_screen_needs_its_click(self):
        args = ("screen", FIX / "screen.yaml", FIX / "entities.yaml", FIX / "board.json")
        self.assertEqual(self.run_cmd(*args).returncode, 1)
        self.assertEqual(self.run_cmd(*args, "ambient6-click").returncode, 0)

    def test_typescript(self):
        out = Path(self.tmp.name) / "v.ts"
        self.assertEqual(self.run_cmd("ts", out).returncode, 0)
        self.assertIn('illuminance: "lx"', out.read_text())


if __name__ == "__main__":
    unittest.main()
