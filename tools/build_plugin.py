#!/usr/bin/env python3
"""Construit le pilote d'une Click : sa colle, la passerelle mikroSDK, et le pilote officiel pris à sa source.

    python3 tools/build_plugin.py list                           # les Click qui ont un pilote
    python3 tools/build_plugin.py fetch <click-id> <dossier>     # le pilote officiel, au commit déclaré
    python3 tools/build_plugin.py files <click-id> <dossier>     # trois lignes : pilote officiel, colle, essai
    python3 tools/build_plugin.py build <click-id> <dossier>     # <dossier>/<click-id>.oicp (pas encore signé)

`build` veut le compilateur de l'ESP32-S3 (xtensa-esp32s3-elf-gcc), celui de l'image ESP-IDF de la CI. Le résultat
est reproductible : mêmes sources et même compilateur, mêmes octets.
"""
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_click as g  # noqa: E402
import gen_screen  # noqa: E402

PLUGIN = g.ROOT / "plugin"
DRAWING = PLUGIN / "display"           # ce qui s'ajoute à la colle d'un écran
ESSAYS = g.ROOT / "test" / "plugin"
TOOL = "xtensa-esp32s3-elf-"
IMAGE_FIELDS = ("magic", "abi", "chip", "size", "entry", "ram_src", "ram_addr", "ram_init", "ram_total", "click")
IMAGE_HEAD = "<%dI32s16s" % len(IMAGE_FIELDS)
CFLAGS = ["-std=gnu17", "-Os", "-mlongcalls", "-ffunction-sections", "-fdata-sections", "-Wall", "-Wextra", "-Werror"]
# Le code officiel n'est pas à nous : ses avertissements ne nous arrêtent pas, ses erreurs oui.
VENDOR_CFLAGS = [f for f in CFLAGS if not f.startswith("-W")] + ["-w"]


def run(*cmd, **kw):
    return subprocess.run([str(c) for c in cmd], check=True, text=True, stdout=subprocess.PIPE, **kw).stdout


def declared(click_id):
    click = next((c for c in g.load_clicks(g.vocabulary()) if c["id"] == click_id), None)
    if click is None:
        raise g.Refused(["%s : pas de Click de ce nom" % click_id])
    return click


def fetch(click, out):
    """Le dossier du pilote officiel, à la version déclarée. Rend son chemin ; déjà là, il est repris tel quel."""
    d = click["driver"]
    repo = Path(out) / "vendor" / click["id"]
    if not (repo / ".git").exists():
        repo.mkdir(parents=True, exist_ok=True)
        run("git", "init", "-q", repo)
        run("git", "-C", repo, "remote", "add", "origin", "https://github.com/%s.git" % d["repo"])
    run("git", "-C", repo, "sparse-checkout", "set", "--no-cone", "/LICENSE*", "/%s/" % d["path"])
    if subprocess.run(["git", "-C", str(repo), "cat-file", "-e", d["commit"]], stderr=subprocess.DEVNULL).returncode:
        run("git", "-C", repo, "fetch", "-q", "--depth", "1", "--filter=blob:none", "origin", d["commit"])
    run("git", "-C", repo, "checkout", "-q", "--force", d["commit"])
    run("git", "-C", repo, "clean", "-qfdx")
    path = repo / d["path"]
    if not list(path.glob("src/*.c")):
        raise g.Refused(["%s : aucun source dans %s au commit %s" % (click["id"], d["path"], d["commit"][:10])])
    return path


RETVAL = "_RETVAL"   # le type rendu par les anciens pilotes : RELAY2_RETVAL, et RELAY2_OK quand tout va bien


def prototypes(vendor):
    """Les fonctions que le pilote officiel déclare : nom -> (type rendu, [types des paramètres])."""
    text = "\n".join(h.read_text(encoding="utf-8", errors="replace") for h in sorted(vendor.glob("include/*.h")))
    fine = set(re.findall(r"^[ \t]*#define[ \t]+(\w+)_OK[ \t]+\(?(?:0x[0-9A-Fa-f]+|\d+)", text, re.M))
    text = re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)
    found = {}
    for kind, name, params in re.findall(r"^[ \t]*(\w+)[ \t]+(\w+)\s*\(([^;{}()]*)\)\s*;", text, re.M):
        if kind.endswith(RETVAL) and kind[:-len(RETVAL)] not in fine:
            kind = "int"   # pas de X_OK : zéro veut dire bien, comme partout ailleurs
        found[name] = (kind, [re.sub(r"\s*\w+$", "", re.sub(r"\s+", " ", p).strip()).replace(" *", "*") for p in params.split(",")])
    return found


def step(kind, call):
    """Un appel dont l'échec se voit. Un code d'erreur est non nul, sauf dans les anciens pilotes : ils nomment ce que vaut
    « bien », et ce n'est pas toujours zéro (RELAY2_OK vaut 0x70)."""
    well = kind[:-len(RETVAL)] + "_OK" if kind.endswith(RETVAL) else "0"
    return "    %s;" % call if kind == "void" else "    if (%s != %s) return false;" % (call, well)


def takes_integer(params, args):
    """Le paramètre qui reçoit VALUE est-il un entier ? Un float, lui, prend le niveau tel quel."""
    return g.VALUE in args and len(params) > 1 + args.index(g.VALUE) and params[1 + args.index(g.VALUE)] != "float"


def order(known, ctx, o, errors, value=None):
    """L'appel d'un ordre : on, off ou level. `value` : l'expression C du niveau."""
    kind, params = known.get(o["call"], (None, []))
    args = [value if a == g.VALUE else a for a in o.get("args", [])]
    if kind is None:
        errors.append("%s : fonction absente du pilote officiel" % o["call"])
    elif params[:1] != [ctx] or len(params) != 1 + len(args) or any("*" in p for p in params[1:]):
        errors.append("%s : « args » ne correspond pas à %s(%s)" % (o["call"], o["call"], ", ".join(params)))
    return step(kind or "void", "%s(%s)" % (o["call"], ", ".join(["&s_click"] + args))).strip()


def generated_glue(click, vendor):
    """La colle, déduite de `driver.read`, de `driver.write` et des en-têtes du pilote officiel."""
    known, errors = prototypes(vendor), []
    prefixes = [n[:-len("_cfg_setup")] for n in known if n.endswith("_cfg_setup")]
    if len(prefixes) != 1:
        raise g.Refused(["%s : pilote officiel d'une forme inattendue, il lui faut sa colle (clicks/%s.c)" % (click["id"], click["id"])])
    p = prefixes[0]
    ctx, names = p + "_t*", [e["name"] for e in click["provides"]]
    start = [step(known.get(p + "_init", ("void",))[0], "%s_init(&s_click, &cfg)" % p)]
    if p + "_default_cfg" in known:
        kind, params = known[p + "_default_cfg"]
        if params != [ctx]:
            errors.append("%s_default_cfg demande des réglages : il lui faut sa colle" % p)
        start.append(step(kind, "%s_default_cfg(&s_click)" % p))
    body = []
    for i, r in enumerate(click["driver"].get("read", [])):
        kind, params = known.get(r["call"], (None, []))
        args, count = r.get("args", []), len(r["gives"])
        head = ", ".join(["&s_click"] + args)
        middle = params[1:1 + len(args)]
        if kind is None:
            errors.append("%s : fonction absente du pilote officiel" % r["call"])
        elif params[:1] != [ctx] or len(middle) != len(args) or any("*" in m for m in middle):
            errors.append("%s : « args » ne correspond pas à %s(%s)" % (r["call"], r["call"], ", ".join(params)))
        elif kind == "float" and count == 1 and len(params) == 1 + len(args):
            body += ["    float v%d[1] = { %s(%s) };" % (i, r["call"], head)]
        elif params[1 + len(args):] == ["float*"] * count:
            outs = "".join(", &v%d[%d]" % (i, k) for k in range(count))
            body += ["    float v%d[%d] = { 0 };" % (i, count), step(kind, "%s(%s%s)" % (r["call"], head, outs))]
        else:
            errors.append("%s : ne rend pas %d mesure(s) en float : %s(%s)" % (r["call"], count, r["call"], ", ".join(params)))
        body += ["    values[%d] = v%d[%d] * %rf;" % (names.index(n), i, k, float(r.get("scale", 1))) for k, n in enumerate(r["gives"])]
    cases, orders = [], click["driver"].get("write", [])
    for o in orders:
        i = names.index(o["sets"])
        if "level" in o:
            whole = takes_integer(known.get(o["level"]["call"], (None, []))[1], o["level"].get("args", []))
            call = order(known, ctx, o["level"], errors, "(%svalue)" % ("uint32_t)(0.5f + " if whole else ""))
            cases.append("    case %d: value = value * %rf; %s break;" % (i, float(o["max"]) / 100, call))
        else:
            cases.append("    case %d: if (value != 0) { %s } else { %s } break;" % (i, order(known, ctx, o["on"], errors), order(known, ctx, o["off"], errors)))
    # Tout éteint avant que le PWM ne sorte, et à l'arrêt.
    # Un réglage raté ne se cache pas derrière l'extinction qui suit : write_value oublie les échecs d'avant.
    settled = ["    if (mikrosdk_failed()) return false;"] if orders else []
    off = ["    if (!write_value(%d, 0)) return false;" % names.index(o["sets"]) for o in orders]
    running = [step(known[p + "_pwm_start"][0], "%s_pwm_start(&s_click)" % p)] if orders and p + "_pwm_start" in known else []
    if errors:
        raise g.Refused(["%s : %s" % (click["id"], e) for e in errors])
    writes = """static bool write_value(uint32_t entity, float value) {
    mikrosdk_failed();
    switch (entity) {
%s
    default: return false;
    }
    return !mikrosdk_failed();
}

""" % "\n".join(cases) if orders else ""
    reads = """static bool read_values(float *values) {
    mikrosdk_failed();   /* une lecture ratée ne condamne pas la suivante */
%s
    return %s!mikrosdk_failed();   /* beaucoup de pilotes officiels ignorent les erreurs du bus */
}

""" % ("\n".join(body), "".join("__builtin_isfinite(values[%d]) && " % names.index(n) for r in click["driver"]["read"] for n in r["gives"])) if body else ""
    headers = "".join('#include "%s"\n' % h.name for h in sorted(vendor.glob("include/*.h")))
    return """/* Engendré depuis clicks/%s.yaml : ne pas modifier. */
%s#include "oic_plugin.h"

static %s_t s_click;

%sstatic bool start(void) {
    %s_cfg_t cfg;
    %s_cfg_setup(&cfg);
    %s_MAP_MIKROBUS(cfg, 1);
    mikrosdk_failed();   /* un échec d'avant ne compte pas */
%s
    return !mikrosdk_failed();
}

static void stop(void) {
%s}

%sstatic const oic_plugin_t PLUGIN = { .kind = OIC_KIND_SENSOR, .start = start, .stop = stop, .read = %s, .write = %s };

const oic_plugin_t *oic_plugin_entry(const oic_host_t *host) {
    mikrosdk_begin(host);
    return &PLUGIN;
}
""" % (click["id"], headers, p, writes, p, p, p.upper(), "\n".join(start + settled + off + running),
       "".join("    write_value(%d, 0);\n" % names.index(o["sets"]) for o in orders), reads,
       "read_values" if reads else "NULL", "write_value" if orders else "NULL")


def written(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")
    return path


def glue_and_essay(click, vendor, out, own=True):
    """La colle et l'essai : engendrés quand la déclaration suffit (`driver.read`), apportés par la Click sinon.
    `own` faux : sans regarder si une colle existe déjà (index_drivers.py essaie le pilote, pas la Click)."""
    handmade = g.CLICKS / (click["id"] + ".c")
    if not {"read", "write"} & set(click["driver"]):
        essay = ESSAYS / handmade.name
        missing = [str(f.name) for f in (handmade, essay, essay.with_suffix(".mutations.sh")) if not f.exists()]
        if missing:
            raise g.Refused(["%s : sans « driver.read » ni « driver.write », il faut aussi %s" % (click["id"], ", ".join(missing))])
        return handmade, essay
    if own and handmade.exists():
        raise g.Refused(["%s : « driver.read » et « driver.write », ou %s, pas les deux" % (click["id"], handmade.name)])
    folder = Path(out).resolve() / "generated"
    glue = generated_glue(click, vendor)
    facts = {"ID": '"%s"' % click["id"], "ADDRESS": click["chips"][0].get("address", -1), "COUNT": len(click["provides"]), "PERIOD_S": click.get("period_s", 60),
             "SPI": int(click["chips"][0].get("bus") == g.BUS_SPI),
             "ORDERS": ", ".join({g.KIND_SWITCH: "1"}.get(e["kind"], "100" if e["kind"] in g.LEVELS else "0") for e in click["provides"])}
    essay = "".join("#define ESSAY_%s %s\n" % f for f in facts.items()) + '#include "%s"\n' % (ESSAYS / "one_file.c")
    return written(folder / (click["id"] + ".c"), glue), written(folder / (click["id"] + ".essay.c"), essay)


def sources(click, vendor, out):
    glue, _ = glue_and_essay(click, vendor, out)
    return [glue, PLUGIN / "mikrosdk" / "mikrosdk.c"], sorted(vendor.glob("src/*.c"))


def includes(vendor):
    return ["-I%s" % p for p in (PLUGIN, PLUGIN / "mikrosdk", DRAWING, vendor / "include", g.CLICKS)]


def read_head(image):
    values = struct.unpack_from(IMAGE_HEAD, image)
    head = dict(zip(IMAGE_FIELDS, values))
    head["id"], head["version"] = (v.rstrip(b"\0").decode() for v in values[-2:])
    return head


def build(click, out):
    out = Path(out)
    vendor = fetch(click, out)
    ours, theirs = sources(click, vendor, out)
    obj = out / click["id"]
    shutil.rmtree(obj, ignore_errors=True)
    obj.mkdir(parents=True)
    names = ['-DOIC_ID="%s"' % click["id"], '-DOIC_VERSION="%s"' % click["driver"]["version"]]
    # Aucun chemin de la machine dans l'image : la même chez tout le monde.
    paths = ["-ffile-prefix-map=%s=." % g.ROOT, "-ffile-prefix-map=%s=." % out.resolve(), "-ffile-prefix-map=%s=." % out]
    voc = g.vocabulary()
    ours += [PLUGIN / "image.c", written(obj / "declaration.c", g.generate_click_c(click, voc))]
    entry = "oic_plugin_entry"
    if "display" in click:
        entry = "oic_display_entry"
        names.append("-DOIC_ENTRY=" + entry)
        size = (click["display"]["width"], click["display"]["height"])
        ours += [*sorted(DRAWING.glob("*.c")), written(obj / "shows.c", gen_screen.shows_c(size, voc))]
    objects = []
    for flags, files in ((CFLAGS, ours), (VENDOR_CFLAGS, theirs)):
        for f in files:
            objects.append(obj / (f.stem + ".o"))
            run(TOOL + "gcc", *flags, *paths, *names, *includes(vendor), "-include", PLUGIN / "mikrosdk" / "preinit.h", "-DPREINIT_SUPPORTED", "-c", f, "-o", objects[-1])
    elf, image = obj / "plugin.elf", out / (click["id"] + ".oicp")
    run(TOOL + "gcc", "-nostdlib", "-mlongcalls", "-Wl,--gc-sections", "-Wl,--strip-debug", "-Wl,--orphan-handling=error", "-Wl,-T,%s" % (PLUGIN / "plugin.ld"),
        "-Wl,-e," + entry, *objects, "-lgcc", "-lc", "-o", elf)
    run(TOOL + "objcopy", "-O", "binary", "-j", ".rodata", "-j", ".data", "-j", ".text", elf, image)
    data = image.read_bytes()
    head = read_head(data)
    if head["size"] != len(data) or head["id"] != click["id"]:
        raise g.Refused(["%s : image incohérente (%d octets, %d annoncés)" % (click["id"], len(data), head["size"])])
    print("%s %s : %d octets, %d octets de variables" % (head["id"], head["version"], head["size"], head["ram_total"]))
    return image


def driven():
    return [c["id"] for c in g.load_clicks(g.vocabulary())]


def main(argv):
    if argv == ["list"]:
        try:
            print("\n".join(driven()))
        except g.Refused as r:
            for m in r.errors:
                print("REFUSÉ " + m, file=sys.stderr)
            return 1
        return 0
    if len(argv) != 3 or argv[0] not in ("fetch", "files", "build"):
        print(__doc__, file=sys.stderr)
        return 2
    try:
        click = declared(argv[1])
        if argv[0] == "build":
            print(build(click, argv[2]))
        else:
            vendor = fetch(click, argv[2])
            print(*([vendor] if argv[0] == "fetch" else [vendor, *glue_and_essay(click, vendor, argv[2])]), sep="\n")
    except g.Refused as r:
        for m in r.errors:
            print("REFUSÉ " + m, file=sys.stderr)
        return 1
    except subprocess.CalledProcessError as e:
        print("ÉCHEC : %s" % " ".join(map(str, e.cmd))[:300], file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
