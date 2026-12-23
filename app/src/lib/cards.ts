/* Le catalogue des cartes, et le fichier d'une carte. `drivers.json` : les capteurs dont le pilote officiel a passé nos
 * essais, leur seul fichier suffit. `cards.json` : toutes les autres, leur nom et leur sorte. */
import catalog from '../../cards.json' with { type: 'json' };
import switches from '../../relays.json' with { type: 'json' };
import guesses from '../../chips.json' with { type: 'json' };
import { clickErrorsOf } from './schema.ts';
import { fold, matches, squash } from './search.ts';
import { parseYaml, scalar } from './yaml.ts';

export { matches };

export const SORT = { measure: 'measure', screen: 'screen', light: 'light', relay: 'relay', motor: 'motor', button: 'button', voltage: 'voltage', sound: 'sound', radio: 'radio', technical: 'technical' } as const;
export type Sort = (typeof SORT)[keyof typeof SORT];
/* Même ordre que le rang écrit dans cards.json. */
const SORTS: Sort[] = [SORT.measure, SORT.screen, SORT.light, SORT.relay, SORT.motor, SORT.button, SORT.voltage, SORT.sound, SORT.radio, SORT.technical];
export const SORT_TEXT: Record<Sort, { many: string; one: string; becomes: string; words: string }> = {
  measure: { many: 'Capteurs', one: 'Capteur', becomes: 'un capteur, avec son historique', words: 'capteur mesure sonde' }, screen: { many: 'Écrans', one: 'Écran', becomes: 'une lampe : marche, arrêt, luminosité', words: 'ecran afficheur' },
  light: { many: 'Lumières', one: 'Lumière', becomes: 'une lumière, avec sa luminosité', words: 'lumiere led lampe eclairage' }, relay: { many: 'Relais', one: 'Relais', becomes: 'un interrupteur', words: 'relais interrupteur commutateur' },
  motor: { many: 'Moteurs', one: 'Moteur', becomes: 'un moteur, avec sa vitesse', words: 'moteur ventilateur vibreur pompe' }, button: { many: 'Boutons', one: 'Bouton', becomes: 'un événement, pour lancer un scénario', words: 'bouton touche clavier molette' },
  voltage: { many: 'Tensions', one: 'Tension', becomes: 'un nombre réglable', words: 'tension alimentation' }, sound: { many: 'Son', one: 'Son', becomes: 'un volume et une lecture', words: 'son audio micro haut-parleur' },
  radio: { many: 'Radio', one: 'Radio', becomes: 'un message reçu', words: 'radio gps bluetooth badge' }, technical: { many: 'Techniques', one: 'Technique', becomes: 'rien directement : elle sert à une autre carte', words: 'memoire horloge' } };
export const BUS_TEXT: Record<string, { name: string; later?: string }> = { i2c: { name: 'I2C' }, spi: { name: 'SPI' }, gpio: { name: 'broches' }, uart: { name: 'série', later: 'liaison série' }, adc: { name: 'analogique', later: 'liaison analogique' }, pwm: { name: 'PWM' }, '1w': { name: '1-Wire', later: 'liaison 1-Wire' } };

export interface Driver { slug: string; name: string; mpn: string; path: string; bus: string; address?: number; read: { call: string; outputs: string[] }[] }
export interface Catalog { repo: string; commit: string; drivers: Driver[] }
/** Une commande du pilote officiel, et un relais : comment le fermer, comment l'ouvrir (tools/index_relays.py). */
export interface Order { call: string; args?: string[] }
export interface RelayDriver { path: string; bus: string; address?: number; pins: Record<string, { role: string; initial: string }>; write: { on: Order; off: Order }[] }
export interface Card { slug: string; name: string; mpn: string; bus: string; sort: Sort; path: string; driver?: Driver; relay?: RelayDriver; done: boolean; search: string; own: string }

/** Son seul fichier suffit : la page sait le préparer. */
export const ready = (c: Card): boolean => Boolean(c.driver ?? c.relay);

/* Les noms de MikroE sont en anglais ; on cherche en français. */
const FRENCH: [RegExp, string][] = [
  [/therm|temp/i, 'temperature thermometre chaleur'], [/hum|hygro|sht|htu|hdc/i, 'humidite hygrometrie'], [/baro|press|altitude/i, 'pression barometre'], [/ambient|light|lux/i, 'lumiere luminosite eclairement'], [/\buv/i, 'uv ultraviolet'], [/co ?2/i, 'co2 dioxyde de carbone air'],
  [/air|gas|voc|smoke|ozone|no2|\bco\b/i, 'air gaz fumee qualite'], [/colou?r/i, 'couleur'], [/prox|distance|rang|lidar|ultrasonic/i, 'proximite distance presence'], [/current|ammeter/i, 'courant intensite amperemetre'], [/volt|adc/i, 'tension'], [/power|energy|watt/i, 'puissance energie'],
  [/accel|gyro|imu|dof/i, 'mouvement acceleration gyroscope'], [/compass|magnet|hall/i, 'boussole aimant magnetique'], [/angle|inclino|rotary/i, 'angle inclinaison rotation'], [/weight|load ?cell|force/i, 'poids force balance'], [/water|moisture|soil|level|liquid/i, 'eau humidite sol niveau'],
  [/heart|ecg|pulse|spo2/i, 'coeur sante pouls'], [/batt|charger/i, 'pile batterie chargeur'], [/fan/i, 'ventilateur'], [/motor|stepper|servo/i, 'moteur'], [/pir|motion|presence/i, 'mouvement presence detecteur'], [/gps|gnss/i, 'gps position'], [/clock|rtc/i, 'horloge heure'], [/key|touch/i, 'touche tactile clavier'], [/relay/i, 'relais'], [/display|oled|lcd|ink|seg\b/i, 'ecran afficheur'], [/\bled|rgb/i, 'lumiere led'], [/button|switch/i, 'bouton']];
/** `own` : ce que dit son nom. Le reste de `search` vient de sa sorte, moins précise : ces cartes-là passent après. */
const searchable = (name: string, mpn: string): string => [fold(name), squash(name), fold(mpn), squash(mpn), ...FRENCH.filter(([re]) => re.test(name)).map(([, w]) => w)].join(' ');

export function allCards(known: Catalog, done: ReadonlySet<string>): Card[] {
  const sensors = new Map(known.drivers.map((d) => [d.mpn, d]));
  const make = (slug: string, name: string, mpn: string, bus: string, sort: Sort): Card => { const driver = sensors.get(mpn), relay = (switches.relays as unknown as Record<string, RelayDriver | undefined>)[mpn], s = driver ? SORT.measure : sort; return { slug, name, mpn, bus: driver?.bus ?? bus, sort: s, path: driver?.path ?? relay?.path ?? `clicks/${slug}/lib_${slug}`, ...(driver ? { driver } : relay ? { relay } : {}), done: done.has(mpn), own: searchable(name, mpn), search: `${searchable(name, mpn)} ${SORT_TEXT[s].words}` }; };
  const cards = (catalog.cards as [string, string, string, string, number][]).map(([slug, name, mpn, bus, rank]) => make(slug, name, mpn, bus, SORTS[rank] ?? SORT.technical)), seen = new Set(cards.map((c) => c.mpn));
  return [...cards, ...known.drivers.filter((d) => !seen.has(d.mpn)).map((d) => make(d.slug, d.name, d.mpn, d.bus, SORT.measure))].sort((a, b) => Number(b.done) - Number(a.done) || a.name.localeCompare(b.name, 'fr', { numeric: true }));
}

/* --- Les mesures d'un capteur --- */
export interface Klass { unit: string; fr: string; en: string; digits: number; demo: [number, number, number]; icon: string; match: RegExp }
export const CLASS: Record<string, Klass> = {
  temperature: { unit: '°C', fr: 'Température', en: 'Temperature', digits: 1, demo: [-10, 45, 21.4], icon: 'M10 14V5a2 2 0 1 1 4 0v9a4 4 0 1 1-4 0', match: /temp|(^|_)t_(amb|obj)|tdie|^tj$/ },
  humidity: { unit: '%', fr: 'Humidité', en: 'Humidity', digits: 0, demo: [0, 100, 47], icon: 'M12 3s6 6.5 6 11a6 6 0 0 1-12 0c0-4.5 6-11 6-11', match: /hum/ },
  pressure: { unit: 'hPa', fr: 'Pression', en: 'Pressure', digits: 0, demo: [950, 1050, 1013], icon: 'M4 15a8 8 0 1 1 16 0M12 15l3-5', match: /press/ },
  illuminance: { unit: 'lx', fr: 'Luminosité', en: 'Illuminance', digits: 0, demo: [0, 100_000, 412], icon: 'M12 8a4 4 0 1 0 0 8 4 4 0 0 0 0-8M12 2v2M12 20v2M2 12h2M20 12h2M5 5l1.5 1.5M17.5 17.5L19 19M5 19l1.5-1.5M17.5 6.5L19 5', match: /lux|light|als|^get_ambient$/ },
  carbon_dioxide: { unit: 'ppm', fr: 'CO₂', en: 'CO₂', digits: 0, demo: [400, 2500, 780], icon: 'M4 14a4 4 0 0 1 4-4 5 5 0 0 1 9.5 1A3.5 3.5 0 0 1 17 18H8a4 4 0 0 1-4-4', match: /co2/ } };
export const PLAIN: Klass = { unit: '', fr: 'Autre', en: 'Other', digits: 2, demo: [0, 10, 3.3], icon: 'M3 12h4l3-7 4 14 3-7h4', match: /$^/ };
export const klass = (cls: string): Klass => CLASS[cls] ?? PLAIN;
export interface Measure { call: string; name: string; cls: string; fr: string; en: string; digits: number; value: number }
const classOf = (output: string): string => Object.keys(CLASS).find((c) => CLASS[c]?.match.test(output)) ?? '';
const pretty = (s: string): string => { const t = s.replace(/^(get|read|calculate|calc)_/, '').replaceAll('_', ' '); return t.charAt(0).toUpperCase() + t.slice(1); };
export function measuresOf(d: Driver): Measure[] {
  const seen: Record<string, number> = {};
  return d.read.flatMap((r) => r.outputs.map((o) => {
    const cls = classOf(o), key = cls || o, n = seen[key] = (seen[key] ?? 0) + 1, k = klass(cls), base = (cls || o.toLowerCase().replace(/[^a-z0-9_]/g, '_').replace(/^[^a-z]+/, 'm_')).slice(0, 20);
    return { call: r.call, name: n > 1 ? `${base}_${n}` : base, cls, fr: (cls ? k.fr : pretty(o)) + (n > 1 ? ` ${n}` : ''), en: (cls ? k.en : pretty(o)) + (n > 1 ? ` ${n}` : ''), digits: k.digits, value: k.demo[2] };
  }));
}

/** Changer ce que mesure une valeur : son identifiant suit, le nom écrit par l'utilisateur reste. */
export function retype(all: Measure[], m: Measure, cls: string): void {
  const was = klass(m.cls), k = klass(cls), others = new Set(all.filter((x) => x !== m).map((x) => x.name)), base = cls || 'value';
  const auto = (now: string, before: string): boolean => !now.trim() || now.replace(/ \d+$/, '') === before;
  if (cls && (auto(m.fr, was.fr) || !m.cls)) m.fr = k.fr;
  if (cls && (auto(m.en, was.en) || !m.cls)) m.en = k.en;
  let name = base; for (let n = 2; others.has(name); n++) name = `${base}_${n}`;
  Object.assign(m, { cls, name, digits: k.digits, value: k.demo[2] });
}

/* --- Son fichier --- */
export const RAIL = { low: '3v3', high: '5v' } as const;
export type Rail = (typeof RAIL)[keyof typeof RAIL];
/** `guessed` : la puce vient du catalogue de TME (tools/index_chips.py), personne ne l'a encore vérifiée. `voltage` : la tension
 * vient de là aussi ; sinon, c'est notre valeur par défaut. */
export interface Details { maker: string; chip: string; rail: Rail; ma: number; period: number; tested: string; guessed: boolean; voltage: boolean }
export const NEW_DETAILS: Details = { maker: '', chip: '', rail: RAIL.low, ma: 5, period: 60, tested: '', guessed: false, voltage: false };
/** Une bobine de 5 V tire autour de 75 mA, et la plupart de ces cartes en portent deux : un plafond de départ, à vérifier. */
const RELAY_MA = 160;
export function detailsOf(c: Card): Details {
  const base = c.relay ? { ...NEW_DETAILS, rail: RAIL.high, ma: RELAY_MA } : NEW_DETAILS;
  const g = (guesses as Record<string, { maker: string; chip: string; rail?: string } | undefined>)[c.mpn];
  return g ? { ...base, maker: g.maker, chip: g.chip, rail: g.rail === RAIL.high ? RAIL.high : g.rail ? RAIL.low : base.rail, guessed: true, voltage: g.rail !== undefined } : { ...base };
}
/** Ce que la Super donne au mikroBUS (boards/isno-super.json, mikrobus_link) : calculé, pas mesuré. */
export const BUDGET = { '3v3': 250, '5v': 450 } as const;
const LABEL_BYTES = 47;   /* LABEL_MAX de gen_click.py */
const slugged = (s: string): string => fold(s).replace(/[^a-z0-9]/g, '');
export const clickId = (c: Card): string => `${c.slug.replaceAll('_', '-')}-click`;

/** Un relais tel qu'on le nomme ; `on` : l'interrupteur d'essai de la page. */
export interface Switch { name: string; fr: string; en: string; on: boolean }
export const switchesOf = (c: Card): Switch[] => (c.relay?.write ?? []).map((_, i, all) => ({ name: `relay_${i + 1}`, fr: all.length > 1 ? `Relais ${i + 1}` : 'Relais', en: all.length > 1 ? `Relay ${i + 1}` : 'Relay', on: false }));

const label = (x: { fr: string; en: string }): string => `label: { fr: ${scalar(x.fr.trim())}, en: ${scalar(x.en.trim())} }`;
const order = (o: Order): string => `{ call: ${o.call}${o.args ? `, args: [${o.args.map((a) => scalar(a)).join(', ')}]` : ''} }`;
/** Le fichier de la carte : ses mesures, ou ses relais. */
export function clickText(c: Card, known: Catalog, m: Measure[], d: Details, relays: Switch[] = []): string {
  const calls = new Map<string, string[]>(); for (const x of m) calls.set(x.call, [...(calls.get(x.call) ?? []), x.name]);
  const address = c.driver?.address ?? c.relay?.address, bus = address !== undefined ? `i2c, address: 0x${address.toString(16).toUpperCase().padStart(2, '0')}` : c.relay?.bus ?? c.bus, pins = Object.entries(c.relay?.pins ?? {});
  const does = c.relay ? ['  write:', ...relays.flatMap((x, i) => { const w = c.relay?.write[i]; return w ? [`    - sets: ${x.name}`, `      on: ${order(w.on)}`, `      off: ${order(w.off)}`] : []; })]
    : ['  read:', ...[...calls].map(([call, names]) => `    - { call: ${call}, gives: [${names.join(', ')}] }`)];
  return [`id: ${clickId(c)}`, `name: ${JSON.stringify(c.name)}`, `mpn: ${c.mpn}`, 'driver:', '  version: 1.0.0', `  repo: ${known.repo}`, `  path: ${c.path}`, `  commit: ${known.commit}`, ...does,
    'chips:', `  - { compatible: ${JSON.stringify(`${slugged(d.maker)},${slugged(d.chip)}`)}, bus: ${bus} }${d.guessed ? '   # proposée d\'après le catalogue de TME : puce et tension à vérifier' : ''}`,
    ...(pins.length ? ['pins:', ...pins.map(([pin, x]) => `  ${pin}: { role: ${x.role}, initial: ${x.initial} }`)] : []), `power: { rail: ${d.rail}, max_ma: ${d.ma} }`, ...(c.relay ? [] : [`period_s: ${d.period}`]),
    ...(d.tested.trim() ? [`tested_on: ${JSON.stringify(d.tested.trim())}`] : []), 'provides:',
    ...(c.relay ? relays.map((x) => `  - { name: ${x.name}, kind: switch, ${label(x)} }`) : m.map((x) => `  - { name: ${x.name}, kind: number, ${x.cls ? `class: ${x.cls}, ` : ''}precision: ${x.digits}, ${label(x)} }`))].join('\n') + '\n';
}
/** Ce qui manque, dit simplement ; puis les schémas du dépôt, pour ne rien laisser passer. */
export function clickProblems(c: Card, known: Catalog, m: Measure[], d: Details, relays: Switch[] = []): string[] {
  const named = [...m, ...relays], thing = c.relay ? 'd\'un relais' : 'd\'une mesure';
  const bytes = (s: string): number => new TextEncoder().encode(s.trim()).length, out: string[] = [];
  const lacks = [!slugged(d.maker) && 'le fabricant', !slugged(d.chip) && (c.relay ? 'la référence' : 'le nom')].filter(Boolean);
  if (lacks.length) out.push(`${lacks.join(' et ')} ${c.relay ? 'du composant' : 'de la puce'}`);
  if (named.some((x) => !x.fr.trim() || !x.en.trim())) out.push(`le nom ${thing}`);
  if (named.some((x) => bytes(x.fr) > LABEL_BYTES || bytes(x.en) > LABEL_BYTES)) out.push(`un nom plus court ${thing}`);
  if (d.ma > BUDGET[d.rail]) out.push('un courant que la Super peut donner');
  if (out.length) return out;
  try { return clickErrorsOf(parseHex(clickText(c, known, m, d, relays))); } catch (e) { return [String(e)]; }
}
/* « 0x10 » se lit pareil des deux côtés, mais notre lecteur refuse par prudence ce qui commence comme un nombre bizarre. */
const parseHex = (t: string) => parseYaml(t.replace(/address: (0x[0-9A-F]+)/, (_, h: string) => `address: ${parseInt(h, 16)}`)).value;
