/* Le concepteur : une vue se dessine à la souris ou au clavier, et son fichier s'écrit tout seul ; ou l'inverse. Le TEXTE
 * fait foi : tant qu'il est illisible, rien d'autre ne le modifie. */
import { applyEdit, viewText } from '../lib/edit.ts';
import { Engine, type Value } from '../lib/engine.ts';
import { editFile, newFile, type Proposal } from '../lib/github.ts';
import { currentViews, isAlways, itemLabel, judge, room, spanOf, turnsOf, viewErrors, type Span } from '../lib/rules.ts';
import { exampleSource, FIRST, LABEL, newWorld, scaleOf } from '../lib/sample.ts';
import { COLORS, FIRMWARES, ICONS, ITEM, KIND, MISSING, SIDE, type Entity, type FirmwareId, type Item, type ItemType, type Rules, type Turn, type View } from '../lib/types.ts';
import { $, button, chip, copy, COPY_REFUSED, el, field, fill, fold, focusOn, group, link, paint, visible, type Child } from './dom.ts';

const VIEW: Record<string, string> = { 'radio-live': 'Radio', shutter: 'Volet', network: 'Wi-Fi', stove: 'Poêle' };
const viewName = (s: string): string => VIEW[s] ?? s;
const FAMILY: Record<string, string> = { radio: 'Radio', rx: 'Dernière trame reçue', order: 'Dernier ordre', shutter: 'Volets', remote: 'Télécommandes', schedule: 'Horaires', network: 'Réseau', mqtt: 'Liaisons', cloud: 'Liaisons', device: 'Boîtier', stove: 'Poêle', service: 'Entretien', pellets: 'Pellets', program: 'Programmes' };
const WORD: Record<string, string> = {
  [MISSING]: 'sans valeur', on: 'oui', off: 'non', none: 'aucun', still: 'arrêté', opening: 's\'ouvre', closing: 'se ferme', open: 'ouvrir', close: 'fermer', sent: 'envoyé par le boîtier', remote: 'télécommande', setup: 'premier démarrage', searching: 'recherche', connected: 'connecté', fallback: 'perdu',
  keeloq: 'KeeLoq', somfy_rts: 'Somfy RTS', came_top432: 'CAME', starting: 'démarre', loading_pellets: 'charge les pellets', ignition: 'allumage', work: 'en marche', brazier_cleaning: 'nettoie le brasier', final_cleaning: 'nettoyage final', standby: 'en veille', alarm: 'alarme', memory_alarm: 'alarme passée', ok: 'bon', warning: 'attention', critical: 'critique' };
const ICON_NAME: Record<string, string> = { 'arrow-up': 'flèche haut', 'arrow-down': 'flèche bas', 'arrow-left': 'flèche gauche', 'arrow-right': 'flèche droite', warning: 'attention', flame: 'flamme', drop: 'goutte', sun: 'soleil', wifi: 'Wi-Fi', battery: 'pile' };
const COLOR_NAME: Record<string, string> = { white: 'blanc', grey: 'gris', dark: 'gris très sombre', red: 'rouge', orange: 'orange', yellow: 'jaune', green: 'vert', cyan: 'cyan', blue: 'bleu', magenta: 'magenta' };
const RULES_MAX = 3, TICK = 500, FREE_PRIORITY = 40;

export function design(engine: Engine): void {
  let fw: FirmwareId = FIRST, text = '', view: View | null = null, errors: string[] = [], selected = -1, turn = -1, now = 1000, last = 0, drawn = false, partial = false;
  let world = newWorld(fw), example: (n: string) => Value = () => undefined;
  const entities = (): Entity[] => FIRMWARES[fw].entities, entity = (n: string): Entity | undefined => entities().find((e) => e.name === n);

  /* --- Ouvrir, lire, écrire --- */
  function open(next: FirmwareId, name?: string): void {
    fw = next; world = newWorld(fw); world.actions[0]?.go(500); world.step(5000, 5500); if (fw === 'openprofalux') { world.actions[3]?.go(900); world.step(4000, 4900); }
    example = exampleSource(fw, world, () => now); selected = turn = -1;
    text = name ? FIRMWARES[fw].screens[name] ?? '' : viewText({ screen: 'ma-vue', size: [SIDE, SIDE], items: [{ type: ITEM.text, text: 'TEXTE', at: [4, 4] }] });
    read(); area().value = text; all();
  }
  const area = (): HTMLTextAreaElement => $<HTMLTextAreaElement>('pen-yaml');
  function read(): void { const j = judge(text, fw); view = j.view; errors = j.errors; build(); }
  /* Une vue dont la forme est bonne se dessine, même si elle n'est pas encore acceptable. */
  function build(): void { drawn = partial = false; if (!view) return; const v = view; const fine = v.items.filter((i) => !viewErrors({ ...v, items: [i] }, entities()).length); partial = fine.length < v.items.length; if (!fine.length) { paint($<HTMLCanvasElement>('pen'), new Uint8Array(2 * SIDE * SIDE)); return; } drawn = true; partial = !engine.build({ ...v, items: fine }, fw, fine.indexOf(v.items[selected] as Item)) || partial; }
  /** Un changement fait à la souris : dans le texte, puis tout se relit. */
  function change(edit: (v: View) => void, what: 'all' | 'live' = 'all'): void {
    if (!view) return;
    const v = structuredClone(view); edit(v);
    v.show = v.show?.map(tidy); if (!v.show?.length) delete v.show;
    text = applyEdit(text, v); area().value = text;
    const j = judge(text, fw); view = j.view ?? v; errors = j.errors; build();
    if (what === 'all') all(); else { status(); outline(); }
  }
  /* « Ou quand elle change » sans durée n'existe pas : dix secondes par défaut. */
  const tidy = (t: Turn): Turn => { const o: Turn = { ...t }; if (!Object.keys(o.when ?? {}).length) delete o.when; if (!o.changed?.length) delete o.changed; if (o.changed && !o.for_s) o.for_s = 10; if (isAlways(o)) delete o.for_s; return o; };

  /* --- Montrer --- */
  function all(): void { choices(); moments(); items(); status(); outline(); }
  function status(): void {
    const known = view ? FIRMWARES[fw].screens[view.screen] : undefined, same = known === text, first = errors[0], s = $('pen-state');
    let p: Proposal | null = null;
    if (!first && view && !same) p = known !== undefined ? editFile(`screens/${fw}/${view.screen}.yaml`) : newFile(`screens/${fw}`, `${view.screen}.yaml`, text);
    /* Une vue neuve n'est pas en faute : il lui manque juste son moment. */
    const fresh = errors.length === 1 && view !== null && !view.show?.length;
    s.textContent = fresh ? 'Ajoutez « + Un moment », pour dire quand la montrer' : first ? `À corriger : ${first}${errors.length > 1 ? ` (et ${errors.length - 1} autre${errors.length > 2 ? 's' : ''})` : ''}` : same ? 'C\'est la vue actuelle, sans changement' : p?.paste ? 'Prête. Le bouton copie le fichier : sur GitHub, remplacez tout le contenu par le vôtre' : 'Prête : GitHub s\'ouvre avec le fichier déjà rempli';
    if (!first && partial) s.textContent += '. L\'aperçu, lui, ne montre pas tout : la vue est trop chargée';
    s.className = fresh ? 'state' : first ? 'state todo' : same ? 'state' : 'state good';
    const send = $<HTMLAnchorElement>('pen-send'); send.textContent = known !== undefined ? 'Proposer la modification' : 'Proposer la vue'; send.dataset.paste = p?.paste ? '1' : ''; link(send, p?.url ?? null);
    const name = $<HTMLInputElement>('pen-name'); if (document.activeElement !== name) name.value = view?.screen ?? ''; name.disabled = !view;
    $('pen-broken').hidden = Boolean(view); $('pen-editor').toggleAttribute('inert', !view);
  }
  function choices(): void {
    fill($('pen-firmware'), ...(Object.keys(LABEL) as FirmwareId[]).map((id) => chip(LABEL[id], id === fw, () => open(id, Object.keys(FIRMWARES[id].screens)[0]), id)));
    const names = Object.keys(FIRMWARES[fw].screens);
    fill($('pen-views'), ...names.map((n) => chip(viewName(n), view?.screen === n, () => open(fw, n), n)), chip('Vue vide', Boolean(view) && !names.includes(view?.screen ?? ''), () => open(fw), 'empty'));
    fill($('pen-add'), ...([ITEM.text, ITEM.entity, ITEM.icon, ITEM.gauge, ITEM.bar, ITEM.graph, ITEM.box] as ItemType[]).map((t) => el('button', { type: 'button', className: 'chip', textContent: `+ ${itemLabel(t)}`, k: t, onclick: () => add(t) })));
  }
  function add(t: ItemType): void {
    const like = (f: (e: Entity) => boolean): Entity => entities().find(f) ?? (entities()[0] as Entity), n = view?.items.length ?? 0, at: [number, number] = [4, 4 + 10 * (n % 9)];
    const level = like((e) => e.kind === KIND.number && (e.unit === '%' || e.class === 'temperature')), wave = like((e) => e.class === 'signal_strength'), curve = wave.kind === KIND.number ? wave : level, some = like((e) => ['order.shutter', 'stove.room_temp'].includes(e.name));
    const made: Record<ItemType, () => Item> = {
      text: () => ({ type: t, text: 'TEXTE', at }), entity: () => ({ type: t, entity: some.name, at, color: 'cyan' }), icon: () => ({ type: t, icon: 'sun', at: [40, 40], scale: 2, color: 'yellow' }), box: () => ({ type: t, at: [0, 12], size: [96, 1], color: 'grey' }), shutter: () => ({ type: t, entity: level.name, at: [18, 16], size: [60, 64] }),
      gauge: () => ({ type: t, entity: level.name, at: [18, 30], size: [60, 30], range: scaleOf(level), color: 'orange' }), bar: () => ({ type: t, entity: level.name, at: [8, 80], size: [80, 6], range: scaleOf(level), color: 'green' }), graph: () => ({ type: t, entity: curve.name, at: [0, 50], size: [96, 30], range: scaleOf(curve), color: 'cyan' }) };
    selected = n; change((v) => { v.items.push(made[t]()); });
  }

  /* --- Les données, rangées par famille, avec leur valeur --- */
  const wordText = (w: string): string => WORD[w] ?? w;
  function valueText(e: Entity): string { const v = example(e.name); if (v === undefined) return ''; if (typeof v === 'number') return `${v.toLocaleString('fr-FR', { minimumFractionDigits: e.precision, maximumFractionDigits: e.precision })} ${e.unit}`.trim(); return typeof v === 'string' ? wordText(v) : v.text; }
  function pickEntity(value: string, keep: (e: Entity) => boolean, go: (n: string) => void, k: string, label: string, prompt?: string): HTMLSelectElement {
    const groups = new Map<string, Entity[]>();
    for (const e of entities()) if (keep(e) || e.name === value) { const f = FAMILY[e.name.split('.')[0] ?? ''] ?? 'Autres'; groups.set(f, [...(groups.get(f) ?? []), e]); }
    const s = el('select', { className: 'in', k, aria: { label }, onchange: (ev) => go((ev.target as HTMLSelectElement).value) }, prompt !== undefined && el('option', { value: '', textContent: prompt }), ...[...groups].map(([f, list]) => el('optgroup', { label: f }, ...list.map((e) => el('option', { value: e.name, textContent: `${e.label.fr} : ${valueText(e)}` })))));
    s.value = value; return s;
  }

  /* --- Une condition : des mots, ou une comparaison pour un nombre --- */
  function ruleEditor(rules: Rules, save: (r: Rules) => void, k: string): HTMLElement {
    const usable = (e: Entity): boolean => e.kind !== KIND.timestamp, first = (e: Entity): string => e.kind === KIND.number ? `> ${Math.round(Number(example(e.name)) || 0)}` : e.words[0] ?? MISSING;
    const put = (name: string, list: string[]): void => save({ ...rules, [name]: list });
    const rows = Object.entries(rules).map(([name, list]) => {
      const e = entity(name); if (!e) return el('p', { className: 'hint', textContent: `${name} : donnée inconnue` });
      const swap = (to: string): void => { const t = entity(to); if (t) save(Object.fromEntries(Object.entries(rules).map(([n, l]) => n === name ? [to, [first(t)]] : [n, l]))); }, drop = (): void => { const r = { ...rules }; delete r[name]; save(r); focusOn($('v-concevoir'), `${k}.more`); };
      const toggle = (w: string): void => { const on = list.includes(w), next = on ? list.filter((x) => x !== w) : [...list, w]; if (next.length) put(name, next); };
      const body = e.kind === KIND.number ? compare(e, list, (l) => put(name, l), `${k}.${name}`) : el('div', { className: 'chips' }, ...[...e.words, MISSING].map((w) => chip(wordText(w), list.includes(w), () => toggle(w), `${k}.${name}.${w}`, true)));
      return el('div', { className: 'rule' }, el('div', { className: 'rowline' }, pickEntity(name, (x) => usable(x) && !(x.name in rules), swap, `${k}.${name}`, 'Donnée à regarder'), el('button', { type: 'button', className: 'step', textContent: '×', onclick: drop, aria: { label: `Retirer la condition sur ${e.label.fr}` } })), body);
    });
    const more = (): void => { const free = entities().filter((e) => usable(e) && !(e.name in rules)), e = free.find((x) => x.kind === KIND.enum) ?? free[0]; if (e) put(e.name, [first(e)]); };
    return el('div', { className: 'rules' }, ...rows, rows.length < RULES_MAX && el('button', { type: 'button', className: 'chip', textContent: rows.length ? '+ Et aussi' : '+ Une condition', onclick: more, k: `${k}.more` }));
  }
  function compare(e: Entity, list: string[], save: (l: string[]) => void, k: string): HTMLElement {
    const none = list.includes(MISSING), span: Span = spanOf(list.find((v) => v !== MISSING) ?? '') ?? { way: '>', a: 0, b: 1 }, write = (n: number): string => String(Number(n.toFixed(3)));
    const put = (s: Span, m = none): void => save([...(m ? [MISSING] : []), s.way === '..' ? `${write(Math.min(s.a, s.b))}..${write(Math.max(s.a, s.b))}` : `${s.way} ${write(s.a)}`]);
    const number = (v: number, go: (n: number) => void, label: string): HTMLInputElement => el('input', { className: 'in num', type: 'number', step: 'any', value: write(v), k: `${k}.${label}`, aria: { label }, onchange: (ev) => { const n = (ev.target as HTMLInputElement).valueAsNumber; if (Number.isFinite(n) && Math.abs(n) < 1e9) go(n); else (ev.target as HTMLInputElement).value = write(v); } });
    const way = el('select', { className: 'in way', k: `${k}.way`, aria: { label: 'Comparaison' }, onchange: (ev) => { const w = (ev.target as HTMLSelectElement).value as Span['way']; put({ way: w, a: span.a, b: w === '..' && span.b === span.a ? span.a + 1 : span.b }); } }, ...([['>', 'au-dessus de'], ['<', 'en dessous de'], ['..', 'entre']] as const).map(([v, t]) => el('option', { value: v, textContent: t }))); way.value = span.way;
    return el('div', { className: 'compare' }, way, number(span.a, (a) => put({ ...span, a }), 'Valeur'), span.way === '..' && el('span', { textContent: 'et' }), span.way === '..' && number(span.b, (b) => put({ ...span, b }), 'Seconde valeur'), el('span', { className: 'hint', textContent: `${e.unit} (en ce moment ${valueText(e)})`.trim() }), chip(wordText(MISSING), none, () => put(span, !none), `${k}.missing`, true));
  }

  /* --- Quand la montrer --- */
  const saySpan = (v: string): string => { const s = spanOf(v); if (!s) return wordText(v); const f = (n: number): string => n.toLocaleString('fr-FR'); return s.way === '>' ? `plus de ${f(s.a)}` : s.way === '<' ? `moins de ${f(s.a)}` : `${f(s.a)} à ${f(s.b)}`; };
  const named = (n: string): string => (entity(n)?.label.fr ?? n).toLowerCase();
  function sayTurn(t: Turn): string {
    if (isAlways(t)) return 'Le reste du temps';
    const parts = [Object.keys(t.when ?? {}).length ? 'tant que ' + Object.entries(t.when ?? {}).map(([n, l]) => `${named(n)} : ${l.map(saySpan).join(' ou ')}`).join(', et ') : '', t.changed?.length ? `quand change ${t.changed.map(named).join(' ou ')}` : '', t.for_s ? `puis encore ${t.for_s} s` : ''].filter(Boolean).join(' ; ');
    return parts.charAt(0).toUpperCase() + parts.slice(1);
  }
  function moments(): void {
    if (!view) return;
    const show = view.show ?? [], others = turnsOf(currentViews(fw).filter((v) => v.screen !== view?.screen)), set = (n: number, edit: (t: Turn) => void) => (): void => change((v) => { const t = v.show?.[n]; if (t) edit(t); });
    const taken = others.map((o) => `${o.priority} (${viewName(o.screen)})`).join(', ');
    const whole = (label: string, v: number | undefined, min: number, max: number, go: (n: number) => void, k: string): HTMLElement => field(label, el('input', { className: 'in', type: 'number', min: String(min), max: String(max), step: '1', value: String(v ?? 0), k, onchange: (e) => { const n = (e.target as HTMLInputElement).valueAsNumber; go(Number.isFinite(n) ? Math.min(max, Math.max(min, Math.round(n))) : min); } }));
    fill($('pen-show'), ...show.map((t, n) => fold({ k: `turn.${n}`, peek: sayTurn(t), open: turn === n, toggle: () => { turn = turn === n ? -1 : n; moments(); }, body: () => [
      group('Tant que', ruleEditor(t.when ?? {}, (r) => set(n, (x) => { x.when = r; })(), `turn.${n}`)),
      group('Ou quand cette donnée vient de changer', el('div', { className: 'chips' }, ...entities().filter((e) => /(time|state|address|online|active)$/.test(e.name)).map((e) => chip(e.label.fr, t.changed?.includes(e.name) ?? false, set(n, (x) => { x.changed = x.changed?.includes(e.name) ? x.changed.filter((c) => c !== e.name) : [...(x.changed ?? []), e.name]; }), `turn.${n}.${e.name}`, true)))),
      el('div', { className: 'four' }, whole('Encore (secondes)', t.for_s, t.changed ? 1 : 0, 86_400, (v) => set(n, (x) => { if (v) x.for_s = v; else delete x.for_s; })(), `turn.${n}.for`), whole('Rang', t.priority, 1, 99, (v) => set(n, (x) => { x.priority = v; })(), `turn.${n}.priority`)),
      el('p', { className: 'hint', textContent: `Quand plusieurs vues peuvent s'afficher, le plus petit rang gagne. Déjà pris : ${taken || 'aucun'}.` }),
      button('Retirer ce moment', () => { turn = -1; change((v) => { v.show?.splice(n, 1); }); focusOn($('pen-show'), `turn.${n}`, `turn.${n - 1}`, 'turn.add'); }, `turn.${n}.drop`)] })),
      el('button', { type: 'button', className: 'chip', textContent: '+ Un moment', k: 'turn.add', onclick: () => { const used = new Set([...others, ...show].map((t) => t.priority)); let p = FREE_PRIORITY; while (used.has(p)) p++; turn = show.length; const e = entities().find((x) => x.kind === KIND.enum); change((v) => { v.show = [...(v.show ?? []), { priority: p, ...(e ? { when: { [e.name]: [e.words[1] ?? e.words[0] ?? MISSING] } } : {}) }]; }); } }));
  }

  /* --- Les éléments --- */
  function items(): void {
    if (!view) return;
    fill($('pen-items'), ...view.items.map((i, n) => {
      const hex = COLORS[i.color ?? 'white']?.hex ?? '#fff';
      return fold({ k: `item.${n}`, tag: itemLabel(i.type), color: hex, peek: i.type === ITEM.text ? i.text ?? '' : i.icon ? ICON_NAME[i.icon] ?? i.icon : entity(i.entity ?? '')?.label.fr ?? '', open: n === selected, toggle: () => { selected = n === selected ? -1 : n; build(); items(); outline(); }, body: () => itemBody(i, n) });
    }));
  }
  function itemBody(i: Item, n: number): Child[] {
    const set = (edit: (x: Item) => void, what: 'all' | 'live' = 'all'): void => change((v) => { const x = v.items[n]; if (x) edit(x); }, what), k = (s: string): string => `item.${n}.${s}`;
    /* Un champ de saisie ne se reconstruit pas pendant qu'on y tape. */
    const typed = (e: Event): string => (e.target as HTMLInputElement).value;
    const whole = (label: string, v: number, min: number, max: number, go: (x: Item, v: number) => void): HTMLElement => field(label, el('input', { className: 'in', type: 'number', min: String(min), max: String(max), step: '1', value: String(v), k: k(label), oninput: (e) => { const x = (e.target as HTMLInputElement).valueAsNumber; if (Number.isInteger(x) && x >= min && x <= max) set((y) => go(y, x), 'live'); }, onblur: (e) => { (e.target as HTMLInputElement).value = String(view?.items[n] ? { Gauche: view.items[n]?.at[0], Haut: view.items[n]?.at[1], Largeur: view.items[n]?.size?.[0], Hauteur: view.items[n]?.size?.[1], Taille: view.items[n]?.scale ?? 1 }[label] ?? v : v); } }));
    const real = (label: string, v: number, go: (x: Item, v: number) => void): HTMLElement => field(label, el('input', { className: 'in', type: 'number', step: 'any', value: String(v), k: k(label), onchange: (e) => { const x = (e.target as HTMLInputElement).valueAsNumber; if (Number.isFinite(x) && Math.abs(x) < 1e9) set((y) => go(y, x)); else (e.target as HTMLInputElement).value = String(v); } }));
    const toEntity = (name: string): void => set((x) => { const e = entity(name); x.entity = name; delete x.format; delete x.words; if (x.range && e) x.range = scaleOf(e); });
    const text = i.type === ITEM.text, writes = text || i.type === ITEM.entity;
    return [
      text && field('Texte', el('input', { className: 'in', type: 'text', value: i.text ?? '', maxLength: 120, k: k('text'), oninput: (e) => { const t = typed(e); set((x) => { x.text = t; if (!/\{[a-z0-9_.]+\}/.test(t)) { delete x.empty; delete x.words; } }, 'live'); } })),
      text && field('Y glisser une donnée', pickEntity('', () => true, (name) => set((x) => { x.text = `${(x.text ?? '').trimEnd()} {${name}}`; }), k('insert'), 'Donnée à ajouter', 'Choisir…')),
      i.entity !== undefined && field('Donnée', pickEntity(i.entity, (e) => i.type === ITEM.shutter ? e.unit === '%' : i.type === ITEM.entity || e.kind === KIND.number, toEntity, k('entity'), 'Donnée')),
      i.icon !== undefined && group('Icône', el('div', { className: 'chips' }, ...Object.keys(ICONS).map((c) => chip(ICON_NAME[c] ?? c, i.icon === c, () => set((x) => { x.icon = c; }), k(`icon.${c}`), true)))),
      el('div', { className: 'four' }, whole('Gauche', i.at[0], 0, SIDE, (x, v) => { x.at = [v, x.at[1]]; }), whole('Haut', i.at[1], 0, SIDE, (x, v) => { x.at = [x.at[0], v]; }),
        i.size ? whole('Largeur', i.size[0], 1, SIDE, (x, v) => { x.size = [v, x.size?.[1] ?? 1]; }) : whole('Taille', i.scale ?? 1, 1, 8, (x, v) => { if (v === 1) delete x.scale; else x.scale = v; }), i.size && whole('Hauteur', i.size[1], 1, SIDE, (x, v) => { x.size = [x.size?.[0] ?? 1, v]; })),
      i.range && el('div', { className: 'four' }, real('Échelle : de', Number(i.range[0]), (x, v) => { x.range = [v, Number(x.range?.[1] ?? 100)]; }), real('à', Number(i.range[1]), (x, v) => { x.range = [Number(x.range?.[0] ?? 0), v]; })),
      writes && group('Alignement', el('div', { className: 'chips' }, ...([['left', 'à gauche'], ['center', 'au centre'], ['right', 'à droite']] as const).map(([v, t]) => chip(t, (i.align ?? 'left') === v, () => set((x) => { const [from, , w] = extent(x); if (v === 'left') delete x.align; else x.align = v; x.at = [anchor(from, w, v), x.at[1]]; }), k(`align.${v}`), true)))),
      i.type !== ITEM.shutter && group('Couleur', el('div', { className: 'chips' }, ...Object.entries(COLORS).map(([c, { hex }]) => el('button', { type: 'button', className: 'swatch', title: COLOR_NAME[c] ?? c, style: `background:${hex}`, k: k(`color.${c}`), aria: { label: COLOR_NAME[c] ?? c, pressed: (i.color ?? 'white') === c }, onclick: () => set((x) => { x.color = c; }) })))),
      group('Visible seulement si', ruleEditor(i.when ?? {}, (r) => set((x) => { if (Object.keys(r).length) x.when = r; else delete x.when; }), k('when'))),
      button('Retirer', () => { selected = -1; change((v) => { v.items.splice(n, 1); }); focusOn($('v-concevoir'), `item.${n}`, `item.${n - 1}`, ITEM.text); }, k('drop'))];
  }
  /** La place d'un élément, en points : pour le montrer, le choisir et le déplacer. */
  function extent(i: Item): [number, number, number, number] {
    const k = i.scale ?? 1, [x, y] = i.at; if (i.size) return [x, y, i.size[0], i.size[1]]; if (i.type === ITEM.icon) return [x, y, 8 * k, 8 * k];
    const shown = (name: string): string => { const e = entity(name); return e ? valueText(e) : ''; }, t = i.type === ITEM.text ? (i.text ?? '').replace(/\{([a-z0-9_.]+)\}/g, (_, n: string) => shown(n)) : (i.words ? Object.values(i.words)[0] ?? '' : i.format ? i.format.replace(/%(\.\d)?f/, '00').replaceAll('%%', '%') : shown(i.entity ?? ''));
    const w = Math.max(6 * k, Math.min(room(i, SIDE), [...t].length * 6 * k - k)); return [i.align === 'right' ? x - w : i.align === 'center' ? x - w / 2 : x, y, w, 8 * k];
  }
  /** Où ancrer un texte large de `w`, commençant en `from`, pour qu'il tienne entier dans l'écran. */
  function anchor(from: number, w: number, align: 'left' | 'center' | 'right'): number {
    const shift = align === 'left' ? 0 : align === 'center' ? w / 2 : w, low = Math.ceil(shift), high = Math.floor(SIDE - w + shift);
    return Math.max(low, Math.min(high, Math.round(from + shift)));
  }
  function outline(): void {
    const i = view?.items[selected], box = $('pen-box'); box.hidden = !i; if (!i) return;
    const pc = (v: number): string => `${v / SIDE * 100}%`, [x, y, w, h] = extent(i); Object.assign(box.style, { left: pc(x), top: pc(y), width: pc(w), height: pc(h) });
  }

  /* --- Prendre un élément sur l'écran, au point près --- */
  function pointer(): void {
    const host = $('pen-area'); let grab: { x: number; y: number; at: [number, number] } | null = null, moved: [number, number] | null = null;
    const at = (e: PointerEvent): [number, number] => { const r = host.getBoundingClientRect(); return [(e.clientX - r.left) / r.width * SIDE, (e.clientY - r.top) / r.height * SIDE]; };
    host.addEventListener('pointerdown', (e) => {
      if (!view) return;
      const [px, py] = at(e), hit = view.items.map((i, n) => ({ n, b: extent(i) })).filter(({ b: [x, y, w, h] }) => px >= x - 1 && px <= x + w + 1 && py >= y - 2 && py <= y + h + 2).sort((a, b) => a.b[2] * a.b[3] - b.b[2] * b.b[3])[0];
      selected = hit?.n ?? -1; build(); items(); outline(); const i = view.items[selected]; if (!i) return;
      grab = { x: px, y: py, at: i.at }; host.setPointerCapture(e.pointerId); e.preventDefault();
    });
    host.addEventListener('pointermove', (e) => {
      if (!grab || !view) return; if (!host.offsetWidth) { grab = null; return; }   /* l'onglet a changé en plein geste */
      const i = view.items[selected]; if (!i) return;
      const [px, py] = at(e), [ex, ey, w, h] = extent(i), dx = i.at[0] - ex, limit = (v: number, a: number, b: number): number => Math.max(a, Math.min(Math.max(a, b), Math.round(v)));   /* tout l'élément reste dans l'écran */
      const to: [number, number] = [limit(grab.at[0] + px - grab.x, Math.ceil(dx), Math.floor(SIDE - w + dx)), limit(grab.at[1] + py - grab.y, i.at[1] - ey, SIDE - h)];
      if (to[0] === i.at[0] && to[1] === i.at[1]) return;
      const first = moved === null; moved = to; if (first) requestAnimationFrame(() => { const m = moved; moved = null; if (m && host.offsetWidth) change((v) => { const x = v.items[selected]; if (x) x.at = m; }, 'live'); });
    });
    const drop = (): void => { if (grab) { grab = null; requestAnimationFrame(items); } }; host.addEventListener('pointerup', drop); host.addEventListener('pointercancel', drop);
  }
  function frame(real: number): void {
    requestAnimationFrame(frame);
    if (real - last < TICK / 2 || !visible('v-concevoir')) return; last = real; now += TICK / 2;
    if (drawn) { const image = engine.draw(now, example); if (image) paint($<HTMLCanvasElement>('pen'), image); }
  }

  area().addEventListener('input', () => { text = area().value; read(); if (view && selected >= view.items.length) selected = -1; all(); });
  $('pen-name').addEventListener('input', (e) => { const v = (e.target as HTMLInputElement).value.trim(); change((x) => { x.screen = v; }, 'live'); choices(); });
  $('pen-copy').addEventListener('click', (e) => { void copy(text, e.currentTarget as HTMLButtonElement, area()); });
  $('pen-send').addEventListener('click', (e) => { if ((e.currentTarget as HTMLElement).dataset.paste) void copy(text, null, area()).then((ok) => { if (!ok) { $('pen-state').textContent = COPY_REFUSED; $('pen-state').className = 'state todo'; } }); });
  pointer(); open(FIRST, Object.keys(FIRMWARES[FIRST].screens).find((n) => n !== 'network')); requestAnimationFrame(frame);
}
