/* La page où l'on ajoute une carte : la liste, puis la carte choisie. L'adresse garde la carte : elle se partage, et le
 * bouton retour du navigateur revient à la liste. */
import type { Photos } from './lib/photos.ts';
import { cards } from './ui/cards.ts';
import { $ } from './ui/dom.ts';

const PREFIX = '#carte-';
const done = new Set(($('click-app').dataset.done ?? '').split(',').filter(Boolean));
const given = (name: 'photos' | 'shop'): unknown => JSON.parse($('click-app').dataset[name] ?? '{}');   /* écrit par ClickAdd.astro */
const open = cards({ done, photos: given('photos') as Photos, shop: given('shop') as Record<string, string> }, (slug) => { location.hash = PREFIX + slug; });
function route(): void {
  const found = location.hash.startsWith(PREFIX) && open(location.hash.slice(PREFIX.length));   /* un nom court : lettres, chiffres, « _ », jamais encodé */
  $('v-integrer').hidden = !found; $('v-cartes').hidden = found; $('home').hidden = found;
}
let place = 0;   /* où l'on était dans la liste, pour y revenir */
addEventListener('scroll', () => { if (!$('v-cartes').hidden) place = scrollY; }, { passive: true });
addEventListener('hashchange', () => { const back = place; route(); if ($('v-cartes').hidden) $('click-app').scrollIntoView({ block: 'start' }); else scrollTo({ top: back, behavior: 'instant' }); }); route();
