/* Les cartes : les trouver, voir ce qu'elles donneront, proposer leur fichier. */
import drivers from '../../drivers.json' with { type: 'json' };
import { allCards, BUDGET, BUS_TEXT, CLASS, clickId, clickProblems, clickText, detailsOf, klass, matches, measuresOf, RAIL, retype, SORT_TEXT, type Card, type Catalog, type Details, type Measure, type Sort } from '../lib/cards.ts';
import { photoOf, type Photos } from '../lib/photos.ts';
import { newFile, newIssue, REPO } from '../lib/github.ts';
import { $, chip, copy, COPY_REFUSED, el, field, fill, focusOn, fold, group, link } from './dom.ts';
import { board, mountDial } from './dial.ts';

const PAGE = 48, COLORS = ['var(--c0)', 'var(--c1)', 'var(--c4)', 'var(--c5)', 'var(--c6)', 'var(--c3)', 'var(--c2)', 'var(--c7)'];
const READY = 'ready', PERIODS = [[10, '10 s'], [30, '30 s'], [60, '1 min'], [300, '5 min']] as const;
const known = drivers as Catalog;
const short = (c: Card): string => c.name.replace(/ Click$/, '');
const number = (v: number, digits: number): string => v.toLocaleString('fr-FR', { minimumFractionDigits: digits, maximumFractionDigits: digits });

/** Rend de quoi ouvrir une carte par son nom court ; faux si elle n'existe pas. */
export interface Site { done: ReadonlySet<string>; photos: Photos; shop: Readonly<Record<string, string>> }
export function cards({ done, photos, shop }: Site, go: (slug: string) => void): (slug: string) => boolean {
  const all = allCards(known, done), sold = (c: Card): HTMLElement | undefined => { const href = shop[c.mpn]; return href ? el('a', { className: 'sold', href, textContent: 'Disponible dans la boutique' }) : undefined; };
  const picture = (c: Card): HTMLElement => { const src = photoOf(photos, c.mpn), frame = el('span', { className: 'photo' }); if (src) frame.append(el('img', { src, alt: '', width: 1200, height: 900, loading: 'lazy' })); else { const d = el('span', { className: 'drawn' }); d.innerHTML = board(c.bus, '3v3', false); frame.append(d); } return frame; };
  let sort: Sort | typeof READY | '' = '', shown = PAGE;

  function filters(): void {
    const one = (k: Sort | typeof READY, t: string): HTMLElement => chip(t, sort === k, () => { sort = sort === k ? '' : k; shown = PAGE; filters(); list(); }, k);
    fill($('filters'), one(READY, 'Prêtes en un fichier'), ...(Object.keys(SORT_TEXT) as Sort[]).map((k) => one(k, SORT_TEXT[k].many)));
  }
  function list(): void {
    const q = $<HTMLInputElement>('q').value.trim(), hit = all.filter((c) => (!q || matches(c, q)) && (!sort || (sort === READY ? Boolean(c.driver) : c.sort === sort)));
    if (q) hit.sort((a, b) => Number(matches({ search: b.own }, q)) - Number(matches({ search: a.own }, q)));
    $('count').textContent = hit.length ? `${number(hit.length, 0)} carte${hit.length > 1 ? 's' : ''} sur ${number(all.length, 0)}` : 'Aucune carte ne correspond. Essayez sa référence, par exemple MIKROE-3444.';
    $('more').hidden = hit.length <= shown;
    fill($('tiles'), ...hit.slice(0, shown).map((c) => 
      el('li', {}, el('button', { type: 'button', className: 'tile', k: c.mpn + c.slug, onclick: () => go(c.slug) }, picture(c), el('span', {}, el('b', { textContent: short(c) }), el('small', { textContent: c.mpn }), el('span', { className: 'kind', textContent: SORT_TEXT[c.sort].one }), (c.done || c.driver) && el('span', { className: 'badge', textContent: c.done ? 'intégrée' : 'prête' }))), sold(c))));
  }

  /* --- Une carte --- */
  let card = all[0] as Card, measures: Measure[] = [], details: Details = detailsOf(card), open: number | 'chip' | 'test' | null = 0, look: 'values' | 'board' | 'file' = 'values', redial = (): void => undefined;
  const hue = (i: number): string => COLORS[i % COLORS.length] ?? 'var(--accent)', valueOf = (m: Measure): string => `${number(m.value, m.digits)} ${klass(m.cls).unit}`.trim(), peek = (m: Measure): string => `${m.fr || 'Sans nom'} · ${valueOf(m)}`;
  function show(c: Card): void {
    card = c; measures = c.driver ? measuresOf(c.driver) : []; details = detailsOf(c); open = 0; look = c.driver ? 'values' : 'board';
    $('t-shop').replaceChildren(...[sold(c)].filter((x) => x !== undefined)); const bus = BUS_TEXT[c.bus]; $('t-name').textContent = c.name; $('t-sub').textContent = [c.mpn, c.driver?.address !== undefined ? `I2C, adresse 0x${c.driver.address.toString(16).toUpperCase()}` : bus?.name ?? c.bus, 'pilote officiel de MikroE'].join(' · ');
    render();
  }
  function render(): void { left(); right(); bar(); }
  const text = (): string => clickText(card, known, measures, details);
  function left(): void {
    fill($('modes'), ...(card.driver ? ([['values', 'Aperçu'], ['board', 'Carte'], ...(card.done ? [] : [['file', 'Fichier']] as const)] as const) : ([['board', 'Carte']] as const)).map(([k, t]) => chip(t, look === k, () => { look = k; render(); }, k)));
    const host = $('dial'), hint = $('dial-hint'); host.onpointerdown = host.onpointermove = host.onkeydown = null; redial = () => undefined;
    if (look === 'file') { host.replaceChildren(el('pre', { tabIndex: 0, textContent: `# clicks/${clickId(card)}.yaml\n${text()}` })); hint.textContent = 'Il se remplit tout seul.'; return; }
    if (look === 'board') { host.innerHTML = board(card.bus, details.rail, true); if (photoOf(photos, card.mpn)) host.prepend(picture(card)); hint.textContent = 'En jaune, les broches que cette carte emploie.'; return; }
    redial = mountDial(host, () => {
      const sel = typeof open === 'number' ? Math.min(open, measures.length - 1) : 0, m = measures[sel] as Measure, k = klass(m.cls), share = (x: Measure): number => { const [lo, hi] = klass(x.cls).demo; return Math.min(1, Math.max(0, (x.value - lo) / (hi - lo))); };
      return { selected: sel, sectors: measures.map((x, i) => ({ share: share(x), color: hue(i), label: x.fr })), name: m.fr, big: number(m.value, m.digits), unit: k.unit, text: valueOf(m), icon: k.icon, note: card.done ? '' : details.period === 60 ? 'une fois par minute' : `toutes les ${details.period < 60 ? `${details.period} s` : `${details.period / 60} min`}`,
        move: (s) => { m.value = k.demo[0] + (k.demo[1] - k.demo[0]) * s; right(); }, select: (i) => { open = i; render(); } };
    });
    hint.textContent = measures.length > 1 ? 'Tirez la poignée, ou touchez une autre mesure.' : 'Tirez la poignée pour faire varier la mesure.';
  }
  /** La personne a confirmé ou corrigé la puce : plus rien ne dit « à vérifier ». */
  const settle = (): void => { if (details.guessed) { details.guessed = false; render(); } };
  const soft = (): void => { redial(); bar(); };
  function right(): void {
    const toggle = (k: typeof open) => (): void => { open = open === k ? null : k; if (typeof open === 'number' && card.driver) look = 'values'; if (open === 'chip') look = 'board'; render(); };
    const input = (k: string, v: string, go: (v: string) => void, placeholder = '', max = 47): HTMLInputElement => el('input', { className: 'in', type: 'text', value: v, placeholder, maxLength: max, autocomplete: 'off', k, oninput: (e) => { go((e.target as HTMLInputElement).value); soft(); } });
    if (!card.driver || card.done) {
      const s = SORT_TEXT[card.sort], later = BUS_TEXT[card.bus]?.later;
      fill($('items'), el('div', { className: 'panel' }, el('h2', { textContent: 'Dans Home Assistant' }), el('p', { textContent: `Cette carte ${card.done ? 'devient' : 'deviendrait'} ${s.becomes}.` })), el('div', { className: 'panel' }, el('h2', { textContent: card.done ? 'Déjà intégrée' : 'Ce qu\'il reste à faire' }), el('p', { textContent: card.done ? 'Carte éteinte, posez-la sur le mikroBUS, puis rallumez. Elle se choisit dans l\'interface de votre boîtier : Système, Carte sur le mikroBUS. Si vous ne voyez pas ce réglage, votre version ne gère pas encore les cartes Click : il arrive avec les prochaines versions stables.' : later ? `Votre boîtier ne gère pas encore la ${later}. Dites-nous ce que vous aimeriez en faire : c'est ce qui décide des suivantes.` : 'Cette page ne sait pas encore préparer son fichier. Dites-nous ce que vous aimeriez en faire, quelqu\'un pourra prendre la suite.' }), !card.done && !later && el('p', {}, 'Un relais, une lampe ou une sortie se décrit aussi à la main, sans code : ', el('a', { href: `${REPO}/blob/main/CONTRIBUTING.md`, target: '_blank', rel: 'noopener', textContent: 'voir le guide' }), '.')));
      return;
    }
    const step = details.ma >= 20 ? 10 : details.ma >= 5 ? 5 : 1, down = details.ma > 20 ? 10 : details.ma > 5 ? 5 : 1, max = BUDGET[details.rail], named = details.maker.trim() && details.chip.trim();
    fill($('items'), ...measures.map((m, i) => fold({ k: `m.${i}`, tag: `Mesure ${i + 1}`, color: hue(i), peek: peek(m), open: open === i, toggle: toggle(i), body: () => [
      group('Ce qu\'elle mesure', el('div', { className: 'chips' }, ...Object.entries(CLASS).map(([c, k]) => chip(k.fr, m.cls === c, () => { retype(measures, m, c); render(); }, `m.${i}.${c}`)), chip('Autre', !m.cls, () => { retype(measures, m, ''); render(); }, `m.${i}.other`))),
      el('div', { className: 'two' }, field('Nom en français', input(`m.${i}.fr`, m.fr, (v) => { m.fr = v; })), field('Nom en anglais', input(`m.${i}.en`, m.en, (v) => { m.en = v; }))),
      group('Décimales', el('div', { className: 'chips' }, ...[0, 1, 2, 3].map((n) => chip(String(n), m.digits === n, () => { m.digits = n; render(); }, `m.${i}.d${n}`)))),
      !m.cls && el('p', { className: 'hint', textContent: 'Sans classe, Home Assistant ne connaît pas l\'unité : précisez-la dans le nom.' }), el('code', { textContent: `Lu par ${m.call}` })] })),
      fold({ k: 'chip', tag: 'Puce', peek: named ? `${details.maker} ${details.chip} · ${details.rail === RAIL.high ? '5 V' : '3,3 V'} · ${details.ma} mA${details.guessed ? ' · à vérifier' : ''}` : 'À remplir', todo: !named, open: open === 'chip', toggle: toggle('chip'), body: () => [
        el('p', { className: 'hint', textContent: details.guessed ? 'Rempli d\'après le catalogue de TME. Vérifiez la puce et la tension sur votre carte, et le courant dans la fiche de la puce.' : 'Le nom de la puce est écrit dessus, ou sur la page de la carte chez MikroE. Le courant est dans la fiche de la puce.' }),
        details.guessed && el('button', { type: 'button', className: 'chip', textContent: 'C\'est vérifié', k: 'sure', onclick: () => { settle(); focusOn($('items'), 'maker'); } }),
        el('div', { className: 'two' }, field('Fabricant', input('maker', details.maker, (v) => { details.maker = v; settle(); }, 'Sensirion', 40)), field('Puce', input('chipname', details.chip, (v) => { details.chip = v; settle(); }, 'SHT40', 40))),
        el('div', { className: 'two' }, group('Alimentation', el('div', { className: 'chips' }, chip('3,3 V', details.rail === RAIL.low, () => { details.rail = RAIL.low; render(); }, 'rail3'), chip('5 V', details.rail === RAIL.high, () => { details.rail = RAIL.high; render(); }, 'rail5'))), group('Courant maximal', el('div', { className: 'stepper' }, el('button', { type: 'button', className: 'step', textContent: '−', k: 'ma-', aria: { label: 'Baisser le courant' }, onclick: () => { details.ma = Math.max(1, details.ma - down); render(); } }), el('output', { textContent: `${details.ma} mA` }), el('button', { type: 'button', className: 'step', textContent: '+', k: 'ma+', aria: { label: 'Augmenter le courant' }, onclick: () => { details.ma = Math.min(500, details.ma + step); render(); } })))),
        el('p', { className: details.ma > max ? 'hint todo' : 'hint', textContent: `La Super peut donner ${max} mA en ${details.rail === RAIL.high ? '5 V' : '3,3 V'} (calculé, pas mesuré).` }),
        group('Une lecture toutes les', el('div', { className: 'chips' }, ...PERIODS.map(([v, t]) => chip(t, details.period === v, () => { details.period = v; render(); }, `p${v}`))))] }),
      fold({ k: 'test', tag: 'Essai', peek: details.tested.trim() || 'Pas encore essayée', open: open === 'test', toggle: toggle('test'), body: () => [field('Sur quelle carte l\'avez-vous essayée ?', input('tested', details.tested, (v) => { details.tested = v; }, 'Super v1.1', 60)), el('p', { className: 'hint', textContent: 'Laissez vide sinon : c\'est accepté, et la publication le dit.' })] }));
  }
  let paste = '';
  function bar(): void {
    const s = $('state'), send = $<HTMLAnchorElement>('send'), fileButton = $('file'); fileButton.hidden = !card.driver || card.done; paste = '';
    if (card.done) { s.textContent = 'Déjà intégrée, rien à proposer'; s.className = 'state good'; send.textContent = 'Proposer la carte'; link(send, null); return; }
    if (!card.driver) { s.textContent = 'La demande s\'ouvre déjà rédigée, à vous de la compléter'; s.className = 'state'; send.textContent = 'Préparer la demande'; link(send, newIssue(short(card), `Carte : ${card.name} (${card.mpn})\nPilote officiel de MikroE : ${card.path}\nLiaison : ${BUS_TEXT[card.bus]?.name ?? card.bus}\n\nCe que j'aimerais en faire :\n`).url); return; }
    const l = clickProblems(card, known, measures, details), p = l.length ? null : newFile('clicks', `${clickId(card)}.yaml`, text()); if (p?.paste) paste = text();
    s.textContent = l.length ? `Il manque ${l.slice(0, 3).join(' et ')}` : p?.paste ? 'Prête. Le bouton copie le fichier, collez-le sur GitHub' : details.guessed ? 'Prête. Vérifiez la puce et la tension avant de proposer' : 'Prête : GitHub s\'ouvre avec le fichier déjà rempli'; s.className = l.length ? 'state todo' : 'state good'; send.textContent = 'Proposer la carte'; link(send, p?.url ?? null);
  }
  $('file').addEventListener('click', () => { look = look === 'file' ? 'values' : 'file'; render(); });
  $('send').addEventListener('click', () => { if (paste) void copy(paste, null).then((ok) => { if (!ok) { look = 'file'; render(); $('state').textContent = COPY_REFUSED; $('state').className = 'state todo'; } }); });
  $('q').addEventListener('input', () => { shown = PAGE; list(); });
  $('more').addEventListener('click', () => { const next = shown; shown += PAGE; list(); $('tiles').querySelectorAll<HTMLElement>('.tile')[next]?.focus(); });
  filters(); list();
  let now: Card | undefined;   /* revenir à la même carte garde ce qu'on y a écrit */
  return (slug) => { const c = all.find((x) => x.slug === slug); if (c && c !== now) show(now = c); return Boolean(c); };
}
