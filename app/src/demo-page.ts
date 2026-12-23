/* L'écran à essayer, sur la page de sa carte. */
import { withEngine } from './engines.ts';
import { demo } from './ui/demo.ts';

if (document.getElementById('essayer')) withEngine(demo, 'oled-state');
