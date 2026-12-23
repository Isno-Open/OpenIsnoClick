/* Proposer : GitHub s'ouvre avec le fichier déjà rempli, sur le compte de la personne. Rien ne part d'ici. */
export const REPO = 'https://github.com/Isno-Open/OpenIsnoClick';
/** Au-delà, GitHub refuse l'adresse : le fichier passe alors par le presse-papiers. */
export const URL_MAX = 7000;
export interface Proposal { url: string; paste: boolean }

const params = (o: Record<string, string>): string => Object.entries(o).map(([k, v]) => `${k}=${encodeURIComponent(v)}`).join('&');
export function newFile(folder: string, name: string, text: string): Proposal {
  const base = `${REPO}/new/main/${folder}`, url = `${base}?${params({ filename: name, value: text })}`;
  return url.length <= URL_MAX ? { url, paste: false } : { url: `${base}?${params({ filename: name })}`, paste: true };
}
/** GitHub ne sait préremplir qu'un fichier nouveau : pour un fichier qui existe, son éditeur, et le texte à coller. */
export const editFile = (path: string): Proposal => ({ url: `${REPO}/edit/main/${path}`, paste: true });
export const newIssue = (title: string, body: string): Proposal => ({ url: `${REPO}/issues/new?${params({ title, body })}`, paste: false });
