#!/usr/bin/env python3
"""La liste des capteurs que l'application propose : les pilotes officiels de MikroE qu'un seul YAML suffit à piloter.

    python3 tools/index_drivers.py <copie de mikrosdk_click_v2> [<sortie.json>]

Chaque pilote est essayé comme le ferait la CI (test/plugin/one_file.c) ; n'entre dans la liste que ce qui passe. Rien
n'est saisi à la main : le nom et la référence viennent du README de MikroE, l'adresse de ce que le pilote envoie.
"""
import concurrent.futures
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_plugin as b  # noqa: E402
import gen_click as g  # noqa: E402
from index_cards import Sort, sort_of  # noqa: E402

REPO = "MikroElektronika/mikrosdk_click_v2"
OUT = g.ROOT / "app" / "drivers.json"
STRAY = re.compile(r"parle à l'adresse 0x(\w+)")
WRONG_BUS = "parle en SPI"
# Rendre un nombre ne suffit pas : ces fonctions règlent ou calculent, elles ne mesurent pas.
# Un moteur ou une radio qui ne sait que se lire décevrait : il lui faut ses commandes.
NOT_A_SENSOR = (Sort.MOTOR, Sort.RADIO)
NOT_A_READING = re.compile(r"_(set|calc|calculate)_(?!angle)")


def outputs(vendor, call, count):
    """Le nom que MikroE donne à chaque mesure : celui du paramètre, ou de la fonction si elle rend la valeur."""
    text = "\n".join(h.read_text(encoding="utf-8", errors="replace") for h in vendor.glob("include/*.h"))
    params = re.search(r"\b%s\s*\(([^)]*)\)\s*;" % call, text).group(1)
    names = re.findall(r"float\s*\*\s*(\w+)", params)
    return names if len(names) == count else [call.split("_", 1)[1]]


def reads(vendor, example):
    """Les fonctions de lecture sans réglage que l'exemple de MikroE appelle."""
    known = b.prototypes(vendor)
    prefix = [n[:-len("_cfg_setup")] for n in known if n.endswith("_cfg_setup")]
    if len(prefix) != 1:
        return []
    found = []
    for name, (kind, params) in known.items():
        if NOT_A_READING.search(name) or params[:1] != [prefix[0] + "_t*"] or not re.search(r"\b%s\b" % name, example):
            continue
        count = 1 if kind == "float" and len(params) == 1 else len(params) - 1 if set(params[1:]) == {"float*"} else 0
        if count:
            found.append({"call": name, "outputs": outputs(vendor, name, count)})
    return found


def attempt(folder, work):
    libs = [p for p in folder.glob("lib_*") if (p / "include").is_dir()]
    example, readme = folder / "example" / "main.c", folder / "README.md"
    if len(libs) != 1 or not example.exists() or not readme.exists():
        return None
    vendor, about = libs[0], readme.read_text(encoding="utf-8", errors="replace")
    title, mpn = re.search(r"^# (.+)$", about, re.M), re.search(r"MIKROE-\d+", about)
    calls = reads(vendor, example.read_text(encoding="utf-8", errors="replace"))
    if not (title and mpn and calls) or sort_of(title.group(1), []) in NOT_A_SENSOR:
        return None
    names = ["m%d" % i for i in range(sum(len(c["outputs"]) for c in calls))]
    todo = iter(names)
    click = {"id": folder.name + "-click", "driver": {"read": [{"call": c["call"], "gives": [next(todo) for _ in c["outputs"]]} for c in calls]},
             "period_s": 60, "provides": [{"name": n, "kind": g.KIND_NUMBER} for n in names]}
    here = work / folder.name
    here.mkdir()
    address = 0
    for _ in range(3):   # une adresse fausse est nommée par l'essai : on la prend, et on recommence
        click["chips"] = [{} if address is None else {"address": address}]
        try:
            glue, essay = b.glue_and_essay(click, vendor, here, own=False)
        except g.Refused:
            return None
        r = subprocess.run([str(b.ESSAYS / "try.sh"), str(vendor), str(glue), str(essay), str(g.ROOT), str(here / "t")],
                           capture_output=True, text=True, errors="replace")
        text = r.stdout + r.stderr
        if r.returncode == 0:
            break
        if STRAY.search(text):
            address = int(STRAY.search(text).group(1), 16)
        elif WRONG_BUS in text:
            address = None
        else:
            return None
    else:
        return None
    low, high = (json.loads((g.SCHEMA / "click.schema.json").read_text(encoding="utf-8"))["properties"]["chips"]["items"]["properties"]["address"][k] for k in ("minimum", "maximum"))
    if address is not None and not low <= address <= high:
        return None   # une adresse que l'I2C réserve
    return {"slug": folder.name, "name": title.group(1).strip(), "mpn": mpn.group(0), "path": "clicks/%s/%s" % (folder.name, vendor.name),
            "bus": g.BUS_SPI if address is None else g.BUS_I2C, **({} if address is None else {"address": address}), "read": calls}


def main(argv):
    if len(argv) not in (1, 2):
        print(__doc__, file=sys.stderr)
        return 2
    source = Path(argv[0]).resolve()
    commit = subprocess.run(["git", "-C", str(source), "rev-parse", "HEAD"], check=True, capture_output=True, text=True).stdout.strip()
    with tempfile.TemporaryDirectory() as work, concurrent.futures.ThreadPoolExecutor() as pool:
        found = [d for d in pool.map(lambda f: attempt(f, Path(work)), sorted((source / "clicks").iterdir())) if d]
    out = Path(argv[1]) if len(argv) == 2 else OUT
    out.write_text(json.dumps({"repo": REPO, "commit": commit, "drivers": found}, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print("%d capteurs sur %d pilotes" % (len(found), len(list((source / "clicks").iterdir()))))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
