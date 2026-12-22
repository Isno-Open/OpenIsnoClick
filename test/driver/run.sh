#!/bin/bash
# Le pilote du VEML7700 sur le poste, puis ses témoins de mutation (sur une copie).
set -uo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
work="$(mktemp -d)"; trap 'rm -r "$work"' EXIT
python3 "$root/tools/gen_click.py" c "$root/test/fixtures/entities.yaml" "$root/test/fixtures/board.json" "$work/oic.h" || exit 1
run() {  # <dossier des sources>
  cc -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I "$work" -I "$root/openisnoclick/include" -I "$1" \
     "$root/test/driver/test_veml7700.c" "$1/veml7700.c" "$1/drivers.c" -lm -o "$work/t" && timeout 10 "$work/t"   # une recherche sans fin est un échec
}
run "$root/openisnoclick/src" || exit 1
fail=0 count=0
mutate() {  # <description> <texte> <remplacement>
  mkdir -p "$work/m"; cp "$root"/openisnoclick/src/veml7700.[ch] "$root/openisnoclick/src/drivers.c" "$work/m/"
  python3 - "$work/m/veml7700.c" "$2" "$3" <<'P' || { echo "MUTATION NON APPLIQUÉE : $1"; fail=1; return; }
import sys
p, a, b = sys.argv[1:]
s = open(p, encoding="utf-8").read()
if s.count(a) != 1: sys.exit(1)
open(p, "w", encoding="utf-8").write(s.replace(a, b))
P
  if run "$work/m" >/dev/null 2>&1; then echo "SURVIT : $1"; fail=1; else count=$((count + 1)); fi
}
mutate "ancienne résolution" "0.0042f" "0.0036f"
mutate "sans correction" "if (STEPS[step].corrected) x" "if (0) x"
mutate "sans borne haute" "x > VEML7700_LUX_MAX ?" "0 ?"
mutate "jamais plus sensible" "counts <= COUNTS_LOW &&" "0 &&"
mutate "jamais moins sensible" "counts > COUNTS_HIGH &&" "0 &&"
mutate "une autre puce acceptée" "|| id != DEVICE_ID" ""
mutate "lue trop tôt" "WAKE_MS + STEPS[step].integration_ms +" "WAKE_MS +"
mutate "ne dort jamais" "return bus->write16(bus->ctx, REG_CONFIG, STEPS[s_step].config | CONFIG_SHUTDOWN);" "return true;"
mutate "recherche sans fin de garde" "if (tries < STEP_COUNT - 1) s_step = next;" "s_step = next; tries = 0;"
echo "$count mutation(s) attrapée(s)"
exit "$fail"
