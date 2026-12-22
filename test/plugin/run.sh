#!/bin/bash
# Chaque pilote déclaré, sur le poste, avec le vrai code de MikroE et une puce simulée, puis ses témoins de mutation.
# Une Click apporte <click-id>.c (l'essai) et <click-id>.mutations.sh (ses témoins) : rien à changer ici.
set -uo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
work="$(mktemp -d)"; trap 'rm -r "$work"' EXIT
cache="${1:-$work}"   # où garder le code de MikroE d'un lancement à l'autre
fail=0 count=0
NOT_BUILT=99
run() {  # <click-id> <dossier des sources> ; rend NOT_BUILT si rien ne se compile
  cc -std=gnu17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I "$2/plugin" -I "$2/plugin/mikrosdk" -I "$2/clicks" -I "$vendor/include" \
     -include "$2/plugin/mikrosdk/preinit.h" -DPREINIT_SUPPORTED "$root/test/plugin/$1.c" "$2/clicks/$1.c" "$2/plugin/mikrosdk/mikrosdk.c" \
     -isystem "$vendor/include" "$vendor"/src/*.c -lm -o "$work/t" || return "$NOT_BUILT"
  timeout 10 "$work/t"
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
  local code=0; run "$click" "$work/m" >/dev/null 2>&1 || code=$?
  case "$code" in
    0) echo "SURVIT : $1"; fail=1 ;;
    "$NOT_BUILT") echo "MUTATION QUI NE COMPILE PAS, elle ne prouve rien : $1"; fail=1 ;;
    *) count=$((count + 1)) ;;
  esac
}
clicks="$(python3 "$root/tools/build_plugin.py" list)" && [ -n "$clicks" ] || { echo "AUCUN PILOTE À ESSAYER"; exit 1; }
for click in $clicks; do
  for f in "$click.c" "$click.mutations.sh"; do
    [ -f "$root/test/plugin/$f" ] || { echo "REFUSÉ $click : test/plugin/$f manque"; exit 1; }
  done
  vendor="$(python3 "$root/tools/build_plugin.py" fetch "$click" "$cache")" || exit 1
  run "$click" "$root" || { echo "ÉCHEC $click"; exit 1; }
  before=$count
  . "$root/test/plugin/$click.mutations.sh"
  [ "$count" -gt "$before" ] || { echo "REFUSÉ $click : aucun témoin de mutation"; fail=1; }
done
echo "$count mutation(s) attrapée(s)"
exit "$fail"
