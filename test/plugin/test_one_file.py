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
        for name in ("args-click", "floats-click", "relay-click", "dimmer-click", "pwm-click", "oldrelay-click"):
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
        self.fails("la déclaration dit 0x45", "args-click", lambda c: c["chips"][0].update(address=0x45))
        self.fails("plus que son rythme", "floats-click", spoil=[("    float v0[1]", "    for (int i = 0; i < 61; i++) Delay_ms(1000);\n    float v0[1]")])
        self.fails("invente une mesure", "floats-click", spoil=[("mikrosdk_failed();   /* beaucoup", "false;   /* beaucoup")])
        self.fails("ne repart pas", "args-click", spoil=[("    mikrosdk_failed();   /* une lecture", "    /* une lecture"),
                                                             ("    values[1] =", "    if (v0[0] > 125) return false;   /* un pilote qui voit la panne */\n    values[1] =")])
        self.fails("écrit plus de 2", "floats-click", spoil=[("    float v0[1]", "    values[2] = 1;\n    float v0[1]")])
        self.fails("pas rendue", "floats-click", spoil=[("values[1] = v1[0] * 1.0f;", "(void)v1;")])
        self.fails("attend sans fin", "floats-click", spoil=[("    float v0[1]", "    while (1) Delay_ms(1);\n    float v0[1]")])

    def test_orders_can_fail(self):
        first = "case 0: if (value != 0) { relay_set_state(&s_click, RELAY_NUM_1, RELAY_STATE_ON); }"
        self.fails("font la même chose", "relay-click", spoil=[(first, first.replace("STATE_ON", "STATE_OFF"))])
        self.fails("ne démarre jamais", "relay-click", spoil=[("case 1:", "case 7:")])
        self.fails("n'est pas éteinte au démarrage", "relay-click", spoil=[("    if (!write_value(1, 0)) return false;", "    if (!write_value(1, 1)) return false;")])
        self.fails("n'éteint pas tout", "relay-click", spoil=[("    write_value(0, 0);\n", "")])
        self.fails("n'éteint pas tout", "dimmer-click", spoil=[("    write_value(0, 0);\n", "")])
        self.fails("démarre malgré l'échec", "dimmer-click", spoil=[("    if (mikrosdk_failed()) return false;\n", ""), ("    if (leddriver15_default_cfg(&s_click) != 0) return false;", "    leddriver15_default_cfg(&s_click);")])
        self.fails("démarre allumée", "dimmer-click", spoil=[("    if (!write_value(0, 0)) return false;", "    if (!write_value(0, 100)) return false;")])
        self.fails("ne fait rien", "relay-click", spoil=[("relay_set_state(&s_click, RELAY_NUM_2, RELAY_STATE_ON);", ";")])
        self.fails("la moitié ne change rien", "dimmer-click", spoil=[("(uint32_t)(0.5f + value)", "value > 0 ? 31 : 0")])
        self.fails("carte débranchée", "dimmer-click", spoil=[("    }\n    return !mikrosdk_failed();\n}\n\nstatic bool start", "    }\n    return true;\n}\n\nstatic bool start"),
                                                                ("if (leddriver15_set_i2c_dimming(&s_click, (uint32_t)(0.5f + value)) != 0) return false;", "leddriver15_set_i2c_dimming(&s_click, (uint32_t)(0.5f + value));")])
        self.fails("l'ordre 100 de l'entité 1", "pwm-click", spoil=[("case 0: value = value * 0.01f;", "case 0: value = 0; if (value == 0) break;")])

    def test_an_old_driver_says_what_fine_means(self):
        self.fails("ne démarre jamais", "oldrelay-click", spoil=[("!= RELAY2_OK)", "!= 0)")])

    def test_order_refusals(self):
        write = lambda **kw: lambda c: c["driver"]["write"][0].update(kw)
        self.refused("fonction absente", "relay-click", write(on={"call": "relay_nothing"}))
        self.refused("ne correspond pas", "relay-click", write(off={"call": "relay_set_state", "args": ["1"]}))
        self.refused("ne correspond pas", "dimmer-click", write(level={"call": "leddriver15_set_i2c_dimming", "args": ["VALUE", "1"]}))

    def test_orders_in_the_declaration(self):
        def bad(name, before, after, needle):
            text = (FIXTURES / (name + ".yaml")).read_text()
            self.assertEqual(text.count(before), 1, before)
            path = self.dir / (name + ".yaml")
            path.write_text(text.replace(before, after))
            with self.assertRaises(g.Refused) as ctx:
                g.load_click(path, g.vocabulary())
            self.assertIn(needle, str(ctx.exception))
        bad("relay-click", "bus: pins", "bus: uart", "pas encore de pilote")
        bad("relay-click", "sets: relay_2", "sets: relay_1", "chaque entité qui se commande")
        bad("relay-click", "name: relay_2, kind: switch", "name: relay_2, kind: light", "« level » et « max »")
        bad("dimmer-click", "[VALUE]", "[\"3\"]", "VALUE doit être")
        bad("dimmer-click", "kind: light", "kind: switch", "« on » et « off »")
        bad("dimmer-click", "address: 0x17 }", "address: 0x17, signature: { register: 0, mask: 255, value: 1 } }", "se choisit à la main")
        bad("dimmer-click", "power:", "period_s: 5\npower:", "period_s")
        bad("args-click", "provides:\n", "provides:\n  - { name: lamp, kind: light, label: { fr: L, en: L } }\n", "chaque entité qui se commande")
        bad("relay-click", "pins:\n  pwm: { role: relay_1, initial: low }\n  cs: { role: relay_2, initial: low }\n", "", "dit ses broches")

    def test_refusals(self):
        read = lambda **kw: lambda c: c["driver"]["read"][0].update(kw)
        self.refused("fonction absente", "floats-click", read(call="temphum13_nothing"))
        self.refused("ne correspond pas", "args-click", read(args=["1", "2", "3", "4"]))
        self.refused("ne rend pas 1 mesure(s)", "args-click", read(args=[], gives=["temperature"]))
        self.refused("ne rend pas 2 mesure(s)", "floats-click", read(gives=["temperature", "humidity"]))
        self.refused("il faut aussi", "floats-click", lambda c: c["driver"].pop("read"))

    def test_own_glue_or_read_not_both(self):
        old, g.CLICKS = g.CLICKS, self.dir
        self.addCleanup(setattr, g, "CLICKS", old)
        (self.dir / "floats-click.c").write_text("")
        self.refused("pas les deux", "floats-click")

    def test_every_measure_is_read_once(self):
        text = (FIXTURES / "floats-click.yaml").read_text()
        path = self.dir / "floats-click.yaml"
        path.write_text(text.replace("gives: [humidity]", "gives: [temperature]"))
        with self.assertRaises(g.Refused) as ctx:
            g.load_click(path, g.vocabulary())
        self.assertIn("chaque mesure", str(ctx.exception))


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        CACHE = Path(sys.argv.pop(1)) if len(sys.argv) > 1 else Path(work)
        unittest.main()
