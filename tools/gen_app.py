#!/usr/bin/env python3
"""Ce que l'application sait du dépôt : couleurs, icônes, données et vues de chaque firmware. Rien n'y est recopié à la main.

    python3 tools/gen_app.py [<firmware>=<entities.yaml>,<carte.json> ...]    # écrit app/src/generated/kit.json

Sans argument, les données viennent des firmwares publiés (screens/<firmware>/display.yaml), comme à la construction.
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_click as g  # noqa: E402
import gen_screen as s  # noqa: E402

OUT = g.ROOT / "app" / "src" / "generated" / "kit.json"


def firmware(folder, voc, files):
    doc, screens, entities = s.load_display(folder, voc, files)
    return {
        "sleep": doc["sleep"],
        "entities": [{"name": e["name"], "kind": e["kind"], "class": e.get("class", ""), "precision": e.get("precision", 0), "label": e["label"],
                      "unit": e.get("unit") or voc["classes"].get(e.get("class"), {}).get("unit", ""), "words": s.words_of(e) or []}
                     for e in entities if "instances" not in e],
        "screens": {x["screen"]: (folder / (x["screen"] + ".yaml")).read_text(encoding="utf-8") for x in screens}}


def kit(files):
    voc = g.vocabulary()
    rgb, icons = s.palette()
    names = g.read_yaml(g.SCHEMA / "screen.yaml")
    return {"colors": {k: {"rgb": v, "hex": names["colors"][k]} for k, v in rgb.items()}, "icons": icons, "settings": names["settings"], "classes": voc["classes"],
            "firmwares": {f.name: firmware(f, voc, files.get(f.name)) for f in s.firmwares()}}


def main(argv):
    try:
        files = {name: tuple(paths.split(",")) for name, paths in (a.split("=", 1) for a in argv)}
        OUT.parent.mkdir(parents=True, exist_ok=True)
        g.write(str(OUT), json.dumps(kit(files), ensure_ascii=False, indent=1) + "\n")
    except g.Refused as r:
        for m in r.errors:
            print("REFUSÉ " + m, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
