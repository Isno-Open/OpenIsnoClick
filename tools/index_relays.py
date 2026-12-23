#!/usr/bin/env python3
"""Les relais que l'application sait déclarer : les cartes de MikroE qui ouvrent et ferment, et leurs commandes.

    python3 tools/index_relays.py <copie de mikrosdk_click_v2> [<sortie.json>]

Les pilotes officiels suivent quelques formes (FORMS) : une paire fermer/ouvrir, un état en argument, un numéro de voie.
On cherche la forme de chacun dans ses en-têtes, puis on l'essaie comme le ferait la CI (test/plugin/one_file.c) : éteint
au démarrage et à l'arrêt, chaque ordre différent. N'entre dans la liste que ce qui passe. L'essai voit que « marche » et
« arrêt » diffèrent, pas lequel ferme le contact : seule une vraie carte le dit, et la page le demande.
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
from index_cards import Sort  # noqa: E402
from index_drivers import REPO, STRAY, WRONG_BUS  # noqa: E402

CARDS, OUT = g.ROOT / "app" / "cards.json", g.ROOT / "app" / "relays.json"
CHANNELS_MAX = 8
# Une paire de fonctions sans argument : (marche, arrêt). {n} : le numéro de la voie, absent s'il n'y en a qu'une.
PAIRS = [("set_relay{n}_close", "set_relay{n}_open"), ("enable_out{n}", "disable_out{n}"), ("enable_output", "disable_output")]
# Une paire de fonctions qui prend la voie.
CHANNEL_PAIRS = [("relay_on", "relay_off"), ("enable_output", "disable_output")]
# Une fonction qui prend l'état : 1 ferme, 0 ouvre.
STATES = ["relay{n}_control", "set_relay{n}", "set_out{n}", "set_in{n}_pin", "set_in_pin", "output_enable"]
# Une fonction qui prend la voie puis l'état.
CHANNEL_STATES = ["set_state", "set_relay", "set_relay_state", "set_out_level"]
# Une fonction qui prend la voie à fermer, puis la voie à ouvrir ; « aucune » se nomme.
CLOSE_OPEN = "set_relay"
NOTHING = r"\b(%s_NONE_PIN)\b"
# Ce que l'en-tête nomme : une voie (RELAY_NUM_1, IPD2015_OUT_SEL_1), un état.
CHANNEL_NAME = r"#define\s+(%s_(?:\w*_)?(?:RELAY|REL|NUM|OUT|OUT_SEL|CH|CHANNEL|RELAY_SEL)_?([1-8])(?:_PIN)?(?:_MASK)?)\b"
STATE_NAME = r"\b(%s_(?:\w*_)?(?:STATE_)?(?:%s))\b"
PIN_MAP = r"cfg\.(\w+)\s*=\s*MIKROBUS\s*\(\s*\w+\s*,\s*MIKROBUS_(\w+)\s*\)"
# Un relais derrière un circuit I2C qui garde son état (PCA9538) : ce circuit part avec ses sorties à 1, et le pilote de
# MikroE les active avant d'écrire « ouvert ». Les relais se ferment donc un instant à chaque démarrage, et y restent si
# un échange rate à ce moment-là. Pas proposé.
HOLDS_ITS_STATE = re.compile(r"_REG_OUTPUT|port_expander", re.I)
MAPPED = {"AN": "an", "RST": "rst", "CS": "cs", "PWM": "pwm", "INT": "int"}


def call(name, *args):
    return {"call": name, **({"args": [str(a) for a in args]} if args else {})}


def channels(header, prefix):
    """Les voies que l'en-tête nomme, dans l'ordre de leur numéro."""
    named = {}
    for name, n in re.findall(CHANNEL_NAME % prefix.upper(), header):
        named.setdefault(int(n), name)
    return [named[n] for n in sorted(named)] if sorted(named) == list(range(1, len(named) + 1)) else []


def state(header, prefix, words, value):
    found = re.search(STATE_NAME % (prefix.upper(), words), header)
    return found.group(1) if found else value


def orders(known, header, prefix):
    """Les ordres de la carte, une liste par forme reconnue : [(marche, arrêt), ...]."""
    def has(name, count):
        full = "%s_%s" % (prefix, name)
        return full if full in known and len(known[full][1]) == 1 + count and not any("*" in p for p in known[full][1][1:]) else None

    numbers, ways = [""] + list(range(1, CHANNELS_MAX + 1)), channels(header, prefix)
    none = re.search(NOTHING % prefix.upper(), header)
    on, off = state(header, prefix, "ON|CLOSE|HIGH", "1"), state(header, prefix, "OFF|OPEN|LOW", "0")
    for up, down in PAIRS:
        found = [(has(up.format(n=n), 0), has(down.format(n=n), 0)) for n in (numbers if "{n}" in up else [""])]
        yield [(call(u), call(d)) for u, d in found if u and d]
    for name in STATES:
        found = [has(name.format(n=n), 1) for n in (numbers + [0] if "{n}" in name else [""])]
        yield [(call(f, 1), call(f, 0)) for f in found if f]
    for up, down in CHANNEL_PAIRS:
        u, d = has(up, 1), has(down, 1)
        yield [(call(u, w), call(d, w)) for w in ways] if u and d else []
    for name in CHANNEL_STATES:
        f = has(name, 2)
        yield [(call(f, w, on), call(f, w, off)) for w in ways] if f and not none else []
    f = has(CLOSE_OPEN, 2)
    yield [(call(f, w, none.group(1)), call(f, none.group(1), w)) for w in ways] if f and none else []


def pins(header):
    """Les broches que le pilote emploie, hors bus : une sortie part éteinte."""
    inputs = set(re.findall(r"digital_in_t\s+(\w+)\s*;", header))
    return {MAPPED[m]: {"role": role, "initial": "input" if role in inputs else "low"} for role, m in re.findall(PIN_MAP, header) if m in MAPPED}


def attempt(folder, work, bus):
    """`bus` : celui que MikroE annonce. Un pilote qui n'y dit rien quand on commande n'est pas compris."""
    libs = [p for p in folder.glob("lib_*") if (p / "include").is_dir()]
    if len(libs) != 1:
        return None
    vendor, known = libs[0], b.prototypes(libs[0])
    prefix = [n[:-len("_cfg_setup")] for n in known if n.endswith("_cfg_setup")]
    if len(prefix) != 1:
        return None
    header = "\n".join(h.read_text(encoding="utf-8", errors="replace") for h in vendor.glob("include/*.h"))
    if HOLDS_ITS_STATE.search(header):
        return None
    used = pins(header)
    for rank, found in enumerate(orders(known, header, prefix[0])):
        if not found:
            continue
        names = ["relay_%d" % (i + 1) for i in range(len(found))]
        click = {"id": folder.name + "-click", "driver": {"write": [{"sets": n, "on": u, "off": d} for n, (u, d) in zip(names, found)]},
                 "provides": [{"name": n, "kind": g.KIND_SWITCH} for n in names], "pins": used}
        here = work / ("%s-%d" % (folder.name, rank))
        here.mkdir()
        address = g.BUS_PINS_ONLY
        for _ in range(4):   # l'essai nomme l'adresse ou le bus qu'il voit : on le prend, et on recommence
            chip = {"bus": address} if isinstance(address, str) else {"bus": g.BUS_I2C, "address": address}
            click["chips"] = [chip]
            try:
                glue, essay = b.glue_and_essay(click, vendor, here, own=False)
            except g.Refused:
                break
            r = subprocess.run([str(b.ESSAYS / "try.sh"), str(vendor), str(glue), str(essay), str(g.ROOT), str(here / "t")], capture_output=True, text=True, errors="replace")
            text = r.stdout + r.stderr
            if r.returncode == 0:
                if (chip["bus"] == g.BUS_PINS_ONLY) == (bus in (g.BUS_I2C, g.BUS_SPI)):
                    break
                own = {k: v for k, v in used.items() if k not in g.BUS_PINS[chip["bus"]]}
                return {"path": "clicks/%s/%s" % (folder.name, vendor.name), **chip, "pins": own, "write": [{"on": u, "off": d} for u, d in found]}
            if STRAY.search(text):
                address = int(STRAY.search(text).group(1), 16)
            elif WRONG_BUS in text:
                address = g.BUS_SPI
            else:
                if "-v" in sys.argv:
                    print(folder.name, rank, text[-300:].replace("\n", " | "), file=sys.stderr)
                break
    return None


def main(argv):
    argv = [a for a in argv if a != "-v"]
    if len(argv) not in (1, 2):
        print(__doc__, file=sys.stderr)
        return 2
    source, catalog = Path(argv[0]).resolve(), json.loads(CARDS.read_text(encoding="utf-8"))
    commit = subprocess.run(["git", "-C", str(source), "rev-parse", "HEAD"], check=True, capture_output=True, text=True).stdout.strip()
    if commit != catalog["commit"]:
        print("cards.json vient d'une autre version de MikroE : la refaire d'abord", file=sys.stderr)
        return 1
    cards = [c for c in catalog["cards"] if c[4] == Sort.RELAY]
    with tempfile.TemporaryDirectory() as work, concurrent.futures.ThreadPoolExecutor() as pool:
        tried = list(pool.map(lambda c: attempt(source / "clicks" / c[0], Path(work), c[3]), cards))
    found = {c[2]: t for c, t in zip(cards, tried) if t}
    rows = ",\n".join("  %s: %s" % (json.dumps(mpn), json.dumps(t, ensure_ascii=False)) for mpn, t in found.items())
    (Path(argv[1]) if len(argv) == 2 else OUT).write_text('{\n "repo": "%s",\n "commit": "%s",\n "relays": {\n%s\n }\n}\n' % (REPO, commit, rows), encoding="utf-8")
    print("%d cartes sur %d" % (len(found), len(cards)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
