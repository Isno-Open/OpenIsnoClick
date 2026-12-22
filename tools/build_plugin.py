#!/usr/bin/env python3
"""Construit le pilote d'une Click : sa colle, la passerelle mikroSDK, et le pilote officiel pris à sa source.

    python3 tools/build_plugin.py list                           # les Click qui ont un pilote
    python3 tools/build_plugin.py fetch <click-id> <dossier>     # le pilote officiel, au commit déclaré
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

PLUGIN = g.ROOT / "plugin"
TOOL = "xtensa-esp32s3-elf-"
IMAGE_FIELDS = ("magic", "abi", "chip", "size", "entry", "ram_src", "ram_addr", "ram_init", "ram_total")
IMAGE_HEAD = "<%dI32s16s" % len(IMAGE_FIELDS)
CFLAGS = ["-std=gnu17", "-Os", "-mlongcalls", "-ffunction-sections", "-fdata-sections", "-Wall", "-Wextra", "-Werror"]
# Le code officiel n'est pas à nous : ses avertissements ne nous arrêtent pas, ses erreurs oui.
VENDOR_CFLAGS = [f for f in CFLAGS if not f.startswith("-W")] + ["-w"]


def run(*cmd, **kw):
    return subprocess.run([str(c) for c in cmd], check=True, text=True, stdout=subprocess.PIPE, **kw).stdout


def declared(click_id):
    click = next((c for c in g.load_clicks(g.vocabulary()) if c["id"] == click_id), None)
    if click is None or "driver" not in click:
        raise g.Refused(["%s : pas de pilote déclaré" % click_id])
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


def sources(click, vendor):
    glue = g.CLICKS / (click["id"] + ".c")
    if not glue.exists():
        raise g.Refused(["%s : %s manque" % (click["id"], glue.name)])
    return [glue, PLUGIN / "mikrosdk" / "mikrosdk.c"], sorted(vendor.glob("src/*.c"))


def includes(vendor):
    return ["-I%s" % p for p in (PLUGIN, PLUGIN / "mikrosdk", vendor / "include", g.CLICKS)]


def read_head(image):
    values = struct.unpack_from(IMAGE_HEAD, image)
    head = dict(zip(IMAGE_FIELDS, values))
    head["id"], head["version"] = (v.rstrip(b"\0").decode() for v in values[-2:])
    return head


def build(click, out):
    out = Path(out)
    vendor = fetch(click, out)
    ours, theirs = sources(click, vendor)
    obj = out / click["id"]
    shutil.rmtree(obj, ignore_errors=True)
    obj.mkdir(parents=True)
    names = ['-DOIC_ID="%s"' % click["id"], '-DOIC_VERSION="%s"' % click["driver"]["version"]]
    # Aucun chemin de la machine dans l'image : la même chez tout le monde.
    paths = ["-ffile-prefix-map=%s=." % g.ROOT, "-ffile-prefix-map=%s=." % out.resolve(), "-ffile-prefix-map=%s=." % out]
    objects = []
    for flags, files in ((CFLAGS, ours + [PLUGIN / "image.c"]), (VENDOR_CFLAGS, theirs)):
        for f in files:
            objects.append(obj / (f.stem + ".o"))
            run(TOOL + "gcc", *flags, *paths, *names, *includes(vendor), "-include", PLUGIN / "mikrosdk" / "preinit.h", "-DPREINIT_SUPPORTED", "-c", f, "-o", objects[-1])
    elf, image = obj / "plugin.elf", out / (click["id"] + ".oicp")
    run(TOOL + "gcc", "-nostdlib", "-mlongcalls", "-Wl,--gc-sections", "-Wl,--strip-debug", "-Wl,--orphan-handling=error", "-Wl,-T,%s" % (PLUGIN / "plugin.ld"),
        "-Wl,-e,oic_plugin_entry", *objects, "-lgcc", "-lc", "-o", elf)
    run(TOOL + "objcopy", "-O", "binary", "-j", ".rodata", "-j", ".data", "-j", ".text", elf, image)
    data = image.read_bytes()
    head = read_head(data)
    if head["size"] != len(data) or head["id"] != click["id"]:
        raise g.Refused(["%s : image incohérente (%d octets, %d annoncés)" % (click["id"], len(data), head["size"])])
    print("%s %s : %d octets, %d octets de variables" % (head["id"], head["version"], head["size"], head["ram_total"]))
    return image


def driven():
    return [c["id"] for c in g.load_clicks(g.vocabulary()) if "driver" in c]


def main(argv):
    if argv == ["list"]:
        try:
            print("\n".join(driven()))
        except g.Refused as r:
            for m in r.errors:
                print("REFUSÉ " + m, file=sys.stderr)
            return 1
        return 0
    if len(argv) != 3 or argv[0] not in ("fetch", "build"):
        print(__doc__, file=sys.stderr)
        return 2
    try:
        click = declared(argv[1])
        print(fetch(click, argv[2]) if argv[0] == "fetch" else build(click, argv[2]))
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
