/* Les cartes : les trouver, voir ce qu'elles donneront, proposer leur fichier. */
import drivers from '../../drivers.json' with { type: 'json' };
import { allCards, BUDGET, BUS_TEXT, CLASS, clickId, clickProblems, clickText, detailsOf, klass, matches, measuresOf, ready, switchesOf, RAIL, retype, SORT_TEXT, type Card, type Catalog, type Details, type Measure, type Sort, type Switch } from '../lib/cards.ts';
import { photoOf, type Photos } from '../lib/photos.ts';
import { newFile, newIssue, REPO } from '../lib/github.ts';
import { $, chip, copy, COPY_REFUSED, el, field, fill, focusOn, fold, group, link } from './dom.ts';
import { board, mountDial } from './dial.ts';
import { SHOP } from './shop.ts';

const PAGE = 48, COLORS = ['var(--c0)', 'var(--c1)', 'var(--c4)', 'var(--c5)', 'var(--c6)', 'var(--c3)', 'var(--c2)', 'var(--c7)'];
const READY = 'ready', PERIODS = [[10, '10 s'], [30, '30 s'], [60, '1 min'], [300, '5 min']] as const;
const known = drivers as Catalog;
const short = (c: Card): string => c.name.replace(/ Click$/, '');
const number = (v: number, digits: number): string => v.toLocaleString('fr-FR', { minimumFractionDigits: digits, maximumFractionDigits: digits });

/** `done` : les cartes déjà intégrées, et l'adresse de leur page. */
export interface Site { done: Readonly<Record<string, string>>; photos: Photos; shop: Readonly<Record<string, string>> }
/** Rend de quoi ouvrir une carte par son nom court ; faux si elle n'existe pas. */
export function cards({ done, photos, shop }: Site, go: (slug: string) => void): (slug: string) => boolean {
  const all = allCards(known, new Set(Object.keys(done))), sold = (c: Card): HTMLElement | undefined => { const href = shop[c.mpn]; if (!href) return undefined; const a = el('a', { className: SHOP.className, href, title: SHOP.label, aria: { label: SHOP.label } }); a.innerHTML = SHOP.icon; return a; };
  const picture = (c: Card): HTMLElement => { const src = photoOf(photos, c.mpn), frame = el('span', { className: 'photo' }); if (src) frame.append(el('img', { src, alt: '', width: 1200, height: 900, loading: 'lazy' })); else { const d = el('span', { className: 'drawn' }); d.innerHTML = board(c.bus, '3v3', false); frame.append(d); } return frame; };
  let sort: Sort | typeof READY | '' = '', shown = PAGE;

  function filters(): void {
    const one = (k: Sort | typeof READY, t: string): HTMLElement => chip(t, sort === k, () => { sort = sort === k ? '' : k; shown = PAGE; filters(); list(); }, k);
    fill($('filters'), one(READY, 'Prêtes en un fichier'), ...(Object.keys(SORT_TEXT) as Sort[]).map((k) => one(k, SORT_TEXT[k].many)));
  }
  function list(): void {
    const q = $<HTMLInputElement>('q').value.trim(), hit = all.filter((c) => (!q || matches(c, q)) && (!sort || (sort === READY ? ready(c) : c.sort === sort)));
    if (q) hit.sort((a, b) => Number(matches({ search: b.own }, q)) - Number(matches({ search: a.own }, q)));
    $('count').textContent = hit.length ? `${number(hit.length, 0)} carte${hit.length > 1 ? 's' : ''} sur ${number(all.length, 0)}` : 'Aucune carte ne correspond. Essayez sa référence, par exemple MIKROE-3444.';
    $('more').hidden = hit.length <= shown;
    fill($('tiles'), ...hit.slice(0, shown).map((c) => 
      el('li', {}, el('button', { type: 'button', className: 'tile', k: c.mpn + c.slug, onclick: () => { const page = done[c.mpn]; if (page) location.href = page; else go(c.slug); } }, picture(c), el('span', {}, el('b', { textContent: short(c) }), el('small', { textContent: c.mpn }), el('span', { className: 'kind', textContent: SORT_TEXT[c.sort].one }), (c.done || ready(c)) && el('span', { className: 'badge', textContent: c.done ? 'intégrée' : 'prête' }))), sold(c))));
  }

  /* --- Une carte --- */
  let card = all[0] as Card, measures: Measure[] = [], relays: Switch[] = [], details: Details = detailsOf(card), open: number | 'chip' | 'test' | null = 0, look: 'values' | 'board' | 'file' = 'values', redial = (): void => undefined;
  const hue = (i: number): string => COLORS[i % COLORS.length] ?? 'var(--accent)', valueOf = (m: Measure): string => `${number(m.value, m.digits)} ${klass(m.cls).unit}`.trim(), peek = (m: Measure): string => `${m.fr || 'Sans nom'} · ${valueOf(m)}`;
  function show(c: Card): void {
    card = c; measures = c.driver ? measuresOf(c.driver) : []; relays = switchesOf(c); details = detailsOf(c); open = 0; look = ready(c) ? 'values' : 'board';
    $('t-shop').replaceChildren(...[sold(c)].filter((x) => x !== undefined)); const bus = BUS_TEXT[c.bus], address = c.driver?.address ?? c.relay?.address; $('t-name').textContent = c.name; $('t-sub').textContent = [c.mpn, address !== undefined ? `I2C, adresse 0x${address.toString(16).toUpperCase()}` : bus?.name ?? c.bus, 'pilote officiel de MikroE'].join(' · ');
    render();
  }
  function render(): void { left(); right(); bar(); }
  const text = (): string => clickText(card, known, measures, details, relays);
  function left(): void {
    fill($('modes'), ...(ready(card) ? ([['values', 'Aperçu'], ['board', 'Carte'], ...(card.done ? [] : [['file', 'Fichier']] as const)] as const) : ([['board', 'Carte']] as const)).map(([k, t]) => chip(t, look === k, () => { look = k; render(); }, k)));
    const host = $('dial'), hint = $('dial-hint'); host.onpointerdown = host.onpointermove = host.onkeydown = null; redial = () => undefined;
    if (look === 'file') { host.replaceChildren(el('pre', { tabIndex: 0, textContent: `# clicks/${clickId(card)}.yaml\n${text()}` })); hint.textContent = 'Il se remplit tout seul.'; return; }
    if (look === 'board') { host.innerHTML = board(card.bus, details.rail, true); if (photoOf(photos, card.mpn)) host.prepend(picture(card)); hint.textContent = 'En jaune, les broches que cette carte emploie.'; return; }
    if (card.relay) { redial = () => toggles(host); redial(); hint.textContent = 'Appuyez : c\'est ce que vous verrez dans Home Assistant.'; return; }
    redial = mountDial(host, () => {
      const sel = typeof open === 'number' ? Math.min(open, measures.length - 1) : 0, m = measures[sel] as Measure, k = klass(m.cls), share = (x: Measure): number => { const [lo, hi] = klass(x.cls).demo; return Math.min(1, Math.max(0, (x.value - lo) / (hi - lo))); };
      return { selected: sel, sectors: measures.map((x, i) => ({ share: share(x), color: hue(i), label: x.fr })), name: m.fr, big: number(m.value, m.digits), unit: k.unit, text: valueOf(m), icon: k.icon, note: card.done ? '' : details.period === 60 ? 'une fois par minute' : `toutes les ${details.period < 60 ? `${details.period} s` : `${details.period / 60} min`}`,
        move: (s) => { m.value = k.demo[0] + (k.demo[1] - k.demo[0]) * s; right(); }, select: (i) => { open = i; render(); } };
    });
    hint.textContent = measures.length > 1 ? 'Tirez la poignée, ou touchez une autre mesure.' : 'Tirez la poignée pour faire varier la mesure.';
  }
  /** Les relais comme Home Assistant les montre : un interrupteur chacun. */
  function toggles(host: HTMLElement): void {
    fill(host, el('div', { className: 'switches' }, ...relays.map((x, i) => el('button', { type: 'button', className: 'switch', role: 'switch', k: `s.${i}`, aria: { checked: x.on }, onclick: () => { x.on = !x.on; redial(); refresh(); } }, el('span', { textContent: x.fr || 'Sans nom' }), el('i', {})))));
  }
  /* Ce qui résume chaque fiche, et la consigne de la puce : recalculés pendant la frappe, sans toucher aux champs. Le curseur,
   * « annuler » et un accent en cours de frappe restent au navigateur. */
  const named = (): boolean => Boolean(details.maker.trim() && details.chip.trim()), volts = (): string => details.rail === RAIL.high ? '5 V' : '3,3 V';
  const peekOf = (k: string): string => k === 'chip' ? named() ? `${details.maker} ${details.chip} · ${volts()} · ${details.ma} mA${details.guessed ? ' · à vérifier' : ''}` : 'À remplir'
    : k === 'test' ? details.tested.trim() || 'Pas encore essayée' : k.startsWith('r.') ? `${relays[Number(k.slice(2))]?.fr || 'Sans nom'} · ${relays[Number(k.slice(2))]?.on ? 'marche' : 'arrêt'}` : peek(measures[Number(k.slice(2))] as Measure);
  const thing = (): string => card.relay ? 'du relais' : 'de la puce';
  const advice = (): string => details.guessed ? `${card.relay ? 'Composant' : 'Puce'}${details.voltage ? ' et tension remplis' : ' rempli'}${card.relay ? '' : details.voltage ? 'es' : 'e'} d'après le catalogue de TME, à vérifier sur votre carte.${details.voltage ? '' : ` TME ne dit pas la tension : ${volts()} est notre choix par défaut.`} Le courant est dans la fiche ${thing()}.`
    : card.relay ? 'Le relais lui-même, ou le circuit qui le commande si la carte est en I2C. Son nom est écrit dessus, ou sur la page de la carte chez MikroE. Le courant est dans sa fiche.'
    : 'La puce qui répond au boîtier : pour un capteur analogique, c\'est le convertisseur, pas le capteur. Son nom est écrit dessus, ou sur la page de la carte chez MikroE. Le courant est dans sa fiche.';
  function refresh(): void {
    const at = (k: string): HTMLElement | undefined => [...$('items').querySelectorAll<HTMLElement>('[data-k]')].find((n) => n.dataset.k === k);
    for (const k of [...measures.map((_, i) => `m.${i}`), ...relays.map((_, i) => `r.${i}`), 'chip', 'test']) { const p = at(k)?.querySelector('.peek'); if (p) { p.textContent = peekOf(k); p.classList.toggle('todo', k === 'chip' && !named()); } }
    const say = at('chip.advice'), sure = at('sure'); if (say) say.textContent = advice(); if (sure) sure.hidden = !details.guessed;
  }
  /** La personne a confirmé ou corrigé la puce : plus rien ne dit « à vérifier ». */
  const settle = (): void => { details.guessed = false; };
  const soft = (): void => { redial(); bar(); refresh(); };
  function right(): void {
    const toggle = (k: typeof open) => (): void => { open = open === k ? null : k; if (typeof open === 'number') look = 'values'; if (open === 'chip') look = 'board'; render(); };
    const input = (k: string, v: string, go: (v: string) => void, placeholder = '', max = 47): HTMLInputElement => el('input', { className: 'in', type: 'text', value: v, placeholder, maxLength: max, autocomplete: 'off', k, oninput: (e) => { go((e.target as HTMLInputElement).value); soft(); } });
    if (!ready(card) || card.done) {
      const s = SORT_TEXT[card.sort], later = BUS_TEXT[card.bus]?.later;
      fill($('items'), el('div', { className: 'panel' }, el('h2', { textContent: 'Dans Home Assistant' }), el('p', { textContent: `Cette carte ${card.done ? 'devient' : 'deviendrait'} ${s.becomes}.` })), el('div', { className: 'panel' }, el('h2', { textContent: card.done ? 'Déjà intégrée' : 'Ce qu\'il reste à faire' }), card.done ? el('p', {}, el('a', { href: done[card.mpn] ?? '', textContent: 'Sa page dit comment la monter et la choisir' }), '.') : el('p', { textContent: later ? `Votre boîtier ne gère pas encore la ${later}. Dites-nous ce que vous aimeriez en faire : c'est ce qui décide des suivantes.` : 'Cette page ne sait pas encore préparer son fichier. Dites-nous ce que vous aimeriez en faire, quelqu\'un pourra prendre la suite.' }), !card.done && !later && el('p', {}, 'Une lampe ou une sortie se décrit aussi à la main, sans code : ', el('a', { href: `${REPO}/blob/main/CONTRIBUTING.md`, target: '_blank', rel: 'noopener', textContent: 'voir le guide' }), '.')));
      return;
    }
    const step = details.ma >= 20 ? 10 : details.ma >= 5 ? 5 : 1, down = details.ma > 20 ? 10 : details.ma > 5 ? 5 : 1, max = BUDGET[details.rail];
    fill($('items'), ...measures.map((m, i) => fold({ k: `m.${i}`, tag: `Mesure ${i + 1}`, color: hue(i), peek: peekOf(`m.${i}`), open: open === i, toggle: toggle(i), body: () => [
      group('Ce qu\'elle mesure', el('div', { className: 'chips' }, ...Object.entries(CLASS).map(([c, k]) => chip(k.fr, m.cls === c, () => { retype(measures, m, c); render(); }, `m.${i}.${c}`)), chip('Autre', !m.cls, () => { retype(measures, m, ''); render(); }, `m.${i}.other`))),
      el('div', { className: 'two' }, field('Nom en français', input(`m.${i}.fr`, m.fr, (v) => { m.fr = v; })), field('Nom en anglais', input(`m.${i}.en`, m.en, (v) => { m.en = v; }))),
      group('Décimales', el('div', { className: 'chips' }, ...[0, 1, 2, 3].map((n) => chip(String(n), m.digits === n, () => { m.digits = n; render(); }, `m.${i}.d${n}`)))),
      !m.cls && el('p', { className: 'hint', textContent: 'Sans classe, Home Assistant ne connaît pas l\'unité : précisez-la dans le nom.' }), el('code', { textContent: `Lu par ${m.call}` })] })),
      ...relays.map((x, i) => fold({ k: `r.${i}`, tag: relays.length > 1 ? `Relais ${i + 1}` : 'Relais', color: hue(i), peek: peekOf(`r.${i}`), open: open === i, toggle: toggle(i), body: () => [
        el('div', { className: 'two' }, field('Nom en français', input(`r.${i}.fr`, x.fr, (v) => { x.fr = v; }, 'Pompe du jardin')), field('Nom en anglais', input(`r.${i}.en`, x.en, (v) => { x.en = v; }, 'Garden pump'))),
        el('p', { className: 'hint', textContent: 'Il s\'éteint tout seul au démarrage et à l\'arrêt du boîtier. Sur une vraie carte, vérifiez que « marche » ferme bien le contact, sans rien de dangereux branché.' }), el('code', { textContent: `Commandé par ${card.relay?.write[i]?.on.call ?? ''}` })] })),
      fold({ k: 'chip', tag: card.relay ? 'Composant' : 'Puce', peek: peekOf('chip'), todo: !named(), open: open === 'chip', toggle: toggle('chip'), body: () => [
        el('p', { className: 'hint', k: 'chip.advice', textContent: advice() }),
        el('button', { type: 'button', className: 'chip', textContent: 'C\'est vérifié', k: 'sure', hidden: !details.guessed, onclick: () => { settle(); render(); focusOn($('items'), 'maker'); } }),
        el('div', { className: 'two' }, field('Fabricant', input('maker', details.maker, (v) => { details.maker = v; settle(); }, card.relay ? 'Omron' : 'Sensirion', 40)), field(card.relay ? 'Référence' : 'Puce', input('chipname', details.chip, (v) => { details.chip = v; settle(); }, card.relay ? 'G6D-1A' : 'SHT40', 40))),
        el('div', { className: 'two' }, group('Alimentation', el('div', { className: 'chips' }, chip('3,3 V', details.rail === RAIL.low, () => { details.rail = RAIL.low; render(); }, 'rail3'), chip('5 V', details.rail === RAIL.high, () => { details.rail = RAIL.high; render(); }, 'rail5'))), group('Courant maximal', el('div', { className: 'stepper' }, el('button', { type: 'button', className: 'step', textContent: '−', k: 'ma-', aria: { label: 'Baisser le courant' }, onclick: () => { details.ma = Math.max(1, details.ma - down); render(); } }), el('output', { textContent: `${details.ma} mA` }), el('button', { type: 'button', className: 'step', textContent: '+', k: 'ma+', aria: { label: 'Augmenter le courant' }, onclick: () => { details.ma = Math.min(500, details.ma + step); render(); } })))),
        el('p', { className: details.ma > max ? 'hint todo' : 'hint', textContent: `La Super peut donner ${max} mA en ${details.rail === RAIL.high ? '5 V' : '3,3 V'} (calculé, pas mesuré).` }),
        !card.relay && group('Une lecture toutes les', el('div', { className: 'chips' }, ...PERIODS.map(([v, t]) => chip(t, details.period === v, () => { details.period = v; render(); }, `p${v}`))))] }),
      fold({ k: 'test', tag: 'Essai', peek: peekOf('test'), open: open === 'test', toggle: toggle('test'), body: () => [field('Sur quelle carte l\'avez-vous essayée ?', input('tested', details.tested, (v) => { details.tested = v; }, 'Super v1.1', 60)), el('p', { className: 'hint', textContent: 'Laissez vide sinon : c\'est accepté, et la publication le dit.' })] }));
  }
  let paste = '';
  function bar(): void {
    const s = $('state'), send = $<HTMLAnchorElement>('send'), fileButton = $('file'); fileButton.hidden = !ready(card) || card.done; paste = '';
    if (card.done) { s.textContent = 'Déjà intégrée, rien à proposer'; s.className = 'state good'; send.textContent = 'Proposer la carte'; link(send, null); return; }
    if (!ready(card)) { s.textContent = 'La demande s\'ouvre déjà rédigée, à vous de la compléter'; s.className = 'state'; send.textContent = 'Préparer la demande'; link(send, newIssue(short(card), `Carte : ${card.name} (${card.mpn})\nPilote officiel de MikroE : ${card.path}\nLiaison : ${BUS_TEXT[card.bus]?.name ?? card.bus}\n\nCe que j'aimerais en faire :\n`).url); return; }
    const l = clickProblems(card, known, measures, details, relays), p = l.length ? null : newFile('clicks', `${clickId(card)}.yaml`, text()); if (p?.paste) paste = text();
    s.textContent = l.length ? `Il manque ${l.slice(0, 3).join(' et ')}` : p?.paste ? 'Prête. Le bouton copie le fichier, collez-le sur GitHub' : details.guessed ? `Prête. Vérifiez ${card.relay ? 'le composant' : 'la puce'} et la tension avant de proposer` : 'Prête : GitHub s\'ouvre avec le fichier déjà rempli'; s.className = l.length ? 'state todo' : 'state good'; send.textContent = 'Proposer la carte'; link(send, p?.url ?? null);
  }
  $('file').addEventListener('click', () => { look = look === 'file' ? 'values' : 'file'; render(); });
  $('send').addEventListener('click', () => { if (paste) void copy(paste, null).then((ok) => { if (!ok) { look = 'file'; render(); $('state').textContent = COPY_REFUSED; $('state').className = 'state todo'; } }); });
  $('q').addEventListener('input', () => { shown = PAGE; list(); });
  $('more').addEventListener('click', () => { const next = shown; shown += PAGE; list(); $('tiles').querySelectorAll<HTMLElement>('.tile')[next]?.focus(); });
  filters(); list();
  let now: Card | undefined;   /* revenir à la même carte garde ce qu'on y a écrit */
  return (slug) => { const c = all.find((x) => x.slug === slug); if (c && c !== now) show(now = c); return Boolean(c); };
}
