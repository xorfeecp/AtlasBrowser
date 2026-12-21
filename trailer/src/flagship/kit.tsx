import React from 'react';
import {AbsoluteFill, random, spring} from 'remotion';
import {DISPLAY, UI} from '../fonts';
import {band, level} from './audioBands';
import {KICKS, SNARES} from './beats';

export const FPS = 60;
export const W = 1920;
export const H = 1080;

/* ------------------------------------------------------------------ springs */
/** The film's UI spring, exactly as specified: mass 0.8, stiffness 380, damping 26. */
export const UI_SPRING = {mass: 0.8, stiffness: 380, damping: 26};
/** Softer spring for camera moves (same mass and damping ratio family, longer travel). */
export const CAM_SPRING = {mass: 0.8, stiffness: 60, damping: 11};

export const sp = (frame: number, at: number, config: Partial<typeof UI_SPRING> = UI_SPRING) =>
  frame < at ? 0 : spring({frame: frame - at, fps: FPS, config: {...UI_SPRING, ...config}, durationRestThreshold: 0.0005});

/**
 * Keyframed value driven by springs: every key starts a spring from the previous value
 * to the new one, so motion is continuous and physical (no linear or CSS easing).
 */
export type Key = [at: number, value: number];
export const springTrack = (frame: number, keys: Key[], config: Partial<typeof UI_SPRING> = CAM_SPRING) => {
  let v = keys[0][1];
  for (let i = 1; i < keys.length; i++) {
    const [at, val] = keys[i];
    if (frame < at) break;
    v += (val - keys[i - 1][1]) * sp(frame, at, config);
  }
  return v;
};

export const clamp01 = (v: number) => Math.max(0, Math.min(1, v));
export const mix = (a: number, b: number, t: number) => a + (b - a) * t;
export const lin = (frame: number, a: number, b: number) => clamp01((frame - a) / (b - a));

/** Decaying 0..1 envelope that fires on every frame in `hits`. */
export const pulse = (frame: number, hits: readonly number[], decay = 8) => {
  let v = 0;
  for (const h of hits) {
    const d = frame - h;
    if (d >= 0 && d < decay * 7) v = Math.max(v, Math.exp(-d / decay));
  }
  return v;
};
export const kickPulse = (f: number) => pulse(f, KICKS, 7);
export const snarePulse = (f: number) => pulse(f, SNARES, 6);

/** Recoil: a short damped kick after each hit frame. Returns a signed displacement in -1..1. */
export const recoil = (frame: number, hits: readonly number[]) => {
  let v = 0;
  for (const h of hits) {
    const d = frame - h;
    if (d >= 0 && d < 40) v += Math.exp(-d / 6) * Math.sin(d / 2.2 + 0.4);
  }
  return v;
};

/** Smooth, never-static drift so the camera is always alive. */
export const drift = (frame: number, amp: number, speed = 1, seed = 0) =>
  amp * (Math.sin(frame * 0.013 * speed + seed) * 0.6 + Math.sin(frame * 0.0071 * speed + seed * 2.3) * 0.4);

/** Whip-pan: an expo in/out with peak velocity exactly at `mid` (a snare hit). */
export const whip = (frame: number, mid: number, dur = 16) => {
  const start = mid - dur / 2;
  const t = (frame - start) / dur;
  const e = (x: number) => (x <= 0 ? 0 : x >= 1 ? 1 : x < 0.5 ? Math.pow(2, 20 * x - 10) / 2 : (2 - Math.pow(2, -20 * x + 10)) / 2);
  const h = 0.5 / dur;
  const v = t <= 0 || t >= 1 ? 0 : (e(t + h) - e(t - h)) / (2 * h);
  return {p: e(t), v, active: t > 0 && t < 1};
};

/* ------------------------------------------------------------------ palette */
export const C = {
  ink: '#0F172A',
  ink2: '#334155',
  muted: '#64748B',
  faint: '#94A3B8',
  indigo: '#4F46E5',
  violet: '#6366F1',
  sky: '#0EA5E9',
  hair: 'rgba(15,23,42,0.09)',
};
export const SPACES = [
  {name: 'Zen', tint: '#14B8A6', soft: 'rgba(20,184,166,', account: 'Zen container', letter: 'Z'},
  {name: 'Work', tint: '#4F46E5', soft: 'rgba(79,70,229,', account: 'Work container', letter: 'W'},
  {name: 'Personal', tint: '#F97316', soft: 'rgba(249,115,22,', account: 'Personal container', letter: 'P'},
];

/* ------------------------------------------------------------------ stage */
/**
 * A real 3D stage: perspective 1400px, preserve-3d all the way down, with a camera
 * that dollies (translateZ), tilts (rotateX), pans (rotateY) and rolls (rotateZ).
 */
export type Cam = {x?: number; y?: number; z?: number; rx?: number; ry?: number; rz?: number; s?: number};
export const Stage: React.FC<{cam: Cam; children: React.ReactNode; bg?: React.ReactNode; blurX?: number; blurId?: string; origin?: string}> = ({
  cam,
  children,
  bg,
  blurX = 0,
  blurId = 'dirblur',
  origin = '50% 50%',
}) => {
  const {x = 0, y = 0, z = 0, rx = 0, ry = 0, rz = 0, s = 1} = cam;
  return (
    <AbsoluteFill style={{overflow: 'hidden'}}>
      {bg}
      <AbsoluteFill
        style={{
          perspective: '1400px',
          perspectiveOrigin: '50% 45%',
          filter: blurX > 0.4 ? `url(#${blurId})` : undefined,
        }}
      >
        <div
          style={{
            position: 'absolute',
            left: W / 2,
            top: H / 2,
            width: 0,
            height: 0,
            transformStyle: 'preserve-3d',
            transformOrigin: origin,
            transform: `translateZ(${z}px) rotateX(${rx}deg) rotateY(${ry}deg) rotateZ(${rz}deg) scale(${s}) translate(${x}px, ${y}px)`,
          }}
        >
          {children}
        </div>
      </AbsoluteFill>
    </AbsoluteFill>
  );
};

/** Places a child in stage space (centred on x,y) at depth z. */
export const At: React.FC<{x?: number; y?: number; z?: number; rx?: number; ry?: number; rz?: number; s?: number; w: number; h: number; children: React.ReactNode; style?: React.CSSProperties; flat?: boolean}> = ({
  x = 0,
  y = 0,
  z = 0,
  rx = 0,
  ry = 0,
  rz = 0,
  s = 1,
  w,
  h,
  children,
  style,
  flat,
}) => (
  <div
    style={{
      position: 'absolute',
      left: -w / 2,
      top: -h / 2,
      width: w,
      height: h,
      transformStyle: flat ? 'flat' : 'preserve-3d',
      transform: `translate3d(${x}px, ${y}px, ${z}px) rotateX(${rx}deg) rotateY(${ry}deg) rotateZ(${rz}deg) scale(${s})`,
      ...style,
    }}
  >
    {children}
  </div>
);

/** Directional motion-blur filter (SVG). Use with Stage's blurX. */
export const BlurDefs: React.FC<{x: number; id?: string; y?: number}> = ({x, id = 'dirblur', y = 0}) => (
  <svg width={0} height={0} style={{position: 'absolute'}}>
    <defs>
      <filter id={id} x="-10%" y="-10%" width="120%" height="120%">
        <feGaussianBlur stdDeviation={`${Math.max(0.01, x)} ${Math.max(0.01, y)}`} />
      </filter>
    </defs>
  </svg>
);

/** Speed streaks drawn over a whip-pan. */
export const Streaks: React.FC<{v: number; dir?: 1 | -1; seed?: string; vertical?: boolean}> = ({v, dir = 1, seed = 's', vertical}) => {
  if (v < 0.05) return null;
  const n = 26;
  return (
    <AbsoluteFill style={{pointerEvents: 'none', transform: vertical ? 'rotate(90deg) scale(1.8)' : undefined}}>
      {Array.from({length: n}).map((_, i) => {
        const y = random(`${seed}y${i}`) * H;
        const len = 200 + random(`${seed}l${i}`) * 900;
        const x = random(`${seed}x${i}`) * W;
        const op = clamp01(v * 0.9) * (0.25 + 0.6 * random(`${seed}o${i}`));
        return (
          <div
            key={i}
            style={{
              position: 'absolute',
              left: x - len / 2,
              top: y,
              width: len * (0.4 + v),
              height: 1.5 + random(`${seed}h${i}`) * 2,
              borderRadius: 2,
              background: `linear-gradient(${dir > 0 ? 90 : 270}deg, rgba(255,255,255,0), rgba(255,255,255,${op}), rgba(129,140,248,${op * 0.8}), rgba(255,255,255,0))`,
            }}
          />
        );
      })}
    </AbsoluteFill>
  );
};

/** Bright studio void: #F5F7FA to #FFFFFF soft radial lighting, a floor glow, and slow bokeh. */
export const Studio: React.FC<{frame: number; tint?: string; tintAmt?: number; warm?: number; dim?: number}> = ({frame, tint = '#6366F1', tintAmt = 0, warm = 0, dim = 0}) => {
  const k = kickPulse(frame);
  const bok = Array.from({length: 14}).map((_, i) => {
    const bx = random(`bx${i}`) * W;
    const by = random(`by${i}`) * H;
    const r = 40 + random(`br${i}`) * 140;
    const dx = Math.sin(frame * 0.004 + i) * 40;
    const dy = Math.cos(frame * 0.003 + i * 1.7) * 30;
    return (
      <div
        key={i}
        style={{
          position: 'absolute',
          left: bx + dx - r,
          top: by + dy - r,
          width: r * 2,
          height: r * 2,
          borderRadius: '50%',
          background: `radial-gradient(circle, rgba(${i % 3 === 0 ? '199,210,254' : '255,255,255'},${0.35 + 0.25 * random(`bo${i}`)}) 0%, rgba(255,255,255,0) 70%)`,
        }}
      />
    );
  });
  return (
    <AbsoluteFill>
      <AbsoluteFill style={{background: 'radial-gradient(ellipse 85% 80% at 50% 38%, #FFFFFF 0%, #FBFCFD 40%, #F5F7FA 100%)'}} />
      {warm > 0 && (
        <AbsoluteFill
          style={{
            opacity: warm,
            background:
              'radial-gradient(ellipse 70% 70% at 78% 12%, rgba(255,237,213,0.95) 0%, rgba(255,247,237,0.6) 40%, rgba(255,255,255,0) 75%), linear-gradient(115deg, rgba(255,255,255,0) 40%, rgba(255,244,230,0.55) 55%, rgba(255,255,255,0) 70%)',
          }}
        />
      )}
      {tintAmt > 0 && (
        <AbsoluteFill style={{opacity: tintAmt, background: `radial-gradient(ellipse 60% 55% at 50% 55%, ${tint}2E 0%, ${tint}10 45%, rgba(255,255,255,0) 75%)`}} />
      )}
      <AbsoluteFill style={{opacity: 0.25 + 0.35 * k, background: 'radial-gradient(ellipse 55% 45% at 50% 52%, rgba(199,210,254,0.55) 0%, rgba(238,242,255,0.2) 50%, rgba(255,255,255,0) 75%)'}} />
      {bok}
      <AbsoluteFill style={{background: 'linear-gradient(180deg, rgba(255,255,255,0) 72%, rgba(226,232,240,0.45) 100%)'}} />
      {dim > 0 && <AbsoluteFill style={{background: `rgba(15,23,42,${dim})`}} />}
    </AbsoluteFill>
  );
};

/* ------------------------------------------------------------------ glass */
export const glass = (alpha = 0.78): React.CSSProperties => ({
  background: `linear-gradient(155deg, rgba(255,255,255,${alpha + 0.12}) 0%, rgba(255,255,255,${alpha}) 45%, rgba(248,250,252,${alpha - 0.04}) 100%)`,
  boxShadow: [
    'inset 0 0 0 1px rgba(255,255,255,0.95)', // 1px specular hairline
    '0 0 0 1px rgba(15,23,42,0.07)',
    '0 1px 2px rgba(15,23,42,0.05)',
    '0 18px 40px -8px rgba(15,23,42,0.16)', // ambient occlusion drop shadow
    '0 40px 90px -20px rgba(49,46,129,0.18)',
  ].join(', '),
});

/** A moving specular sheen across a glass surface. */
export const Sheen: React.FC<{frame: number; period?: number; offset?: number; radius?: number; strength?: number}> = ({frame, period = 260, offset = 0, radius = 18, strength = 0.55}) => {
  const p = (((frame + offset) % period) / period) * 2.4 - 0.7;
  return (
    <div style={{position: 'absolute', inset: 0, borderRadius: radius, overflow: 'hidden', pointerEvents: 'none'}}>
      <div
        style={{
          position: 'absolute',
          top: '-50%',
          left: `${p * 100}%`,
          width: '28%',
          height: '200%',
          transform: 'rotate(18deg)',
          background: `linear-gradient(90deg, rgba(255,255,255,0), rgba(255,255,255,${strength}), rgba(255,255,255,0))`,
        }}
      />
    </div>
  );
};

/* ------------------------------------------------------------------ type */
/**
 * Mask reveal: text rises from behind a hairline divider. The divider draws first,
 * then each word springs up through it.
 */
export const MaskLine: React.FC<{
  text: string;
  frame: number;
  at: number;
  size: number;
  weight?: number;
  color?: string;
  font?: string;
  hairline?: boolean;
  exitAt?: number;
  align?: 'left' | 'center' | 'right';
  tracking?: number;
  gradient?: string;
  from?: 'below' | 'above';
}> = ({text, frame, at, size, weight = 800, color = C.ink, font = DISPLAY, hairline = true, exitAt, align = 'left', tracking = -0.035, gradient, from = 'below'}) => {
  const words = text.split(' ');
  const line = sp(frame, at - 6);
  const out = exitAt !== undefined ? sp(frame, exitAt) : 0;
  const dir = from === 'below' ? 1 : -1;
  return (
    <div style={{position: 'relative', display: 'inline-block', textAlign: align}}>
      <div style={{display: 'inline-flex', gap: size * 0.26, overflow: 'hidden', padding: `${size * 0.1}px ${size * 0.06}px ${size * 0.2}px`}}>
        {words.map((w, i) => {
          const s = sp(frame, at + i * 4);
          const y = (1 - s) * 115 * dir - out * 115 * dir;
          return (
            <span
              key={i}
              style={{
                display: 'inline-block',
                fontFamily: font,
                fontWeight: weight,
                fontSize: size,
                lineHeight: 1.02,
                letterSpacing: `${tracking}em`,
                whiteSpace: 'nowrap',
                color: gradient ? 'transparent' : color,
                backgroundImage: gradient,
                WebkitBackgroundClip: gradient ? 'text' : undefined,
                backgroundClip: gradient ? 'text' : undefined,
                transform: `translateY(${y}%)`,
              }}
            >
              {w}
            </span>
          );
        })}
      </div>
      {hairline && (
        <div
          style={{
            position: 'absolute',
            left: align === 'right' ? undefined : 0,
            right: align === 'right' ? 0 : undefined,
            bottom: from === 'below' ? size * 0.2 : undefined,
            top: from === 'above' ? size * 0.1 : undefined,
            height: 1,
            width: `${(line - out) * 100}%`,
            background: 'linear-gradient(90deg, rgba(99,102,241,0.9), rgba(99,102,241,0.15))',
            boxShadow: '0 0 8px rgba(99,102,241,0.6)',
          }}
        />
      )}
    </div>
  );
};

/** 3D-extruded type: stacked slices along -Z with a gradient face. */
export const Extruded: React.FC<{text: string; size: number; depth?: number; face?: string; side?: string; tracking?: number; weight?: number}> = ({
  text,
  size,
  depth = 18,
  face = 'linear-gradient(180deg, #1E1B4B 0%, #4F46E5 100%)',
  side = '#C7D2FE',
  tracking = -0.045,
  weight = 800,
}) => {
  const base: React.CSSProperties = {
    position: 'absolute',
    left: 0,
    top: 0,
    fontFamily: DISPLAY,
    fontWeight: weight,
    fontSize: size,
    lineHeight: 1,
    letterSpacing: `${tracking}em`,
    whiteSpace: 'nowrap',
  };
  return (
    <div style={{position: 'relative', transformStyle: 'preserve-3d', width: 'max-content', height: size * 1.1}}>
      <span style={{...base, position: 'relative', visibility: 'hidden'}}>{text}</span>
      {Array.from({length: depth}).map((_, i) => (
        <span key={i} style={{...base, color: side, opacity: 0.55 + 0.45 * (i / depth), transform: `translateZ(${-(depth - i) * 1.6}px)`}}>
          {text}
        </span>
      ))}
      <span style={{...base, color: 'transparent', backgroundImage: face, WebkitBackgroundClip: 'text', backgroundClip: 'text', transform: 'translateZ(0.5px)'}}>{text}</span>
    </div>
  );
};

export const Pill: React.FC<{children: React.ReactNode; tint?: string; style?: React.CSSProperties}> = ({children, tint = C.indigo, style}) => (
  <div
    style={{
      display: 'inline-flex',
      alignItems: 'center',
      gap: 10,
      height: 40,
      padding: '0 18px',
      borderRadius: 20,
      fontFamily: UI,
      fontWeight: 500,
      fontSize: 18,
      color: tint,
      ...glass(0.82),
      ...style,
    }}
  >
    {children}
  </div>
);

/* ------------------------------------------------------------------ keys and cursor */
export const Key3D: React.FC<{label: string; frame: number; enterAt: number; pressAt: number; w?: number; tint?: string}> = ({label, frame, enterAt, pressAt, w = 120, tint = C.indigo}) => {
  const e = sp(frame, enterAt);
  const d = frame >= pressAt ? Math.exp(-(frame - pressAt) / 6) : 0;
  const lit = frame >= pressAt ? 0.3 + 0.7 * Math.exp(-(frame - pressAt) / 16) : 0;
  const hgt = 104;
  const travel = 10 * d;
  const ring = frame >= pressAt ? clamp01(1 - (frame - pressAt) / 22) : 0;
  return (
    <div style={{position: 'relative', width: w, height: hgt + 14, opacity: clamp01(e * 1.5), transform: `translateY(${(1 - e) * 120}px) rotateX(${(1 - e) * 50}deg)`, transformStyle: 'preserve-3d'}}>
      <div style={{position: 'absolute', left: 0, right: 0, top: 14, height: hgt, borderRadius: 20, background: 'linear-gradient(180deg,#E0E7FF,#C7D2FE)', boxShadow: `0 ${20 - travel}px ${34 - travel}px rgba(49,46,129,0.25)`}} />
      <div
        style={{
          position: 'absolute',
          left: 0,
          right: 0,
          top: travel,
          height: hgt,
          borderRadius: 20,
          ...glass(0.92),
          boxShadow: `inset 0 0 0 1px rgba(255,255,255,1), inset 0 -5px 12px rgba(99,102,241,0.12), 0 0 0 1px rgba(99,102,241,${0.15 + 0.6 * lit}), 0 0 ${30 * lit}px rgba(99,102,241,${0.45 * lit})`,
          display: 'flex',
          alignItems: 'center',
          justifyContent: 'center',
          fontFamily: UI,
          fontWeight: 600,
          fontSize: label.length > 2 ? 30 : 40,
          color: lit > 0.45 ? tint : C.ink,
        }}
      >
        {label}
      </div>
      {ring > 0 && <div style={{position: 'absolute', inset: -12 - 26 * (1 - ring), top: -12 - 26 * (1 - ring) + travel, borderRadius: 32, border: `2px solid rgba(99,102,241,${0.7 * ring})`}} />}
    </div>
  );
};

export const KeyCombo: React.FC<{keys: string[]; frame: number; at: number; step?: number; exitAt?: number}> = ({keys, frame, at, step = 7, exitAt}) => {
  const out = exitAt !== undefined ? sp(frame, exitAt) : 0;
  return (
    <div style={{display: 'flex', gap: 18, alignItems: 'center', transform: `translateY(${out * 60}px)`, opacity: 1 - out, transformStyle: 'preserve-3d'}}>
      {keys.map((k, i) => (
        <React.Fragment key={i}>
          {i > 0 && <span style={{fontFamily: UI, fontWeight: 500, fontSize: 34, color: C.faint, opacity: clamp01(sp(frame, at - 10 + i * 3) * 1.4)}}>+</span>}
          <Key3D label={k} frame={frame} enterAt={at - 14 + i * 3} pressAt={at + i * step} w={k.length > 2 ? 150 : 108} />
        </React.Fragment>
      ))}
    </div>
  );
};

/** Animated cursor that follows a spring path between waypoints, with click ripple shockwaves. */
export type Waypoint = [at: number, x: number, y: number];
export const cursorPos = (frame: number, pts: Waypoint[]) => ({
  x: springTrack(frame, pts.map((p) => [p[0], p[1]] as Key), {mass: 0.8, stiffness: 120, damping: 17}),
  y: springTrack(frame, pts.map((p) => [p[0], p[2]] as Key), {mass: 0.8, stiffness: 120, damping: 17}),
});
export const Cursor: React.FC<{frame: number; x: number; y: number; clicks: number[]; grab?: boolean; scale?: number}> = ({frame, x, y, clicks, grab, scale = 1}) => {
  let press = 0;
  for (const c of clicks) if (frame >= c && frame < c + 14) press = Math.max(press, Math.exp(-(frame - c) / 4));
  return (
    <>
      {clicks.map((c, i) => {
        const t = (frame - c) / 30;
        if (t < 0 || t > 1) return null;
        const e = 1 - Math.pow(1 - t, 3);
        return (
          <React.Fragment key={i}>
            <div style={{position: 'absolute', left: x - 60 * e, top: y - 60 * e, width: 120 * e, height: 120 * e, borderRadius: '50%', border: `2px solid rgba(99,102,241,${(1 - t) * 0.9})`, boxShadow: `0 0 18px rgba(99,102,241,${(1 - t) * 0.5})`}} />
            <div style={{position: 'absolute', left: x - 30 * e, top: y - 30 * e, width: 60 * e, height: 60 * e, borderRadius: '50%', background: `rgba(99,102,241,${(1 - t) * 0.18})`}} />
          </React.Fragment>
        );
      })}
      <svg
        width={34}
        height={40}
        viewBox="0 0 34 40"
        style={{position: 'absolute', left: x - 4, top: y - 2, transform: `scale(${scale * (1 - 0.14 * press)})`, transformOrigin: '4px 2px', filter: 'drop-shadow(0 4px 6px rgba(15,23,42,0.3))', overflow: 'visible'}}
      >
        {grab ? (
          <path d="M9 14 v-6 a2.5 2.5 0 0 1 5 0 v4 v-6 a2.5 2.5 0 0 1 5 0 v6 v-4 a2.5 2.5 0 0 1 5 0 v5 v-2 a2.5 2.5 0 0 1 5 0 v11 a9 9 0 0 1 -9 9 h-3 a9 9 0 0 1 -8 -5 l-5 -9 a2.5 2.5 0 0 1 4 -3 z" fill="#fff" stroke="#0F172A" strokeWidth={1.6} strokeLinejoin="round" />
        ) : (
          <path d="M4 2 L4 30 L11 23.5 L15.5 34 L20 32 L15.6 21.8 L25 21.8 Z" fill="#0F172A" stroke="#fff" strokeWidth={2} strokeLinejoin="round" />
        )}
      </svg>
    </>
  );
};

/* ------------------------------------------------------------------ audio-reactive */
export const Waveform: React.FC<{frame: number; bars?: number; w: number; h: number; color?: string; muted?: number; gap?: number}> = ({frame, bars = 16, w, h, color = C.indigo, muted = 0, gap = 2}) => {
  const bw = (w - gap * (bars - 1)) / bars;
  return (
    <div style={{display: 'flex', alignItems: 'center', gap, width: w, height: h}}>
      {Array.from({length: bars}).map((_, i) => {
        const b = band(frame, Math.floor((i / bars) * 16));
        const v = clamp01(0.12 + b * 0.95) * (1 - 0.85 * muted);
        return <div key={i} style={{width: bw, height: Math.max(2, v * h), borderRadius: bw, background: color, opacity: 0.55 + 0.45 * v}} />;
      })}
    </div>
  );
};
export {band, level};

export const Shock: React.FC<{frame: number; at: number; x: number; y: number; size?: number; dur?: number; color?: string}> = ({frame, at, x, y, size = 600, dur = 30, color = '99,102,241'}) => {
  const t = (frame - at) / dur;
  if (t < 0 || t > 1) return null;
  const e = 1 - Math.pow(1 - t, 3);
  return (
    <div
      style={{
        position: 'absolute',
        left: x - size / 2,
        top: y - size / 2,
        width: size,
        height: size,
        borderRadius: '50%',
        transform: `scale(${0.08 + e})`,
        border: `${3 * (1 - t) + 1}px solid rgba(${color},${(1 - t) * 0.8})`,
        boxShadow: `0 0 40px rgba(${color},${(1 - t) * 0.4}), inset 0 0 40px rgba(${color},${(1 - t) * 0.25})`,
        pointerEvents: 'none',
      }}
    />
  );
};

/** Caption block used in every scene: small kicker + mask-revealed headline. */
export const Caption: React.FC<{frame: number; at: number; kicker: string; title: string; exitAt?: number; size?: number; align?: 'left' | 'center' | 'right'}> = ({frame, at, kicker, title, exitAt, size = 64, align = 'left'}) => {
  const k = sp(frame, at - 8);
  const out = exitAt !== undefined ? sp(frame, exitAt) : 0;
  return (
    <div style={{display: 'flex', flexDirection: 'column', alignItems: align === 'center' ? 'center' : align === 'right' ? 'flex-end' : 'flex-start'}}>
      <div style={{fontFamily: UI, fontWeight: 600, fontSize: 18, letterSpacing: '0.18em', color: C.indigo, opacity: clamp01(k - out), transform: `translateY(${(1 - k) * 14}px)`, marginBottom: 4}}>{kicker}</div>
      <MaskLine text={title} frame={frame} at={at} size={size} exitAt={exitAt} align={align} />
    </div>
  );
};
