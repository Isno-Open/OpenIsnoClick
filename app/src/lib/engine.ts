/* Le vrai moteur de l'écran, compilé pour le navigateur (app/wasm). La page joue le firmware : elle répond quand il
 * demande une donnée. Deux usages : l'écran entier, avec ses vues et sa veille, et une vue en cours de dessin. */
import { columnMs, FORMAT, ICON_SIDE, NUMERIC, rangeOf } from './rules.ts';
import { COLORS, FIRMWARES, ICONS, ITEM, KIND, MISSING, SIDE, type FirmwareId, type Item, type ItemType, type View } from './types.ts';

/** Ce que vaut une donnée : un nombre, un texte ou le mot d'un état, un instant (`stamp` change avec lui), ou rien. */
export type Value = number | string | { stamp: number; text: string } | undefined;
export type Source = (entity: string) => Value;

interface Exports extends WebAssembly.Exports {
  memory: WebAssembly.Memory; _initialize(): void; name(): number; start(): void; show(now: number): number; set(which: number, v: number): number; ram(): number; brightness(): number;
  d_reset(): void; d_text(n: number): number; d_item(type: number, align: number, x: number, y: number, w: number, h: number, scale: number, color: number, low: number, high: number, ms: number, entity: number, empty: number): number;
  d_icon(n: number, row: number, bits: number): void; d_part(n: number, text: number, entity: number, kind: number, precision: number): void; d_word(n: number, word: number, shown: number): void;
  d_when(n: number, entity: number): void; d_is(n: number, word: number): void; d_range(n: number, low: number, high: number): void; d_tint(n: number, entity: number, color: number): void; d_draw(now: number): number;
}
/* Mêmes ordres que oic_widget_type_t, oic_align_t (oic_view.h) et oic_kind_t (oic_types.h). */
const TYPE: Record<ItemType, number> = { text: 0, entity: 0, graph: 1, gauge: 2, bar: 3, shutter: 4, icon: 5, box: 6 };
const ALIGN = { left: 0, center: 1, right: 2 } as const;
const KIND_ID = { [KIND.number]: 0, [KIND.text]: 1, [KIND.enum]: 2, [KIND.binary]: 3, [KIND.timestamp]: 4 } as const;
const TEXT_MAX = 64;
const PIXELS = 2 * SIDE * SIDE;

export class Engine {
  private source: Source = () => undefined;
  private constructor(private readonly w: Exports) { w._initialize(); }

  static async load(wasm: BufferSource): Promise<Engine> {
    let engine: Engine | undefined;
    const { instance } = await WebAssembly.instantiate(wasm, { env: { value: (name: number, number: number, text: number): number => engine?.answer(name, number, text) ?? 0 } });
    engine = new Engine(instance.exports as Exports);
    return engine;
  }
  private get bytes(): Uint8Array { return new Uint8Array(this.w.memory.buffer); }
  private answer(name: number, number: number, text: number): number {
    const m = this.bytes;
    let end = name;
    while (m[end]) end++;
    const v = this.source(new TextDecoder().decode(m.slice(name, end)));
    if (v === undefined) return 0;
    const [n, t] = typeof v === 'number' ? [v, ''] : typeof v === 'string' ? [0, v] : [v.stamp, v.text];
    new DataView(m.buffer).setFloat32(number, n, true);
    m.set(clip(t, TEXT_MAX - 1), text);
    return 1;
  }
  /** Une copie : la mémoire du module change à l'image suivante. */
  private pixels(at: number): Uint8Array { return this.bytes.slice(at, at + PIXELS); }

  /* --- L'écran entier --- */
  start(firmware: string): void {
    const at = this.w.name(), b = new TextEncoder().encode(firmware);
    this.bytes.set(b, at); this.bytes[at + b.length] = 0;
    this.w.start();
  }
  set(which: number, value: number): void { this.w.set(which, value); }
  show(now: number, source: Source): void { this.source = source; this.w.show(now); }
  get image(): Uint8Array { return this.pixels(this.w.ram()); }
  get brightness(): number { return this.w.brightness(); }

  /* --- Une vue en cours de dessin --- */
  /** `bare` : l'élément qu'on modifie, montré même si sa condition est fausse. La vue doit être acceptée par viewErrors. */
  build(view: View, firmware: FirmwareId, bare = -1): boolean {
    const w = this.w, known = new Map(FIRMWARES[firmware].entities.map((e) => [e.name, e])), rgb = (c: string | undefined): number => COLORS[c ?? 'white']?.rgb ?? 0;
    w.d_reset();
    let whole = true;
    const str = (s: string): number => { const b = new TextEncoder().encode(s), at = w.d_text(b.length + 1); if (!at) { whole = false; return 0; } this.bytes.set(b, at); this.bytes[at + b.length] = 0; return at; };
    for (const [rank, i] of view.items.entries()) {
      const k = i.scale ?? 1, [sw, sh] = i.size ?? (i.type === ITEM.icon ? [ICON_SIDE * k, ICON_SIDE * k] : [i.width ?? 0, ICON_SIDE * k]), [low, high] = i.range ?? [0, 100], numeric = NUMERIC.has(i.type);
      const n = w.d_item(TYPE[i.type], ALIGN[i.align ?? 'left'], i.at[0], i.at[1], sw, sh, k, rgb(i.color), Number(low), Number(high), columnMs(i), numeric ? str(i.entity ?? '') : 0, i.empty !== undefined ? str(i.empty) : 0);
      if (n < 0) return false;
      if (i.type === ITEM.icon) ICONS[i.icon ?? '']?.forEach((bits, row) => w.d_icon(n, row, bits));
      for (const p of parts(i, (name) => known.get(name)?.unit ?? '')) { const e = p.entity ? known.get(p.entity) : undefined; w.d_part(n, str(p.text), p.entity ? str(p.entity) : 0, e ? KIND_ID[e.kind] : 0, p.precision ?? e?.precision ?? 0); }
      for (const [a, b] of Object.entries(i.words ?? {})) w.d_word(n, str(a), str(b));
      if (rank !== bare) for (const [name, list] of Object.entries(i.when ?? {})) { w.d_when(n, str(name)); for (const v of list) { const r = known.get(name)?.kind === KIND.number ? rangeOf(v) : null; if (r) w.d_range(n, r[0], r[1]); else w.d_is(n, v === MISSING ? 0 : str(v)); } }
      for (const [name, c] of Object.entries(i.color_if ?? {})) w.d_tint(n, str(name), rgb(c));
    }
    return whole;
  }
  draw(now: number, source: Source): Uint8Array | null { this.source = source; const at = this.w.d_draw(now); return at ? this.pixels(at) : null; }
}

interface Part { text: string; entity?: string; precision?: number }
/** Un texte et ses données, comme `parts` de gen_screen.py. */
export function parts(i: Item, unit: (entity: string) => string): Part[] {
  if (i.type === ITEM.entity) {
    const entity = i.entity ?? '', f = i.format === undefined ? null : FORMAT.exec(i.format), after = f ? (f[3] ?? '').replaceAll('%%', '%') : unit(entity) ? ' ' + unit(entity) : '';
    return [{ text: f ? (f[1] ?? '').replaceAll('%%', '%') : '', entity, ...(f ? { precision: Number(f[2] ?? 0) } : {}) }, ...(after ? [{ text: after }] : [])];
  }
  if (i.type !== ITEM.text) return [];
  const pieces = (i.text ?? '').split(/\{([a-z0-9_.]+)\}/), out: Part[] = [];
  for (let k = 0; k < pieces.length; k += 2) { const text = pieces[k] ?? '', entity = pieces[k + 1]; if (entity) out.push({ text, entity }); else if (text) out.push({ text }); }
  return out;
}
function clip(t: string, max: number): Uint8Array { let b = new TextEncoder().encode(t); if (b.length > max) b = new TextEncoder().encode(new TextDecoder().decode(b.slice(0, max)).replace(/�+$/, '')); return b; }
