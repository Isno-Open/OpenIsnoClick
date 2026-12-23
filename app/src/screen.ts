/* La page où l'on dessine une vue. */
import { withEngine } from './engines.ts';
import { design } from './ui/design.ts';

withEngine(design, 'pen-state');
