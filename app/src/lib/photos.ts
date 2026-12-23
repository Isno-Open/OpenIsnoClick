/** Les photos que le site possède : une adresse où `{mpn}` est la référence, et les cartes qui n'en ont pas. */
export interface Photos { url: string; missing: readonly string[] }
export const photoOf = (p: Photos, mpn: string): string | undefined => p.missing.includes(mpn) ? undefined : p.url.replace('{mpn}', mpn);
