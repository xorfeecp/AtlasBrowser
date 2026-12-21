import '../fonts';
import React from 'react';
import {AbsoluteFill, Audio, staticFile, useCurrentFrame} from 'remotion';
import {CUE, SCENE} from './beats';
import {Hook, SidebarScene, Tour} from './scenes1';
import {ExtensionsScene, PaletteScene, SplitScene} from './scenes2';
import {Finale, LogoCard, SleepScene} from './scenes3';

/**
 * Atlas flagship launch film: 50 s, 60 fps. Authored at 1920 x 1080 and rendered with
 * --scale 2, so the browser rasterises every layer natively at 3840 x 2160.
 */
export const AtlasFlagshipFilm: React.FC = () => {
  const f = useCurrentFrame();
  let scene: React.ReactNode;
  if (f < SCENE.tour) scene = <Hook f={f} />;
  else if (f < SCENE.sidebar) scene = <Tour f={f} />;
  else if (f < SCENE.palette) scene = <SidebarScene f={f} />;
  else if (f < SCENE.split) scene = <PaletteScene f={f} />;
  else if (f < SCENE.extensions) scene = <SplitScene f={f} />;
  else if (f < SCENE.sleep) scene = <ExtensionsScene f={f} />;
  else if (f < SCENE.finale) scene = <SleepScene f={f} />;
  else if (f < CUE.cut) scene = <Finale f={f} />;
  else scene = <LogoCard f={f} />;

  // a short light flash on each cut, timed to the crash on that bar line
  const cuts = [SCENE.tour, SCENE.sidebar, SCENE.palette, SCENE.split, SCENE.extensions, SCENE.sleep];
  let flash = 0;
  for (const c of cuts) if (f >= c && f < c + 12) flash = Math.max(flash, 0.55 * Math.exp(-(f - c) / 3.5));

  return (
    <AbsoluteFill style={{background: '#F5F7FA'}}>
      {scene}
      {flash > 0.01 && <AbsoluteFill style={{background: '#FFFFFF', opacity: flash}} />}
      <Audio src={staticFile('flagship_soundtrack.wav')} />
    </AbsoluteFill>
  );
};
