/* Changer une vue dans son TEXTE : seul ce qui change est réécrit. Les commentaires et la mise en forme des autres lignes
 * restent, et la proposition sur GitHub ne montre que la vraie différence. */
import { isMap, isScalar, isSeq, type YAMLSeq } from 'yaml';
import { isDict, type Json } from './schema.ts';
import { flow, parseYaml, scalar } from './yaml.ts';
import type { View } from './types.ts';

const same = (a: unknown, b: unknown): boolean => JSON.stringify(a) === JSON.stringify(b);
export const viewText = (v: View): string => [`screen: ${scalar(v.screen)}`, `size: ${flow(v.size)}`, ...(v.show?.length ? ['show:', ...v.show.map((t) => `  - ${flow(t as unknown as Json)}`)] : []), 'items:', ...v.items.map((i) => `  - ${flow(i as unknown as Json)}`)].join('\n') + '\n';

type Range = [number, number];
const rangeOfNode = (n: unknown): Range | null => { const r = (n as { range?: [number, number, number] | null } | null)?.range; return r ? [r[0], r[1]] : null; };

/** `text` avec le contenu de `view`. Le texte de départ doit être lisible ; sinon, ou s'il a une forme inattendue, tout est réécrit. */
export function applyEdit(text: string, view: View): string {
  const clean = JSON.parse(JSON.stringify(view)) as View;   /* sans les champs indéfinis */
  let out = text;
  try {
    out = editScalar(out, 'screen', clean.screen);
    out = editScalar(out, 'size', clean.size as unknown as Json);
    out = editList(out, 'show', (clean.show ?? []) as unknown as Json[], 'size');
    out = editList(out, 'items', clean.items as unknown as Json[], 'show');
    if (same(parseYaml(out).value, clean)) return out;
  } catch { /* forme inattendue : on réécrit tout */ }
  return viewText(clean);
}

function root(text: string) { const { doc } = parseYaml(text); if (!isMap(doc.contents)) throw new Error('forme'); return doc.contents; }

function editScalar(text: string, key: string, value: Json): string {
  const node = root(text).get(key, true);
  const r = rangeOfNode(node);
  if (!r) throw new Error('forme');
  const now = (parseYaml(text).value as Record<string, Json>)[key];
  return same(now, value) ? text : text.slice(0, r[0]) + (Array.isArray(value) ? flow(value) : scalar(value)) + text.slice(r[1]);
}

/* Une liste « - … » : on garde les lignes identiques au début et à la fin, et on ne réécrit que le milieu. */
function editList(text: string, key: string, want: Json[], after: string): string {
  const map = root(text), pair = map.items.find((p) => isScalar(p.key) && p.key.value === key), have = ((parseYaml(text).value as Record<string, Json>)[key] ?? []) as Json[];
  if (same(have, want)) return text;
  if (!pair) {   /* pas encore de liste : juste après `after` */
    const at = map.items.find((p) => isScalar(p.key) && p.key.value === after) ?? map.items.at(-1);
    const r = rangeOfNode(at?.value);
    if (!r) throw new Error('forme');
    const eol = endOfLine(text, r[1]);
    return `${text.slice(0, eol)}${key}:\n${want.map((x) => `  - ${flow(x)}\n`).join('')}${text.slice(eol)}`;
  }
  const seq = pair.value as YAMLSeq;
  if (!isSeq(seq) || seq.flow || !seq.items.length) throw new Error('forme');
  if (!want.length) { const from = startOfLine(text, rangeOfNode(pair.key)?.[0] ?? 0); return text.slice(0, from) + text.slice(endOfLine(text, rangeOfNode(seq.items.at(-1))?.[1] ?? 0)); }
  let head = 0, tail = 0;
  while (head < have.length && head < want.length && same(have[head], want[head])) head++;
  while (tail < have.length - head && tail < want.length - head && same(have[have.length - 1 - tail], want[want.length - 1 - tail])) tail++;
  const range = (i: number): Range => { const r = rangeOfNode(seq.items[i]); if (!r) throw new Error('forme'); return r; };
  const middle = want.slice(head, want.length - tail), old = have.length - tail - head;
  let out = text;
  if (middle.length === old) {   /* des lignes changées, à leur place */
    for (let i = old - 1; i >= 0; i--) if (!same(have[head + i], middle[i])) { const [a, b] = range(head + i); out = out.slice(0, a) + flow(middle[i] as Json) + out.slice(b); }
    return out;
  }
  const dash = text.lastIndexOf('-', range(Math.min(head, have.length - 1))[0]), indent = text.slice(startOfLine(text, dash), dash);
  const from = head < have.length ? blockStart(text, range(head)[0]) : endOfLine(text, range(have.length - 1)[1]), to = old ? endOfLine(text, range(head + old - 1)[1]) : from;
  const glue = from && out[from - 1] !== '\n' ? '\n' : '';
  return out.slice(0, from) + glue + middle.map((x) => `${indent}- ${flow(x)}\n`).join('') + out.slice(to);
}
const startOfLine = (t: string, at: number): number => t.lastIndexOf('\n', at - 1) + 1;
const endOfLine = (t: string, at: number): number => { const n = t.indexOf('\n', at); return n < 0 ? t.length : n + 1; };
/** Le début d'un élément, avec les commentaires écrits juste au-dessus. */
function blockStart(t: string, at: number): number {
  let from = startOfLine(t, t.lastIndexOf('-', at));
  for (let up = startOfLine(t, from - 1); from > 0 && /^\s*#/.test(t.slice(up, from)); up = startOfLine(t, from - 1)) from = up;
  return from;
}
/** Un élément est-il un simple champ connu ? Pour l'éditeur, qui lit la vue telle qu'elle est écrite. */
export const isView = (v: Json): boolean => isDict(v) && Array.isArray(v.items);
