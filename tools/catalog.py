#!/usr/bin/env python3
"""Le catalogue des pilotes publiés : ce que le firmware lit pour savoir quoi télécharger.

    python3 tools/catalog.py check <dossier> [<catalogue-publie.json>]           # PR : une version à monter ?
    python3 tools/catalog.py make <clef.pem> <dossier> <sortie> [<publie.json>]  # main : signe et écrit le catalogue

<dossier> contient <click-id>.oicp, sortis de build_plugin.py. Un pilote dont l'image change change de version : un
numéro publié désigne toujours les mêmes octets. `make` sort 3 quand rien n'a changé depuis le catalogue publié.
"""
import hashlib
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_plugin  # noqa: E402
import gen_click as g  # noqa: E402
import sign_plugin  # noqa: E402

FORMAT = 1
NOTHING_NEW = 3
SIGNED_FIELDS = ("file", "size", "sha256")   # ajoutés à la signature, qui change à chaque fois
INDEX_HEAD = "OIC-INDEX 2"   # oic_index.c
PUBLIC_KEY = g.ROOT / "plugin" / "signing_key.pub.pem"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def numbers(version):
    return tuple(int(n) for n in version.split("."))


def collect(folder):
    """Une entrée par Click pilotée, relue dans l'image et recoupée avec la déclaration."""
    entries = []
    for click in g.load_clicks(g.vocabulary()):
        image = (Path(folder) / (click["id"] + ".oicp")).read_bytes()
        head, driver = build_plugin.read_head(image), click["driver"]
        if (head["id"], head["version"], head["size"]) != (click["id"], driver["version"], len(image)):
            raise g.Refused(["%s : l'image ne correspond pas à la déclaration" % click["id"]])
        entries.append({"id": click["id"], "name": click["name"], "mpn": click["mpn"], "version": driver["version"],
                        "abi": head["abi"], "chip": head["chip"], "image_sha256": digest(image),
                        "source": {k: driver[k] for k in ("repo", "path", "commit")},
                        "provides": click.get("provides", []),
                        **({"tested_on": click["tested_on"]} if "tested_on" in click else {})})
    return entries


def against_published(entries, published):
    old = {d["id"]: d for d in published.get("drivers", [])}
    errors = []
    for e in entries:
        o = old.get(e["id"])
        if o is None:
            continue
        if e["version"] == o["version"] and e["image_sha256"] != o["image_sha256"]:
            errors.append("%s : l'image a changé, monter `driver.version` (publiée : %s)" % (e["id"], o["version"]))
        elif numbers(e["version"]) < numbers(o["version"]):
            errors.append("%s : version %s, plus ancienne que la publiée (%s)" % (e["id"], e["version"], o["version"]))
    if errors:
        raise g.Refused(errors)


def load(path):
    return json.loads(Path(path).read_text(encoding="utf-8")) if path and Path(path).exists() else {}


def make(key, folder, out, published):
    entries = collect(folder)
    against_published(entries, published)
    # Tout ce que dit la déclaration compte : un essai réel noté plus tard se publie sans monter la version.
    if entries == [{k: v for k, v in d.items() if k not in SIGNED_FIELDS} for d in published.get("drivers", [])]:
        return NOTHING_NEW
    Path(out).mkdir(parents=True, exist_ok=True)
    for e in entries:
        name = e["id"] + ".oicp"
        signed = sign_plugin.sign(key, (Path(folder) / name).read_bytes())
        if not sign_plugin.verify(PUBLIC_KEY, signed):
            raise g.Refused(["la clef de la CI n'est pas celle de plugin/signing_key.pub.pem"])
        (Path(out) / name).write_bytes(signed)
        e.update(file=name, size=len(signed), sha256=digest(signed))
    text = json.dumps({"format": FORMAT, "drivers": entries}, ensure_ascii=False, indent=2) + "\n"
    (Path(out) / "catalog.json").write_text(text, encoding="utf-8")
    declared = {c["id"]: c for c in g.load_clicks(g.vocabulary())}
    lines = [INDEX_HEAD] + [g.index_line(declared[e["id"]], e["abi"], e["size"]) for e in entries]
    (Path(out) / ("index-%d.txt" % entries[0]["abi"])).write_text("\n".join(lines) + "\n", encoding="utf-8")
    return 0


def main(argv):
    try:
        if len(argv) in (2, 3) and argv[0] == "check":
            against_published(collect(argv[1]), load(argv[2] if len(argv) == 3 else None))
            print("versions cohérentes")
            return 0
        if len(argv) in (4, 5) and argv[0] == "make":
            return make(argv[1], argv[2], argv[3], load(argv[4] if len(argv) == 5 else None))
    except g.Refused as r:
        for m in r.errors:
            print("REFUSÉ " + m, file=sys.stderr)
        return 1
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
