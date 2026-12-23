/* Changer une vue dans son TEXTE : seul ce qui change est réécrit, champ par champ. Les commentaires et la mise en forme du
 * reste ne bougent pas, et la proposition sur GitHub ne montre que la vraie différence. */
import { isMap, isScalar, isSeq, type Pair, type YAMLMap, type YAMLSeq } from 'yaml';
import { isDict, type Dict, type Json } from './schema.ts';
import { flow, parseYaml, scalar } from './yaml.ts';
import type { View } from './types.ts';

/** Égal, quel que soit l'ordre des champs. */
const canon = (v: unknown): unknown => Array.isArray(v) ? v.map(canon) : isDict(v as Json) ? Object.fromEntries(Object.entries(v as Dict).sort(([a], [b]) => a < b ? -1 : 1).map(([k, x]) => [k, canon(x)])) : v;
const same = (a: unknown, b: unknown): boolean => JSON.stringify(canon(a)) === JSON.stringify(canon(b));
export const viewText = (v: View): string => [`screen: ${scalar(v.screen)}`, `size: ${flow(v.size)}`, ...(v.show?.length ? ['show:', ...v.show.map((t) => `  - ${flow(t as unknown as Json)}`)] : []), 'items:', ...v.items.map((i) => `  - ${flow(i as unknown as Json)}`)].join('\n') + '\n';

/** `text` avec le contenu de `view`. Une forme vraiment inattendue est réécrite, en gardant les commentaires du début. */
export function applyEdit(text: string, view: View): string {
  const want = JSON.parse(JSON.stringify(view)) as Dict;   /* sans les champs indéfinis */
  let out = text.endsWith('\n') ? text : `${text}\n`;
  try {
    if (same(parseYaml(text).value, want)) return text;
    for (const key of ['screen', 'size', 'show', 'items']) out = editRoot(out, key, want[key]);
    if (same(parseYaml(out).value, want)) return out;
  } catch { /* on réécrit */ }
  return (/^(\s*#.*\r?\n|\s*\r?\n)*/.exec(text)?.[0] ?? '') + viewText(view);
}

const startOfLine = (t: string, at: number): number => t.lastIndexOf('\n', at - 1) + 1;
const endOfLine = (t: string, at: number): number => { const n = t.indexOf('\n', at); return n < 0 ? t.length : n + 1; };
/** Où commence et finit un nœud, sans les blancs ni le commentaire qui le suivent. */
function span(t: string, node: unknown): [number, number] {
  if (isMap(node) && !node.flow && node.items.length) return [span(t, node.items[0]?.key)[0], spanOfPair(t, node.items.at(-1) as Pair)[1]];
  if (isSeq(node) && !node.flow && node.items.length) return [(node.range as [number, number, number])[0], span(t, node.items.at(-1))[1]];
  const r = (node as { range?: [number, number, number] | null } | null)?.range;
  if (!r) throw new Error('forme');
  let end = r[1];
  while (end > r[0] && /\s/.test(t[end - 1] ?? '')) end--;
  return [r[0], end];
}
const spanOfPair = (t: string, p: Pair): [number, number] => [span(t, p.key)[0], span(t, p.value)[1]];
const keyOf = (p: Pair): string => isScalar(p.key) ? String(p.key.value) : '';
const replace = (t: string, [a, b]: [number, number], by: string): string => t.slice(0, a) + by + t.slice(b);

function editRoot(text: string, key: string, want: Json | undefined): string {
  const { value, doc } = parseYaml(text), map = doc.contents;
  if (!isMap(map) || map.flow || !isDict(value)) throw new Error('forme');
  const have = value[key], pair = map.items.find((p) => keyOf(p) === key);
  if (same(have, want)) return text;
  if (want === undefined || (Array.isArray(want) && !want.length && key === 'show')) { if (!pair) return text; const [a, b] = spanOfPair(text, pair); return text.slice(0, startOfLine(text, a)) + text.slice(endOfLine(text, b)); }
  if (!pair) { const before = map.items.find((p) => keyOf(p) === 'items'); if (!before) throw new Error('forme'); const at = blockStart(text, span(text, before.key)[0]); return `${text.slice(0, at)}${key}:\n${(want as Json[]).map((x) => `  - ${flow(x)}\n`).join('')}${text.slice(at)}`; }
  if (isSeq(pair.value) && Array.isArray(have) && Array.isArray(want) && key !== 'size') return editList(text, pair.value, have, want);
  return replace(text, span(text, pair.value), flow(want));
}

/** Les paires d'éléments identiques, dans l'ordre : la plus longue suite commune. */
function anchors(have: Json[], want: Json[]): [number, number][] {
  const best = Array.from({ length: have.length + 1 }, () => new Array<number>(want.length + 1).fill(0)), at = (i: number, j: number): number => best[i]?.[j] ?? 0;
  const eq = have.map((a) => want.map((b) => same(a, b)));
  for (let i = have.length - 1; i >= 0; i--) for (let j = want.length - 1; j >= 0; j--) (best[i] as number[])[j] = eq[i]?.[j] ? at(i + 1, j + 1) + 1 : Math.max(at(i + 1, j), at(i, j + 1));
  const out: [number, number][] = [];
  for (let i = 0, j = 0; i < have.length && j < want.length;) { if (eq[i]?.[j]) out.push([i++, j++]); else if (at(i + 1, j) >= at(i, j + 1)) i++; else j++; }
  return out;
}
/* Les éléments identiques ne bougent pas. Entre eux, on change champ par champ, puis on ajoute ou on retire. */
function editList(text: string, seq: YAMLSeq, have: Json[], want: Json[]): string {
  if (!seq.items.length || (seq.flow && have.length !== want.length)) return replace(text, span(text, seq), flow(want));
  const stops: [number, number][] = [...anchors(have, want), [have.length, want.length]];
  const dash = dashOf(text, span(text, seq.items[0])[0]), indent = seq.flow ? '' : text.slice(startOfLine(text, dash), dash);
  let out = text;
  /* De la fin vers le début : les positions d'avant restent justes. */
  for (let n = stops.length - 1; n >= 0; n--) {
    const [i1, j1] = stops[n] as [number, number], [pi, pj] = stops[n - 1] ?? [-1, -1], i0 = pi + 1, j0 = pj + 1, kept = Math.min(i1 - i0, j1 - j0);
    if (i1 - i0 !== j1 - j0) {
      if (seq.flow) return replace(text, span(text, seq), flow(want));
      const at = i0 + kept, from = at < have.length ? blockStart(text, dashOf(text, span(text, seq.items[at])[0])) : endOfLine(text, span(text, seq.items.at(-1))[1]), to = i1 > at ? endOfLine(text, span(text, seq.items[i1 - 1])[1]) : from;
      out = replace(out, [from, to], want.slice(j0 + kept, j1).map((x) => `${indent}- ${flow(x)}\n`).join(''));
    }
    for (let k = kept - 1; k >= 0; k--) out = editItem(out, text, seq.items[i0 + k], have[i0 + k] as Json, want[j0 + k] as Json);
  }
  return out;
}

/** `text` est le texte d'origine, celui des positions ; `now`, le même déjà changé plus loin. */
function editItem(now: string, text: string, node: unknown, have: Json, want: Json): string {
  if (!isMap(node) || !isDict(have) || !isDict(want)) return replace(now, span(text, node), flow(want));
  const pairs = (node as YAMLMap).items, first = pairs.findIndex((p) => want[keyOf(p)] !== undefined);
  if (first < 0 || (first > 0 && !node.flow)) return replace(now, span(text, node), flow(want));
  let out = now;
  const fresh = Object.keys(want).filter((k) => !pairs.some((p) => keyOf(p) === k)), start = span(text, pairs[0]?.key)[0], end = spanOfPair(text, pairs.at(-1) as Pair)[1];
  if (fresh.length) out = replace(out, [end, end], fresh.map((k) => (node.flow ? ', ' : `\n${' '.repeat(start - startOfLine(text, start))}`) + `${scalar(k)}: ${flow(want[k] as Json)}`).join(''));
  for (let i = pairs.length - 1; i >= first; i--) {
    const pair = pairs[i] as Pair, k = keyOf(pair), b = spanOfPair(text, pair)[1];
    if (want[k] === undefined) out = replace(out, node.flow ? [spanOfPair(text, pairs[i - 1] as Pair)[1], b] : [startOfLine(text, span(text, pair.key)[0]) - 1, b], '');
    else if (!same(have[k], want[k])) out = replace(out, span(text, pair.value), flow(want[k] as Json));
  }
  return first > 0 ? replace(out, [start, span(text, pairs[first]?.key)[0]], '') : out;
}
/** Le tiret d'un élément : il peut être seul sur la ligne d'avant. */
function dashOf(t: string, at: number): number {
  /* On remonte ligne par ligne : un tiret écrit dans un commentaire n'en est pas un. */
  for (let from = startOfLine(t, at), to = at; ; to = from, from = startOfLine(t, from - 1)) {
    const line = t.slice(from, to), dash = /^\s*-(?=\s|$)/.exec(line);
    if (dash) return from + dash[0].length - 1;
    if (from === 0 || line.replace(/#.*/, '').trim()) return at;
  }
}
/** Le début d'un élément, avec les commentaires écrits juste au-dessus. */
function blockStart(t: string, at: number): number {
  let from = startOfLine(t, at);
  for (let up = startOfLine(t, from - 1); from > 0 && /^\s*#/.test(t.slice(up, from)); up = startOfLine(t, from - 1)) from = up;
  return from;
}
