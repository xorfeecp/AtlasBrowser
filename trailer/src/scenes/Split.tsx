import React from 'react';
import {AbsoluteFill} from 'remotion';
import {CUES, KICKS, SNARES} from '../beatMap';
import {COPY} from '../copy';
import {UI} from '../fonts';
import {clamp01, ease, pulse} from '../motion';
import {AtlasWindow} from '../components/Atlas';
import {Shockwave} from '../components/fx';
import {Keycap} from '../components/Keycap';
import {KineticWord} from '../components/type';

/** 9.2 s to 14.9 s: Ctrl + Shift + V slam down on 16ths and the viewport slices into two panes. */
export const Split: React.FC<{frame: number}> = ({frame}) => {
  const f = frame;
  const split = ease(f, CUES.splitOpen, 20);
  const laserLeftIn = ease(f, CUES.splitOpen + 2, CUES.laserDone - CUES.splitOpen, 0, 1, (t) => 1 - Math.pow(1 - t, 2));
  const laserLeft = laserLeftIn * (1 - ease(f, CUES.activeRight, 8)) + ease(f, CUES.activeLeft, 26, 0, 1, (t) => 1 - Math.pow(1 - t, 2));
  const laserRight = ease(f, CUES.activeRight, 26, 0, 1, (t) => 1 - Math.pow(1 - t, 2)) * (1 - ease(f, CUES.activeLeft, 8));
  const kick = pulse(f, KICKS, 8);
  const snare = pulse(f, SNARES, 6);
  const drift = (f - CUES.whip1) / (CUES.whip2 - CUES.whip1);
  const keysOut = ease(f, CUES.splitOpen + 4, 16, 0, 1, (t) => t * t);
  const keyPush = Math.max(pulse(f, [CUES.keyCtrl, CUES.keyShift, CUES.keyV], 5), 0);
  const rigY = 470 - 40 * (1 - keysOut);
  const sliceFlash = clamp01(1 - Math.abs(f - CUES.splitOpen - 4) / 10);

  return (
    <AbsoluteFill>
      <AbsoluteFill style={{perspective: 2600}}>
        <div
          style={{
            position: 'absolute',
            left: 960,
            top: rigY,
            transformStyle: 'preserve-3d',
            transform: `rotateY(${-7 + 11 * drift}deg) rotateX(${4 - 3 * drift}deg) scale(${0.76 * (1 + 0.01 * kick + 0.012 * snare + 0.02 * keyPush)})`,
          }}
        >
          <div style={{position: 'absolute', left: -740, top: -450, transformStyle: 'preserve-3d'}}>
            <AtlasWindow
              frame={f}
              mode={1}
              content="split"
              split={split}
              laserLeft={laserLeft}
              laserRight={laserRight}
              glintAngle={(f / 90) * 360}
              glint={0.3 + 0.7 * sliceFlash}
            />
          </div>
          {/* slice line that cuts the viewport open */}
          {sliceFlash > 0.01 && (
            <div style={{position: 'absolute', left: 21, top: -398, width: 4, height: 838, background: 'linear-gradient(180deg, rgba(99,102,241,0), #FFFFFF 30%, #818CF8 50%, #FFFFFF 70%, rgba(99,102,241,0))', opacity: sliceFlash, boxShadow: '0 0 30px 8px rgba(129,140,248,0.7)', transform: `scaleY(${ease(f, CUES.splitOpen - 2, 8)})`}} />
          )}
        </div>
      </AbsoluteFill>
      {/* keycaps */}
      {keysOut < 1 && (
        <div style={{position: 'absolute', left: 0, right: 0, top: 820, display: 'flex', justifyContent: 'center', gap: 34, perspective: 1200, transform: `translateY(${keysOut * 380}px)`, opacity: 1 - keysOut}}>
          <Keycap label={COPY.split.keys[0]} width={230} frame={f} enterAt={CUES.whip1 + 2} pressAt={CUES.keyCtrl} />
          <Keycap label={COPY.split.keys[1]} width={270} frame={f} enterAt={CUES.whip1 + 5} pressAt={CUES.keyShift} />
          <Keycap label={COPY.split.keys[2]} width={160} frame={f} enterAt={CUES.whip1 + 8} pressAt={CUES.keyV} />
        </div>
      )}
      <Shockwave frame={f} at={CUES.keyV} y={900} size={800} dur={24} />
      <Shockwave frame={f} at={CUES.splitOpen} y={470} size={1400} dur={32} color="129,140,248" />
      {/* title */}
      {f >= CUES.splitOpen + 18 && (
        <div style={{position: 'absolute', left: 0, right: 0, top: 902, display: 'flex', justifyContent: 'center', alignItems: 'baseline', gap: 24}}>
          <KineticWord text={COPY.split.title} frame={f} start={CUES.splitOpen + 20} size={60} />
          <span style={{display: 'flex', gap: 8, opacity: ease(f, CUES.splitOpen + 30, 14)}}>
            {COPY.split.keys.map((k, i) => (
              <span key={i} style={{fontFamily: UI, fontWeight: 600, fontSize: 22, color: '#4F46E5', padding: '6px 12px', borderRadius: 10, background: 'rgba(255,255,255,0.9)', boxShadow: '0 0 0 1px rgba(99,102,241,0.25), 0 4px 12px rgba(79,70,229,0.12)'}}>
                {k}
              </span>
            ))}
          </span>
        </div>
      )}
    </AbsoluteFill>
  );
};
