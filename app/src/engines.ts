/* Charge le programme de l'écran, puis lance ce qui s'en sert. */
import wasmUrl from './generated/screen.wasm?url';
import { Engine } from './lib/engine.ts';
import { $ } from './ui/dom.ts';

export function withEngine(go: (e: Engine) => void, state: string): void {
  fetch(wasmUrl).then((r) => { if (!r.ok) throw new Error(`écran : ${r.status}`); return r.arrayBuffer(); }).then((b) => Engine.load(b)).then(go)
    .catch((e: unknown) => { console.error(e); $(state).textContent = 'Cette partie demande un navigateur récent.'; });
}
