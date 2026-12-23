/* De faux firmwares, pour la démonstration et l'aperçu : ils répondent comme les vrais aux données d'entities.yaml. */
import { FIRMWARES, KIND, type Entity, type FirmwareId } from './types.ts';
import type { Value } from './engine.ts';

export interface World { step(ms: number, now: number): void; value(entity: string, now: number): Value; actions: { label: string; go(now: number): void }[] }
const SHUTTER_MS = 12_000, PEAK_MS = 700, NOISE = -96, NEAR = -44;
const clamp = (v: number, a: number, b: number): number => Math.min(b, Math.max(a, v));

function openProfalux(): World {
  type Order = { at: number; action: 'open' | 'close' | 'stop'; origin: 'sent' | 'remote' };
  type Frame = { at: number; band: string; shutter?: string; protocol: string; action: string; button: number; rssi: number };
  const s = { opening: 100, move: 'still', order: undefined as Order | undefined, frame: undefined as Frame | undefined, net: 'connected', peak: {} as Record<string, number> };
  const order = (now: number, action: Order['action'], origin: Order['origin']): void => { s.peak['868'] = now; s.order = { at: now, action, origin }; s.move = action === 'open' && s.opening < 100 ? 'opening' : action === 'close' && s.opening > 0 ? 'closing' : 'still'; };
  const level = (band: number, now: number): number => now - (s.peak[band] ?? -1e9) < PEAK_MS ? NEAR : Math.round(NOISE + 5 * Math.sin(now / 900 + band) + 3 * Math.sin(now / 370 + 2 * band));
  return {
    step(ms) { if (s.move === 'still') return; s.opening = clamp(s.opening + (s.move === 'opening' ? 1 : -1) * ms / SHUTTER_MS * 100, 0, 100); if (s.opening === 0 || s.opening === 100) s.move = 'still'; },
    value(name, now) {
      const o = s.order, f = s.frame, stamp = (at: number): Value => ({ stamp: at / 1000 + 1, text: '11:42' });
      switch (name) {
        case 'radio.433.rssi': return level(433, now); case 'radio.868.rssi': return level(868, now);
        case 'network.state': return s.net; case 'network.host': return 'openprofalux';
        case 'network.address': return s.net === 'connected' ? '192.168.1.42' : s.net === 'setup' ? '192.168.4.1' : undefined;
        case 'order.time': return o && stamp(o.at); case 'order.shutter': return o && 'Chambre'; case 'order.action': return o?.action; case 'order.origin': return o?.origin; case 'order.band': return o && '868';
        case 'order.opening': return o && Math.round(s.opening); case 'order.move': return o && s.move;
        case 'rx.last.time': return f && stamp(f.at); case 'rx.last.band': return f?.band; case 'rx.last.shutter': return f?.shutter; case 'rx.last.protocol': return f?.protocol;
        case 'rx.last.action': return f?.action; case 'rx.last.button': return f?.button; case 'rx.last.rssi': return f?.rssi;
        default: return undefined;
      }
    },
    actions: [
      { label: 'Ouvrir le volet', go: (now) => order(now, 'open', 'sent') }, { label: 'Le fermer', go: (now) => order(now, 'close', 'sent') }, { label: 'Stop', go: (now) => order(now, 'stop', 'sent') },
      { label: 'Appuyer sur la télécommande', go: (now) => { const action = s.opening > 50 ? 'close' : 'open'; order(now, action, 'remote'); s.frame = { at: now, band: '868', shutter: 'Chambre', protocol: 'keeloq', action, button: 2, rssi: NEAR }; } },
      { label: 'Une télécommande inconnue', go: (now) => { s.peak['433'] = now; s.frame = { at: now, band: '433', protocol: 'somfy_rts', action: 'none', button: 4, rssi: -61 }; } },
      { label: 'Couper ou rétablir le Wi-Fi', go: () => { s.net = s.net === 'connected' ? 'searching' : 'connected'; } }, { label: 'Premier démarrage', go: () => { s.net = s.net === 'setup' ? 'connected' : 'setup'; } },
    ],
  };
}

function openXtraflame(): World {
  const s = { online: true, state: 'work', power: 3, setpoint: 21, room: 19.5, smoke: 168, alarm: 0, lit: 0 };
  return {
    step(ms, now) {
      if (s.state === 'ignition' && now > s.lit) s.state = 'work';
      const hot = s.state === 'work' ? 120 + 25 * s.power : s.state === 'ignition' ? 90 : 25, k = 1 - Math.exp(-ms / 6000);
      s.smoke += (hot - s.smoke) * k; s.room += ((s.state === 'work' ? s.setpoint + 0.3 : 17.5) - s.room) * k / 12;
    },
    value(name) {
      if (name === 'network.address') return '192.168.1.43'; if (name === 'stove.name') return 'Salon'; if (name === 'stove.online') return s.online ? 'on' : 'off';
      if (!s.online && name.startsWith('stove.')) return undefined;
      switch (name) {
        case 'stove.state': return s.state; case 'stove.power': return s.power; case 'stove.setpoint': return s.setpoint; case 'stove.room_temp': return s.room; case 'stove.smoke_temp': return s.smoke;
        case 'stove.alarm.active': return s.alarm ? 'on' : 'off'; case 'stove.alarm.code': return s.alarm; default: return undefined;
      }
    },
    actions: [
      { label: 'Allumer', go: (now) => { s.state = 'ignition'; s.alarm = 0; s.lit = now + 4000; } }, { label: 'Éteindre', go: () => { s.state = 'off'; } }, { label: 'Consigne +1°', go: () => { s.setpoint = Math.min(30, s.setpoint + 1); } },
      { label: 'Consigne −1°', go: () => { s.setpoint = Math.max(10, s.setpoint - 1); } }, { label: 'Puissance', go: () => { s.power = s.power % 5 + 1; } },
      { label: 'Une alarme', go: () => { s.alarm = s.alarm ? 0 : 5; s.state = s.alarm ? 'alarm' : 'off'; } }, { label: 'Débrancher le poêle', go: () => { s.online = !s.online; } },
    ],
  };
}
const WORLD = { openprofalux: openProfalux, openxtraflame: openXtraflame } satisfies Record<FirmwareId, () => World>;
/** Ce que chaque firmware fait, dit au visiteur : il cherche son usage, pas un nom de projet. L'ordre est celui de l'affichage. */
export const LABEL: Record<FirmwareId, string> = { openxtraflame: 'Poêle à granulés', openprofalux: 'Volets et radio' };
export const FIRST: FirmwareId = 'openxtraflame';
export const newWorld = (fw: FirmwareId): World => WORLD[fw]();

/* Pour l'aperçu d'une vue : chaque donnée déclarée a un exemple plausible, même quand la démonstration ne la joue pas. */
const BY_CLASS: Record<string, number> = { temperature: 21.5, signal_strength: -58, frequency: 868.35, duration: 86_400, weight: 12.5, monetary: 184, data_size: 61_140, humidity: 47 };
const BY_NAME: Record<string, string> = { 'network.ssid': 'Maison', 'device.version': '0.2.24', 'device.latest_version': '0.2.24', 'rx.last.serial': '0x0001067', 'rx.last.code': '0xA4F1CF73', 'schedule.next.shutter': 'Chambre', 'pellets.empty_time': 'jeudi 18:00' };
export function example(e: Entity, world: World, now: number): Value {
  const v = world.value(e.name, now);
  if (v !== undefined) return v;
  if (e.kind === KIND.enum) return e.words.find((w) => w !== 'none'); if (e.kind === KIND.binary) return 'on'; if (e.kind === KIND.timestamp) return { stamp: 1, text: BY_NAME[e.name] ?? '16:35' };
  if (e.kind === KIND.text) return BY_NAME[e.name] ?? e.label.fr;
  return BY_CLASS[e.class] ?? (e.unit === '%' ? 60 : e.unit === 'h' ? 1234 : 12);
}
/** L'échelle d'une jauge ou d'une courbe, selon ce que la donnée mesure. */
export function scaleOf(e: Entity): [number, number] {
  if (e.unit === '%' || e.class === 'humidity') return [0, 100]; if (e.class === 'signal_strength') return [-110, -30]; if (/smoke/.test(e.name)) return [0, 300]; if (e.class === 'temperature') return [0, 40]; if (/power/.test(e.name)) return [0, 5];
  const max = 10 ** Math.ceil(Math.log10(2 * Math.max(1, Math.abs(BY_CLASS[e.class] ?? 12)))); return [0, max];
}
export const exampleSource = (fw: FirmwareId, world: World, now: () => number) => { const known = new Map(FIRMWARES[fw].entities.map((e) => [e.name, e])); return (name: string): Value => { const e = known.get(name); return e && example(e, world, now()); }; };
