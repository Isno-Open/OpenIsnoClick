import { expect, test } from 'vitest';
import cases from './verdicts.json' with { type: 'json' };
import { applyEdit, viewText } from '../src/lib/edit.ts';
import { newFile, URL_MAX } from '../src/lib/github.ts';
import { judge } from '../src/lib/rules.ts';
import { FIRMWARES, type FirmwareId, type Item, type View } from '../src/lib/types.ts';
import { parseYaml } from '../src/lib/yaml.ts';

const NETWORK = FIRMWARES.openprofalux.screens.network ?? '', read = (t: string): View => parseYaml(t).value as unknown as View;
const comments = (t: string): string[] => t.split('\n').filter((l) => l.includes('#'));

test('rien de changé : pas un octet', () => {
  for (const f of Object.values(FIRMWARES)) for (const t of Object.values(f.screens)) expect(applyEdit(t, read(t))).toBe(t);
});
test('un champ changé : une seule ligne change, les commentaires restent', () => {
  const v = read(NETWORK); (v.items[1] as Item).color = 'green';
  const out = applyEdit(NETWORK, v), a = NETWORK.split('\n'), b = out.split('\n');
  expect(read(out)).toEqual(v); expect(b.length).toBe(a.length); expect(b.filter((l, i) => l !== a[i]).length).toBe(1); expect(comments(out)).toEqual(comments(NETWORK));
});
test('ajouter, retirer, renommer, changer de moment', () => {
  const v = read(NETWORK); v.items.push({ type: 'text', text: 'A : "b" é', at: [1, 2] }); v.items.splice(2, 1); v.screen = 'my-view'; v.show = [{ priority: 45, when: { 'network.state': ['setup'] } }];
  const out = applyEdit(NETWORK, v); expect(read(out)).toEqual(v); expect(comments(out).length).toBeGreaterThan(1);
  v.show = []; delete v.show; expect(read(applyEdit(out, v))).toEqual(v);
  expect(read(applyEdit(applyEdit(out, v), { ...v, show: [{ priority: 3 }] })).show).toEqual([{ priority: 3 }]);
});
/* Chaque vue du dépôt, et les mêmes écrites autrement : un geste ne coûte jamais un commentaire. */
const UNUSUAL = `# le début
screen: odd   # son nom

size: [96, 96]
show: [{ priority: 45, when: { stove.state: [work] } }]
items:   # la liste
  # le premier
  - type: text   # sa sorte
    text: "A"
    # sa place
    at: [0, 0]
  - { type: box, at: [0, 20],   # une ligne coupée
      size: [9, 9], color: red }

  # le dernier
  - type: entity
    entity: stove.power
    at: [4, 40]
# la fin
`;
const GESTURES: ((i: Item) => void)[] = [(i) => { i.at = [1, 1]; }, (i) => { i.color = 'cyan'; }, (i) => { i.scale = 2; }, (i) => { delete i.color; }, (i) => { i.when = { 'network.address': ['missing'] }; }, (i) => { delete i.when; delete i.align; i.at = [2, 3]; }];
test('un geste ne coûte aucun commentaire', () => {
  const texts = [...Object.values(FIRMWARES).flatMap((f) => Object.values(f.screens)), UNUSUAL, UNUSUAL.trimEnd(), UNUSUAL.replaceAll('\n', '\r\n')];
  for (const t of texts) { const n = read(t).items.length; for (let i = 0; i < n; i++) for (const g of GESTURES) {
    const v = read(t); g(v.items[i] as Item); const out = applyEdit(t, v), want = JSON.parse(JSON.stringify(v)) as View;
    expect(read(out)).toEqual(want); expect(out.split('#').length, out).toBe(t.split('#').length); expect(read(applyEdit(out, v))).toEqual(want);
  } }
}, 30_000);
test('un tiret seul sur sa ligne : retirer un élément garde les commentaires des autres', () => {
  const plain = "# début\nscreen: odd\nsize: [96, 96]\nshow:\n  - priority: 45\nitems:\n  # un\n  -\n    type: text\n    text: A\n    at: [0, 0]\n  # deux\n  -\n    type: text\n    text: B\n    at: [0, 9]\n  # trois\n  -\n    type: text\n    text: C\n    at: [0, 18]\n";
  for (const t of [plain, plain.replaceAll('  -\n', '  -   # mi-temps\n'), plain.replaceAll('  -\n', '  -\n    # - vieux\n')]) for (const [n, lost] of [[0, 'un'], [1, 'deux'], [2, 'trois']] as const) { const v = read(t); v.items.splice(n, 1); const out = applyEdit(t, v); expect(read(out)).toEqual(v); for (const w of ['début', 'un', 'deux', 'trois']) if (w !== lost) expect(out).toContain(`# ${w}`); }
});
test('retirer puis remettre un moment : les autres commentaires restent', () => {
  for (const t of [NETWORK, UNUSUAL]) { const v = read(t), show = v.show; delete v.show; const without = applyEdit(t, v), items = (x: string): number => x.slice(x.indexOf('items:')).split('#').length; expect(items(without)).toBe(items(t)); v.show = show; expect(items(applyEdit(without, v))).toBe(items(t)); expect(read(applyEdit(without, v)).show).toEqual(show); }
});
test('n\'importe quelle vue vers n\'importe quelle autre, sans perte', () => {
  const views = cases.filter((c) => c.ok && judge(c.text, c.firmware as FirmwareId).view).filter((_, n) => n % 5 === 0).map((c) => read(c.text)), texts = Object.values(FIRMWARES).flatMap((f) => Object.values(f.screens));
  for (const v of views) { expect(read(viewText(v))).toEqual(JSON.parse(JSON.stringify(v))); for (const t of texts) expect(read(applyEdit(t, v))).toEqual(JSON.parse(JSON.stringify(v))); }
}, 30_000);
test('ce qu\'on écrit se relit pareil', () => {
  for (const text of ['123', 'null', '2026-12-23', 'a: b', '# x', '{', '-', 'yes', '> 22', '"', '\\', 'É', ' a ', '']) expect(read(viewText({ screen: 'a', size: [96, 96], items: [{ type: 'text', text, at: [0, 0] }] })).items[0]?.text).toBe(text);
  expect(viewText({ screen: '123', size: [96, 96], items: [] })).toContain('screen: "123"');
  expect(viewText({ screen: 'a', size: [96, 96], items: [{ type: 'bar', at: [0, 0], range: [1e-9, 1e21] }] })).not.toMatch(/\de/);
});
test('une erreur de YAML dit sa ligne', () => {
  expect(judge('screen: a\nitems: [', 'openprofalux').errors[0]).toMatch(/^ligne \d+ : /); expect(judge('screen: a\nscreen: b', 'openprofalux').errors[0]).toContain('deux fois');
});
test('une adresse trop longue passe par le presse-papiers', () => {
  const short = newFile('screens/x', 'a.yaml', 'é&#='), long = newFile('screens/x', 'a.yaml', 'x'.repeat(9000));
  expect(new URL(short.url).searchParams.get('value')).toBe('é&#='); expect(short.paste).toBe(false); expect(long.paste).toBe(true); expect(long.url.length).toBeLessThan(URL_MAX);
  expect((['openprofalux', 'openxtraflame'] as FirmwareId[]).length).toBe(2);
});
