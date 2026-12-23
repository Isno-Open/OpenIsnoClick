/* La liste des cartes prises en charge : elle arrive entière du serveur, on ne fait ici que la chercher et la filtrer. */
import { matches } from './lib/search.ts';
import { $ } from './ui/dom.ts';

const PAGE = 24;
const cards = [...$('supported').children].filter((c) => c.id !== 'yours') as HTMLElement[], chips = [...$('sorts').querySelectorAll<HTMLButtonElement>('button')], input = $<HTMLInputElement>('find');
let shown = PAGE;
const pressed = (b: HTMLButtonElement): boolean => b.getAttribute('aria-pressed') === 'true';

function show(): void {
  const q = input.value.trim(), sort = chips.find((b) => b.dataset.sort !== undefined && pressed(b))?.dataset.sort, tested = chips.some((b) => b.dataset.tested !== undefined && pressed(b));
  const hit = cards.filter((c) => (!q || matches({ search: c.dataset.search ?? '' }, q)) && (!sort || c.dataset.sort === sort) && (!tested || c.dataset.tested !== undefined)), page = new Set(hit.slice(0, shown));
  for (const c of cards) c.hidden = !page.has(c);
  $('found').textContent = `${hit.length} carte${hit.length > 1 ? 's' : ''}${hit.length < cards.length ? ` sur ${cards.length}` : ''}`;
  $('rest').hidden = hit.length <= shown; $('none').hidden = hit.length > 0;
}
for (const b of chips) b.addEventListener('click', () => {
  const on = !pressed(b);
  if (b.dataset.sort !== undefined) for (const x of chips) if (x.dataset.sort !== undefined) x.setAttribute('aria-pressed', 'false');
  b.setAttribute('aria-pressed', String(on)); shown = PAGE; show();
});
input.addEventListener('input', () => { shown = PAGE; show(); });
$('rest').addEventListener('click', () => { const next = shown; shown += PAGE; show(); cards.filter((c) => !c.hidden)[next]?.querySelector('a')?.focus(); });
show();
