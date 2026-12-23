import { execFileSync } from 'node:child_process';
import { mkdtempSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { expect, test } from 'vitest';
import drivers from '../drivers.json' with { type: 'json' };
import catalog from '../cards.json' with { type: 'json' };
import { allCards, clickId, clickProblems, clickText, detailsOf, matches, measuresOf, NEW_DETAILS, retype, switchesOf, type Card, type Catalog, type Measure } from '../src/lib/cards.ts';

const known = drivers as Catalog, all = allCards(known, new Set(['MIKROE-3444'])), ready = all.filter((c) => c.driver), filled = { ...NEW_DETAILS, maker: 'STMicro electronics', chip: 'HTS-221' };
/* Le vrai contrôle du dépôt, sur les fichiers que la page écrit. */
const CHECK = `import sys; sys.path.insert(0, sys.argv[1]); import gen_click as g, pathlib
voc = g.vocabulary(); bad = []
for p in sorted(pathlib.Path(sys.argv[2]).glob("*.yaml")):
    try: g.load_click(p, voc)
    except g.Refused as r: bad.append(str(r))
print("\\n".join(bad))`;
const refused = (files: [string, string][]): string => { const d = mkdtempSync(join(tmpdir(), 'clicks-')); for (const [n, t] of files) writeFileSync(join(d, `${n}.yaml`), t); return execFileSync('python3', ['-B', '-c', CHECK, new URL('../../tools', import.meta.url).pathname, d], { encoding: 'utf8' }).trim(); };

test('le fichier de chaque carte prête est accepté par le dépôt', () => {
  expect(ready.length).toBeGreaterThan(160);
  for (const c of ready) expect(clickProblems(c, known, measuresOf(c.driver!), filled), c.name).toEqual([]);
  expect(refused(ready.map((c) => [clickId(c), clickText(c, known, measuresOf(c.driver!), filled)]))).toBe('');
});
test('des noms tordus : la page et le dépôt sont d\'accord', () => {
  const c = ready.find((x) => /^Temp Hum Click/.test(x.name)) as Card;
  for (const fr of ['É'.repeat(24), 'É'.repeat(23), 'a: b', '"', '123', 'null', '2026-12-23', '# x', '{', ' x ', '']) { const m = measuresOf(c.driver!); m[0]!.fr = fr; const ok = !clickProblems(c, known, m, filled).length; if (fr.trim()) expect(refused([[clickId(c), clickText(c, known, m, filled)]]) === '', fr).toBe(ok); else expect(ok).toBe(false); }
  expect(clickProblems(c, known, measuresOf(c.driver!), NEW_DETAILS)[0]).toContain('puce'); expect(clickProblems(c, known, measuresOf(c.driver!), { ...filled, ma: 400 })[0]).toContain('courant');
});
test('on cherche en français, avec ou sans accents ni espaces', () => {
  const names = (q: string): string[] => all.filter((c) => matches(c, q)).map((c) => c.name);
  for (const q of ['température', 'temperature', 'humidité', 'baromètre', 'relais', 'lumières', 'CO2', 'temp hum 4', 'MIKROE-3444', 'mikroe3444']) expect(names(q).length, q).toBeGreaterThan(0);
  expect(names('MIKROE-3444')).toEqual(['Ambient 6 Click']); expect(names('zzzz')).toEqual([]); expect(names('température humidité').length).toBeLessThan(names('température').length);
  expect(all[0]?.name).toBe('Ambient 6 Click');
});

test('changer ce que mesure une valeur : son identifiant suit, sans doublon, et le nom choisi reste', () => {
  const m = measuresOf({ slug: 'x', name: 'X', mpn: 'MIKROE-1', path: 'p', bus: 'i2c', read: [{ call: 'a', outputs: ['humidity'] }, { call: 'b', outputs: ['temperature'] }] }), [a, b] = m as [Measure, Measure];
  retype(m, a, 'temperature'); expect(a.name).toBe('temperature_2'); expect(a.fr).toBe('Température');
  b.fr = 'Cave'; retype(m, b, 'humidity'); expect(b).toMatchObject({ name: 'humidity', fr: 'Cave', en: 'Humidity' });
  retype(m, a, ''); expect(a.name).toBe('value');
});
test('le catalogue et la liste des capteurs viennent de la même version de MikroE', () => { expect(catalog.commit).toBe(drivers.commit); expect(catalog.cards.length).toBeGreaterThan(1500); });
test('la puce proposée suffit : presque toutes les cartes prêtes sont acceptées telles quelles', () => {
  const full = ready.filter((c) => detailsOf(c).maker);
  expect(full.length).toBeGreaterThan(ready.length * 0.85);
  for (const c of full) expect(clickProblems(c, known, measuresOf(c.driver!), detailsOf(c)), c.name).toEqual([]);
  expect(refused(full.map((c) => [clickId(c), clickText(c, known, measuresOf(c.driver!), detailsOf(c))]))).toBe('');
  const sample = full[0] as Card, text = (guessed: boolean): string => clickText(sample, known, measuresOf(sample.driver!), { ...detailsOf(sample), guessed });
  expect(text(true)).toContain('à vérifier'); expect(text(false)).not.toContain('à vérifier');
});
test('aucune puce sans bus n\'est proposée avec l\'adresse d\'une autre', () => {
  for (const n of ['Hall Current 3', 'Hall Current 4', 'Hall Current 6', 'Hall Current 16', 'Diff Press', 'UVC', 'CO 2', 'One Shot']) { const c = ready.find((x) => x.name === `${n} Click`) as Card; expect(c, n).toBeDefined(); expect(detailsOf(c).chip, n).toBe(''); }
});
test('les cartes dont le nom répond à la recherche passent devant leur sorte', () => {
  const own = all.filter((c) => matches({ search: c.own }, 'relais')).map((c) => c.name); expect(own.length).toBeGreaterThan(3); expect(own.every((n) => /relay/i.test(n)), own.join()).toBe(true);
});
test('chaque relais : son fichier est accepté par le dépôt, tout seul', () => {
  const switches = all.filter((c) => c.relay); expect(switches.length).toBeGreaterThan(8); const names = switches.map((c) => c.name); expect(names).toContain('Relay 2 Click');
  /* Leur circuit I2C ferme les relais un instant au démarrage. */
  for (const n of ['Relay 5 Click', 'Relay 6 Click', 'Relay 7 Click']) expect(names).not.toContain(n);
  for (const c of switches) { expect(c.driver).toBeUndefined(); expect(switchesOf(c).length).toBe(c.relay?.write.length); expect(clickProblems(c, known, [], { ...detailsOf(c), maker: 'a', chip: 'b' }, switchesOf(c)), c.name).toEqual([]); }
  expect(refused(switches.map((c) => [clickId(c), clickText(c, known, [], { ...detailsOf(c), maker: 'a', chip: 'b' }, switchesOf(c))]))).toBe('');
  const one = switches[0] as Card, blank = switchesOf(one); blank[0]!.fr = ' '; expect(clickProblems(one, known, [], { ...detailsOf(one), maker: 'a', chip: 'b' }, blank)[0]).toContain('relais');
});
