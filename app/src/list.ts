/* La page des cartes prises en charge : seul l'écran à essayer y est vivant. */
import { withEngine } from './engines.ts';
import { demo } from './ui/demo.ts';

withEngine(demo, 'oled-state');
