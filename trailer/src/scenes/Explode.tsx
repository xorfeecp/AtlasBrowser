import React from 'react';
import {AbsoluteFill} from 'remotion';
import {CUES, KICKS, SNARES} from '../beatMap';
import {COPY} from '../copy';
import {UI} from '../fonts';
import {clamp01, ease, pulse, springAt} from '../motion';
import {AtlasWindow} from '../components/Atlas';
import {Shockwave} from '../components/fx';
import {KineticWord} from '../components/type';

/** 4.0 s to 9.2 s: rig slams in on the drop, explodes into 4 glass layers, snaps back, morphs modes. */
export const Explode: React.FC<{frame: number}> = ({frame}) => {
  const f = frame;
  const slam = springAt(f, CUES.rigSlam, {damping: 13, stiffness: 150, mass: 1});
  const slamBlur = Math.max(0, 1 - (f - CUES.rigSlam) / 12) * 14;

  // explode: open with the exponential curve, then snap shut on the beat with a spring (overshoot = shockwave)
  const open = ease(f, CUES.explodeStart, CUES.explodePeak - CUES.explodeStart);
  const snap = springAt(f, CUES.explodeSnap, {damping: 9, stiffness: 260, mass: 0.8});
  const explode = open * (1 - snap);
  // orbit the camera 18deg around the stack while it is open
  const orbitOpen = ease(f, CUES.explodeStart, 50);
  const orbit = -18 * orbitOpen * (1 - springAt(f, CUES.explodeSnap, {damping: 12, stiffness: 160}));
  const tilt = 14 * explode;

  const mode = ease(f, CUES.morphOptimized, 18) + ease(f, CUES.morphMinimal, 18);
  const morphPunch = Math.max(pulse(f, [CUES.morphOptimized, CUES.morphMinimal], 7), 0);
  const kick = pulse(f, KICKS, 8);
  const snare = pulse(f, SNARES, 6);

  const scale = (0.76 + 0.30 * (1 - slam) * 1.6) * (1 + 0.012 * kick + 0.025 * morphPunch) * (1 - 0.06 * explode);
  const glintAngle = ((f - CUES.rigSlam) / 80) * 360 + 120 * snap;
  const glint = clamp01(1 - (f - CUES.rigSlam) / 70) + clamp01(1 - Math.abs(f - CUES.explodeSnap - 18) / 26) * 0.9 + 0.25;
  const xShift = -170 * orbitOpen * (1 - snap);

  const modeIndex = f >= CUES.morphMinimal ? 2 : f >= CUES.morphOptimized ? 1 : 0;
  const modeStart = [CUES.explodeSnap + 6, CUES.morphOptimized, CUES.morphMinimal][modeIndex];
  const modeCopy = COPY.modes[modeIndex];

  return (
    <AbsoluteFill>
      <AbsoluteFill style={{perspective: 2400, perspectiveOrigin: '50% 45%'}}>
        <div
          style={{
            position: 'absolute',
            left: 960,
            top: 500,
            transformStyle: 'preserve-3d',
            transform: `translate(${xShift}px, ${-12 * snare}px) rotateX(${tilt + 22 * (1 - slam)}deg) rotateY(${orbit}deg) scale(${scale})`,
            filter: slamBlur > 0.3 ? `blur(${slamBlur}px)` : undefined,
          }}
        >
          <div style={{position: 'absolute', left: -740, top: -450, transformStyle: 'preserve-3d'}}>
            <AtlasWindow frame={f} mode={mode} explode={explode} content="start" boosts={clamp01(explode * 2) + ease(f, CUES.explodeStart, 12) * (1 - ease(f, CUES.explodeSnap + 20, 16))} glintAngle={glintAngle} glint={clamp01(glint)} />
          </div>
        </div>
      </AbsoluteFill>
      <Shockwave frame={f} at={CUES.rigSlam} size={1500} dur={40} />
      <Shockwave frame={f} at={CUES.explodeSnap} size={1300} dur={34} />
      <Shockwave frame={f} at={CUES.morphOptimized} size={700} y={500} dur={26} color="129,140,248" />
      <Shockwave frame={f} at={CUES.morphMinimal} size={700} y={500} dur={26} color="129,140,248" />
      {/* mode caption */}
      {f >= modeStart && (
        <div style={{position: 'absolute', left: 0, right: 0, top: 930, display: 'flex', justifyContent: 'center', alignItems: 'baseline', gap: 22}}>
          <KineticWord key={`m${modeIndex}`} text={modeCopy.name} frame={f} start={modeStart} size={54} weight={800} />
          <span style={{fontFamily: UI, fontWeight: 500, fontSize: 26, color: '#6366F1', opacity: ease(f, modeStart + 6, 12), transform: `translateY(${(1 - ease(f, modeStart + 6, 12)) * 14}px)`}}>
            {modeCopy.detail}
          </span>
        </div>
      )}
    </AbsoluteFill>
  );
};
