"""Une Click d'un seul fichier : la colle et l'essai engendrés, avec de vrais pilotes de MikroE, et ce qu'ils refusent.

    python3 test/plugin/test_one_file.py [<dossier où garder le code de MikroE>]
"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import build_plugin as b  # noqa: E402
import gen_click as g  # noqa: E402

FIXTURES = ROOT / "test" / "fixtures" / "clicks"
CACHE = None
TEMPERATURE, HUMIDITY = ({"name": n, "range": [0, 100]} for n in ("temperature", "humidity"))


class OneFile(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.dir = Path(t.name)

    def attempt(self, name, change=None, spoil=()):
        """Rend (code, texte) de l'essai commun. `change` modifie la déclaration, `spoil` la colle engendrée."""
        click = g.load_click(FIXTURES / (name + ".yaml"), g.vocabulary())
        if change:
            change(click)
        vendor = b.fetch(click, CACHE)
        glue, essay = b.glue_and_essay(click, vendor, self.dir)
        for before, after in spoil:
            text = glue.read_text()
            self.assertEqual(text.count(before), 1, before)
            glue.write_text(text.replace(before, after))
        r = subprocess.run([ROOT / "test/plugin/try.sh", vendor, glue, essay, ROOT, self.dir / "t"], capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr

    def fails(self, needle, *args, **kw):
        code, text = self.attempt(*args, **kw)
        self.assertNotIn(code, (0, 99), text)
        self.assertIn(needle, text)

    def refused(self, needle, *args, **kw):
        with self.assertRaises(g.Refused) as ctx:
            self.attempt(*args, **kw)
        self.assertIn(needle, str(ctx.exception))

    def test_yaml_alone_is_enough(self):
        for name in ("args-click", "floats-click"):
            code, text = self.attempt(name)
            self.assertEqual(code, 0, text)
            self.assertIn(name + " : OK", text)

    def test_values_go_to_their_declared_place(self):
        """args-click déclare l'humidité d'abord, le pilote rend la température d'abord."""
        click = g.load_click(FIXTURES / "args-click.yaml", g.vocabulary())
        glue = b.generated_glue(click, b.fetch(click, CACHE))
        self.assertIn("values[1] = v0[0]", glue)
        self.assertIn("values[0] = v0[1]", glue)
        click["driver"]["read"][0]["scale"] = 0.01
        self.assertIn("* 0.01f;", b.generated_glue(click, b.fetch(click, CACHE)))

    def test_the_essay_can_fail(self):
        no_range = ("if (!(values[i] >= RANGES[i][0] && values[i] <= RANGES[i][1])) return false;", "if (RANGES[i][0] > 1e30f) return false;")
        self.fails("la déclaration dit 0x45", "args-click", lambda c: c["chips"][0].update(address=0x45))
        self.fails("plus que son rythme", "floats-click", spoil=[("    float v0[1]", "    for (int i = 0; i < 61; i++) Delay_ms(1000);\n    float v0[1]")])
        self.fails("invente une mesure", "floats-click", spoil=[no_range, ("mikrosdk_failed();   /* beaucoup", "false;   /* beaucoup")])
        self.fails("hors de sa plage : 65536", "floats-click", spoil=[no_range])   # réponse abîmée : le pilote officiel rend 65536
        self.fails("ne repart pas", "args-click", spoil=[("    mikrosdk_failed();   /* une lecture", "    /* une lecture")])
        self.fails("écrit plus de 2", "floats-click", spoil=[("    float v0[1]", "    values[2] = 1;\n    float v0[1]")])
        self.fails("pas rendue", "floats-click", spoil=[no_range, ("values[1] = v1[0] * 1.0f;", "(void)v1;")])
        self.fails("attend sans fin", "floats-click", spoil=[("    float v0[1]", "    while (1) Delay_ms(1);\n    float v0[1]")])

    def test_refusals(self):
        read = lambda **kw: lambda c: c["driver"]["read"][0].update(kw)
        self.refused("fonction absente", "floats-click", read(call="temphum13_nothing"))
        self.refused("ne correspond pas", "args-click", read(args=["1", "2", "3", "4"]))
        self.refused("ne rend pas 1 mesure(s)", "args-click", read(args=[], gives=[TEMPERATURE]))
        self.refused("ne rend pas 2 mesure(s)", "floats-click", read(gives=[TEMPERATURE, HUMIDITY]))
        self.refused("il faut aussi", "floats-click", lambda c: c["driver"].pop("read"))

    def test_own_glue_or_read_not_both(self):
        old, g.CLICKS = g.CLICKS, self.dir
        self.addCleanup(setattr, g, "CLICKS", old)
        (self.dir / "floats-click.c").write_text("")
        self.refused("pas les deux", "floats-click")

    def test_every_measure_is_read_once(self):
        text = (FIXTURES / "floats-click.yaml").read_text()
        path = self.dir / "floats-click.yaml"
        path.write_text(text.replace("gives: [{ name: humidity", "gives: [{ name: temperature"))
        with self.assertRaises(g.Refused) as ctx:
            g.load_click(path, g.vocabulary())
        self.assertIn("chaque mesure", str(ctx.exception))
        path.write_text(text.replace("[0, 100]", "[100, 0]"))
        with self.assertRaises(g.Refused) as ctx:
            g.load_click(path, g.vocabulary())
        self.assertIn("plage vide", str(ctx.exception))


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        CACHE = Path(sys.argv.pop(1)) if len(sys.argv) > 1 else Path(work)
        unittest.main()
