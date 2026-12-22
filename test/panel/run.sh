#!/bin/bash
# La dalle sur PC, puis ses témoins : chaque erreur mise exprès doit se voir.
set -uo pipefail
cd "$(dirname "$0")" || exit 1
src=../../openisnoclick/src source=$src/oic_panel.c
work="$(mktemp -d)"; trap 'rm -r "$work"' EXIT
run() { cc -std=gnu17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I ../../openisnoclick/include -I ../../plugin -I "$src" main.c "$1" "$src/oic_view.c" "$src/oic_font.c" -lm -o "$work/t" || return 99; "$work/t"; }
run "$source" || exit 1
. ../witness.sh
mutate "tout renvoyé à chaque fois" 'if (p->sent[i] && p->sums[i] == sum) continue;' ''
mutate "changement manqué" 'p->sums[i] == sum' 'p->sums[i] | 1'
mutate "allumée avant l'image" 'if (brightness) {
        ok = send' 'if (brightness && p->plugin->brightness(brightness)) {
        ok = send'
mutate "dernière bande trop haute" 'p->height - y < BAND_ROWS ? (uint16_t)(p->height - y) : BAND_ROWS' 'BAND_ROWS'
mutate "panne oubliée" 'if (!ok) memset(p->sent, 0, bands(p) * sizeof *p->sent);' ''
mutate "panne tue" '    return ok;' '    return true;'
mutate "image d'avant la panne" 'p->shown = ok ? view : NULL;' 'p->shown = view;'
mutate "courbe arrêtée hors de l'écran" 'oic_view_update(p->views[i].view, d' 'if (!p->shown || p->shown == p->views[i].view) oic_view_update(p->views[i].view, d'
mutate "écran inconnu laissé allumé" 'if (!view) brightness = 0;' 'if (!view) view = p->views[0].view;'
mutate "écran d'une autre taille pris" 'if (screens[i].width != width || screens[i].height != height) continue;' ''
mutate "éteinte, copiée allumée" 'p->shown && p->brightness > 0' 'p->shown'
echo "$count témoin(s)"
exit "$fail"
