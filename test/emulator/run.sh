#!/bin/bash
# Construit les deux pilotes, les signe avec une clef d'essai, et les charge dans l'émulateur de l'ESP32-S3.
# À lancer dans l'image espressif/idf (environnement chargé). $1 : dossier de travail, hors du dépôt.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
work="$(mkdir -p "$1" && cd "$1" && pwd)"
export PYTHONDONTWRITEBYTECODE=1
key="$work/test.pem"; other="$work/other.pem"
for k in "$key" "$other"; do openssl ecparam -name prime256v1 -genkey -noout -out "$k"; done
openssl pkey -in "$key" -pubout -out "$work/test.pub.pem"
for c in ambient6-click oled-c-click; do python "$root/tools/build_plugin.py" build "$c" "$work"; done
idf.py -C "$root/test/emulator" -B "$work/build" -D SDKCONFIG="$work/sdkconfig" -D IDF_TARGET=esp32s3 -D OIC_TEST_KEY="$work/test.pub.pem" \
  -D OIC_VENDOR="$(python "$root/tools/build_plugin.py" fetch ambient6-click "$work")" build > "$work/build.log" 2>&1 \
  || { grep -E " error:|undefined|CMake Error" -A3 "$work/build.log" | head -40; exit 1; }
(cd "$work/build" && esptool --chip esp32s3 merge-bin -o "$work/flash.bin" --pad-to-size 8MB @flash_args > /dev/null)
python - "$root" "$work" <<'P'
import struct, sys
from pathlib import Path
root, work = Path(sys.argv[1]), Path(sys.argv[2])
sys.path.insert(0, str(root / "tools"))
import build_plugin as b, sign_plugin as s
amb, oled = ((work / (n + ".oicp")).read_bytes() for n in ("ambient6-click", "oled-c-click"))
key, other = work / "test.pem", work / "other.pem"
def edit(field, value):
    """Une tête fausse mais bien signée : la cohérence se contrôle à part de la signature."""
    d = bytearray(amb); struct.pack_into("<I", d, 4 * b.IMAGE_FIELDS.index(field), value); return bytes(d)
good = s.sign(key, amb)
assert s.verify(work / "test.pub.pem", good)
flipped = bytearray(good); flipped[len(amb) // 2] ^= 1
assert not s.verify(work / "test.pub.pem", bytes(flipped))
slots = [good, s.sign(key, oled), bytes(flipped), s.sign(other, amb), amb,
         s.sign(key, edit("entry", 0x43FC0000 + len(amb))), s.sign(key, edit("ram_addr", 0x50000000)), s.sign(key, edit("chip", 5))]
flash = bytearray((work / "flash.bin").read_bytes())
for i, d in enumerate(slots):
    at = 0x400000 + i * 0x10000
    flash[at:at + 0x10000] = d.ljust(0x10000, b"\xff")
(work / "flash.bin").write_bytes(flash)
P
# Un seul fil : à plusieurs, QEMU 9.2 plante parfois lui-même quand la MMU change pendant l'exécution.
timeout 90 qemu-system-xtensa -nographic -machine esp32s3 -accel tcg,thread=single -drive "file=$work/flash.bin,if=mtd,format=raw" -no-reboot > "$work/qemu.log" 2>&1 &
pid=$!
for _ in $(seq 80); do sleep 1; grep -qaE "EMULATEUR :|Guru|abort\(\)|Rebooting" "$work/qemu.log" && break; kill -0 $pid 2>/dev/null || break; done
sleep 1; kill $pid 2>/dev/null || true
tr -d '\r' < "$work/qemu.log" | grep -aE "OK$|ÉCHEC|refusé|chargé|Guru|abort|EXCVADDR|Backtrace" | sed 's/\x1b\[[0-9;]*m//g' | head -60
grep -qa "EMULATEUR : OK" "$work/qemu.log"
