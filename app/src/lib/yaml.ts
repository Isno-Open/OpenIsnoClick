/* Lire et écrire le YAML comme le dépôt le lira. Deux lecteurs ne comprennent pas toujours la même chose (une date, « 1_000 »,
 * « 010 ») : ce qui est ambigu est refusé ici, plutôt qu'accepté par l'un et pas par l'autre. */
import { isAlias, isMap, isNode, isScalar, isSeq, parseDocument, visit, type Document } from 'yaml';
import { Float, isDict, type Json } from './schema.ts';

const PLAIN_NUMBER = /^-?(0|[1-9]\d*)(\.\d+)?$/;
/** Un texte sans guillemets qui commence comme un nombre, une date ou une valeur spéciale de YAML 1.1. */
const ODD = /^([-+.]?\d[\d_.:eExXoObBtTzZ +-]*|\.(inf|nan)|[-+]\.inf|=|<<)$/i;
/** « 18..22 » ou « 1.0.0 » : du texte pour les deux lecteurs. */
const TEXT_FOR_BOTH = /^(-?\d+(\.\d+)?\.\.-?\d+(\.\d+)?|\d+(\.\d+){2,})$/;

export interface Parsed { value: Json; doc: Document.Parsed }

/** Dans une ligne à accolades ou crochets, PyYAML refuse ce que notre lecteur accepte. */
const BAD_IN_FLOW = /\?|^:|:(?=[,[\]{}]|$)/;

/** Ce que PyYAML n'accepte nulle part, même en commentaire, et les fins de ligne qu'il est seul à voir. */
const FORBIDDEN = /[^\n\r\x20-\x7e\u00a0-\u2027\u202a-\ud7ff\ue000-\ufefe\uff00-\ufffd\u{10000}-\u{10ffff}]/u;

export function parseYaml(text: string): Parsed {
  if (text.includes('\t')) throw new Error('une tabulation : remplacez-la par des espaces');
  if (FORBIDDEN.test(text)) throw new Error('un caractère invisible : effacez-le, puis retapez la ligne');
  if (/^(---|\.\.\.|%)/m.test(text)) throw new Error('un seul document, sans « --- »');
  const doc = parseDocument(text, { version: '1.2', schema: 'core', uniqueKeys: true });
  if (doc.errors[0]) throw new Error(explain(doc.errors[0]));
  let odd = '';
  /* À part : un visiteur « Node » ne voit pas les nœuds qu'un visiteur plus précis (« Scalar ») prend déjà. */
  visit(doc, (_, node) => {
    if (isAlias(node) || (isNode(node) && 'anchor' in node && node.anchor)) odd ||= 'les renvois « & » et « * » ne sont pas acceptés ici';
    else if (isNode(node) && node.tag) odd ||= 'mettez entre guillemets ce qui commence par « ! »';
    if (isMap(node)) for (const p of node.items) { const a = isNode(p.key) ? p.key.range?.[1] : undefined, b = isNode(p.value) ? p.value.range?.[0] : undefined; if (a !== undefined && b !== undefined && /^[^:]*\n/.test(text.slice(a, b).replace(/#.*/g, ''))) odd ||= 'le « : » doit être sur la même ligne que le nom du champ'; }
  });
  visit(doc, {
    Scalar(_, node, path) {
      if (node.type !== 'PLAIN' || node.source === undefined) return;
      const s = node.source;
      if (/^%/.test(s) || (path.some((p) => (isMap(p) || isSeq(p)) && p.flow) && BAD_IN_FLOW.test(s))) odd ||= `mettez « ${s} » entre guillemets`;
      if (typeof node.value === 'number' ? !PLAIN_NUMBER.test(s) : typeof node.value === 'string' && ODD.test(s) && !TEXT_FOR_BOTH.test(s)) odd ||= `« ${s} » est ambigu : mettez-le entre guillemets`;
      if (typeof node.value === 'boolean' && s !== 'true' && s !== 'false') odd ||= `« ${s} » est ambigu : mettez-le entre guillemets`;
    },
  });
  if (odd) throw new Error(odd);
  return { value: toJson(doc.contents), doc };
}

function toJson(node: unknown): Json {
  if (node === null || node === undefined) return null;
  if (isMap(node)) return Object.fromEntries(node.items.map((p) => { const k = isScalar(p.key) ? p.key.value : p.key; if (typeof k !== 'string') throw new Error(`« ${String(k)} » : le nom d'un champ est un texte`); return [k, toJson(p.value)]; }));
  if (isSeq(node)) return node.items.map(toJson);
  if (isScalar(node)) return typeof node.value === 'number' && node.source?.includes('.') && Number.isInteger(node.value) ? (new Float(node.value) as unknown as number) : (node.value as Json);
  throw new Error('YAML non pris en charge');
}

function explain(e: { message: string; linePos?: [{ line: number }, ...unknown[]] | undefined }): string {
  const line = e.linePos?.[0].line;
  const what = /unique/i.test(e.message) ? 'le même champ deux fois' : /indent/i.test(e.message) ? 'décalage en début de ligne' : /(flow|bracket|brace|\]|\})/i.test(e.message) ? 'accolade ou crochet mal fermé' : /quote/i.test(e.message) ? 'guillemet mal fermé' : 'ce n\'est pas du YAML';
  return line ? `ligne ${line} : ${what}` : what;
}

/* --- Écrire -------------------------------------------------------------------------------------------------------- */

const SAFE = /^[A-Za-z][\w.-]*( [\w.-]+)*$/;
const SPECIAL = /^(null|true|false|~)$/i;
export function scalar(v: Json): string {
  if (typeof v === 'string') return SAFE.test(v) && !SPECIAL.test(v) ? v : JSON.stringify(v);
  if (typeof v === 'number') return Number.isFinite(v) ? decimal(v) : '0';
  return String(v);
}
/** Jamais « 1e-9 » : le dépôt y lirait un texte. */
export function decimal(v: number): string {
  const s = String(v);
  return /e/i.test(s) ? v.toLocaleString('en-US', { useGrouping: false, maximumFractionDigits: 20 }) : s;
}
export function flow(v: Json): string {
  if (v instanceof Float) return decimal(Number(v));
  if (Array.isArray(v)) return `[${v.map(flow).join(', ')}]`;
  if (isDict(v)) return `{ ${Object.entries(v).filter(([, x]) => x !== undefined).map(([k, x]) => `${scalar(k)}: ${flow(x)}`).join(', ')} }`;
  return scalar(v);
}
