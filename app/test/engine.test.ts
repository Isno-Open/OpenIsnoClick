/* Le moteur dans la page : chaque vue du dépôt, construite ici, donne les mêmes points que dans le vrai pilote. */
import { readFileSync } from 'node:fs';
import { expect, test } from 'vitest';
import { Engine } from '../src/lib/engine.ts';
import { currentViews, isAlways } from '../src/lib/rules.ts';
import { exampleSource, newWorld } from '../src/lib/sample.ts';
import { FIRMWARES, type FirmwareId, type View } from '../src/lib/types.ts';

const engine = await Engine.load(readFileSync(new URL('../src/generated/screen.wasm', import.meta.url)));
const lit = (b: Uint8Array | null): number => b ? b.reduce((n, v) => n + (v ? 1 : 0), 0) : 0;

test('la vue du reste du temps : mêmes points que le pilote entier', () => {
  for (const fw of Object.keys(FIRMWARES) as FirmwareId[]) {
    const world = newWorld(fw), view = currentViews(fw).find((v) => v.show?.some(isAlways)) as View;
    engine.start(fw); expect(engine.build(view, fw)).toBe(true);
    let draft: Uint8Array | null = null;
    for (let now = 1000; now < 40_000; now += 500) { const src = (n: string) => world.value(n, now); engine.show(now, src); draft = engine.draw(now, src); }
    expect(lit(draft)).toBeGreaterThan(500); expect(draft).toEqual(engine.image);
  }
});
test('chaque donnée déclarée s\'affiche', () => {
  for (const fw of Object.keys(FIRMWARES) as FirmwareId[]) for (const e of FIRMWARES[fw].entities) {
    engine.build({ screen: 'a', size: [96, 96], items: [{ type: 'entity', entity: e.name, at: [0, 0], empty: ' ' }] }, fw);
    expect(lit(engine.draw(1000, exampleSource(fw, newWorld(fw), () => 1000))), e.name).toBeGreaterThan(0);
  }
});
test('une condition cache, sauf l\'élément qu\'on modifie', () => {
  const view: View = { screen: 'a', size: [96, 96], items: [{ type: 'box', at: [0, 0], size: [9, 9], when: { 'stove.room_temp': ['> 30'] } }] }, src = exampleSource('openxtraflame', newWorld('openxtraflame'), () => 0);
  engine.build(view, 'openxtraflame'); expect(lit(engine.draw(0, src))).toBe(0); engine.build(view, 'openxtraflame', 0); expect(lit(engine.draw(0, src))).toBeGreaterThan(0);
  view.items[0]!.when = { 'stove.room_temp': ['> 10'] }; engine.build(view, 'openxtraflame'); expect(lit(engine.draw(0, src))).toBeGreaterThan(0);
});
test('une vue trop grande le dit, sans rien casser', () => {
  const items = Array.from({ length: 70 }, () => ({ type: 'box' as const, at: [0, 0] as [number, number], size: [1, 1] as [number, number] }));
  expect(engine.build({ screen: 'a', size: [96, 96], items }, 'openprofalux')).toBe(false); expect(engine.build({ screen: 'a', size: [96, 96], items: items.slice(0, 40) }, 'openprofalux')).toBe(true);
});
