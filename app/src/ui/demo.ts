/* La démonstration : l'écran entier, son vrai pilote, et un faux firmware qu'on fait réagir. */
import { Engine } from '../lib/engine.ts';
import { LABEL, newWorld, type World } from '../lib/sample.ts';
import { FIRMWARES, type FirmwareId } from '../lib/types.ts';
import { $, button, chip, el, fill, paint, visible } from './dom.ts';

const TICK = 500, FULL = 100;
/* Même ordre que oic_setting_t (plugin/display/oic_show.h). */
const SETTINGS = [{ label: 'Luminosité', unit: '%', max: 100 }, { label: 'Atténuer après', unit: 'min', max: 30, never: true }, { label: 'Luminosité atténuée', unit: '%', max: 100 }, { label: 'Éteindre après', unit: 'min', max: 60, never: true }] as const;
const SPEEDS = [[1, 'Temps réel'], [60, 'Une minute par seconde']] as const;
/** L'adresse s'affiche au démarrage (15 s au plus) : on la passe quand on change de boîtier, pas la première fois. */
const SKIP_MS = 16_000;

export function demo(engine: Engine): void {
  let fw: FirmwareId = 'openprofalux', world: World = newWorld(fw), now = 1000, speed = 1, owed = TICK, last = 0;
  const { dim_after, dim, off_after } = FIRMWARES[fw].sleep, settings = [FULL, dim_after, dim, off_after];
  const step = (): void => { now += TICK; world.step(TICK, now); engine.show(now, (n) => world.value(n, now)); };
  function start(next: FirmwareId, skip: boolean): void {
    fw = next; world = newWorld(fw); engine.start(fw); settings.forEach((v, i) => engine.set(i, v));
    for (let t = 0; skip && t < SKIP_MS; t += TICK) step();
    controls(); draw();
  }
  function draw(): void {
    paint($<HTMLCanvasElement>('oled'), engine.image);
    const b = engine.brightness; $('oled').style.filter = b ? `brightness(${(0.3 + 0.7 * b / FULL).toFixed(2)})` : 'brightness(0)';
    $('oled-state').textContent = b ? `Allumé, luminosité ${b} %` : settings[0] === 0 ? 'Éteint par votre réglage de luminosité' : 'En veille : le prochain événement le rallume';
  }
  function controls(): void {
    fill($('demo-firmware'), ...(Object.keys(LABEL) as FirmwareId[]).map((id) => chip(LABEL[id], id === fw, () => start(id, true), id)));
    fill($('demo-actions'), ...world.actions.map((a) => button(a.label, () => a.go(now), a.label)));
    fill($('demo-speed'), ...SPEEDS.map(([v, t]) => chip(t, speed === v, () => { speed = v; controls(); }, t)));
    fill($('demo-settings'), ...SETTINGS.map((s, i) => {
      const out = el('output'), say = (v: number): void => { out.textContent = 'never' in s && v === 0 ? 'jamais' : `${v} ${s.unit}`; };
      say(settings[i] ?? 0);
      return el('label', { className: 'slide' }, el('span', { textContent: s.label }), out, el('input', { type: 'range', min: '0', max: String(s.max), value: String(settings[i]), k: s.label, oninput: (e) => { const v = Number((e.target as HTMLInputElement).value); settings[i] = v; say(v); engine.set(i, v); } }));
    }));
  }
  function frame(real: number): void {
    requestAnimationFrame(frame);
    const due = Math.min(200, real - (last || real)) * speed; last = real;
    if (!visible('essayer')) return;
    owed += due; if (owed < TICK) return;
    while (owed >= TICK) { owed -= TICK; step(); }
    draw();
  }
  start(fw, false); requestAnimationFrame(frame);
}
