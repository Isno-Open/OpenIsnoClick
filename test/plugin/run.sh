#!/bin/bash
# Chaque pilote sur le poste, avec le vrai code de MikroE et une puce simulée, puis ses témoins de mutation.
set -uo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
work="$(mktemp -d)"; trap 'rm -r "$work"' EXIT
cache="${1:-$work}"   # où garder le code de MikroE d'un lancement à l'autre
fail=0 count=0
run() {  # <click-id> <essai> <dossier des sources>
  cc -std=gnu17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I "$3/plugin" -I "$3/plugin/mikrosdk" -I "$3/clicks" -I "$vendor/include" \
     -include "$3/plugin/mikrosdk/preinit.h" -DPREINIT_SUPPORTED "$root/test/plugin/$2" "$3/clicks/$1.c" "$3/plugin/mikrosdk/mikrosdk.c" \
     -isystem "$vendor/include" "$vendor"/src/*.c -lm -o "$work/t" && timeout 10 "$work/t"
}
mutate() {  # <description> <fichier> <texte> <remplacement>
  rm -rf "$work/m"; mkdir -p "$work/m"; cp -r "$root/plugin" "$root/clicks" "$work/m/"
  python3 - "$work/m/$2" "$3" "$4" <<'P' || { echo "MUTATION NON APPLIQUÉE : $1"; fail=1; return; }
import sys
p, a, b = sys.argv[1:]
s = open(p, encoding="utf-8").read()
if s.count(a) != 1: sys.exit(1)
open(p, "w", encoding="utf-8").write(s.replace(a, b))
P
  if run "$click" "$test" "$work/m" >/dev/null 2>&1; then echo "SURVIT : $1"; fail=1; else count=$((count + 1)); fi
}
begin() { click="$1" test="$2"; vendor="$(python3 "$root/tools/build_plugin.py" fetch "$click" "$cache")" || exit 1; run "$click" "$test" "$root" || exit 1; }

begin ambient6-click test_ambient6.c
f=clicks/ambient6-click.c
mutate "ancienne résolution" $f "0.0042f" "0.0036f"
mutate "sans correction" $f "if (STEPS[step].corrected) x" "if (0) x"
mutate "sans borne haute" $f "x > AMBIENT6_LUX_MAX ?" "0 ?"
mutate "jamais plus sensible" $f "counts <= COUNTS_LOW &&" "0 &&"
mutate "jamais moins sensible" $f "counts > COUNTS_HIGH &&" "0 &&"
mutate "une autre puce acceptée" $f "|| (id[0] | id[1] << 8) != DEVICE_ID" ""
mutate "lue trop tôt" $f "CLOCK_TOLERANCE_PCT 30" "CLOCK_TOLERANCE_PCT 25"
mutate "ne dort jamais" $f "    sleep_chip();   /* entre" "    /* entre"
mutate "panne de mise en veille ignorée" $f "    sleep_chip();   /* entre deux lectures, la puce dort */
    return !mikrosdk_failed();" "    sleep_chip();   /* entre deux lectures, la puce dort */
    return true;"
mutate "passerelle : erreur du bus oubliée" plugin/mikrosdk/mikrosdk.c "if (!ok) s_failed = true;" ""

begin oled-c-click test_oledc.c
f=clicks/oled-c-click.c
mutate "colonne décalée" $f "OLEDC_COL_OFF + x)," "x),"
mutate "zone hors de l'écran" $f "x + w > OLEDC_SCREEN_WIDTH ||" ""
mutate "R/W haut" $f "digital_out_low(&s_click.rw);" "digital_out_high(&s_click.rw);"
mutate "points envoyés en commande" $f "    digital_out_high(&s_click.dc);" "    digital_out_low(&s_click.dc);"
mutate "0 % n'éteint pas" $f "    if (percent) {" "    if (1) {"
mutate "panne ignorée" $f "    spi_master_deselect_device(s_click.chip_select);
    return !mikrosdk_failed();" "    spi_master_deselect_device(s_click.chip_select);
    return true;"
mutate "dalle alimentée à l'arrêt" $f "    oledc_enable(&s_click, 0);" ""
mutate "passerelle : sélection à l'envers" plugin/mikrosdk/mikrosdk.c "drive(cs, s_cs_polarity == SPI_MASTER_CHIP_SELECT_POLARITY_ACTIVE_HIGH);" "drive(cs, s_cs_polarity == SPI_MASTER_CHIP_SELECT_POLARITY_ACTIVE_LOW);"
echo "$count mutation(s) attrapée(s)"
exit "$fail"
