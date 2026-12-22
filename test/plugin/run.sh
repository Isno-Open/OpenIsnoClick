#!/bin/bash
# Chaque pilote déclaré, sur le poste, avec le vrai code de MikroE et une puce simulée, puis ses témoins de mutation.
# La plupart n'ont que leur YAML : la colle est engendrée, l'essai est one_file.c. Une Click qui a sa propre colle
# apporte aussi <click-id>.c (l'essai) et <click-id>.mutations.sh (ses témoins). Rien à changer ici.
set -uo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
work="$(mktemp -d)"; trap 'rm -r "$work"' EXIT
cache="${1:-$work}"   # où garder le code de MikroE d'un lancement à l'autre
fail=0 count=0
NOT_BUILT=99   # rendu par try.sh
run() {  # <colle> <dossier des sources>
  "$root/test/plugin/try.sh" "$vendor" "$1" "$essay" "$2" "$work/t"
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
  local code=0; run "$work/m/clicks/$click.c" "$work/m" >/dev/null 2>&1 || code=$?
  case "$code" in
    0) echo "SURVIT : $1"; fail=1 ;;
    "$NOT_BUILT") echo "MUTATION QUI NE COMPILE PAS, elle ne prouve rien : $1"; fail=1 ;;
    *) count=$((count + 1)) ;;
  esac
}
clicks="$(python3 "$root/tools/build_plugin.py" list)" && [ -n "$clicks" ] || { echo "AUCUN PILOTE À ESSAYER"; exit 1; }
for click in $clicks; do
  files="$(python3 "$root/tools/build_plugin.py" files "$click" "$cache")" || exit 1
  { read -r vendor; read -r glue; read -r essay; } <<< "$files"
  run "$glue" "$root" || { echo "ÉCHEC $click"; exit 1; }
  [ "$glue" = "$root/clicks/$click.c" ] || continue   # colle engendrée : ses témoins sont ceux de l'essai commun
  before=$count
  . "$root/test/plugin/$click.mutations.sh"
  [ "$count" -gt "$before" ] || { echo "REFUSÉ $click : aucun témoin de mutation"; fail=1; }
done
echo "$count mutation(s) attrapée(s)"
exit "$fail"
