"""Ce qui s'exécute cache coupé ne doit rien demander à la flash. Se lit dans le binaire : l'émulateur ne coupe pas
le cache, et l'attribut IRAM_ATTR ne suffit pas (le compilateur peut fondre la fonction dans celle qui l'appelle).
Usage : python3 test/iram.py <dossier de construction>   (toute carte, environnement ESP-IDF chargé)"""
import json
import re
import subprocess
import sys
from pathlib import Path

TARGET = "esp32s3"                        # la seule puce dont le chargeur projette un pilote (oic_loader.c)
LOADER = "oic_loader_open"                # absente d'une carte sans mikroBUS : l'édition de liens l'a retirée
FUNCTION = "map_page"                     # appelée par LOADER, cache coupé
TOOLS = "xtensa-esp32s3-elf-"
IRAM = range(0x40370000, 0x403E0000)      # mémoire vive interne, côté instructions
FLASH_CODE = range(0x42000000, 0x43FC0000)   # le firmware en flash ; au-delà, la page des pilotes, désignée ici exprès


def tool(name, *args):
    return subprocess.run([TOOLS + name, *args], check=True, capture_output=True, text=True).stdout


def faults(elf):
    symbols = [l.split() for l in tool("nm", elf).splitlines()]
    if not any(s[-1] == LOADER for s in symbols):
        return None
    found = [int(s[0], 16) for s in symbols if s[-1] == FUNCTION]
    if not found:
        return ["%s absente du binaire : fondue dans son appelant, donc en flash" % FUNCTION]
    out = ["%s en 0x%08x, hors de la mémoire vive" % (FUNCTION, a) for a in found if a not in IRAM]
    code = tool("objdump", "-d", "--disassemble=" + FUNCTION, elf)
    calls = re.findall(r"\bcall\w*\s", code)
    if not calls:
        out.append("aucun appel lu dans %s : ce contrôle ne regarde plus rien" % FUNCTION)
    # Les appels directs montrent leur cible ; les autres la chargent d'abord par l32r, montrée entre parenthèses.
    targets = re.findall(r"\bcall\d+\s+([0-9a-f]{8})\b", code) + re.findall(r"\bl32r\s.*\(([0-9a-f]{8})\b", code)
    if not targets:
        out.append("aucune cible lue dans %s : ce contrôle ne regarde plus rien" % FUNCTION)
    return out + ["%s appelle 0x%s, en flash" % (FUNCTION, t) for t in targets if int(t, 16) in FLASH_CODE]


def main(build):
    project = json.loads((build / "project_description.json").read_text())
    bad = faults(str(build / project["app_elf"])) if project["target"] == TARGET else None
    if bad is None:
        print("cache coupé : sans objet, cette image ne charge aucun pilote")
        return False
    for b in bad:
        print("REFUS : " + b)
    print("cache coupé : %s" % ("ÉCHEC" if bad else "OK"))
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main(Path(sys.argv[1])))
