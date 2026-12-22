#!/bin/bash
# Les écrans sur PC, avec les contrôles de mémoire, puis leurs témoins : chaque erreur mise exprès doit se voir.
set -uo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
export PYTHONDONTWRITEBYTECODE=1
work="$(mktemp -d)"; trap 'rm -r "$work"' EXIT
LD_PRELOAD="$(cc -print-file-name=libasan.so)" ASAN_OPTIONS=detect_leaks=0 SANITIZE="-g -fsanitize=address,undefined -fno-sanitize-recover=all" \
  python3 "$root/test/test_screen.py" Drawing || exit 1
python3 "$root/test/test_screen.py" || exit 1
fail=0 count=0
mutate() {  # <engine|generator> <description> <texte> <remplacement>
  local source="$root/openisnoclick/src/oic_view.c" out="$work/oic_view.c" log="$work/log"
  [ "$1" = generator ] && source="$root/tools/gen_screen.py" out="$work/gen_screen.py"
  python3 - "$source" "$out" "$3" "$4" <<'P' || { echo "TÉMOIN NON APPLIQUÉ : $2"; fail=1; return; }
import sys
src, dst, a, b = sys.argv[1:]
s = open(src, encoding="utf-8").read()
if s.count(a) != 1: sys.exit(1)
open(dst, "w", encoding="utf-8").write(s.replace(a, b))
P
  if [ "$1" = engine ]; then SOURCE="$work" SANITIZE="-O0" timeout 120 python3 "$root/test/test_screen.py" -f Drawing > "$log" 2>&1
  else PYTHONPATH="$root/tools" GENERATOR="$out" timeout 120 python3 "$root/test/test_screen.py" -f Refusals > "$log" 2>&1; fi
  if [ $? = 0 ]; then echo "SURVIT : $2"; fail=1
  elif grep -qE "CalledProcessError|SyntaxError|NameError" "$log"; then echo "NE COMPILE PAS : $2"; fail=1
  else count=$((count + 1)); fi
}
mutate engine "bande débordée" 'y1 = y + h < b->top + b->rows ? y + h : b->top + b->rows' 'y1 = y + h'
mutate engine "bord droit débordé" 'x1 = x + w < b->width ? x + w : b->width' 'x1 = x + w + 1'
mutate engine "« -0 »" 'fabsf(v.number) < half ? 0 : v.number' 'fabsf(v.number) < 0 * half ? 0 : v.number'
mutate engine "rang inconnu lu" 'v.number >= p->words_count) return false;' 'v.number >= p->words_count) v.number = 0;'
mutate engine "« empty » oublié" 'if (!known && w->empty)' 'if (!known && w->empty && w->empty[0] == 1)'
mutate engine "texte trop long coupé sans le dire" 'mark = most > (int)strlen(ELLIPSIS) ? (int)strlen(ELLIPSIS) : 0' 'mark = 0'
mutate engine "largeur permise oubliée" 'if (w->w && w->w < room) room = w->w;' ''
mutate engine "« when » oublié" '        if (!s->shown) continue;' ''
mutate engine "une seule condition suffit" 's->shown &= number' 's->shown = number'
mutate engine "« color_if » oublié" 'v.number != 0) s->color' 'v.number > 9) s->color'
mutate engine "valeur hors de l'échelle" 'level < 0 ? 0 : level > 1 ? 1 : level' 'level < 0 ? 0 : level'
mutate engine "crête oubliée" 'fmaxf(s->peak, s->level)' 's->level'
mutate engine "absence comblée" 'height(w, s->level) : HOLE' 'height(w, s->level) : height(w, s->level)'
mutate engine "vieille crête prise pour la valeur" 'i + 1 == due ? height(w, s->level)' 'i + 1 == due ? height(w, fmaxf(s->peak, s->level))'
mutate engine "crête d'une autre colonne" 'if (due <= 1 || (due <= LATE_COLUMNS && isnan(s->peak)))' 'if (true)'
mutate engine "retard laissé en trou" '#define LATE_COLUMNS 2u' '#define LATE_COLUMNS 1u'
mutate engine "horloge qui fait le tour" 'wait = (int32_t)(now - s->next_ms) < 0' 'wait = now < s->next_ms'
mutate engine "volet à l'envers" '(1 - s->level) * (float)(w->h - 2)' 's->level * (float)(w->h - 2)'
mutate engine "jauge à l'envers" 'tx * dy - ty * dx >= 0' 'tx * dy - ty * dx <= 0'
mutate engine "barre debout de haut en bas" 'w->y + w->h - full, w->w, full' 'w->y, w->w, full'
mutate engine "accent illisible" 'c >= 0xC0 && c <= 0xFF' 'c >= 0xFF && c <= 0xFF'
mutate generator "règles non appelées" '    errors = screen_errors(screen, entities)' '    errors = []'
mutate generator "schéma non appelé" '    g.against_schema(screen, "screen.schema.json", path)' '    pass'
mutate generator "nom du fichier ignoré" 'if screen["screen"] != Path(path).stem' 'if False'
mutate generator "Click incompatible acceptée" '            if misfit:' '            if False:'
mutate generator "écran en double accepté" '        if twice:' '        if False:'
mutate generator "texte trop large accepté" 'if n > TEXT_MAX or n * CELL_W * scale - scale > room(item, width):' 'if False:'
mutate generator "bornes confondues acceptées" 'as_float(item["range"][0]) >= as_float(item["range"][1])' 'item["range"][0] >= item["range"][1]'
mutate generator "refus sans code de sortie" '        return 1' '        return 0'
echo "$count témoin(s)"
exit "$fail"
