import React from 'react';
import {AbsoluteFill} from 'remotion';
import {CUES, OUTRO_BEATS} from '../beatMap';
import {COPY} from '../copy';
import {DISPLAY, UI} from '../fonts';
import {clamp01, ease, pulse, springAt} from '../motion';
import {CompassDraw} from '../components/Compass';
import {Shockwave} from '../components/fx';
import {KineticWord} from '../components/type';

/** 21.5 s to 26.0 s: final impact, the compass draws itself, the wordmark and the CTA lock in. */
export const Finale: React.FC<{frame: number}> = ({frame}) => {
  const f = frame;
  const t0 = CUES.impact;
  const ring = ease(f, t0, 44);
  const meridian = ease(f, t0 + 10, 36);
  const needle = ease(f, t0 + 16, 32);
  const fill = ease(f, OUTRO_BEATS[1], 16);
  const glow = clamp01(0.25 + 0.75 * (1 - ease(f, t0 + 40, 90))) + 0.4 * pulse(f, OUTRO_BEATS.slice(1, 5), 10);
  const markIn = springAt(f, t0, {damping: 13, stiffness: 120, mass: 1});
  const push = ease(f, t0, CUES.end - t0, 0, 1, (t) => t);

  const btnIn = springAt(f, CUES.button, {damping: 12, stiffness: 220, mass: 0.7});
  const btnPress = f >= CUES.button + 18 ? Math.exp(-(f - CUES.button - 18) / 6) * Math.sin(((f - CUES.button - 18) / 6) * Math.PI) : 0;
  const shimmer1 = ease(f, CUES.button + 26, 40, -0.4, 1.4, (t) => t);
  const shimmer2 = ease(f, CUES.button + 96, 40, -0.4, 1.4, (t) => t);
  const shimmer = shimmer2 > -0.4 + 1e-6 && f >= CUES.button + 96 ? shimmer2 : shimmer1;

  const subWords = COPY.subtitle.split(' ');

  return (
    <AbsoluteFill style={{transform: `scale(${1.0 + 0.045 * push})`}}>
      <AbsoluteFill style={{alignItems: 'center', justifyContent: 'center', flexDirection: 'column'}}>
        <div style={{transform: `scale(${0.55 + 0.45 * markIn}) rotate(${(1 - markIn) * -40}deg)`, marginBottom: 18, marginTop: -40}}>
          <CompassDraw size={250} ring={ring} meridian={meridian} needle={needle} fill={fill} glow={glow} />
        </div>
        <div style={{height: 112, display: 'flex', alignItems: 'center'}}>
          {f >= CUES.wordmark - 1 && <KineticWord text={COPY.brand} frame={f} start={CUES.wordmark} size={84} weight={800} stagger={2} tracking={-0.035} />}
        </div>
        <div style={{display: 'flex', gap: 10, marginTop: 4, height: 44, alignItems: 'center'}}>
          {subWords.map((w, i) => (
            <span
              key={i}
              style={{
                fontFamily: UI,
                fontWeight: 500,
                fontSize: 30,
                color: i >= 4 ? '#4F46E5' : '#4B5563',
                opacity: ease(f, CUES.subtitle + i * 2.5, 12),
                transform: `translateY(${(1 - ease(f, CUES.subtitle + i * 2.5, 14)) * 18}px)`,
                display: 'inline-block',
              }}
            >
              {w}
            </span>
          ))}
        </div>
        <div style={{marginTop: 44, height: 76}}>
          {f >= CUES.button && (
            <div
              style={{
                position: 'relative',
                overflow: 'hidden',
                padding: '0 38px',
                height: 72,
                borderRadius: 36,
                display: 'flex',
                alignItems: 'center',
                background: 'linear-gradient(135deg, #4F46E5 0%, #312E81 55%, #111827 100%)',
                color: '#fff',
                fontFamily: DISPLAY,
                fontWeight: 700,
                fontSize: 26,
                letterSpacing: '-0.005em',
                transform: `scale(${(0.6 + 0.4 * btnIn) * (1 - 0.05 * btnPress)})`,
                opacity: clamp01(btnIn * 1.4),
                boxShadow: `0 18px 40px rgba(79,70,229,0.35), 0 0 0 1px rgba(255,255,255,0.18) inset, 0 0 ${30 * btnPress}px rgba(129,140,248,0.8)`,
              }}
            >
              <div style={{position: 'absolute', top: 0, bottom: 0, width: 120, left: `${shimmer * 100}%`, marginLeft: -60, background: 'linear-gradient(100deg, rgba(255,255,255,0) 0%, rgba(255,255,255,0.45) 50%, rgba(255,255,255,0) 100%)', transform: 'skewX(-18deg)'}} />
              <span style={{position: 'relative'}}>{COPY.cta}</span>
            </div>
          )}
        </div>
      </AbsoluteFill>
      <Shockwave frame={f} at={t0} size={1700} dur={46} />
      <Shockwave frame={f} at={t0 + 6} size={1100} dur={40} color="79,70,229" />
    </AbsoluteFill>
  );
};
