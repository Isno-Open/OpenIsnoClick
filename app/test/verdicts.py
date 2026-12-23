"""Le vrai verdict du dépôt (tools/gen_screen.py) sur des centaines de vues abîmées : ce que la page doit dire aussi.
Écrit verdicts.json, lu par rules.test.ts. Tiré au sort, mais toujours pareil : une même graine."""
import copy
import json
import random
import shutil
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import gen_app  # noqa: E402
import gen_click as g  # noqa: E402
import gen_screen as s  # noqa: E402

ODD = [None, True, 0, 1, -3, 4.5, 40.5, 7, 96, 97, 200, 1e10, "", " ", "{", "a}", "{nothing}", "123", "null", "white", "fuchsia", "on", "off", "missing", "> 22", "< 1", "9..3", "3..9", "> many",
       "%.1f", "%s", "50%% %.0f", "center", "É" * 24, "x" * 80, [], {}, [0, 0], [1], [0.5, 2], [100, 0], [0, 1, 2], ["on"], ["missing"], ["> 5"], ["opening"], ["work"], [22]]
TYPED = ["screen: a\nsize: [96, 96]\nitems: [", "items: []", "", "- a", "screen: 123\nsize: [96, 96]\nshow: [{ priority: 5, when: { %E: [missing] } }]\nitems: [{ type: text, text: A, at: [0, 0] }]",
         "screen: a\nscreen: b\n", "screen: a\nsize: [96, 96]\nshow: [{ priority: 010, when: { %E: [missing] } }]\nitems: [{ type: text, text: A, at: [0, 0] }]",
         "screen: a\nsize: [96, 96]\nshow: [{ priority: 5, when: { %E: [missing] } }]\nitems: [{ type: text, text: 2026-12-23, at: [0, 0] }]",
         "screen: a\nsize: [96, 96]\nshow: [{ priority: 5, when: { %E: [missing] } }]\nitems: [{ type: text, text: 12:30, at: [0, 0] }]",
         "screen: a\nsize: [96, 96]\nshow: [{ priority: 5, when: { %E: [missing] } }]\nitems: [{ type: text, text: A, at: [1_0, 0] }]",
         "screen: a\nsize: [96.0, 96]\nshow: [{ priority: 5, when: { %E: [missing] } }]\nitems: [{ type: text, text: A, at: [0, 0] }]",
         "# un mot\nscreen: a\nsize: [96, 96]\nshow:\n  - { priority: 5, when: { %E: [missing] } }\nitems:\n  # un autre\n  - { type: text, text: \"on\", at: [0, 0] }\n"]


RAW = ["!x A", "!!str A", "&a A", "\x07A", "\x7fA", "A # \u2028b", "A # \x85b", "\ufffeA", "OUVERT ?", "?", "? a", ":a", "a:", "a:b", "a: b", "a #b", "a# b", "%x", "@x", "`x", "!x", "&x", "*x", "a,b", "a]b", "a}b", "[a", "- a", "-a", "-", "É", "a\tb", "|x", ">x", "> 3", "'x", "x'", "'x'", "\"x", "\"x\"", "a:,b",
       "~", "=", "<<", "1e3", "1.5e3", "0x1F", "1:30", "1_0", ".5", "5.", "+1", "0o7", "08", "1.2.3", "2026-12-23", "true", "True", "yes", "null", "Null", "---", "...", "a  b", "€", "a\\nb", ".inf", "-.inf", ".nan"]


def verdict(folder, voc, files, name, text):
    """Vrai si le dépôt accepterait ce fichier parmi les vues du firmware."""
    with tempfile.TemporaryDirectory() as d:
        copy_of = Path(d) / folder.name
        shutil.copytree(folder, copy_of)
        (copy_of / (name + ".yaml")).write_text(text, encoding="utf-8")
        try:
            _, screens, _ = s.load_display(copy_of, voc, files)
            return all(x["size"] == [96, 96] for x in screens)
        except g.Refused:
            return False


def paths(x, at=()):
    yield at
    for k, v in x.items() if isinstance(x, dict) else enumerate(x) if isinstance(x, list) else ():
        yield from paths(v, at + (k,))


def change(view, rng):
    v = copy.deepcopy(view)
    for _ in range(rng.choice((1, 1, 1, 2))):
        at = rng.choice([p for p in paths(v) if p])
        node = v
        for k in at[:-1]:
            node = node[k]
        what = rng.random()
        if what < 0.2:
            node.pop(at[-1])
        elif what < 0.35 and isinstance(node, dict):
            node[rng.choice(("typo", "when", "empty", "scale", "width", "words", "format", "range", "color_if", "changed", "for_s", "align", "span_s"))] = copy.deepcopy(rng.choice(ODD))
        elif what < 0.45 and isinstance(node, list):
            node.append(copy.deepcopy(node[at[-1]]))
        elif isinstance(node[at[-1]], (int, float)) and what < 0.8:
            node[at[-1]] += rng.choice((-100, -20, -7, -1, 1, 7, 20, 100, 0.5))
        else:
            node[at[-1]] = copy.deepcopy(rng.choice(ODD))
    return v


def main():
    rng, voc, cases = random.Random(20261223), g.vocabulary(), []
    kit = json.loads(gen_app.OUT.read_text(encoding="utf-8"))
    for folder in s.firmwares():
        doc = g.read_yaml(folder / s.DISPLAY)
        with tempfile.TemporaryDirectory() as d:
            files = s.published(doc["source"], d)
            views = [g.read_yaml(p) for p in sorted(folder.glob("*.yaml")) if p.name != s.DISPLAY]
            fresh = [{"screen": "new-view", "size": [96, 96], "show": [{"priority": 45, "when": {e["name"]: [(e["words"] or ["missing"])[0]]}}],
                      "items": [{"type": "text", "text": "A {%s}" % e["name"], "at": [4, 4]}, {"type": "entity", "entity": e["name"], "at": [96, 20], "align": "right"}]} for e in kit["firmwares"][folder.name]["entities"]]
            candidates = views + fresh + [change(rng.choice(views + fresh[:6]), rng) for _ in range(420)]
            texts = [(v.get("screen"), json.dumps(v, ensure_ascii=False)) for v in candidates if isinstance(v, dict)]
            texts += [("a", t.replace("%E", kit["firmwares"][folder.name]["entities"][0]["name"])) for t in TYPED]
            when = "show: [{ priority: 5, when: { %s: [missing] } }]" % kit["firmwares"][folder.name]["entities"][0]["name"]
            for raw in RAW:   # tapé sans guillemets, sur une ligne puis en bloc
                texts += [("a", "screen: a\nsize: [96, 96]\n%s\nitems:\n  - { type: text, text: %s, at: [0, 0] }\n" % (when, raw)),
                          ("a", "screen: a\nsize: [96, 96]\n%s\nitems:\n  - type: text\n    text: %s\n    at: [0, 0]\n" % (when, raw))]
            level = next(e["name"] for e in kit["firmwares"][folder.name]["entities"] if e["kind"] == "number")
            for high in ("1" + "0" * 39, "-1" + "0" * 39, "1" + "0" * 37):   # au-delà de ce qu'un nombre du boîtier peut porter
                texts.append(("a", "screen: a\nsize: [96, 96]\n%s\nitems: [{ type: bar, entity: %s, at: [0, 0], size: [9, 9], range: [%s] }]\n" % (when, level, "0, " + high if high[0] != "-" else high + ", 0")))
            for size in ("!x [96, 96]", "!!seq [96, 96]", "&a [96, 96]", "[&a 96, &a 96]", "[96, 96] # \x07"):
                texts.append(("a", "screen: a\nsize: %s\n%s\nitems: [{ type: text, text: A, at: [0, 0] }]\n" % (size, when)))
            texts.append(("a", "screen: a\nsize: [96, 96]\n%s\nitems: [{ type # a:b\n : text, text: A, at: [0, 0] }]\n" % when))
            texts += [("a", "screen: a\nsize: [96, 96]\n%s\nitems: [{ type\n : text, text: A, at: [0, 0] }]\n" % when), ("a", "screen: a\nsize: [96, 96]\n%s\nitems: [{ type:\n text, text: A, at: [0, 0] }]\n" % when)]
            for key in ("constructor", "toString", "__proto__", "hasOwnProperty"):
                texts += [("a", "screen: a\nsize: [96, 96]\n%s: 1\n%s\nitems: [{ type: text, text: A, at: [0, 0] }]\n" % (key, when)), ("a", "screen: a\nsize: [96, 96]\n%s\nitems: [{ type: text, text: A, at: [0, 0], %s: 1 }]\n" % (when, key))]
            for name, text in texts:
                good = isinstance(name, str) and name and "/" not in name and name != "display"
                cases.append({"firmware": folder.name, "text": text, "ok": bool(good) and verdict(folder, voc, files, name, text)})
    (Path(__file__).parent / "verdicts.json").write_text(json.dumps(cases, ensure_ascii=False), encoding="utf-8")
    print("%d vues, %d acceptées par le dépôt" % (len(cases), sum(c["ok"] for c in cases)))


main()
