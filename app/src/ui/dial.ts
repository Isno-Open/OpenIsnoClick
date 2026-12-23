/* Le cadran : des secteurs, une poignée à tirer (souris, doigt ou clavier), un disque au centre. */
const VIEW = 400, C = 200, R = 158, FROM = -150, SWEEP = 300;
const at = (a: number, r: number): [number, number] => [C + r * Math.sin(a * Math.PI / 180), C - r * Math.cos(a * Math.PI / 180)];
const arc = (a: number, b: number, r = R): string => { const [x, y] = at(a, r), [u, v] = at(Math.max(b, a + 0.01), r); return `M${x} ${y}A${r} ${r} 0 ${b - a > 180 ? 1 : 0} 1 ${u} ${v}`; };
export const esc = (s: string): string => s.replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c] ?? c);
export interface Sector { share: number; color: string; label: string }
export interface Dial { sectors: Sector[]; selected: number; text: string; name: string; big: string; unit: string; icon: string; note: string; move(share: number): void; select(i: number): void }

export function mountDial(host: HTMLElement, describe: () => Dial): () => void {
  let held = false;
  const layout = (n: number): { gap: number; span: number } => { const gap = n > 1 ? 12 : 0; return { gap, span: (SWEEP - gap * (n - 1)) / n }; }, start = (i: number, n: number): number => { const { gap, span } = layout(n); return FROM + i * (span + gap); };
  function draw(): void {
    const d = describe(), n = d.sectors.length, { span } = layout(n), s = d.sectors[d.selected] ?? d.sectors[0]; if (!s) return;
    const knob = start(d.selected, n) + span * s.share, [kx, ky] = at(knob, R), focused = host.contains(document.activeElement);
    host.innerHTML = `<svg class="dial" viewBox="0 0 ${VIEW} ${VIEW}" role="group" aria-label="Valeurs d'exemple" style="--p:${s.color}">`
      + d.sectors.map((x, i) => `<path class="track" d="${arc(start(i, n), start(i, n) + span)}"/><g class="sector${i === d.selected ? ' sel' : ''}" data-i="${i}" style="--p:${x.color}"><path class="hit" d="${arc(start(i, n), start(i, n) + span)}"/><path class="arc" d="${arc(start(i, n), start(i, n) + span * x.share)}"/></g>`).join('')
      + `<circle class="disc" cx="${C}" cy="${C}" r="104"/><path d="${d.icon}" transform="translate(${C - 15} ${C - 82}) scale(1.25)" fill="none" stroke="var(--p)" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>`
      + `<text x="${C}" y="${C - 34}" class="name">${esc([...(d.name || 'Sans nom')].slice(0, 24).join(''))}</text><text x="${C}" y="${C + 4}" class="big" style="font-size:${d.big.length > 6 ? 30 : 40}px">${esc(d.big)}<tspan dx="4" class="unit">${esc(d.unit)}</tspan></text><text x="${C}" y="${C + 44}" class="ha">Home Assistant</text><text x="${C}" y="${C + 68}" class="mut">${esc(d.note)}</text>`
      + `<g class="handle" role="slider" tabindex="0" aria-label="${esc(d.name)}" aria-valuetext="${esc(d.text)}" aria-valuemin="0" aria-valuemax="100" aria-valuenow="${Math.round(s.share * 100)}"><circle class="grab" cx="${kx}" cy="${ky}" r="24"/><circle class="knob" cx="${kx}" cy="${ky}" r="11"/></g></svg>`;
    if (focused) host.querySelector<SVGGElement>('.handle')?.focus({ preventScroll: true });
  }
  const set = (share: number): void => { describe().move(Math.min(1, Math.max(0, share))); draw(); };
  host.onpointerdown = (e) => { const t = e.target as Element, i = t.closest<SVGGElement>('.sector')?.dataset.i; if (t.closest('.handle')) { held = true; host.setPointerCapture(e.pointerId); host.querySelector<SVGGElement>('.handle')?.focus({ preventScroll: true }); e.preventDefault(); } else if (i !== undefined) describe().select(Number(i)); };
  host.onpointermove = (e) => { if (!held) return; const b = host.querySelector('svg')?.getBoundingClientRect(); if (!b) return; const d = describe(), n = d.sectors.length, { span } = layout(n), from = start(d.selected, n); let a = Math.atan2(e.clientX - b.left - b.width / 2, b.top + b.height / 2 - e.clientY) * 180 / Math.PI; if (a < from - 90) a += 360; if (a > from + span + 90) a -= 360; set((a - from) / span); };
  host.onpointerup = host.onpointercancel = () => { held = false; };
  host.onkeydown = (e) => { const step = ({ ArrowUp: 0.01, ArrowRight: 0.01, ArrowDown: -0.01, ArrowLeft: -0.01, PageUp: 0.1, PageDown: -0.1 } as Record<string, number>)[e.key]; if (!step || !(e.target as Element).closest('.handle')) return; e.preventDefault(); const d = describe(); set((d.sectors[d.selected]?.share ?? 0) + step); };
  draw(); return draw;
}

/* La carte à l'échelle : les broches qu'elle emploie s'allument. Même dessin dans la liste et en grand. */
const LEFT = ['AN', 'RST', 'CS', 'SCK', 'MISO', 'MOSI', '3V3', 'GND'], RIGHT = ['PWM', 'INT', 'RX', 'TX', 'SCL', 'SDA', '5V', 'GND'], HEIGHT = 28.6;
const PINS: Record<string, string[]> = { i2c: ['SCL', 'SDA'], spi: ['CS', 'SCK', 'MISO', 'MOSI'], uart: ['RX', 'TX'], adc: ['AN'], pwm: ['PWM'], gpio: ['INT', 'RST'], '1w': ['INT'] };
export function board(bus: string, rail: string, names: boolean): string {
  const on = new Set(['GND', rail === '5v' ? '5V' : '3V3', ...(PINS[bus] ?? [])]), top = HEIGHT - 24.5;
  const pin = (n: string, i: number, x: number, a: string, tx: number): string => `<circle cx="${x}" cy="${top + i * 2.54}" r="${names ? 0.85 : 1.05}" fill="${on.has(n) ? 'var(--gold)' : 'var(--pcb-edge)'}"/>${names ? `<text x="${tx}" y="${top + i * 2.54 + 0.6}" style="font:600 1.6px var(--font-mono);text-anchor:${a};fill:${on.has(n) ? '#fff' : 'var(--pcb-off)'}">${n}</text>` : ''}`;
  return `<svg viewBox="-.5 -.5 26.4 29.6" aria-hidden="true"><path d="M0 0H25.4V${HEIGHT}H3L0 ${HEIGHT - 3}Z" fill="var(--pcb)" stroke="var(--pcb-edge)" stroke-width=".35"/><rect x="9.2" y="${top + 5.5}" width="7" height="7" rx=".6" fill="#0b1424"/>${LEFT.map((n, i) => pin(n, i, 1.7, 'start', 3.1)).join('')}${RIGHT.map((n, i) => pin(n, i, 23.7, 'end', 22.3)).join('')}</svg>`;
}
