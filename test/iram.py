"""Ce qui s'exécute cache coupé ne doit rien demander à la flash. Se lit dans le binaire : l'émulateur ne coupe pas
le cache, et l'attribut IRAM_ATTR ne suffit pas (le compilateur peut fondre la fonction dans celle qui l'appelle).
Usage : python3 test/iram.py <firmware.elf>   (ESP32-S3, environnement ESP-IDF chargé)"""
import re
import subprocess
import sys

FUNCTION = "map_page"                     # openisnoclick/src/oic_loader.c
TOOLS = "xtensa-esp32s3-elf-"
IRAM = range(0x40370000, 0x403E0000)      # mémoire vive interne, côté instructions
FLASH_CODE = range(0x42000000, 0x43FC0000)   # le firmware en flash ; au-delà, la page des pilotes, désignée ici exprès


def tool(name, *args):
    return subprocess.run([TOOLS + name, *args], check=True, capture_output=True, text=True).stdout


def faults(elf):
    found = [int(l.split()[0], 16) for l in tool("nm", elf).splitlines() if l.split()[-1] == FUNCTION]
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


if __name__ == "__main__":
    bad = faults(sys.argv[1])
    for b in bad:
        print("REFUS : " + b)
    print("cache coupé : %s" % ("ÉCHEC" if bad else "OK"))
    sys.exit(bool(bad))
