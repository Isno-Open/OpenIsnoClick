/* Ce que tools/gen_screen.py accepte et refuse, dans la page. Deux codes, une seule règle : test/verdicts.py fabrique des
 * centaines de vues, demande son verdict au vrai outil, et test/rules.test.ts exige le même ici. */
import { COLORS, FIRMWARES, ICONS, ITEM, KIND, MISSING, SIDE, type Entity, type FirmwareId, type Item, type ItemType, type Rules, type Turn, type View } from './types.ts';
import { screenErrorsOf, type Json } from './schema.ts';
import { parseYaml } from './yaml.ts';

const WRITING = ['color', 'color_if', 'words', 'empty', 'align', 'width', 'scale'];
const NEEDS: Record<ItemType, string[]> = {
  text: ['text'], entity: ['entity'], graph: ['entity', 'size', 'range'], gauge: ['entity', 'size', 'range'], bar: ['entity', 'size', 'range'], shutter: ['entity', 'size'], icon: ['icon'], box: ['size'],
};
const TAKES: Record<ItemType, string[]> = {
  text: WRITING, entity: [...WRITING, 'format'], graph: ['color', 'span_s'], gauge: ['color', 'color_if'], bar: ['color', 'color_if'], shutter: [], icon: ['color', 'color_if', 'scale'], box: ['color'],
};
const COMMON = ['type', 'at', 'when'];
export const NUMERIC: ReadonlySet<ItemType> = new Set([ITEM.graph, ITEM.gauge, ITEM.bar, ITEM.shutter]);
export const ICON_SIDE = 8, CELL_W = 6, GLYPH_W = 5, GLYPH_H = 8, TICK_MS = 500;
const TEXT_MAX = 63, GRAPH_H_MAX = 254, FLOAT_MAX = Math.fround(3.4028234663852886e38);
export const FORMAT = /^((?:[^%]|%%)*)%(?:\.([0-3]))?f((?:[^%]|%%)*)$/;
export const REFERENCE = /\{([a-z0-9_.]+)\}/;
const LABEL: Record<ItemType, string> = { text: 'Texte', entity: 'Donnée', graph: 'Courbe', gauge: 'Cadran', bar: 'Barre', shutter: 'Volet', icon: 'Icône', box: 'Trait ou fond' };
export const itemLabel = (t: ItemType): string => LABEL[t];

/* --- Les nombres ---------------------------------------------------------------------------------------------------- */

function nextFloat(x: number, way: 1 | -1): number {
  const b = new DataView(new ArrayBuffer(4));
  b.setFloat32(0, x);
  if (b.getFloat32(0) === 0) return way * 2 ** -149;
  b.setInt32(0, b.getInt32(0) + (x > 0 ? way : -way));
  return b.getFloat32(0);
}
const N = '(-?\\d+(?:\\.\\d+)?)';
const OVER = new RegExp(`^>\\s*${N}$`), UNDER = new RegExp(`^<\\s*${N}$`), BETWEEN = new RegExp(`^${N}\\.\\.${N}$`);
export interface Span { way: '>' | '<' | '..'; a: number; b: number }
export function spanOf(text: string): Span | null {
  const over = OVER.exec(text), under = UNDER.exec(text), between = BETWEEN.exec(text), m = over ?? under ?? between;
  if (!m || m.slice(1).some((x) => Math.abs(Number(x)) >= FLOAT_MAX)) return null;
  const a = Number(m[1]), b = Number(m[2] ?? m[1]);
  if (between && a > b) return null;
  return { way: over ? '>' : under ? '<' : '..', a, b };
}
/** Les bornes, comprises, sur 32 bits comme dans le boîtier. */
export function rangeOf(text: string): [number, number] | null {
  const s = spanOf(text);
  if (!s) return null;
  return s.way === '>' ? [nextFloat(s.a, 1), FLOAT_MAX] : s.way === '<' ? [-FLOAT_MAX, nextFloat(s.a, -1)] : [Math.fround(s.a), Math.fround(s.b)];
}

/* --- Une vue ----------------------------------------------------------------------------------------------------------- */

const own = (o: object, k: string): boolean => Object.prototype.hasOwnProperty.call(o, k);
export const references = (i: Item): string[] => i.type === ITEM.entity ? [i.entity ?? ''] : [...(i.text ?? '').matchAll(new RegExp(REFERENCE, 'g'))].map((m) => m[1] ?? '');
export function room(i: Item, width: number): number {
  const x = i.at[0], free = { left: width - x, right: x, center: 2 * Math.min(x, width - x) }[i.align ?? 'left'];
  return Math.min(free, i.width ?? free);
}
export const columnMs = (i: Item): number => i.span_s && i.size?.[0] ? Math.floor(i.span_s * 1000 / i.size[0]) : TICK_MS;
const characters = (s: string): number => [...s].length;

function ruleErrors(rules: Rules | undefined, known: Map<string, Entity>): string[] {
  const errors: string[] = [];
  for (const [name, wanted] of Object.entries(rules ?? {})) {
    const e = known.get(name);
    if (!e) { errors.push(`donnée inconnue « ${name} »`); continue; }
    for (const v of wanted) {
      if (v === MISSING) continue;
      if (e.kind === KIND.number) { if (!rangeOf(v)) errors.push(`« ${e.label.fr} » est un nombre : « > 22 », « < 18 » ou « 18..22 », pas « ${v} »`); }
      else if (!e.words.includes(v)) errors.push(`« ${e.label.fr} » ne vaut jamais « ${v} »`);
    }
  }
  return errors;
}

export function viewErrors(view: View, entities: Entity[]): string[] {
  const known = new Map(entities.map((e) => [e.name, e])), [width, height] = view.size, errors: string[] = [];
  view.items.forEach((i, n) => {
    const bad = (t: string): void => { errors.push(`${LABEL[i.type]} (élément ${n + 1}) : ${t}`); };
    const find = (name: string): Entity | undefined => { const e = known.get(name); if (!e) bad(`donnée inconnue « ${name} »`); return e; };
    const has = Object.keys(i), missing = NEEDS[i.type].filter((k) => !own(i, k)), extra = has.filter((k) => ![...NEEDS[i.type], ...TAKES[i.type], ...COMMON].includes(k));
    missing.forEach((k) => bad(`« ${k} » manque`)); extra.forEach((k) => bad(`« ${k} » sans effet ici`));
    if (missing.length || extra.length) return;
    const [x, y] = i.at, scale = i.scale ?? 1, off = `sort de l'écran de ${width} x ${height}`;
    if (i.type === ITEM.text || i.type === ITEM.entity) {
      if (y + GLYPH_H * scale > height || x > width || room(i, width) < GLYPH_W * scale) bad(off);
      else if (i.type === ITEM.text && !REFERENCE.test(i.text ?? '')) {
        const c = characters(i.text ?? '');
        if (c > TEXT_MAX || c * CELL_W * scale - scale > room(i, width)) bad(`« ${i.text} » est trop long`);
      }
    } else {
      const [w, h] = i.size ?? [ICON_SIDE * scale, ICON_SIDE * scale];
      if (w < 1 || h < 1 || x + w > width || y + h > height) bad(off);
      if (i.type === ITEM.graph && h > GRAPH_H_MAX) bad(`${GRAPH_H_MAX} points de haut au plus`);
      if (i.type === ITEM.graph && w && columnMs(i) < TICK_MS) bad('« span_s » est trop court');
    }
    if (i.range?.some((v) => Math.abs(Number(v)) >= FLOAT_MAX)) bad('un nombre trop grand dans l\'échelle');
    else if (i.range && Math.fround(Number(i.range[0])) >= Math.fround(Number(i.range[1]))) bad('l\'échelle va du plus petit au plus grand');
    for (const c of [...(i.color !== undefined ? [i.color] : []), ...Object.values(i.color_if ?? {})]) if (!own(COLORS, c)) bad(`couleur inconnue « ${c} »`);
    if (i.icon !== undefined && !own(ICONS, i.icon)) bad(`icône inconnue « ${i.icon} »`);
    if (NUMERIC.has(i.type)) {
      const e = find(i.entity ?? '');
      if (e && e.kind !== KIND.number) bad(`« ${e.label.fr} » n'est pas un nombre`); else if (e && i.type === ITEM.shutter && e.unit !== '%') bad(`« ${e.label.fr} » n'est pas une ouverture en %`);
    }
    const names = i.type === ITEM.text || i.type === ITEM.entity ? references(i) : [], shown = names.map(find).filter((e): e is Entity => e !== undefined);
    if (i.format !== undefined && shown[0] && (shown[0].kind !== KIND.number || !FORMAT.test(i.format))) bad(`format refusé « ${i.format} » (de %.0f à %.3f, sur un nombre)`);
    if (/[{}]/.test((i.text ?? '').replace(new RegExp(REFERENCE, 'g'), ''))) bad(`accolade mal fermée dans « ${i.text} »`);
    for (const w of Object.keys(i.words ?? {})) if (!shown.some((e) => e.words.includes(w))) bad(`aucune donnée d'ici ne vaut « ${w} »`);
    if (i.empty !== undefined && !names.length) bad('« empty » demande une donnée dans le texte');
    for (const name of Object.keys(i.color_if ?? {})) { const e = find(name); if (e && e.kind !== KIND.binary) bad(`« color_if » attend un oui ou non, pas « ${e.label.fr} »`); }
    ruleErrors(i.when, known).forEach(bad);
  });
  return errors;
}

export const isAlways = (t: Turn): boolean => !Object.keys(t.when ?? {}).length && !t.changed?.length;
export interface NamedTurn extends Turn { screen: string }
export const turnsOf = (views: View[]): NamedTurn[] => views.flatMap((v) => (v.show ?? []).map((t) => ({ ...t, screen: v.screen }))).sort((a, b) => a.priority - b.priority);

/** Toutes les vues d'un firmware ensemble : chacune a son tour, une seule prend le reste du temps. */
export function showErrors(views: View[], entities: Entity[]): string[] {
  const known = new Map(entities.map((e) => [e.name, e])), turns = turnsOf(views), errors: string[] = [];
  turns.forEach((t, i) => {
    const before = turns[i - 1];
    errors.push(...ruleErrors(t.when, known));
    for (const n of t.changed ?? []) if (!known.has(n)) errors.push(`donnée inconnue « ${n} »`);
    if (before && before.priority === t.priority) errors.push(before.screen === t.screen ? `deux moments ont la priorité ${t.priority}` : `la priorité ${t.priority} est prise deux fois : « ${before.screen} » et « ${t.screen} »`);
    if (t.changed && !t.for_s) errors.push('dites combien de secondes elle reste après le changement');
    if (isAlways(t) && i < turns.length - 1) errors.push(`« ${t.screen} » est sans condition : les vues suivantes ne viendraient jamais`);
    if (!isAlways(t) && i === turns.length - 1) errors.push('il faut une vue pour le reste du temps, en dernier');
  });
  for (const v of views) if (!v.show?.length) errors.push(v.screen ? `dites quand montrer « ${v.screen} »` : 'dites quand la montrer');
  return errors;
}

/** Le nom du fichier : `display.yaml` est la configuration du firmware, pas une vue. */
const RESERVED = 'display';
const cache = new Map<FirmwareId, View[]>();
export function currentViews(fw: FirmwareId): View[] {
  let v = cache.get(fw);
  if (!v) { v = Object.values(FIRMWARES[fw].screens).map((t) => parseYaml(t).value as unknown as View); cache.set(fw, v); }
  return v;
}

/** Le verdict du dépôt sur ce fichier, ajouté (ou remplacé) parmi les vues du firmware. `view` : si le texte est lisible. */
export function judge(text: string, fw: FirmwareId): { view: View | null; errors: string[] } {
  let value: Json;
  try { value = parseYaml(text).value; } catch (e) { return { view: null, errors: [e instanceof Error ? e.message : String(e)] }; }
  const shape = screenErrorsOf(value);
  if (shape.length) return { view: null, errors: shape.map(friendly) };
  const view = value as unknown as View, { entities } = FIRMWARES[fw], errors = viewErrors(view, entities);
  if (view.screen === RESERVED) errors.push('« display » est un nom réservé');
  /* Un pilote ne porte qu'une taille d'écran (gen_screen.py, shows_c). */
  if (view.size[0] !== SIDE || view.size[1] !== SIDE) errors.push(`la taille est [${SIDE}, ${SIDE}], celle de l'OLED C`);
  if (!errors.length) errors.push(...showErrors([...currentViews(fw).filter((v) => v.screen !== view.screen), view], entities));
  return { view, errors: [...new Set(errors)] };
}
/** « (racine).items[2].at[0] : integer attendu » devient lisible. */
function friendly(m: string): string {
  return m.replace(/^\(racine\)\.?/, '').replace(/^items\[(\d+)\]\.?/, (_, n: string) => `élément ${Number(n) + 1}, `).replace(/^show\[(\d+)\]\.?/, (_, n: string) => `moment ${Number(n) + 1}, `).replace('integer attendu', 'un nombre entier est attendu').replace('string attendu', 'un texte est attendu').replace('array attendu', 'une liste entre crochets est attendue').replace('object attendu', 'des champs sont attendus').replace(/^ : /, '').replace(/^screen : .*/, 'le nom : des minuscules, des chiffres et des tirets');
}
