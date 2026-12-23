/* La page où l'on ajoute une carte : la liste, puis la carte choisie. L'adresse garde la carte : elle se partage, et le
 * bouton retour du navigateur revient à la liste. */
import { cards } from './ui/cards.ts';
import { $ } from './ui/dom.ts';

const PREFIX = '#carte-';
const done = new Set(($('click-app').dataset.done ?? '').split(',').filter(Boolean));
const open = cards(done, (slug) => { location.hash = PREFIX + slug; });
function route(): void {
  const found = location.hash.startsWith(PREFIX) && open(decodeURIComponent(location.hash.slice(PREFIX.length)));
  $('v-integrer').hidden = !found; $('v-cartes').hidden = found; $('home').hidden = found;
}
addEventListener('hashchange', () => { route(); $('click-app').scrollIntoView({ block: 'start' }); }); route();
