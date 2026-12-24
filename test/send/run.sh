#!/bin/bash
# Quand une mesure part vers Home Assistant, sur PC, puis les témoins : chaque erreur mise exprès doit se voir.
set -uo pipefail
cd "$(dirname "$0")" || exit 1
source=../../openisnoclick/src/oic_send.c
work="$(mktemp -d)"; trap 'rm -r "$work"' EXIT
run() { cc -std=gnu17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I ../../openisnoclick/include -I ../../plugin main.c "$1" -lm -o "$work/t" || return 99; "$work/t"; }
run "$source" || exit 1
. ../witness.sh
mutate "première mesure retenue" '!last->ever || ' ''
mutate "sans marge" ' + SLACK_MS >=' ' + 0 * SLACK_MS >='
mutate "baisse ignorée" 'fabsf(value - last->value)' '(value - last->value)'
mutate "seuil juste manqué" '>= change * NEARLY;' '> change;'
mutate "seuil coupé qui envoie tout" 'change > 0 && fabsf' 'fabsf'
mutate "mouvement en retard" 'return value != last->value;' 'return false;'
mutate "seuil jamais surveillé" 'if (s->by[i].change > 0) return OIC_SEND_WATCH_MS;' 'if (s->by[i].change > 0) return 0;'
mutate "rythme réglé non tenu" 's->every_s != period_s ?' 's->every_s < period_s ?'
mutate "pilote rapide jamais relu" 'period_s < OIC_SEND_EVERY_MIN ? OIC_SEND_EVERY_MIN : period_s' 'period_s'
mutate "seuil trop fin accepté" '(v > 0 && v < OIC_SEND_CHANGE_MIN) || ' ''
mutate "trop rapide accepté" 'v < OIC_SEND_EVERY_MIN || ' ''
mutate "demi-seconde acceptée" ' || v != floorf(v)' ''
mutate "borne haute oubliée" '*end || v > max' '*end || (max < 0)'
mutate "neuvième mesure acceptée" ' || i >= OIC_SEND_MAX' ''
mutate "texte abîmé pris à moitié" 'if (!oic_send_set_change(&read, list, value)) return false;' 'if (!oic_send_set_change(&read, list, value)) break;'
mutate "texte coupé accepté" 'return n > 0 && (size_t)n < cap;' 'return n > 0;'
echo "$count témoin(s)"
exit "$fail"
