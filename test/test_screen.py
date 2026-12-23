"""Les écrans : ce que le générateur refuse, et ce que le moteur dessine. SOURCE et GENERATOR : ce que les témoins
de mutation remplacent. Sous test/screen.sh, le moteur tourne en plus avec les contrôles de mémoire du compilateur."""
import importlib.util
import json
import math
import os
import shutil
import subprocess
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from test_gen_click import FIX, ROOT, Base, edit, g, load  # noqa: E402

GENERATOR = Path(os.environ.get("GENERATOR", ROOT / "tools" / "gen_screen.py"))
spec = importlib.util.spec_from_file_location("gen_screen", GENERATOR)
s = importlib.util.module_from_spec(spec)
sys.modules["gen_screen"] = s
spec.loader.exec_module(s)
import preview_screen as p  # noqa: E402

DEMO = FIX / "screens" / "demo.yaml"
SOURCE = os.environ.get("SOURCE", p.SRC)
FLAGS = ("-O1", *os.environ.get("SANITIZE", "-fsanitize=undefined -fno-sanitize-recover=all").split())
WHITE, RED, GREEN, ORANGE, DARK = 0xFFFF, 0xF900, 0x07E0, 0xFD00, 0x2104


class Screens(Base):
    def setUp(self):
        super().setUp()
        self.entities = g.expand(g.load_entities(FIX / "entities.yaml", self.voc)["provides"], self.board)


class Refusals(Screens):
    def bad(self, path, value, *needles):
        self.refused(lambda: s.load_screen(self.file("demo.yaml", edit(load(DEMO), path, value)), self.entities), *needles)

    def bad_item(self, item, *needles):
        self.bad(["items", 0], item, *needles)

    def test_valid(self):
        self.assertEqual(s.load_screen(DEMO, self.entities)["screen"], "demo")

    def test_fields(self):
        self.bad(["screen"], "other", "n'est pas le nom du fichier")
        self.bad(["items", 1, "typo"], 1, "champ inconnu")
        self.bad(["items", 1, "range"], None, "« range » manque")
        self.bad(["items", 1, "format"], "%.1f", "sans effet ici")
        self.bad(["items", 1, "range"], [-30, -110], "du plus petit au plus grand")
        self.bad(["items", 1, "range"], [1, 1.00000001], "du plus petit au plus grand")   # le même nombre, dans le boîtier
        self.bad(["items", 1, "range"], [0, 10 ** 40], "trop grand")
        self.bad(["items", 1, "span_s"], 47, "trop court")
        self.bad(["items", 3, "color"], "fuchsia", "couleur inconnue")
        self.bad(["items", 3, "color_if"], {"room.alarm": "fuchsia"}, "couleur inconnue")
        self.bad_item({"type": "icon", "icon": "unicorn", "at": [0, 0]}, "icône inconnue")

    def test_entities(self):
        self.bad(["items", 1, "entity"], "radio.915.rssi", "entité inconnue")
        self.bad(["items", 1, "entity"], "room.state", "n'est pas un nombre")
        self.bad(["items", 2, "text"], "{room.nothing}", "entité inconnue")
        self.bad(["items", 2, "text"], "{room.state", "accolade mal fermée")
        self.bad(["items", 3, "format"], "%s", "format refusé")
        self.bad(["items", 3, "format"], "%.0f %n", "format refusé")
        self.bad(["items", 3, "color_if"], {"room.state": "red"}, "attend une entité binaire")
        self.bad(["items", 4, "entity"], "shutter.{id}.opening", "entité inconnue")
        self.bad(["items", 4, "entity"], "radio.868.rssi", "n'est pas une ouverture")
        self.bad_item({"type": "text", "text": "{room.state}", "at": [0, 0], "words": {"stopped": "NON"}}, "ne vaut « stopped »")
        self.bad_item({"type": "text", "text": "ISNO", "at": [0, 0], "empty": "RIEN"}, "demande une entité")
        self.bad_item({"type": "text", "text": "ISNO", "at": [0, 0], "when": {"room.state": ["idle", "stopped"]}}, "ne vaut jamais")
        self.bad_item({"type": "text", "text": "ISNO", "at": [0, 0], "when": {"room.opening": ["1"]}}, "est un nombre")
        for odd in ("> many", "22..18", ">", "1.2.3", "> 3402823466385288598117%s" % ("0" * 17), "0..1" + "0" * 39, "< -1" + "0" * 39):
            self.bad_item({"type": "text", "text": "ISNO", "at": [0, 0], "when": {"room.opening": [odd]}}, "est un nombre")
        self.bad_item({"type": "text", "text": "ISNO", "at": [0, 0], "when": {"room.state": ["> 2"]}}, "ne vaut jamais")
        self.bad_item({"type": "text", "text": "ISNO", "at": [0, 0], "when": {"room.nothing": ["on"]}}, "entité inconnue")

    def test_place(self):
        self.bad(["items", 1, "at"], [1, 16], "sort de l'écran")
        self.bad_item({"type": "text", "text": "I", "at": [0, 89]}, "sort de l'écran")
        self.bad_item({"type": "text", "text": "I", "at": [92, 0]}, "sort de l'écran")
        self.bad_item({"type": "text", "text": "I", "at": [4, 0], "align": "right"}, "sort de l'écran")
        self.bad_item({"type": "icon", "icon": "sun", "at": [81, 0], "scale": 2}, "sort de l'écran")
        self.bad_item({"type": "text", "text": "0123456789ABCDEF", "at": [2, 0]}, "ne tient pas en largeur")
        self.bad_item({"type": "text", "text": "0123456789", "at": [48, 0], "align": "center", "width": 50}, "ne tient pas en largeur")

    def test_palette(self):
        self.assertEqual(s.palette()[0]["orange"], ORANGE)
        real = s.g.SCHEMA
        self.addCleanup(setattr, s.g, "SCHEMA", real)
        s.g.SCHEMA = Path(self.tmp.name)
        for doc, needle in (({"colors": {"a": "red"}, "icons": {}}, "#RRVVBB"), ({"colors": {}, "icons": {"a": ["#" * 8] * 7}}, "8 lignes de 8")):
            self.file("screen.yaml", doc)
            self.refused(s.palette, needle)

    def display(self, path=(), value=None, needles=(), name=None):
        """L'exemple de fixtures/display, un de ses fichiers changé ou non : refusé, ou lu."""
        folder = Path(self.tmp.name) / "demo"
        shutil.copytree(FIX / "display" / "demo", folder, dirs_exist_ok=True)
        if path:
            f = folder / (name or s.DISPLAY)
            f.write_text(json.dumps(edit(g.read_yaml(f), list(path), value)), encoding="utf-8")
        files = FIX / "entities.yaml", FIX / "board.json"
        if not needles:
            return s.load_display(folder, self.voc, files)
        return self.refused(lambda: s.load_display(folder, self.voc, files), *needles)

    def test_display(self):
        doc, screens, _ = self.display()
        self.assertEqual((doc["firmware"], [t["screen"] for t in s.turns_of(screens)]), ("demo", ["alert", "order", "rest"]))
        turn = ["show", 0]
        for name, path, value, needle in (
                (None, ["firmware"], "other", "nom du dossier"), (None, ["source", "commit"], "main", "ne respecte pas"), (None, ["typo"], 1, "champ inconnu"),
                (None, ["sleep", "wake"], ["room.nothing"], "entité inconnue"), (None, ["sleep", "bright"], {"room.nothing": ["on"]}, "« bright »"),
                (None, ["sleep", "lit"], {"room.state": ["stopped"]}, "« lit »"), (None, ["sleep", "dim_after"], 10, "va avant"), (None, ["sleep", "off_after"], 0, "hors borne"),
                ("alert.yaml", ["show"], None, "jamais montrée"), ("alert.yaml", turn + ["when"], {"room.alarm": ["maybe"]}, "ne vaut jamais « maybe »"),
                ("alert.yaml", turn + ["when"], None, "ne viendraient jamais"), ("alert.yaml", turn + ["when"], {}, "ne viendraient jamais"), ("alert.yaml", turn + ["priority"], 20, "même priorité que alert"),
                ("rest.yaml", turn + ["when"], {"room.alarm": ["on"]}, "la dalle reste noire"), ("order.yaml", turn + ["for_s"], None, "ne dure pas"),
                ("order.yaml", turn + ["changed"], ["room.nothing"], "entité inconnue « room.nothing »"), ("order.yaml", turn + ["priority"], 0, "hors borne")):
            self.display(path, value, (needle,), name)
            shutil.rmtree(Path(self.tmp.name) / "demo")

    def test_settings(self):
        """Les réglages déclarés suivent l'ordre du pilote."""
        import re
        header = (ROOT / "plugin" / "display" / "oic_show.h").read_text(encoding="utf-8")
        wanted = {"screen": "LIGHT", "dim_after": "DIM_AFTER", "dim_level": "DIM", "off_after": "OFF_AFTER"}
        self.assertEqual([wanted[e["name"]] for e in g.read_yaml(g.SCHEMA / "screen.yaml")["settings"]] + ["COUNT"], re.findall(r"^    OIC_SETTING_(\w+)", header, re.M))
        declared = g.generate_click_c(next(c for c in g.load_clicks(self.voc) if "display" in c), self.voc)
        self.assertIn('"click.screen", OIC_KIND_LIGHT', declared)
        self.assertRegex(declared, r'"click.off_after", OIC_KIND_LEVEL, "", "min", "", 0, 2,')

    def test_published(self):
        """Les entités viennent du dépôt du firmware, au commit déclaré ; les vues, d'une seule taille."""
        asked = []

        def fake(url, timeout):
            asked.append(url)
            return open(FIX / ("board.json" if url.endswith(".json") else "entities.yaml"), "rb")
        real = s.urllib.request.urlopen, s.SCREENS
        self.addCleanup(lambda: (setattr(s.urllib.request, "urlopen", real[0]), setattr(s, "SCREENS", real[1])))
        s.urllib.request.urlopen, s.SCREENS = fake, FIX / "display"
        self.assertIn('.firmware = "demo"', s.shows_c((24, 20), self.voc))
        self.assertEqual(asked[0], "https://raw.githubusercontent.com/Isno-Open/Demo/%s/entities.yaml" % ("0" * 40))
        self.refused(lambda: s.shows_c((96, 96), self.voc), "d'une autre taille")

    def test_command(self):
        def run(*args):
            return subprocess.run([sys.executable, str(GENERATOR), *map(str, args)], capture_output=True, text=True, env={**os.environ, "PYTHONPATH": str(ROOT / "tools")})
        self.assertNotEqual(run("check", "demo", "--entities", "a").returncode, 0)
        r = run("check", "openprofalux", "--entities", FIX / "entities.yaml", "--board", FIX / "board.json")
        self.assertEqual(r.returncode, 1)
        self.assertIn("entité inconnue", r.stderr)


class Drawing(Screens):
    """Le moteur, appelé comme par un boîtier."""

    def show(self, *items, size=(96, 48)):
        screen = {"screen": "t", "size": list(size), "items": list(items)}
        self.assertEqual(s.screen_errors(screen, self.entities), [])
        self.engine = p.Engine([screen], self.entities, self.voc, SOURCE, FLAGS)
        return self.engine.view("t")

    def draw(self, values, *items, **k):
        view = self.show(*items, **k)
        view.update(values, 0)
        return view.render()

    def same(self, values, item, text, **changes):
        """L'élément montre ce que montrerait ce texte fixe au même endroit."""
        fixed = {k: v for k, v in item.items() if k in ("at", "align", "scale", "color")}
        self.assertEqual(self.draw(values, item), self.draw({}, {**fixed, "type": "text", "text": text, **changes}), text)

    @staticmethod
    def lit(image, color=None):
        return {(x, y) for y, row in enumerate(image) for x, c in enumerate(row) if (c == color if color is not None else c)}

    def test_letters(self):
        """Un I de 5 x 7 points, au bon endroit, à la bonne taille."""
        self.assertEqual(self.lit(self.draw({}, {"type": "text", "text": "I", "at": [10, 20]})),
                         {(12, y) for y in range(20, 27)} | {(x, y) for x in (11, 13) for y in (20, 26)})
        self.assertEqual(max(y for _, y in self.lit(self.draw({}, {"type": "text", "text": "p", "at": [0, 0]}))), 7)   # son jambage
        big = self.lit(self.draw({}, {"type": "text", "text": "I", "at": [0, 0], "scale": 3}))
        self.assertEqual((len(big), max(big)), (11 * 9, (11, 20)))

    def test_align(self):
        def edges(item):
            xs = [x for x, _ in self.lit(self.draw({}, {"type": "text", "text": "HHH", "at": [48, 0], **item}))]
            return min(xs), max(xs)
        self.assertEqual(edges({}), (48, 64))
        self.assertEqual(edges({"align": "right"}), (31, 47))
        self.assertEqual(edges({"align": "center"}), (40, 56))

    def test_values(self):
        at = {"type": "text", "at": [0, 0]}
        number = {"type": "entity", "entity": "radio.868.rssi", "at": [0, 0]}
        self.same({"radio.868.rssi": -41.4}, number, "-41 dBm")
        self.same({"radio.868.rssi": -0.2}, number, "0 dBm")
        self.same({"radio.868.rssi": 7.25}, {**number, "format": "+%.2f%%"}, "+7.25%")
        self.same({}, number, "-- dBm")
        self.same({"radio.868.rssi": math.nan}, number, "-- dBm")
        self.same({}, {**number, "empty": "RIEN"}, "RIEN")
        self.same({"room.state": "running", "room.opening": 40}, {**at, "text": "A {room.state} {room.opening}"}, "A running 40")
        self.same({"room.state": "running"}, {**at, "text": "{room.state}", "words": {"running": "MARCHE"}}, "MARCHE")
        self.same({"room.state": "idle"}, {**at, "text": "{room.state}", "words": {"running": "MARCHE"}}, "idle")
        self.same({"room.state": "new"}, {**at, "text": "{room.state}", "words": {"running": "MARCHE"}}, "new")   # un firmware plus récent
        for value, shown in ((0.05, "0.05"), (1234.5, "1234.50"), (-0.004, "0.00"), (-3.14159, "-3.14"), (99.999, "100.00")):
            self.same({"radio.868.rssi": value}, {**number, "format": "%.2f"}, shown)
        self.same({"room.alarm": "on"}, {**at, "text": "{room.alarm}", "words": {"on": "OUI", "off": "NON"}}, "OUI")
        self.same({"room.seen": "14:32"}, {**at, "text": "{room.seen}"}, "14:32")

    def test_utf8(self):
        seen = {"type": "text", "text": "{room.seen}", "at": [0, 0]}
        self.same({"room.seen": "Été à Orléans"}, seen, "Ete a Orleans")
        self.same({"room.seen": "日本"}, seen, "??")
        self.assertEqual(len(self.lit(self.draw({"room.seen": "°"}, seen))), 8)
        self.assertNotEqual(self.draw({"room.seen": "€"}, seen), self.draw({"room.seen": "?"}, seen))

    def test_too_long(self):
        seen = {"type": "text", "text": "{room.seen}", "at": [0, 0]}
        self.same({"room.seen": "0123456789ABCDEF"}, seen, "0123456789ABCDEF")
        self.same({"room.seen": "0123456789ABCDEFG"}, seen, "0123456789ABCD..")
        self.same({"room.seen": "Chambre parents"}, {**seen, "width": 59}, "Chambre..")
        self.same({"room.seen": "x" * 200}, seen, "x" * 14 + "..")

    def test_conditions(self):
        box = {"type": "box", "at": [0, 0], "size": [4, 4], "when": {"room.state": ["running"], "room.alarm": ["off"]}}
        for state, alarm, seen in (("running", "off", 16), ("idle", "off", 0), ("running", "on", 0), ("running", None, 0)):
            self.assertEqual(len(self.lit(self.draw({"room.state": state, "room.alarm": alarm}, box))), seen)
        gone = {**box, "when": {"room.opening": ["missing"], "room.state": ["idle", "missing"]}}
        for state, opening, seen in ((None, None, 16), ("idle", None, 16), ("running", None, 0), ("idle", 0, 0)):
            self.assertEqual(len(self.lit(self.draw({"room.state": state, "room.opening": opening}, gone))), seen)
        for wanted, yes, no in ((["> 22"], (22.5, 1e9), (22, -5, None)), (["< -3.5"], (-4, -1e9), (-3.5, 0, None)), (["18..22"], (18, 20, 22), (17.9, 22.1, None)),
                                (["< 10", "> 90"], (0, 100), (10, 50, 90, None)), (["missing", "0..1"], (None, 0, 1), (2,)), (["> 0"], (0.001,), (0, -1))):
            rule = {**box, "when": {"room.opening": wanted}}
            for value, seen in [(v, 16) for v in yes] + [(v, 0) for v in no]:
                self.assertEqual(len(self.lit(self.draw({"room.opening": value}, rule))), seen, (wanted, value))
        icon = {"type": "icon", "icon": "arrow-up", "at": [0, 0], "color": "green", "color_if": {"room.alarm": "red"}}
        for alarm, color in (("on", RED), ("off", GREEN), (None, GREEN)):
            points = self.lit(self.draw({"room.alarm": alarm}, icon), color)
            self.assertEqual((len(points), min(points)), (28, (0, 3)))
            self.assertIn((3, 0), points)

    def test_bar(self):
        bar = {"type": "bar", "entity": "room.opening", "at": [10, 5], "size": [40, 4], "range": [0, 200], "color": "green"}
        for value, full in ((0, 0), (50, 10), (200, 40), (999, 40), (-5, 0), (None, 0)):
            image = self.draw({"room.opening": value}, bar)
            self.assertEqual(self.lit(image, GREEN), {(x, y) for x in range(10, 10 + full) for y in range(5, 9)})
            self.assertEqual(len(self.lit(image)), 160)
        up = self.draw({"room.opening": 50}, {**bar, "size": [4, 40]})
        self.assertEqual(self.lit(up, GREEN), {(x, y) for x in range(10, 14) for y in range(35, 45)})

    def test_gauge(self):
        gauge = {"type": "gauge", "entity": "room.opening", "at": [8, 8], "size": [80, 40], "range": [0, 100], "color": "orange"}
        share = []
        for value in (0, 25, 50, 100):
            image = self.draw({"room.opening": value}, gauge)
            on, off = self.lit(image, ORANGE), self.lit(image, DARK)
            share.append(len(on) / (len(on) + len(off)))
            if value == 50:   # la moitié gauche, et elle seule
                self.assertTrue(max(x for x, _ in on) == 47 and min(x for x, _ in off) == 48)
            self.assertNotIn((48, 44), on | off)   # le milieu est vide
        for got, want in zip(share, (0, 0.25, 0.5, 1)):
            self.assertAlmostEqual(got, want, delta=0.02)
        self.assertEqual(self.draw({}, gauge), self.draw({"room.opening": 0}, gauge))

    def test_shutter(self):
        shutter = {"type": "shutter", "entity": "room.opening", "at": [20, 4], "size": [30, 42]}
        for opening, slats in ((0, 40), (40, 24), (100, 0), (None, 0)):
            image = self.draw({"room.opening": opening}, shutter)
            column = [image[y][35] for y in range(5, 45)]
            self.assertEqual(sum(c in (0xFFFF, 0x2104) for c in column), slats)
            self.assertTrue(all(c == 0x0010 for c in column[slats:]))   # le volet descend du haut
            self.assertEqual(len(self.lit(image, 0xC618)), 2 * 30 + 2 * 40)

    GRAPH = {"type": "graph", "entity": "radio.868.rssi", "at": [0, 8], "size": [20, 11], "range": [-110, -10], "color": "green"}

    def graph(self, samples, item=GRAPH):
        view = self.show(item, size=(24, 24))
        for now, value in samples:
            view.update({"radio.868.rssi": value}, now)
        return {x: [y for i, y in sorted(self.lit(view.render(), GREEN)) if i == x] for x in range(20)}

    def test_graph(self):
        columns = self.graph([(500 * i, v) for i, v in enumerate((-110, -10, None, -60, -60, -999))])
        self.assertEqual([columns[x] for x in range(13, 20)], [[], [18], list(range(8, 19)), [], [13], [13], list(range(13, 19))])
        self.assertEqual(self.graph([(0, -60)] + [(500 * i, None) for i in range(1, 20)])[0], [13])   # la plus ancienne, encore là
        self.assertEqual(self.graph([(0, -60)] + [(500 * i, None) for i in range(1, 21)])[0], [])

    def test_graph_keeps_peaks(self):
        slow = {**self.GRAPH, "span_s": 40}   # 2 s par point
        columns = self.graph([(0, -110), (500, -110), (1000, -10), (1500, -110), (2000, -110)], slow)
        self.assertEqual((columns[18], columns[19]), ([18], list(range(8, 19))))

    def test_graph_resumes(self):
        """Après une absence, une vieille crête reste à sa place : elle ne passe pas pour la valeur d'à présent."""
        slow = {**self.GRAPH, "span_s": 40}
        for now, last in ((None, []), (-110, [18])):
            columns = self.graph([(0, -110), (500, -10), (10000, now)], slow)
            self.assertEqual((columns[14], columns[15], columns[18], columns[19]), ([18], list(range(8, 19)), [], last))

    def test_small_range(self):
        bar = {"type": "bar", "entity": "room.opening", "at": [0, 0], "size": [40, 4], "range": [0, 0.0000002], "color": "green"}
        self.assertEqual(len(self.lit(self.draw({"room.opening": 0.0000001}, bar), GREEN)), 80)

    def test_preview(self):
        """L'aperçu rejoue une valeur par colonne, au rythme de la courbe, et refuse une valeur impossible."""
        for span in ({}, {"span_s": 40}, {"span_s": 3600}):
            item = {**self.GRAPH, **span}
            view = self.show(item, size=(24, 24))
            p.play(view, {"items": [item]}, {"radio.868.rssi": [-110, -10] * 10, "room.opening": [1, 2, 3], "room.state": "idle"})
            self.assertEqual({len([1 for i, _ in self.lit(view.render(), GREEN) if i == x]) for x in range(1, 20)}, {11})
        odd = {**self.GRAPH, "span_s": 21}   # 1050 ms par point : pas un multiple du rythme de l'autre liste
        view = self.show(odd, size=(24, 24))
        p.play(view, {"items": [odd]}, {"radio.868.rssi": [-110, -10], "room.opening": [1, 2]})
        self.assertEqual([len([1 for i, _ in self.lit(view.render(), GREEN) if i == x]) for x in (17, 18, 19)], [0, 1, 11])
        self.assertEqual(p.value_errors({"room.state": "idle", "room.alarm": "on", "room.opening": [1, None], "room.seen": "14:32"}, self.entities), [])
        for name, value in (("room.state", "nonexistent"), ("room.alarm", "yes"), ("room.opening", "many"), ("room.seen", 3), ("room.nothing", 1)):
            self.assertEqual(len(p.value_errors({name: value}, self.entities)), 1, name)

    def test_graph_time(self):
        self.assertEqual([bool(c) for c in self.graph([(0, -60), (1010, -60)]).values()][-3:], [True] * 3)            # un appel en retard
        self.assertEqual([bool(c) for c in self.graph([(0, -60), (2500, -60)]).values()][-6:], [True] + [False] * 4 + [True])   # une absence
        wrap = 2 ** 32 - 700
        self.assertEqual([bool(c) for c in self.graph([(wrap, -60), (wrap + 500, -60), (wrap + 600, -60), (wrap + 1000, -60)]).values()][-4:], [False] + [True] * 3)
        self.assertEqual(sum(bool(c) for c in self.graph([(0, -60), (10 ** 9, -60)]).values()), 1)

    def test_bands(self):
        """Même image, quelle que soit la hauteur des bandes : rien ne déborde, rien ne manque."""
        items = load(DEMO)["items"]
        items += [{"type": "gauge", "entity": "room.opening", "at": [50, 50], "size": [40, 21], "range": [0, 100]},
                  {"type": "icon", "icon": "sun", "at": [79, 3], "scale": 2}, {"type": "text", "text": "Ag", "at": [60, 71], "scale": 3}]
        view = self.show(*items, size=(96, 96))
        view.update({"radio.868.rssi": -50, "radio.433.rssi": -70, "room.state": "idle", "room.opening": 60}, 0)
        whole = view.render(96)
        self.assertGreater(len(self.lit(whole)), 1000)
        for rows in (1, 5, 8, 17):
            self.assertEqual(view.render(rows), whole)


if __name__ == "__main__":
    unittest.main()
