/* Le contrôle des schémas JSON du dépôt, dans la page : la même chose que tools/mini_schema.py, mot pour mot. */
import screenSchema from '../../../schema/screen.schema.json' with { type: 'json' };
import clickSchema from '../../../schema/click.schema.json' with { type: 'json' };
import entitiesSchema from '../../../schema/entities.schema.json' with { type: 'json' };

export type Json = null | boolean | number | string | Json[] | { [key: string]: Json };
export type Dict = { [key: string]: Json };
const FILES: Record<string, Dict> = { 'screen.schema.json': screenSchema as Dict, 'click.schema.json': clickSchema as Dict, 'entities.schema.json': entitiesSchema as Dict };
const ANNOTATIONS = new Set(['$schema', '$comment', '$defs', 'properties']);

export const isDict = (v: Json | undefined): v is Dict => typeof v === 'object' && v !== null && !Array.isArray(v);

/** YAML distingue 1 et 1.0 ; JavaScript non. `Float` marque un nombre écrit avec un point (yaml.ts). */
export class Float extends Number {}
const isNumber = (v: unknown): boolean => typeof v === 'number' || v instanceof Float;

function hasType(value: unknown, name: Json): boolean {
  switch (name) {
    case 'integer': return typeof value === 'number' && Number.isInteger(value);
    case 'number': return isNumber(value);
    case 'string': return typeof value === 'string';
    case 'array': return Array.isArray(value);
    case 'object': return isDict(value as Json) && !(value instanceof Float);
    default: throw new Error(`type inconnu : ${String(name)}`);
  }
}

function resolve(ref: string, root: Dict): [Dict, Dict] {
  const [file = '', pointer = ''] = ref.split('#');
  const from = file ? FILES[file] : root;
  if (!from) throw new Error(`schéma inconnu : ${file}`);
  let node: Json | undefined = from;
  for (const part of pointer.split('/').filter(Boolean)) node = isDict(node) ? node[part] : undefined;
  if (!isDict(node)) throw new Error(`référence inconnue : ${ref}`);
  return [node, from];
}

export function validate(value: Json, schema: Dict, root: Dict = schema, where = '(racine)'): string[] {
  const errors: string[] = [];
  for (const [key, rule] of Object.entries(schema)) {
    if (ANNOTATIONS.has(key)) continue;
    if (key === '$ref') { const [target, from] = resolve(String(rule), root); errors.push(...validate(value, target, from, where)); }
    else if (key === 'type') { if (!hasType(value, rule)) return [`${where} : ${String(rule)} attendu`]; }
    else if (key === 'enum') { if (!(rule as Json[]).includes(value)) errors.push(`${where} : « ${String(value)} » n'est pas dans ${(rule as Json[]).join(', ')}`); }
    else if (key === 'required') { if (isDict(value)) for (const k of rule as string[]) if (!Object.hasOwn(value, k)) errors.push(`${where} : champ « ${k} » absent`); }
    else if (key === 'additionalProperties') {
      if (isDict(value)) for (const k of Object.keys(value)) {
        if (Object.hasOwn((schema.properties as Dict | undefined) ?? {}, k)) continue;
        if (rule === false) errors.push(`${where} : champ inconnu « ${k} »`); else errors.push(...validate(value[k] as Json, rule as Dict, root, `${where}.${k}`));
      }
    }
    else if (key === 'items') { if (Array.isArray(value)) value.forEach((v, i) => errors.push(...validate(v, rule as Dict, root, `${where}[${i}]`))); }
    else if (key === 'minItems') { if (Array.isArray(value) && value.length < Number(rule)) errors.push(`${where} : au moins ${rule} élément(s)`); }
    else if (key === 'maxItems') { if (Array.isArray(value) && value.length > Number(rule)) errors.push(`${where} : au plus ${rule} élément(s)`); }
    else if (key === 'uniqueItems') { if (rule && Array.isArray(value) && new Set(value.map(String)).size !== value.length) errors.push(`${where} : éléments en double`); }
    else if (key === 'pattern') { if (typeof value === 'string' && !new RegExp(String(rule)).test(value)) errors.push(`${where} : « ${value} » ne respecte pas ${rule}`); }
    else if (key === 'minLength') { if (typeof value === 'string' && value.length < Number(rule)) errors.push(`${where} : texte vide`); }
    else if (key === 'minimum') { if (isNumber(value) && Number(value) < Number(rule)) errors.push(`${where} : ${String(value)} hors borne (minimum ${rule})`); }
    else if (key === 'maximum') { if (isNumber(value) && Number(value) > Number(rule)) errors.push(`${where} : ${String(value)} hors borne (maximum ${rule})`); }
    else throw new Error(`mot-clé non contrôlé dans le schéma : ${key}`);
  }
  if (isDict(value) && isDict(schema.properties)) for (const [k, sub] of Object.entries(schema.properties)) if (Object.hasOwn(value, k)) errors.push(...validate(value[k] as Json, sub as Dict, root, `${where}.${k}`));
  return errors;
}
export const screenErrorsOf = (value: Json): string[] => validate(value, screenSchema as Dict);
export const clickErrorsOf = (value: Json): string[] => validate(value, clickSchema as Dict);
