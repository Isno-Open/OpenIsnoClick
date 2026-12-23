/* Les Click déjà intégrées, lues dans clicks/ à la construction de la page : la liste ne s'écrit nulle part ailleurs. */
import { parse } from 'yaml';

interface ClickFile { name: string; mpn: string; chips: { bus: string }[]; power: { rail: string }; provides?: { label: { fr: string } }[]; display?: { width: number; height: number }; tested_on?: string }
export interface Integrated { name: string; mpn: string; bus: string; rail: string; gives: string[]; screen: string; tested: string }

export function integrated(): Integrated[] {
  const files = import.meta.glob<string>('../../clicks/*.yaml', { query: '?raw', import: 'default', eager: true });
  return Object.values(files).map((t) => parse(t) as ClickFile).map((c) => ({ name: c.name, mpn: c.mpn, bus: c.chips[0]?.bus ?? '', rail: c.power.rail, gives: (c.provides ?? []).map((p) => p.label.fr), screen: c.display ? `${c.display.width} x ${c.display.height}` : '', tested: c.tested_on ?? '' }));
}
