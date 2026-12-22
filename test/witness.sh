# À charger par un run.sh. mutate : chaque erreur mise exprès dans $source doit faire échouer `run <source modifiée>`.
# `run` rend 99 si rien ne se compile ; $work est un dossier de travail.
fail=0 count=0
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
