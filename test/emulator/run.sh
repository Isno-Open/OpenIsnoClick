#!/bin/bash
# Construit tous les pilotes déclarés, les signe avec une clef d'essai, et les charge dans l'émulateur de l'ESP32-S3.
# La liste vient de clicks/ : une Click de plus ne change rien ici.
# À lancer dans l'image espressif/idf (environnement chargé). $1 : dossier de travail, hors du dépôt.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
work="$(mkdir -p "$1" && cd "$1" && pwd)"
export PYTHONDONTWRITEBYTECODE=1
key="$work/test.pem"; other="$work/other.pem"
for k in "$key" "$other"; do openssl ecparam -name prime256v1 -genkey -noout -out "$k"; done
openssl pkey -in "$key" -pubout -out "$work/test.pub.pem"
clicks="$(python "$root/tools/build_plugin.py" list)"
for c in $clicks; do python "$root/tools/build_plugin.py" build "$c" "$work"; done
idf.py -C "$root/test/emulator" -B "$work/build" -D SDKCONFIG="$work/sdkconfig" -D IDF_TARGET=esp32s3 -D OIC_TEST_KEY="$work/test.pub.pem" \
  -D OIC_CLICKS="$(paste -sd, <<< "$clicks")" -D OIC_WORK="$work" build > "$work/build.log" 2>&1 \
  || { grep -E " error:|undefined|CMake Error" -A3 "$work/build.log" | head -40; exit 1; }
(cd "$work/build" && esptool --chip esp32s3 merge-bin -o "$work/flash.bin" --pad-to-size 8MB @flash_args > /dev/null)
python - "$root" "$work" $clicks <<'P'
import struct, sys
from pathlib import Path
root, work = Path(sys.argv[1]), Path(sys.argv[2])
sys.path.insert(0, str(root / "tools"))
import build_plugin as b, gen_click as g, sign_plugin as s
images = [(work / (n + ".oicp")).read_bytes() for n in sys.argv[3:]]
victim = images[0]   # n'importe lequel : ce qu'on refuse est la tête ou la signature, pas la Click
key, other = work / "test.pem", work / "other.pem"
def edit(field, value):
    """Une tête fausse mais bien signée : la cohérence se contrôle à part de la signature."""
    d = bytearray(victim); struct.pack_into("<I", d, 4 * b.IMAGE_FIELDS.index(field), value); return bytes(d)
good = s.sign(key, victim)
assert s.verify(work / "test.pub.pem", good)
flipped = bytearray(good); flipped[len(victim) // 2] ^= 1
assert not s.verify(work / "test.pub.pem", bytes(flipped))
# Même ordre que REFUSED_* dans main.c. Un emplacement reste vide à la fin.
signed = [s.sign(key, i) for i in images]
slots = signed + [bytes(flipped), s.sign(other, victim), victim,
         s.sign(key, edit("entry", 0x43FC0000 + len(victim))), s.sign(key, edit("ram_addr", 0x50000000)), s.sign(key, edit("chip", 5))]
flash = bytearray((work / "flash.bin").read_bytes())
assert 0x400000 + (len(slots) + 2) * 0x10000 <= len(flash), "trop de pilotes pour 8 Mo : %d" % len(images)
for i, d in enumerate(slots):
    at = 0x400000 + i * 0x10000
    flash[at:at + 0x10000] = d.ljust(0x10000, b"\xff")
# L'index publié, dans le dernier emplacement : main.c joue GitHub avec.
index = "\n".join(["OIC-INDEX 1"] + [g.index_line(c, b.read_head(i)["abi"], len(d)) for c, i, d in zip(g.load_clicks(g.vocabulary()), images, signed)]) + "\n"
flash[-0x10000:] = index.encode().ljust(0x10000, b"\0")
(work / "flash.bin").write_bytes(flash)
P
# Un seul fil : à plusieurs, QEMU 9.2 plante parfois lui-même quand la MMU change pendant l'exécution.
limit=$((80 + 20 * $(wc -l <<< "$clicks")))
timeout "$limit" qemu-system-xtensa -nographic -machine esp32s3 -accel tcg,thread=single -drive "file=$work/flash.bin,if=mtd,format=raw" -no-reboot > "$work/qemu.log" 2>&1 &
pid=$!
for _ in $(seq "$limit"); do sleep 1; grep -qaE "EMULATEUR :|Guru|abort\(\)|Rebooting" "$work/qemu.log" && break; kill -0 $pid 2>/dev/null || break; done
sleep 1; kill $pid 2>/dev/null || true
tr -d '\r' < "$work/qemu.log" | grep -aE "OK$|ÉCHEC|refusé|chargé|téléchargement :|Guru|abort|EXCVADDR|Backtrace" | sed 's/\x1b\[[0-9;]*m//g' | head -60
grep -qa "EMULATEUR : OK" "$work/qemu.log"
