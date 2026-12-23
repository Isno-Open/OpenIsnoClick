import { expect, test } from 'vitest';
import cases from './verdicts.json' with { type: 'json' };
import { currentViews, judge, rangeOf } from '../src/lib/rules.ts';
import { FIRMWARES, type FirmwareId } from '../src/lib/types.ts';

/* Ce que la page refuse exprès alors que le dépôt l'accepterait : un texte que deux lecteurs YAML comprendraient autrement. */
const STRICTER = /est ambigu|ne sont pas acceptés ici|commence par « ! »|caractère invisible/, LONE_DASH = /text: -, /;

test('la page et le dépôt rendent le même verdict', () => {
  const wrong = cases.map((c) => ({ ...c, got: judge(c.text, c.firmware as FirmwareId).errors })).filter((c) => (c.got.length === 0) !== c.ok && !(c.ok && (c.got.some((m) => STRICTER.test(m)) || LONE_DASH.test(c.text))));
  expect(wrong.slice(0, 12).map((c) => `${c.ok ? 'REFUSÉ À TORT' : 'ACCEPTÉ À TORT'} ${c.text}\n   ${c.got.join(' | ')}`)).toEqual([]);
  expect(cases.length).toBeGreaterThan(800);
  expect(cases.filter((c) => c.ok).length).toBeGreaterThan(100);
});
test('les vues actuelles sont acceptées telles quelles', () => {
  for (const fw of Object.keys(FIRMWARES) as FirmwareId[]) for (const [name, text] of Object.entries(FIRMWARES[fw].screens)) expect(judge(text, fw).errors, name).toEqual([]);
  expect(currentViews('openprofalux').length).toBeGreaterThan(2);
});
test('les bornes d\'une comparaison', () => {
  const holds = (t: string, v: number): boolean => { const r = rangeOf(t); return r !== null && Math.fround(v) >= r[0] && Math.fround(v) <= r[1]; };
  expect([holds('> 22', 22), holds('> 22', 22.1), holds('< -3.5', -3.5), holds('< -3.5', -4), holds('18..22', 18), holds('18..22', 22.1), holds('> 0', 0), holds('> 0', 1e-30)]).toEqual([false, true, false, true, true, false, false, true]);
  for (const odd of ['22', '> ', '9..3', '> 1e5', `> ${'9'.repeat(40)}`]) expect(rangeOf(odd), odd).toBeNull();
});
