/* Un visiteur qui demande moins d'animations lance les vidéos lui-même. */
if (matchMedia('(prefers-reduced-motion: reduce)').matches) for (const v of document.querySelectorAll<HTMLVideoElement>('.click-app video')) { v.autoplay = false; v.pause(); }
