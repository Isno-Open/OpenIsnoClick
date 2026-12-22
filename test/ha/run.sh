#!/bin/bash
# Les annonces Home Assistant, sur PC, puis leurs témoins : chaque erreur mise exprès doit se voir.
set -uo pipefail
cd "$(dirname "$0")" || exit 1
source=../../openisnoclick/src/oic_ha.c
work="$(mktemp -d)"; trap 'rm -r "$work"' EXIT
fail=0 count=0
run() { cc -std=gnu17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I ../../openisnoclick/include -I ../../plugin main.c "$1" -o "$work/t" || return 99; "$work/t"; }
run "$source" || exit 1
mutate() {  # <description> <texte> <remplacement>
  python3 - "$source" "$work/m.c" "$2" "$3" <<'P' || { echo "TÉMOIN NON APPLIQUÉ : $1"; fail=1; return; }
import sys
src, dst, a, b = sys.argv[1:]
s = open(src, encoding="utf-8").read()
if s.count(a) != 1: sys.exit(1)
open(dst, "w", encoding="utf-8").write(s.replace(a, b))
P
  local code=0; run "$work/m.c" >/dev/null 2>&1 || code=$?
  case "$code" in 0) echo "SURVIT : $1"; fail=1 ;; 99) echo "NE COMPILE PAS : $1"; fail=1 ;; *) count=$((count + 1)) ;; esac
}
mutate "unité vide annoncée" 'if (m->unit[0]) ' ''
mutate "classe vide annoncée" 'if (m->device_class[0]) ' ''
mutate "disponible sans la Click" '    oic_json_field(&j, "topic", status);' '    oic_json_field(&j, "topic", box->availability); (void)status;'
mutate "guillemet non échappé" "c == '\"' || " ''
mutate "annonce coupée acceptée" 'return j->used < j->cap; }' 'return j->used <= j->cap; }'
mutate "préfixe gardé" '? name + n : name' '? name : name'
mutate "liste sans séparateur" 'used ? "," : ""' '""'
mutate "liste débordée" 'if (used + (used > 0) + strlen(slug) >= cap) return false;' ''
mutate "niveau trop fort accepté" '&& v <= full' ''
mutate "un demi-relais accepté" ' || (kind == OIC_KIND_SWITCH && v != 0 && v != 1)' ''
mutate "ordre pour une mesure accepté" '!oic_takes_orders(kind) || ' ''
mutate "ordre d'un autre boîtier accepté" 'memcmp(topic, start, head) != 0 || ' ''
mutate "sous-topic pris pour une entité" " || memchr(topic + head, '/', n)" ''
mutate "ancienne liste gardée telle quelle" "if (strchr(one, '/')) oic_list_add" "if (one[0]) oic_list_add"
echo "$count témoin(s)"
exit "$fail"
