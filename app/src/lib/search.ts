/* Chercher, sans accents ni majuscules. À part du catalogue : la page des cartes prises en charge n'a pas à charger les 1 887. */
export const fold = (s: string): string => s.normalize('NFD').replace(/[̀-ͯ]/g, '').toLowerCase();
export const squash = (s: string): string => fold(s).replace(/[^a-z0-9]/g, '');
/** Chaque mot cherché doit s'y trouver, accents et espaces compris ou non. */
export const matches = (c: { search: string }, q: string): boolean => c.search.includes(squash(q)) || fold(q).split(/\s+/).filter(Boolean).every((w) => c.search.includes(w) || (w.length > 3 && w.endsWith('s') && c.search.includes(w.slice(0, -1))));
