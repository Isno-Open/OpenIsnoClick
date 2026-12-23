/* De quoi construire la page sans bibliothèque, et sans perdre le clavier : ce qui est reconstruit retrouve son curseur. */
type Props<K extends keyof HTMLElementTagNameMap> = Partial<Omit<HTMLElementTagNameMap[K], 'style' | 'children' | 'dataset'>> & { style?: string; aria?: Record<string, string | boolean>; k?: string };
export type Child = Node | string | false | null | undefined;

export function el<K extends keyof HTMLElementTagNameMap>(tag: K, props: Props<K> = {}, ...kids: Child[]): HTMLElementTagNameMap[K] {
  const { style, aria, k, ...rest } = props, n = Object.assign(document.createElement(tag), rest);
  if (style) n.setAttribute('style', style);
  if (k) n.dataset.k = k;
  for (const [a, v] of Object.entries(aria ?? {})) n.setAttribute(`aria-${a}`, String(v));
  n.append(...kids.filter((c): c is Node | string => Boolean(c)));
  return n;
}
export function $<T extends Element = HTMLElement>(id: string): T { const n = document.getElementById(id); if (!n) throw new Error(`#${id} absent de la page`); return n as unknown as T; }

/** Remplace le contenu. Le contrôle qui avait le curseur le garde : il se reconnaît à sa clef `k`. */
export function fill(host: Element, ...kids: Child[]): void {
  const active = document.activeElement, k = active instanceof HTMLElement && host.contains(active) ? active.dataset.k : undefined;
  const at = active instanceof HTMLInputElement && active.type === 'text' ? active.selectionStart : null;
  host.replaceChildren(...kids.filter((c): c is Node | string => Boolean(c)));
  if (!k) return;
  const again = [...host.querySelectorAll<HTMLElement>('[data-k]')].find((n) => n.dataset.k === k);
  again?.focus({ preventScroll: true });
  if (again instanceof HTMLInputElement && at !== null) again.setSelectionRange(at, at);
}
/** Après un retrait : le clavier va au premier contrôle qui existe encore. */
export function focusOn(host: Element, ...keys: string[]): void { const all = [...host.querySelectorAll<HTMLElement>('[data-k]')]; for (const k of keys) { const n = all.find((x) => x.dataset.k === k); if (n) { n.focus({ preventScroll: true }); return; } } }
export const COPY_REFUSED = 'Votre navigateur a refusé la copie : copiez le fichier à la main, puis collez-le sur GitHub';
export const chip = (text: string, on: boolean, go: () => void, k: string, small = false): HTMLButtonElement => el('button', { type: 'button', className: small ? 'chip small' : 'chip', textContent: text, onclick: go, aria: { pressed: on }, k });
export const button = (text: string, go: () => void, k: string): HTMLButtonElement => el('button', { type: 'button', className: 'btn', textContent: text, onclick: go, k });
export const field = (label: string, input: HTMLElement): HTMLElement => el('label', { className: 'f' }, el('span', { textContent: label }), input);
export const group = (label: string, ...kids: Child[]): HTMLElement => el('div', { className: 'f', role: 'group', aria: { label } }, el('span', { textContent: label }), ...kids);

export interface Fold { k: string; tag?: string; color?: string; peek: string; todo?: boolean; open: boolean; toggle(): void; body(): Child[] }
/** Une fiche qui se déplie. */
export function fold(f: Fold): HTMLElement {
  return el('div', { className: f.open ? 'item open' : 'item', ...(f.color ? { style: `--p:${f.color}` } : {}) },
    el('button', { type: 'button', className: 'head', onclick: f.toggle, aria: { expanded: f.open }, k: f.k }, f.tag !== undefined && el('span', { className: 'tag', textContent: f.tag }), el('span', { className: f.todo ? 'peek todo' : 'peek', textContent: f.peek }), el('i', { className: 'chev' })),
    f.open && el('div', { className: 'body' }, ...f.body()));
}
/** Un lien qui a l'air d'un bouton ; sans adresse, il est éteint, et le clavier passe. */
export function link(a: HTMLAnchorElement, url: string | null): void { if (url) { a.href = url; a.removeAttribute('aria-disabled'); } else { a.removeAttribute('href'); a.setAttribute('aria-disabled', 'true'); } }
/** Faux si le navigateur a refusé : l'appelant le dit. */
export async function copy(text: string, from: HTMLButtonElement | null, fallback?: HTMLTextAreaElement): Promise<boolean> {
  const say = (t: string): void => { if (!from) return; const was = from.dataset.was ?? from.textContent ?? ''; from.dataset.was = was; from.textContent = t; setTimeout(() => { from.textContent = was; }, 2000); };
  try { await navigator.clipboard.writeText(text); say('Copié'); return true; } catch { fallback?.select(); say('Sélectionné'); return false; }
}
export function paint(canvas: HTMLCanvasElement, rgb565: Uint8Array): void {
  const c = canvas.getContext('2d'); if (!c) return;
  const image = c.createImageData(canvas.width, canvas.height);
  for (let i = 0; i < canvas.width * canvas.height; i++) { const v = (rgb565[2 * i] ?? 0) << 8 | (rgb565[2 * i + 1] ?? 0); image.data.set([(v >> 11) * 255 / 31, (v >> 5 & 63) * 255 / 63, (v & 31) * 255 / 31, 255], 4 * i); }
  c.putImageData(image, 0, 0);
}
export const visible = (id: string): boolean => !$(id).hidden && !document.hidden;
