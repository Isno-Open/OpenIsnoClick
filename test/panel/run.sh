#!/bin/bash
# Un écran entier sur PC, comme dans son pilote, puis ses témoins : chaque erreur mise exprès doit se voir.
set -uo pipefail
cd "$(dirname "$0")" || exit 1
root=../.. src=../../plugin/display
work="$(mktemp -d)"; trap 'rm -r "$work"' EXIT
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH="$root/tools" python3 - "$root/test/fixtures" "$work/shows.c" <<'P' || exit 1
import sys
from pathlib import Path
import gen_click as g, gen_screen as s
fix, voc = Path(sys.argv[1]), g.vocabulary()
Path(sys.argv[2]).write_text(s.generate_shows([s.load_display(fix / "display" / "demo", voc, (fix / "entities.yaml", fix / "board.json"))], voc), encoding="utf-8")
P
cp "$src"/*.c "$work/"
CC=(cc -std=gnu17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I "$root/plugin" -I "$src")
parts=(oic_view oic_font oic_panel oic_show oic_display)
for p in "${parts[@]}"; do "${CC[@]}" -c "$src/$p.c" -o "$work/$p.o" || exit 1; done
"${CC[@]}" -c main.c -o "$work/main.o" && "${CC[@]}" -c "$work/shows.c" -o "$work/shows.o" || exit 1
run() {  # <source de $part>
  local objects=() p
  for p in "${parts[@]}"; do [ "$p" = "$part" ] || objects+=("$work/$p.o"); done
  "${CC[@]}" "$1" "${objects[@]}" "$work/main.o" "$work/shows.o" -o "$work/t" || return 99
  "$work/t"
}
part=oic_panel source=$src/$part.c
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
mutate "éteinte, copiée allumée" 'p->shown && p->brightness > 0' 'p->shown'
mutate "mémoire perdue" '    oic_release(p->sums);' ''
part=oic_show source=$src/$part.c
mutate "changement jamais vu" 'any |= now != seen[i];' ''
mutate "changement vu sans fin" 'seen[i] = now;' ''
mutate "date redite prise pour un changement" 'v->number != 0 ? "" : v->text' 'v->text'
mutate "tour rendu trop tôt" 'now - m->since_ms >= ms) m->on' 'now - m->since_ms >= ms / 2) m->on'
mutate "tour jamais rendu" 'm->on = false;' '(void)m;'
mutate "dernier tour devant le premier" 'if (due && !screen)' 'if (due)'
mutate "condition ignorée" 'always || moved || (t->when_count && oic_rules_hold(t->when, t->when_count, source))' 'always || moved'
mutate "endormie au démarrage" 'if (woken || started)' 'if (woken && !started)'
mutate "jamais éteinte" 'if (still >= s->off_ms) c->awake.on = false;' ''
mutate "rallumée par le tour de l'horloge" 'else if (c->awake.on) *brightness' 'else if (still < s->off_ms) *brightness'
mutate "alarme qui s'éteint" 'if (s->bright_count && ' 'if (!s->bright_count && '
mutate "éteinte en marche" 's->lit_count && oic' '!s->lit_count && oic'
mutate "jamais atténuée" 'still < s->bright_ms ? FULL : s->dim' 'FULL'
part=oic_display source=$src/$part.c
mutate "vues d'un autre firmware" 'if (strcmp(show->firmware, s_host->firmware) != 0) continue;' ''
mutate "colle jamais arrêtée" '    s_glue->stop();' ''
mutate "mémoire gardée à l'arrêt" '    s_glue->stop();
    forget();' '    s_glue->stop();'
mutate "mémoire gardée après un refus" 'if (!s_panel) forget();' ''
echo "$count témoin(s)"
exit "$fail"
