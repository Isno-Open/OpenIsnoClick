#!/bin/bash
# Témoins de mutation : chaque règle ou appel retiré doit faire échouer les essais.
# Travaille sur une COPIE, jamais sur l'arbre.
set -uo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
fail=0 count=0
# Une mutation ne prouve rien si les essais échouent déjà.
python3 "$root/test/test_gen_click.py" >/dev/null 2>&1 || { echo "ESSAIS DÉJÀ ROUGES"; exit 1; }
mutate() {  # <description> <texte> <remplacement>
  local d; d="$(mktemp -d)"
  cp -r "$root/schema" "$root/clicks" "$root/tools" "$root/test" "$root/plugin" "$root/openisnoclick" "$d/"
  if ! python3 - "$d/tools/gen_click.py" "$2" "$3" <<'P'
import sys
p, a, b = sys.argv[1:]
s = open(p, encoding="utf-8").read()
if s.count(a) != 1:
    sys.exit("motif trouvé %d fois : %s" % (s.count(a), a))
open(p, "w", encoding="utf-8").write(s.replace(a, b))
P
  then echo "MUTATION NON APPLIQUÉE : $1"; fail=1
  elif python3 "$d/test/test_gen_click.py" >/dev/null 2>&1; then echo "SURVIT : $1"; fail=1
  else count=$((count + 1)); fi
  rm -r "$d"
}
mutate "entités : schéma non appelé" '    against_schema(doc, "entities.schema.json", path)' '    pass'
mutate "Click : schéma non appelé" '    against_schema(click, "click.schema.json", path)' '    pass'
mutate "écran : schéma non appelé" '    against_schema(screen, "screen.schema.json", path)' '    pass'
mutate "entités : règles non appelées" '    errors = [m for e in doc["provides"] for m in entity_errors(e, voc)]' '    errors = []'
mutate "Click : règles d'entités non appelées" '    errors = [m for e in click.get("provides", []) for m in entity_errors(e, voc)]' '    errors = []'
mutate "écran : règles non appelées" '    errors = screen_errors(screen, entities)' '    errors = []'
mutate "index : signature oubliée" 'sign["register"], sign["mask"], sign["value"], click["power"]["rail"]' 'sign["register"], 0, sign["value"], click["power"]["rail"]'
mutate "index : broches oubliées" 'pin_mask(needed_pins(click))' '0'
mutate "broches de la carte oubliées" '% pin_mask(gpio)]' '% 0]'
mutate "unité canonique non imposée" 'unit != voc["classes"][cls]["unit"]' 'False'
mutate "courant non vérifié" 'elif click["power"]["max_ma"] > budget' 'elif False'
mutate "bus non câblé accepté" 'elif link.get(chip["bus"]) is None' 'elif False'
mutate "broche absente acceptée" 'for p in sorted(needed - set(pins))' 'for p in ()'
mutate "clé YAML en double acceptée" '        if key in seen:' '        if False:'
mutate "nom en double une fois rempli accepté" '    if twice:   # deux' '    if False:   # deux'
mutate "écran : Click incompatible acceptée" '        if misfit:' '        if False:'
mutate "bloc qui n'est pas un bus accepté" 'return block if fits else None' 'return block'
mutate "signatures ambiguës acceptées" '    errors = ambiguous(clicks)' '    errors = []'
mutate "« off » lu comme un booléen" 'if tag != BOOL_TAG]' 'if tag]'
mutate "refus sans code de sortie" '            print("REFUSÉ " + m, file=sys.stderr)
        return 1' '            print("REFUSÉ " + m, file=sys.stderr)
        return 0'
echo "$count mutation(s) attrapée(s)"
exit "$fail"
