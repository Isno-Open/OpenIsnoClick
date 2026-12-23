/* La page : ses onglets, et ce qui vit dans chacun. */
import wasmUrl from './generated/screen.wasm?url';
import { Engine } from './lib/engine.ts';
import { cards } from './ui/cards.ts';
import { demo } from './ui/demo.ts';
import { design } from './ui/design.ts';
import { $ } from './ui/dom.ts';

const TABS = ['demo', 'concevoir', 'cartes', 'integrer'] as const;
/* Les Click déjà intégrées : leur référence, dans l'en-tête de clicks/*.yaml, écrite par la page (data-done). */
const done = new Set(($('click-app').dataset.done ?? '').split(',').filter(Boolean));

function route(): void {
  const wanted = location.hash.slice(1), tab = (TABS as readonly string[]).includes(wanted) ? wanted : TABS[0];
  for (const t of TABS) $(`v-${t}`).hidden = t !== tab;
  document.querySelectorAll('.click-app .nav a').forEach((a) => { if (a.getAttribute('href') === `#${tab}`) a.setAttribute('aria-current', 'page'); else a.removeAttribute('aria-current'); });
}
addEventListener('hashchange', () => { route(); $('click-app').scrollIntoView({ block: 'start' }); }); route();
cards(done, (tab) => { location.hash = tab; });
const failed = (id: string): void => { $(id).textContent = 'Cette partie demande un navigateur récent.'; };
const bytes = fetch(wasmUrl).then((r) => { if (!r.ok) throw new Error(`écran : ${r.status}`); return r.arrayBuffer(); });
bytes.then((b) => Engine.load(b)).then(demo).catch((e: unknown) => { console.error(e); failed('oled-state'); });
bytes.then((b) => Engine.load(b)).then(design).catch((e: unknown) => { console.error(e); failed('pen-state'); });
