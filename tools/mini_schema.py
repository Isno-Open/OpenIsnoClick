"""Validation JSON Schema réduite aux mots-clés que nos schémas emploient.

Pourquoi ne pas prendre `jsonschema` : l'environnement Python d'ESP-IDF 6.1 ne l'embarque pas (vérifié le
2026-12-22, PyYAML y est), et la déclaration doit être refusée À LA CONSTRUCTION du firmware, pas seulement
en CI. Un mot-clé inconnu lève une erreur : une règle écrite dans un schéma ne peut pas être ignorée en
silence. La CI compare en plus nos verdicts à ceux de `jsonschema` (test/test_gen_click.py).
"""
import json
import re
from pathlib import Path

ANNOTATIONS = {"$schema", "$comment", "$defs"}
TYPES = {"object": dict, "array": list, "string": str}


class SchemaError(Exception):
    """Le schéma lui-même emploie un mot-clé qu'on ne sait pas contrôler."""


def load(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def _is_type(value, name):
    if name in ("integer", "number"):
        if isinstance(value, bool):
            return False
        return isinstance(value, int) or (name == "number" and isinstance(value, float))
    if name not in TYPES:
        raise SchemaError("type inconnu : %s" % name)
    return isinstance(value, TYPES[name])


def _resolve(ref, root, base):
    file, _, pointer = ref.partition("#")
    if file:
        root = load(base / file)
    node = root
    for part in pointer.strip("/").split("/"):
        node = node[part]
    return node, root


def validate(value, schema, base, root=None, where="(racine)"):
    """Rend la liste des défauts, vide si la valeur respecte le schéma."""
    root = root if root is not None else schema
    errors = []
    for key, rule in schema.items():
        if key in ANNOTATIONS or key == "properties":
            continue
        if key == "$ref":
            target, target_root = _resolve(rule, root, base)
            errors += validate(value, target, base, target_root, where)
        elif key == "type":
            if not _is_type(value, rule):
                return ["%s : %s attendu" % (where, rule)]
        elif key == "enum":
            if value not in rule:
                errors.append("%s : %r n'est pas dans %s" % (where, value, ", ".join(map(str, rule))))
        elif key == "required":
            errors += ["%s : champ « %s » absent" % (where, k) for k in rule if isinstance(value, dict) and k not in value]
        elif key == "additionalProperties":
            if isinstance(value, dict):
                extra = [k for k in value if k not in schema.get("properties", {})]
                if rule is False:
                    errors += ["%s : champ inconnu « %s »" % (where, k) for k in extra]
                else:
                    for k in extra:
                        errors += validate(value[k], rule, base, root, "%s.%s" % (where, k))
        elif key == "items":
            if isinstance(value, list):
                for i, v in enumerate(value):
                    errors += validate(v, rule, base, root, "%s[%d]" % (where, i))
        elif key == "minItems":
            if isinstance(value, list) and len(value) < rule:
                errors.append("%s : au moins %d élément(s)" % (where, rule))
        elif key == "maxItems":
            if isinstance(value, list) and len(value) > rule:
                errors.append("%s : au plus %d élément(s)" % (where, rule))
        elif key == "uniqueItems":
            if rule and isinstance(value, list) and len(set(map(str, value))) != len(value):
                errors.append("%s : éléments en double" % where)
        elif key == "pattern":
            if isinstance(value, str) and not re.search(rule, value):
                errors.append("%s : %r ne respecte pas %s" % (where, value, rule))
        elif key == "minLength":
            if isinstance(value, str) and len(value) < rule:
                errors.append("%s : texte vide" % where)
        elif key in ("minimum", "maximum"):
            if _is_type(value, "number") and (value < rule if key == "minimum" else value > rule):
                errors.append("%s : %s hors borne (%s %s)" % (where, value, key, rule))
        else:
            raise SchemaError("mot-clé non contrôlé dans le schéma : %s" % key)
    if isinstance(value, dict):
        for k, sub in schema.get("properties", {}).items():
            if k in value:
                errors += validate(value[k], sub, base, root, "%s.%s" % (where, k))
    return errors
