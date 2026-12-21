import './fonts';
import React from 'react';
import {AbsoluteFill, Audio, staticFile, useCurrentFrame} from 'remotion';
import {CUES} from './beatMap';
import {UI} from './fonts';
import {ease, whip} from './motion';
import {Aurora, Flash, MotionBlurDefs} from './components/fx';
import {ColdOpen} from './scenes/ColdOpen';
import {Explode} from './scenes/Explode';
import {Split} from './scenes/Split';
import {Boosts} from './scenes/Boosts';
import {Finale} from './scenes/Finale';

const TRAVEL = 2300; // px a whip-pan throws the camera
const MAX_BLUR = 70;

type WhipState = ReturnType<typeof whip>;

/** A scene layer that is thrown off-screen (out) and/or caught from the right (in) by whip-pans. */
const WhipLayer: React.FC<{id: string; inW?: WhipState; outW?: WhipState; children: React.ReactNode; blur: number}> = ({id, inW, outW, children, blur}) => {
  let x = 0;
  let rot = 0;
  if (inW) {
    x += (1 - inW.p) * TRAVEL;
    rot += (1 - inW.p) * -10;
  }
  if (outW) {
    x -= outW.p * TRAVEL;
    rot += outW.p * 10;
  }
  return (
    <AbsoluteFill
      style={{
        transform: `perspective(2000px) translateX(${x}px) rotateY(${rot}deg)`,
        filter: blur > 0.5 ? `url(#${id}) blur(${Math.min(3, blur * 0.04)}px)` : undefined,
      }}
    >
      {children}
    </AbsoluteFill>
  );
};

export const AtlasLaunchFilm: React.FC = () => {
  const f = useCurrentFrame();
  const w1 = whip(f, CUES.whip1);
  const w2 = whip(f, CUES.whip2);
  const blur1 = Math.min(MAX_BLUR, w1.v * TRAVEL * 0.11);
  const blur2 = Math.min(MAX_BLUR, w2.v * TRAVEL * 0.11);

  const dropFlash = 1 - ease(f, CUES.drop, 14, 0, 1);
  const impactFlash = f >= CUES.impact ? 1 - ease(f, CUES.impact, 20, 0, 1) : 0;
  const preImpact = f >= CUES.impact - 3 && f < CUES.impact ? 0.3 : 0;

  return (
    <AbsoluteFill style={{fontFamily: UI, overflow: 'hidden', background: '#F8FAFC'}}>
      <Aurora frame={f} boost={f >= CUES.rollStart && f < CUES.impact ? ((f - CUES.rollStart) / (CUES.impact - CUES.rollStart)) * 0.35 : 0} />
      <MotionBlurDefs blurs={{mb1: blur1, mb2: blur2}} />

      {f < CUES.drop && <ColdOpen frame={f} />}

      {f >= CUES.drop && f < w1.end && (
        <WhipLayer id="mb1" outW={w1} blur={blur1}>
          <Explode frame={f} />
        </WhipLayer>
      )}

      {f >= w1.start && f < w2.end && (
        <WhipLayer id={w2.active ? 'mb2' : 'mb1'} inW={w1} outW={w2} blur={w2.active ? blur2 : blur1}>
          <Split frame={f} />
        </WhipLayer>
      )}

      {f >= w2.start && f < CUES.impact && (
        <WhipLayer id="mb2" inW={w2} blur={blur2}>
          <Boosts frame={f} />
        </WhipLayer>
      )}

      {f >= CUES.impact && <Finale frame={f} />}

      <Flash value={f >= CUES.drop && f < CUES.drop + 14 ? dropFlash * 0.85 : 0} />
      <Flash value={impactFlash + preImpact} />
      <Audio src={staticFile('soundtrack.wav')} />
    </AbsoluteFill>
  );
};
