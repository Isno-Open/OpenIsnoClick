/* Les Click déjà intégrées, lues dans clicks/ quand la page se construit : la liste ne s'écrit nulle part ailleurs. */
import { parse } from 'yaml';
import { allCards, SORT, type Catalog, type Sort } from './lib/cards.ts';
import drivers from '../drivers.json' with { type: 'json' };

interface ClickFile { id: string; name: string; mpn: string; chips: { bus: string }[]; power: { rail: string }; provides?: { label: { fr: string } }[]; display?: { width: number; height: number }; tested_on?: string }
/** `slug` : son adresse. `search` : ce que la recherche regarde, en français. */
export interface Integrated { slug: string; name: string; mpn: string; sort: Sort; bus: string; rail: string; gives: string[]; screen: string; tested: string; search: string }

const files = import.meta.glob<string>('../../clicks/*.yaml', { query: '?raw', import: 'default', eager: true });
const known = new Map(allCards(drivers as Catalog, new Set()).map((c) => [c.mpn, c]));
const list: Integrated[] = Object.values(files).map((t) => parse(t) as ClickFile).map((c) => {
  const card = known.get(c.mpn), gives = (c.provides ?? []).map((p) => p.label.fr);
  return { slug: c.id.replace(/-click$/, ''), name: c.name, mpn: c.mpn, sort: card?.sort ?? SORT.technical, bus: c.chips[0]?.bus ?? '', rail: c.power.rail, gives, screen: c.display ? `${c.display.width} x ${c.display.height}` : '', tested: c.tested_on ?? '', search: card?.search ?? '' };
}).sort((a, b) => a.name.localeCompare(b.name, 'fr', { numeric: true }));
export const integrated = (): readonly Integrated[] => list;
