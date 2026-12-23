#!/bin/bash
# Les annonces Home Assistant, sur PC, puis leurs témoins : chaque erreur mise exprès doit se voir.
set -uo pipefail
cd "$(dirname "$0")" || exit 1
source=../../openisnoclick/src/oic_ha.c
work="$(mktemp -d)"; trap 'rm -r "$work"' EXIT
run() { cc -std=gnu17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I ../../openisnoclick/include -I ../../plugin main.c "$1" -o "$work/t" || return 99; "$work/t"; }
run "$source" || exit 1
. ../witness.sh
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
mutate "réglage gardé en double" "(strncmp(one, slug, n) != 0 || one[n] != '=') && !oic_list_add" "(one[0] || n) && !oic_list_add"
mutate "réglage rangé en diagnostic" '? "config" : "diagnostic"' '? "diagnostic" : "diagnostic"'
echo "$count témoin(s)"
exit "$fail"
