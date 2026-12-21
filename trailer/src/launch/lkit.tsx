import React from 'react';
import {AbsoluteFill, Easing, random, spring} from 'remotion';
import {DISPLAY, UI} from '../fonts';
import {CompassMark} from '../components/Compass';
import {KICKS} from './beats';
import {band} from './audioBands';

export const FPS = 60;
export const W = 1920;
export const H = 1080;
/** One beat at 124 BPM in frames. Beat k sits at frame kf(k). */
export const BEAT = (60 / 124) * FPS;
export const kf = (k: number) => k * BEAT;

/* ------------------------------------------------------------------ motion */
export const UI_SPRING = {mass: 0.8, stiffness: 380, damping: 26};
export const CAM_SPRING = {mass: 0.8, stiffness: 70, damping: 13};
export const SOFT = {mass: 0.8, stiffness: 160, damping: 20};
export const BOUNCE = {mass: 0.8, stiffness: 300, damping: 14};

export const clamp01 = (v: number) => Math.max(0, Math.min(1, v));
export const mix = (a: number, b: number, t: number) => a + (b - a) * t;

/** Spring 0 -> 1 that starts at frame `at`. */
export const sp = (f: number, at: number, cfg: Partial<typeof UI_SPRING> = UI_SPRING) =>
  f < at ? 0 : spring({frame: f - at, fps: FPS, config: {...UI_SPRING, ...cfg}, durationRestThreshold: 0.0005});

/** Keyframes joined by springs: each key starts a spring from the previous value. */
export type Key = [at: number, value: number];
export const track = (f: number, keys: Key[], cfg: Partial<typeof UI_SPRING> = CAM_SPRING) => {
  let v = keys[0][1];
  for (let i = 1; i < keys.length; i++) {
    const [at, val] = keys[i];
    if (f < at) break;
    v += (val - keys[i - 1][1]) * sp(f, at, cfg);
  }
  return v;
};

/** cubic-bezier(.16, 1, .3, 1): the film's expo-out ease for camera glides. */
const expoOut = Easing.bezier(0.16, 1, 0.3, 1);
const inOut = Easing.bezier(0.65, 0, 0.35, 1);
export const ease = (f: number, a: number, b: number) => expoOut(clamp01((f - a) / (b - a)));
export const easeIO = (f: number, a: number, b: number) => inOut(clamp01((f - a) / (b - a)));

export const pulse = (f: number, hits: readonly number[], decay = 7) => {
  let v = 0;
  for (const h of hits) {
    const d = f - h;
    if (d >= 0 && d < decay * 7) v = Math.max(v, Math.exp(-d / decay));
  }
  return v;
};
export const kick = (f: number) => pulse(f, KICKS, 7);

/** Whip: expo in/out with peak velocity exactly at `mid`. */
export const whip = (f: number, mid: number, dur = 16) => {
  const t = (f - (mid - dur / 2)) / dur;
  const e = (x: number) => (x <= 0 ? 0 : x >= 1 ? 1 : x < 0.5 ? Math.pow(2, 20 * x - 10) / 2 : (2 - Math.pow(2, -20 * x + 10)) / 2);
  const h = 0.5 / dur;
  const v = t <= 0 || t >= 1 ? 0 : (e(t + h) - e(t - h)) / (2 * h);
  return {p: e(t), v};
};

export const drift = (f: number, amp: number, speed = 1, seed = 0) =>
  amp * (Math.sin(f * 0.013 * speed + seed) * 0.6 + Math.sin(f * 0.0071 * speed + seed * 2.3) * 0.4);

/* ------------------------------------------------------------------ colour */
const hex = (h: string) => [parseInt(h.slice(1, 3), 16), parseInt(h.slice(3, 5), 16), parseInt(h.slice(5, 7), 16)];
export const mixHex = (a: string, b: string, t: number) => {
  const x = hex(a);
  const y = hex(b);
  const c = x.map((v, i) => Math.round(mix(v, y[i], clamp01(t))));
  return `#${c.map((v) => v.toString(16).padStart(2, '0')).join('')}`;
};
export const rgba = (h: string, a: number) => {
  const [r, g, b] = hex(h);
  return `rgba(${r},${g},${b},${a})`;
};

export const C = {
  ink: '#0F172A',
  ink2: '#334155',
  muted: '#64748B',
  faint: '#94A3B8',
  indigo: '#4F46E5',
  hair: 'rgba(15,23,42,0.08)',
};

/** Atlas workspaces (Ctrl+1..3), each with its accent and its space tint. */
export const SPACES = [
  {name: 'Personal', accent: '#F43F5E', surface: '#F7F4F0', letter: 'P'},
  {name: 'Work', accent: '#4F46E5', surface: '#EEF3F9', letter: 'W'},
  {name: 'Study', accent: '#22A06B', surface: '#EFF5F1', letter: 'S'},
];
export const TINTS = [
  {name: 'Crisp White', c: '#F6F7F9'},
  {name: 'Warm Sand', c: '#F7F4F0'},
  {name: 'Mist Blue', c: '#EEF3F9'},
  {name: 'Sage', c: '#EFF5F1'},
  {name: 'Soft Lavender', c: '#F3F0F8'},
];
export const spaceAt = (s: number) => {
  const v = Math.max(0, Math.min(2, s));
  const i = Math.min(1, Math.floor(v));
  const t = v - i;
  return {
    accent: mixHex(SPACES[i].accent, SPACES[i + 1].accent, t),
    surface: mixHex(SPACES[i].surface, SPACES[i + 1].surface, t),
    idx: Math.round(v),
  };
};

export type Tab = {t: string; c: string; l: string};
export const TABS: Tab[][] = [
  [
    {t: 'Music', c: '#EF4444', l: 'M'},
    {t: 'Recipes', c: '#F59E0B', l: 'R'},
    {t: 'Travel ideas', c: '#0EA5E9', l: 'T'},
    {t: 'Photos', c: '#8B5CF6', l: 'P'},
    {t: 'Shopping list', c: '#10B981', l: 'S'},
  ],
  [
    {t: 'Inbox', c: '#4F46E5', l: 'I'},
    {t: 'Design review', c: '#EC4899', l: 'D'},
    {t: 'Roadmap Q1', c: '#10B981', l: 'R'},
    {t: 'Spline docs', c: '#0EA5E9', l: 'S'},
    {t: 'Pull requests', c: '#334155', l: 'P'},
    {t: 'Calendar', c: '#F97316', l: 'C'},
  ],
  [
    {t: 'Lecture notes', c: '#22A06B', l: 'L'},
    {t: 'Linear algebra', c: '#6366F1', l: 'A'},
    {t: 'Library', c: '#B45309', l: 'L'},
    {t: 'Flashcards', c: '#DB2777', l: 'F'},
    {t: 'Thesis draft', c: '#0F766E', l: 'T'},
  ],
];

/* ------------------------------------------------------------------ backgrounds */
/** Light silk: the space tint with slow, soft colour fields. */
export const Silk: React.FC<{f: number; surface?: string; accent?: string; glow?: number}> = ({f, surface = '#F6F7F9', accent = C.indigo, glow = 0}) => {
  const k = kick(f);
  const blob = (i: number, x: number, y: number, r: number, col: string, a: number) => (
    <div
      key={i}
      style={{
        position: 'absolute',
        left: x + Math.sin(f * 0.006 + i * 2) * 90 - r,
        top: y + Math.cos(f * 0.005 + i) * 60 - r,
        width: r * 2,
        height: r * 2,
        borderRadius: '50%',
        background: `radial-gradient(circle, ${rgba(col, a)} 0%, ${rgba(col, 0)} 68%)`,
      }}
    />
  );
  return (
    <AbsoluteFill style={{background: surface, overflow: 'hidden'}}>
      <AbsoluteFill style={{background: 'radial-gradient(ellipse 80% 75% at 50% 40%, rgba(255,255,255,0.95) 0%, rgba(255,255,255,0.4) 55%, rgba(255,255,255,0) 100%)'}} />
      {blob(0, 360, 260, 620, accent, 0.1 + 0.05 * glow)}
      {blob(1, 1600, 820, 700, '#A5B4FC', 0.12)}
      {blob(2, 1500, 160, 520, '#F0ABFC', 0.07)}
      {blob(3, 380, 980, 560, '#7DD3FC', 0.08)}
      <AbsoluteFill style={{opacity: 0.15 + 0.25 * k, background: `radial-gradient(ellipse 50% 40% at 50% 55%, ${rgba(accent, 0.18)} 0%, rgba(255,255,255,0) 70%)`}} />
      <AbsoluteFill style={{background: 'linear-gradient(180deg, rgba(255,255,255,0) 70%, rgba(15,23,42,0.04) 100%)'}} />
    </AbsoluteFill>
  );
};

/* ------------------------------------------------------------------ type */
const tight = (size: number) => ({fontFamily: DISPLAY, fontWeight: 800, fontSize: size, letterSpacing: '-0.045em', lineHeight: 1.0, whiteSpace: 'nowrap' as const});

/** A word that resolves out of blur on its beat. */
export const BlurWord: React.FC<{text: string; f: number; at: number; size: number; color?: string; gradient?: string; out?: number}> = ({text, f, at, size, color = '#fff', gradient, out = 0}) => {
  const s = sp(f, at, {stiffness: 170, damping: 22});
  const blur = (1 - s) * 22 + out * 18;
  return (
    <span
      style={{
        ...tight(size),
        display: 'inline-block',
        color: gradient ? 'transparent' : color,
        backgroundImage: gradient,
        WebkitBackgroundClip: gradient ? 'text' : undefined,
        backgroundClip: gradient ? 'text' : undefined,
        opacity: clamp01(s * 1.6) * (1 - out),
        filter: blur > 0.3 ? `blur(${blur}px)` : undefined,
        transform: `translateY(${(1 - s) * 24}px) scale(${1.1 - 0.1 * s + out * 0.12})`,
        padding: '0.08em 0.02em 0.14em',
      }}
    >
      {text}
    </span>
  );
};

/** Kinetic headline: each word springs up through a mask, then optionally exits upward. */
export const Headline: React.FC<{text: string; f: number; at: number; size: number; color?: string; exitAt?: number; accentLast?: string; stagger?: number; align?: 'left' | 'center'}> = ({
  text,
  f,
  at,
  size,
  color = C.ink,
  exitAt,
  accentLast,
  stagger = 4,
  align = 'left',
}) => {
  const words = text.split(' ');
  const out = exitAt !== undefined ? sp(f, exitAt, {stiffness: 260, damping: 26}) : 0;
  return (
    <div style={{display: 'flex', gap: size * 0.24, justifyContent: align === 'center' ? 'center' : 'flex-start'}}>
      {words.map((w, i) => {
        const s = sp(f, at + i * stagger, {stiffness: 320, damping: 24});
        const last = i === words.length - 1 && accentLast;
        return (
          <div key={i} style={{overflow: 'hidden', padding: `${size * 0.06}px ${size * 0.03}px ${size * 0.16}px`}}>
            <div
              style={{
                ...tight(size),
                color: last ? 'transparent' : color,
                backgroundImage: last ? accentLast : undefined,
                WebkitBackgroundClip: last ? 'text' : undefined,
                backgroundClip: last ? 'text' : undefined,
                transform: `translateY(${(1 - s) * 135 - out * 135}%) rotate(${(1 - s) * 4}deg)`,
              }}
            >
              {w}
            </div>
          </div>
        );
      })}
    </div>
  );
};

export const Kicker: React.FC<{text: string; f: number; at: number; color?: string; exitAt?: number}> = ({text, f, at, color = C.indigo, exitAt}) => {
  const s = sp(f, at);
  const out = exitAt !== undefined ? sp(f, exitAt) : 0;
  return (
    <div style={{fontFamily: UI, fontWeight: 600, fontSize: 19, letterSpacing: '0.2em', color, opacity: clamp01(s - out), transform: `translateY(${(1 - s) * 14 - out * 10}px)`}}>
      {text}
    </div>
  );
};

/* ------------------------------------------------------------------ keys */
export const Key: React.FC<{label: string; f: number; enter: number; press: number; tint?: string; dark?: boolean}> = ({label, f, enter, press, tint = C.indigo, dark}) => {
  const e = sp(f, enter, {stiffness: 300, damping: 20});
  const d = f >= press ? Math.exp(-(f - press) / 6) : 0;
  const lit = f >= press ? 0.35 + 0.65 * Math.exp(-(f - press) / 18) : 0;
  const w = label.length > 2 ? 132 : 92;
  const h = 88;
  const travel = 8 * d;
  return (
    <div style={{position: 'relative', width: w, height: h + 12, opacity: clamp01(e * 1.6), transform: `translateY(${(1 - e) * 90}px) rotateX(${(1 - e) * 60}deg)`}}>
      <div style={{position: 'absolute', left: 0, right: 0, top: 12, height: h, borderRadius: 18, background: dark ? '#1E2230' : 'linear-gradient(180deg,#E2E8F0,#CBD5E1)', boxShadow: `0 ${18 - travel}px ${30 - travel}px rgba(15,23,42,0.22)`}} />
      <div
        style={{
          position: 'absolute',
          left: 0,
          right: 0,
          top: travel,
          height: h,
          borderRadius: 18,
          background: dark ? 'linear-gradient(180deg,#2A2F3F,#232736)' : 'linear-gradient(180deg,#FFFFFF,#F4F6FA)',
          boxShadow: `inset 0 0 0 1px ${dark ? 'rgba(255,255,255,0.08)' : 'rgba(255,255,255,1)'}, inset 0 -4px 10px ${rgba(tint, 0.08)}, 0 0 0 1px ${rgba(tint, 0.14 + 0.6 * lit)}, 0 0 ${28 * lit}px ${rgba(tint, 0.45 * lit)}`,
          display: 'flex',
          alignItems: 'center',
          justifyContent: 'center',
          fontFamily: UI,
          fontWeight: 600,
          fontSize: label.length > 2 ? 26 : 34,
          color: lit > 0.5 ? tint : dark ? '#E2E8F0' : C.ink,
        }}
      >
        {label}
      </div>
    </div>
  );
};

export const Keys: React.FC<{keys: string[]; f: number; at: number; exitAt: number; tint?: string; step?: number}> = ({keys, f, at, exitAt, tint, step = 7}) => {
  const out = sp(f, exitAt, {stiffness: 260, damping: 24});
  if (f < at - 24 || out > 0.995) return null;
  return (
    <div style={{display: 'flex', gap: 14, alignItems: 'center', transform: `translateY(${out * 70}px) scale(${1 - 0.1 * out})`, opacity: 1 - out}}>
      {keys.map((k, i) => (
        <React.Fragment key={i}>
          {i > 0 && <span style={{fontFamily: UI, fontWeight: 500, fontSize: 28, color: C.faint, opacity: clamp01(sp(f, at - 10 + i * 3) * 1.4)}}>+</span>}
          <Key label={k} f={f} enter={at - 16 + i * 3} press={at + i * step} tint={tint} />
        </React.Fragment>
      ))}
    </div>
  );
};

/* ------------------------------------------------------------------ cursor */
export type WP = [at: number, x: number, y: number];
export const cursorAt = (f: number, pts: WP[]) => ({
  x: track(f, pts.map((p) => [p[0], p[1]] as Key), {stiffness: 120, damping: 17}),
  y: track(f, pts.map((p) => [p[0], p[2]] as Key), {stiffness: 120, damping: 17}),
});
export const Cursor: React.FC<{f: number; x: number; y: number; clicks?: number[]; mode?: 'arrow' | 'grab' | 'cross'; color?: string}> = ({f, x, y, clicks = [], mode = 'arrow', color = C.indigo}) => {
  let press = 0;
  for (const c of clicks) if (f >= c && f < c + 14) press = Math.max(press, Math.exp(-(f - c) / 4));
  return (
    <>
      {clicks.map((c, i) => {
        const t = (f - c) / 28;
        if (t < 0 || t > 1) return null;
        const e = 1 - Math.pow(1 - t, 3);
        return <div key={i} style={{position: 'absolute', left: x - 50 * e, top: y - 50 * e, width: 100 * e, height: 100 * e, borderRadius: '50%', border: `2px solid ${rgba(color, (1 - t) * 0.85)}`}} />;
      })}
      {mode === 'cross' ? (
        <svg width={56} height={56} viewBox="-28 -28 56 56" style={{position: 'absolute', left: x - 28, top: y - 28, overflow: 'visible', transform: `scale(${1 - 0.15 * press})`}}>
          <circle r={14} fill="none" stroke="#EF4444" strokeWidth={2} />
          <path d="M0 -26 V-8 M0 8 V26 M-26 0 H-8 M8 0 H26" stroke="#EF4444" strokeWidth={2} strokeLinecap="round" />
          <circle r={2.5} fill="#EF4444" />
        </svg>
      ) : (
        <svg width={34} height={40} viewBox="0 0 34 40" style={{position: 'absolute', left: x - 4, top: y - 2, transform: `scale(${1 - 0.14 * press})`, transformOrigin: '4px 2px', filter: 'drop-shadow(0 4px 6px rgba(15,23,42,0.3))', overflow: 'visible'}}>
          {mode === 'grab' ? (
            <path d="M9 14 v-6 a2.5 2.5 0 0 1 5 0 v4 v-6 a2.5 2.5 0 0 1 5 0 v6 v-4 a2.5 2.5 0 0 1 5 0 v5 v-2 a2.5 2.5 0 0 1 5 0 v11 a9 9 0 0 1 -9 9 h-3 a9 9 0 0 1 -8 -5 l-5 -9 a2.5 2.5 0 0 1 4 -3 z" fill="#fff" stroke="#0F172A" strokeWidth={1.6} strokeLinejoin="round" />
          ) : (
            <path d="M4 2 L4 30 L11 23.5 L15.5 34 L20 32 L15.6 21.8 L25 21.8 Z" fill="#0F172A" stroke="#fff" strokeWidth={2} strokeLinejoin="round" />
          )}
        </svg>
      )}
    </>
  );
};

/* ------------------------------------------------------------------ fx */
export const Shock: React.FC<{f: number; at: number; x: number; y: number; size?: number; color?: string}> = ({f, at, x, y, size = 420, color = '#4F46E5'}) => {
  const t = (f - at) / 28;
  if (t < 0 || t > 1) return null;
  const e = 1 - Math.pow(1 - t, 3);
  return <div style={{position: 'absolute', left: x - size / 2, top: y - size / 2, width: size, height: size, borderRadius: '50%', transform: `scale(${0.1 + e})`, border: `${3 * (1 - t) + 1}px solid ${rgba(color, (1 - t) * 0.8)}`, pointerEvents: 'none'}} />;
};

/** Particle burst: the zapped element dissolves into flecks of its own colours. */
export const Burst: React.FC<{f: number; at: number; x: number; y: number; w: number; h: number; colors: string[]; seed: string}> = ({f, at, x, y, w, h, colors, seed}) => {
  const t = (f - at) / 40;
  if (t < 0 || t > 1) return null;
  const e = 1 - Math.pow(1 - t, 3);
  return (
    <>
      {Array.from({length: 46}).map((_, i) => {
        const sx = x + (random(`${seed}x${i}`) - 0.5) * w;
        const sy = y + (random(`${seed}y${i}`) - 0.5) * h;
        const a = random(`${seed}a${i}`) * Math.PI * 2;
        const d = 60 + random(`${seed}d${i}`) * 220;
        const r = 3 + random(`${seed}r${i}`) * 7;
        return (
          <div
            key={i}
            style={{
              position: 'absolute',
              left: sx + Math.cos(a) * d * e - r,
              top: sy + Math.sin(a) * d * e - r + 40 * t * t,
              width: r * 2 * (1 - t * 0.7),
              height: r * 2 * (1 - t * 0.7),
              borderRadius: i % 3 ? '50%' : 2,
              background: colors[i % colors.length],
              opacity: 1 - t,
            }}
          />
        );
      })}
    </>
  );
};

export const Streaks: React.FC<{v: number; seed?: string; dir?: number}> = ({v, seed = 's', dir = 1}) => {
  if (v < 0.05) return null;
  return (
    <AbsoluteFill style={{pointerEvents: 'none'}}>
      {Array.from({length: 24}).map((_, i) => {
        const y = random(`${seed}y${i}`) * H;
        const len = 220 + random(`${seed}l${i}`) * 900;
        const x = random(`${seed}x${i}`) * W;
        const op = clamp01(v * 0.8) * (0.25 + 0.55 * random(`${seed}o${i}`));
        return <div key={i} style={{position: 'absolute', left: x - len / 2, top: y, width: len * (0.4 + v), height: 1.5 + random(`${seed}h${i}`) * 2, borderRadius: 2, background: `linear-gradient(${dir > 0 ? 90 : 270}deg, rgba(255,255,255,0), rgba(255,255,255,${op}), rgba(129,140,248,${op * 0.7}), rgba(255,255,255,0))`}} />;
      })}
    </AbsoluteFill>
  );
};

/* ------------------------------------------------------------------ 3D stage */
export type Cam = {x?: number; y?: number; z?: number; rx?: number; ry?: number; rz?: number; s?: number};
export const Stage: React.FC<{cam: Cam; children: React.ReactNode; persp?: number}> = ({cam, children, persp = 1600}) => {
  const {x = 0, y = 0, z = 0, rx = 0, ry = 0, rz = 0, s = 1} = cam;
  return (
    <AbsoluteFill style={{perspective: `${persp}px`, perspectiveOrigin: '50% 46%'}}>
      <div style={{position: 'absolute', left: W / 2, top: H / 2, width: 0, height: 0, transformStyle: 'preserve-3d', transform: `translateZ(${z}px) rotateX(${rx}deg) rotateY(${ry}deg) rotateZ(${rz}deg) scale(${s}) translate(${x}px, ${y}px)`}}>
        {children}
      </div>
    </AbsoluteFill>
  );
};
export const At: React.FC<{x?: number; y?: number; z?: number; rx?: number; ry?: number; rz?: number; s?: number; w: number; h: number; children: React.ReactNode; style?: React.CSSProperties}> = ({x = 0, y = 0, z = 0, rx = 0, ry = 0, rz = 0, s = 1, w, h, children, style}) => (
  <div style={{position: 'absolute', left: -w / 2, top: -h / 2, width: w, height: h, transformStyle: 'preserve-3d', transform: `translate3d(${x}px, ${y}px, ${z}px) rotateX(${rx}deg) rotateY(${ry}deg) rotateZ(${rz}deg) scale(${s})`, ...style}}>
    {children}
  </div>
);

/* ------------------------------------------------------------------ the Atlas window */
export const BW = 1280;
export const BH = 780;
export const TOP = 52;
export const PILLS_H = 46;
export const ROW_H = 40;
export const ROW_GAP = 4;
/** y of sidebar tab row i (window space, row top). */
export const rowY = (i: number) => TOP + 12 + PILLS_H + 22 + i * (ROW_H + ROW_GAP);

export const Favicon: React.FC<{tab: Tab; size?: number; dim?: number}> = ({tab, size = 22, dim = 0}) => (
  <div style={{width: size, height: size, borderRadius: size * 0.3, background: tab.c, color: '#fff', fontFamily: UI, fontWeight: 600, fontSize: size * 0.55, display: 'flex', alignItems: 'center', justifyContent: 'center', flex: 'none', filter: dim > 0.01 ? `grayscale(${dim})` : undefined, opacity: 1 - 0.5 * dim}}>
    {tab.l}
  </div>
);

const Pills: React.FC<{w: number; space: number}> = ({w, space}) => {
  const idx = Math.round(Math.max(0, Math.min(2, space)));
  if (w < 120) {
    const s = SPACES[idx];
    return (
      <div style={{display: 'flex', justifyContent: 'center', height: PILLS_H, alignItems: 'center'}}>
        <div style={{width: 34, height: 34, borderRadius: 11, background: rgba(s.accent, 0.14), boxShadow: `inset 0 0 0 1px ${rgba(s.accent, 0.35)}`, display: 'flex', alignItems: 'center', justifyContent: 'center', fontFamily: UI, fontWeight: 700, fontSize: 14, color: s.accent}}>{s.letter}</div>
      </div>
    );
  }
  const op = clamp01((w - 150) / 70);
  return (
    <div style={{display: 'flex', gap: 4, height: PILLS_H, alignItems: 'center', padding: 4, boxSizing: 'border-box', borderRadius: 13, background: 'rgba(15,23,42,0.04)', opacity: 0.4 + 0.6 * op}}>
      {SPACES.map((s, i) => {
        const on = clamp01(1 - Math.abs(space - i));
        return (
          <div key={i} style={{flex: 1, height: 36, borderRadius: 10, display: 'flex', alignItems: 'center', justifyContent: 'center', gap: 6, background: `rgba(255,255,255,${0.95 * on})`, boxShadow: on > 0.05 ? `0 1px 2px rgba(15,23,42,${0.08 * on}), 0 0 0 1px ${rgba(s.accent, 0.3 * on)}` : 'none'}}>
            <div style={{width: 8, height: 8, borderRadius: 4, background: s.accent, boxShadow: `0 0 ${8 * on}px ${s.accent}`}} />
            <span style={{fontFamily: UI, fontWeight: 600, fontSize: 12, color: on > 0.5 ? C.ink : C.muted, whiteSpace: 'nowrap'}}>{s.name}</span>
          </div>
        );
      })}
    </div>
  );
};

export const SideRail: React.FC<{w: number; space: number; tabs: Tab[]; active?: number; tabIn?: number; lift?: number; sleeping?: number; accent: string}> = ({w, space, tabs, active = 0, tabIn = 1, lift = -1, sleeping = 0, accent}) => {
  const icon = w < 120;
  const textOp = clamp01((w - 130) / 90);
  return (
    <div style={{position: 'absolute', inset: 0, padding: icon ? '12px 0' : '12px 12px', boxSizing: 'border-box', overflow: 'hidden'}}>
      <Pills w={w} space={space} />
      <div style={{height: 22, display: 'flex', alignItems: 'flex-end', paddingBottom: 6, boxSizing: 'border-box', paddingLeft: icon ? 0 : 6, justifyContent: icon ? 'center' : 'flex-start'}}>
        {icon ? <div style={{width: 18, height: 1, background: C.hair}} /> : <span style={{fontFamily: UI, fontSize: 11, fontWeight: 600, letterSpacing: '0.08em', color: C.faint, opacity: textOp}}>TABS</span>}
      </div>
      {tabs.map((tab, i) => {
        const vis = clamp01(tabIn * (tabs.length + 2) - i);
        const sleep = i === active ? 0 : clamp01(sleeping * 3 - i * 0.35);
        const box: React.CSSProperties = {height: ROW_H, margin: icon ? `0 8px ${ROW_GAP}px` : `0 0 ${ROW_GAP}px`, borderRadius: 10};
        if (i === lift) return <div key={i} style={{...box, boxShadow: `inset 0 0 0 1.5px ${rgba(accent, 0.35)}`, background: rgba(accent, 0.05)}} />;
        return (
          <div
            key={i}
            style={{
              ...box,
              display: 'flex',
              alignItems: 'center',
              gap: 10,
              padding: icon ? 0 : '0 10px',
              justifyContent: icon ? 'center' : 'flex-start',
              background: i === active ? 'rgba(255,255,255,0.96)' : 'transparent',
              boxShadow: i === active ? `0 1px 2px rgba(15,23,42,0.06), 0 6px 14px rgba(15,23,42,0.06), inset 0 0 0 1px ${rgba(accent, 0.22)}` : 'none',
              opacity: vis,
              transform: `translateX(${(1 - vis) * -26}px)`,
              position: 'relative',
            }}
          >
            <Favicon tab={tab} dim={sleep} />
            {textOp > 0.01 && <span style={{fontFamily: UI, fontWeight: 500, fontSize: 14, color: i === active ? C.ink : C.ink2, opacity: textOp * (1 - 0.45 * sleep), whiteSpace: 'nowrap'}}>{tab.t}</span>}
            {sleep > 0.02 && !icon && (
              <span style={{marginLeft: 'auto', fontFamily: UI, fontWeight: 700, fontSize: 11, color: '#6366F1', opacity: sleep, transform: `translateY(${(1 - sleep) * 6}px)`}}>z z</span>
            )}
          </div>
        );
      })}
      <div style={{position: 'absolute', left: icon ? 8 : 12, right: icon ? 8 : 12, bottom: 12, height: 40, borderRadius: 10, display: 'flex', alignItems: 'center', justifyContent: icon ? 'center' : 'flex-start', gap: 10, padding: icon ? 0 : '0 12px', boxShadow: 'inset 0 0 0 1px rgba(15,23,42,0.06)'}}>
        <span style={{fontFamily: UI, fontSize: 20, color: C.muted, lineHeight: 1}}>+</span>
        {textOp > 0.01 && <span style={{fontFamily: UI, fontSize: 13.5, color: C.muted, opacity: textOp}}>New tab</span>}
      </div>
    </div>
  );
};

export const ShieldIcon: React.FC<{size?: number; color?: string}> = ({size = 14, color = '#22A06B'}) => (
  <svg width={size} height={size} viewBox="0 0 24 24" style={{flex: 'none'}}>
    <path d="M12 2.5 L20 5.5 V11.5 C20 16.5 16.6 20.2 12 21.5 C7.4 20.2 4 16.5 4 11.5 V5.5 Z" fill={rgba(color, 0.15)} stroke={color} strokeWidth={2} strokeLinejoin="round" />
    <path d="M8.5 12 L11 14.5 L15.5 9.5" fill="none" stroke={color} strokeWidth={2} strokeLinecap="round" strokeLinejoin="round" />
  </svg>
);

export const MediaPill: React.FC<{f: number; scale?: number; glow?: number}> = ({f, scale = 1, glow = 0}) => (
  <div style={{height: 30, borderRadius: 15, display: 'flex', alignItems: 'center', gap: 8, padding: '0 8px 0 4px', background: 'rgba(255,255,255,0.97)', boxShadow: `inset 0 0 0 1px rgba(15,23,42,0.08), 0 4px 12px rgba(15,23,42,0.08), 0 0 ${24 * glow}px ${rgba('#F43F5E', 0.5 * glow)}`, transform: `scale(${scale})`, transformOrigin: '100% 50%', flex: 'none'}}>
    <div style={{width: 22, height: 22, borderRadius: 11, background: 'conic-gradient(from 40deg, #F43F5E, #F97316, #EC4899, #F43F5E)', flex: 'none', transform: `rotate(${f * 2}deg)`}} />
    <span style={{fontFamily: UI, fontWeight: 600, fontSize: 12, color: C.ink, whiteSpace: 'nowrap'}}>Lo-fi radio</span>
    <div style={{display: 'flex', alignItems: 'center', gap: 1.5, height: 16}}>
      {Array.from({length: 12}).map((_, i) => {
        const v = clamp01(0.15 + band(f, i + 1) * 0.95);
        return <div key={i} style={{width: 2.5, height: Math.max(2, v * 16), borderRadius: 2, background: '#F43F5E', opacity: 0.55 + 0.45 * v}} />;
      })}
    </div>
    <svg width={14} height={14} viewBox="0 0 24 24"><rect x={6} y={5} width={4} height={14} rx={1} fill={C.ink2} /><rect x={14} y={5} width={4} height={14} rx={1} fill={C.ink2} /></svg>
  </div>
);

export type WinProps = {
  f: number;
  sidebarW?: number;
  space?: number;
  accent?: string;
  surface?: string;
  tabs?: Tab[];
  active?: number;
  tabIn?: number;
  lift?: number;
  sleeping?: number;
  url?: string;
  page: React.ReactNode;
  page2?: React.ReactNode;
  split?: number;
  splitPos?: number;
  splitFlex?: number;
  activePane?: number; // 0..1 ring position
  media?: React.ReactNode;
  shield?: number; // blocked count, shown in the omnibox
  explode?: number;
  asm?: [number, number, number, number]; // base, side, top, view
  dofView?: number;
  dofChrome?: number;
  topTabs?: number; // 0..1 tab strip on top (sidebar should be 0)
  zen?: number; // 0..1 Zen strip
  ai?: number; // 0..1 AI panel
  overlay?: React.ReactNode;
};

export const AtlasWin: React.FC<WinProps> = ({
  f,
  sidebarW = 248,
  space = 1,
  accent,
  surface,
  tabs,
  active = 0,
  tabIn = 1,
  lift = -1,
  sleeping = 0,
  url = 'atlas://start',
  page,
  page2,
  split = 0,
  splitPos = 0.5,
  splitFlex = 0,
  activePane = 0,
  media,
  shield,
  explode = 0,
  asm = [1, 1, 1, 1],
  dofView = 0,
  dofChrome = 0,
  topTabs = 0,
  zen = 0,
  ai = 0,
  overlay,
}) => {
  const sa = spaceAt(space);
  const acc = accent ?? sa.accent;
  const surf = surface ?? sa.surface;
  const tabList = tabs ?? TABS[sa.idx];
  const [aBase, aSide, aTop, aView] = asm;
  const topH = mix(TOP, 30, zen);
  const stripH = 40 * topTabs;
  const sw = sidebarW * (1 - zen);
  const aiW = 360 * ai;
  const vx = sw > 4 ? sw + 8 : 8;
  const vy = topH + stripH + 4;
  const vw = BW - vx - 8 - aiW - (ai > 0.01 ? 8 * ai : 0);
  const vh = BH - vy - 8;
  const zSide = 40 + 160 * explode + (1 - aSide) * 420;
  const zTop = 60 + 240 * explode + (1 - aTop) * 520;
  const zView = 20 + 90 * explode + (1 - aView) * 700;
  const lay: React.CSSProperties = {position: 'absolute', transformStyle: 'flat'};
  const ao = (z: number) => `0 ${8 + z * 0.22}px ${18 + z * 0.45}px -6px rgba(15,23,42,${0.1 + z * 0.0005})`;
  const gap = 10 * split;
  const leftW = mix(vw, (vw - gap) * splitPos, split);
  const rightW = vw - leftW - gap;
  const ringX = mix(0, leftW + gap, activePane);
  const ringW = mix(leftW, rightW, activePane);
  return (
    <div style={{position: 'relative', width: BW, height: BH, transformStyle: 'preserve-3d'}}>
      {/* shadow plate */}
      <div style={{...lay, left: 40, right: 40, top: 60, bottom: -40, borderRadius: 40, background: 'rgba(30,27,75,0.22)', filter: 'blur(38px)', transform: `translateZ(${-40 - 120 * explode}px)`, opacity: aBase * (1 - 0.4 * explode)}} />
      {/* chrome */}
      <div
        style={{
          ...lay,
          inset: 0,
          borderRadius: 18,
          background: `linear-gradient(165deg, ${mixHex(surf, '#FFFFFF', 0.35)} 0%, ${surf} 60%, ${mixHex(surf, acc, 0.06)} 100%)`,
          boxShadow: `inset 0 0 0 1px rgba(255,255,255,0.9), 0 0 0 1px ${rgba(acc, 0.16)}, 0 30px 70px -20px rgba(15,23,42,0.28)`,
          transform: `scale(${mix(0.86, 1, aBase)})`,
          opacity: clamp01(aBase * 1.5),
          filter: dofChrome > 0.3 ? `blur(${dofChrome}px)` : undefined,
        }}
      />
      {/* page card(s) */}
      <div style={{...lay, left: vx, top: vy, width: vw, height: vh, transform: `translateZ(${zView}px) translateY(${(1 - aView) * 120}px)`, opacity: clamp01(aView * 1.5), filter: dofView > 0.3 ? `blur(${dofView}px)` : undefined}}>
        <div style={{position: 'absolute', left: 0, top: 0, width: leftW, height: vh, borderRadius: 12, overflow: 'hidden', background: '#fff', boxShadow: `0 0 0 1px rgba(15,23,42,0.07), ${ao(zView)}`}}>{page}</div>
        {split > 0.002 && (
          <div style={{position: 'absolute', left: leftW + gap, top: 0, width: rightW, height: vh, borderRadius: 12, overflow: 'hidden', background: '#fff', boxShadow: `0 0 0 1px rgba(15,23,42,0.07), ${ao(zView)}`, opacity: clamp01(split * 2)}}>{page2}</div>
        )}
        {split > 0.002 && (
          <>
            <div style={{position: 'absolute', left: ringX - 3, top: -3, width: ringW + 6, height: vh + 6, borderRadius: 14, boxShadow: `0 0 0 2px ${rgba(acc, 0.9 * clamp01(split))}, 0 0 18px ${rgba(acc, 0.35 * clamp01(split))}`, pointerEvents: 'none'}} />
            <svg width={40} height={vh} style={{position: 'absolute', left: leftW + gap / 2 - 20, top: 0, overflow: 'visible'}}>
              <path d={`M20 8 Q ${20 + splitFlex} ${vh / 2} 20 ${vh - 8}`} stroke={acc} strokeWidth={1.2} fill="none" opacity={clamp01(split) * 0.7} />
              <rect x={16.5 + splitFlex / 2} y={vh / 2 - 24} width={7} height={48} rx={3.5} fill="#fff" stroke={acc} strokeWidth={1.2} opacity={clamp01(split)} />
            </svg>
          </>
        )}
      </div>
      {/* AI panel */}
      {ai > 0.01 && (
        <div style={{...lay, left: BW - 8 - aiW, top: vy, width: 360, height: vh, transform: `translateZ(${zView + 20}px) translateX(${(1 - ai) * 60}px)`, opacity: clamp01(ai * 1.4)}}>
          <AIPanel f={f} accent={acc} />
        </div>
      )}
      {/* sidebar */}
      {sw > 4 && (
        <div style={{...lay, left: 0, top: topH, width: sw, height: BH - topH, transform: `translateZ(${zSide}px) translateX(${(1 - aSide) * -240}px)`, opacity: clamp01(aSide * 1.4), filter: dofChrome > 0.3 ? `blur(${dofChrome}px)` : undefined}}>
          <SideRail w={sw} space={space} tabs={tabList} active={active} tabIn={tabIn} lift={lift} sleeping={sleeping} accent={acc} />
        </div>
      )}
      {/* tab strip (tabs on top) */}
      {topTabs > 0.01 && (
        <div style={{...lay, left: 8, top: topH, width: BW - 16, height: stripH, transform: `translateZ(${zTop - 10}px)`, opacity: topTabs, display: 'flex', gap: 6, alignItems: 'center', overflow: 'hidden'}}>
          {tabList.slice(0, 6).map((t, i) => (
            <div key={i} style={{height: 32, width: 176, borderRadius: 9, display: 'flex', alignItems: 'center', gap: 8, padding: '0 10px', boxSizing: 'border-box', background: i === active ? '#fff' : 'rgba(255,255,255,0.35)', boxShadow: i === active ? `0 1px 2px rgba(15,23,42,0.08), inset 0 0 0 1px ${rgba(acc, 0.2)}` : 'inset 0 0 0 1px rgba(15,23,42,0.04)', flex: 'none', transform: `translateY(${(1 - clamp01(topTabs * 7 - i)) * -14}px)`}}>
              <Favicon tab={t} size={18} />
              <span style={{fontFamily: UI, fontSize: 13, fontWeight: 500, color: C.ink2, whiteSpace: 'nowrap'}}>{t.t}</span>
            </div>
          ))}
        </div>
      )}
      {/* top bar */}
      <div style={{...lay, left: 0, top: 0, width: BW, height: topH, transform: `translateZ(${zTop}px) translateY(${(1 - aTop) * -180}px)`, opacity: clamp01(aTop * 1.4), filter: dofChrome > 0.3 ? `blur(${dofChrome}px)` : undefined}}>
        <TopBar f={f} left={zen > 0.5 ? 0 : sw} url={url} accent={acc} media={media} shield={shield} zen={zen} />
      </div>
      {/* hairline rim */}
      <div style={{...lay, inset: 0, borderRadius: 18, boxShadow: `inset 0 0 0 1px rgba(255,255,255,0.95)`, transform: 'translateZ(1px)', opacity: aBase, pointerEvents: 'none'}} />
      {overlay && <div style={{position: 'absolute', inset: 0, transformStyle: 'preserve-3d'}}>{overlay}</div>}
    </div>
  );
};

const TopBar: React.FC<{f: number; left: number; url: string; accent: string; media?: React.ReactNode; shield?: number; zen: number}> = ({f, left, url, accent, media, shield, zen}) => {
  if (zen > 0.5) {
    return (
      <div style={{position: 'absolute', inset: 0, display: 'flex', alignItems: 'center', padding: '0 14px', gap: 10}}>
        <CompassMark size={16} ink={accent} />
        <span style={{fontFamily: UI, fontSize: 12, color: C.muted}}>{url}</span>
        <div style={{marginLeft: 'auto', display: 'flex', alignItems: 'center', gap: 6, height: 20, padding: '0 8px', borderRadius: 10, background: rgba(accent, 0.1), boxShadow: `inset 0 0 0 1px ${rgba(accent, 0.25)}`}}>
          <span style={{fontFamily: UI, fontWeight: 700, fontSize: 10.5, color: accent, letterSpacing: '0.06em'}}>RAM</span>
          {Array.from({length: 5}).map((_, i) => (
            <div key={i} style={{width: 3, height: 4 + 6 * (0.5 + 0.5 * Math.sin(f * 0.08 + i)), borderRadius: 2, background: accent, opacity: 0.7}} />
          ))}
        </div>
        <span style={{fontFamily: UI, fontWeight: 600, fontSize: 10.5, color: C.faint, letterSpacing: '0.08em'}}>ZEN</span>
      </div>
    );
  }
  return (
    <div style={{position: 'absolute', inset: 0}}>
      <div style={{position: 'absolute', left: 18, top: 14, display: 'flex', alignItems: 'center', gap: 9}}>
        <CompassMark size={24} ink={accent} />
        <span style={{fontFamily: DISPLAY, fontWeight: 700, fontSize: 16, color: C.ink, letterSpacing: '-0.02em', opacity: clamp01((left - 120) / 80)}}>Atlas</span>
      </div>
      <div style={{position: 'absolute', left: Math.max(left + 14, 150), right: 250, top: 10, height: 32, borderRadius: 16, background: '#fff', boxShadow: 'inset 0 0 0 1px rgba(15,23,42,0.08)', display: 'flex', alignItems: 'center', padding: '0 12px 0 14px', gap: 9}}>
        <svg width={12} height={12} viewBox="0 0 24 24"><rect x={5} y={10} width={14} height={11} rx={2.5} fill={C.faint} /><path d="M8 10 v-3 a4 4 0 0 1 8 0 v3" stroke={C.faint} strokeWidth={2.4} fill="none" /></svg>
        <span style={{fontFamily: UI, fontSize: 13.5, color: C.ink2, whiteSpace: 'nowrap'}}>{url}</span>
        <div style={{marginLeft: 'auto', display: 'flex', alignItems: 'center', gap: 8}}>
          {shield !== undefined && (
            <div style={{display: 'flex', alignItems: 'center', gap: 5, height: 22, padding: '0 8px 0 6px', borderRadius: 11, background: 'rgba(34,160,107,0.1)'}}>
              <ShieldIcon size={13} />
              <span style={{fontFamily: UI, fontWeight: 700, fontSize: 11.5, color: '#15803D', fontVariantNumeric: 'tabular-nums'}}>{Math.round(shield)}</span>
            </div>
          )}
          <span style={{fontFamily: UI, fontSize: 11, fontWeight: 600, color: C.faint, padding: '2px 7px', borderRadius: 6, boxShadow: 'inset 0 0 0 1px rgba(15,23,42,0.1)'}}>Ctrl K</span>
        </div>
      </div>
      <div style={{position: 'absolute', right: 118, top: 11, display: 'flex', alignItems: 'center', gap: 10}}>{media}</div>
      <div style={{position: 'absolute', right: 20, top: 20, display: 'flex', gap: 22}}>
        <div style={{width: 12, height: 1.5, background: C.muted, marginTop: 5}} />
        <div style={{width: 11, height: 11, border: `1.5px solid ${C.muted}`, boxSizing: 'border-box', borderRadius: 2}} />
        <svg width={12} height={12} viewBox="0 0 12 12"><path d="M1 1 L11 11 M11 1 L1 11" stroke={C.muted} strokeWidth={1.5} /></svg>
      </div>
    </div>
  );
};

const AIPanel: React.FC<{f: number; accent: string}> = ({accent}) => (
  <div style={{position: 'absolute', inset: 0, borderRadius: 12, background: '#fff', boxShadow: '0 0 0 1px rgba(15,23,42,0.07), 0 20px 40px -12px rgba(15,23,42,0.18)', padding: 18, boxSizing: 'border-box', display: 'flex', flexDirection: 'column', gap: 12}}>
    <div style={{display: 'flex', alignItems: 'center', gap: 8}}>
      <div style={{width: 22, height: 22, borderRadius: 7, background: `linear-gradient(135deg, ${accent}, #A855F7)`}} />
      <span style={{fontFamily: UI, fontWeight: 600, fontSize: 14, color: C.ink}}>Ask about this page</span>
      <span style={{marginLeft: 'auto', fontFamily: UI, fontSize: 11, fontWeight: 600, color: C.faint, padding: '2px 6px', borderRadius: 6, boxShadow: 'inset 0 0 0 1px rgba(15,23,42,0.1)'}}>Ctrl E</span>
    </div>
    <div style={{alignSelf: 'flex-end', maxWidth: 250, padding: '10px 12px', borderRadius: '14px 14px 4px 14px', background: rgba(accent, 0.1), fontFamily: UI, fontSize: 13, color: C.ink, lineHeight: 1.4}}>Summarise the milestones</div>
    <div style={{maxWidth: 290, padding: '10px 12px', borderRadius: '14px 14px 14px 4px', background: '#F6F7F9', fontFamily: UI, fontSize: 13, color: C.ink2, lineHeight: 1.45}}>
      Three milestones: beta in week 4, design freeze in week 7, launch review in week 11.
    </div>
    <div style={{marginTop: 'auto', height: 40, borderRadius: 12, boxShadow: 'inset 0 0 0 1px rgba(15,23,42,0.1)', display: 'flex', alignItems: 'center', padding: '0 12px', fontFamily: UI, fontSize: 13, color: C.faint}}>Ask a follow-up…</div>
  </div>
);

/* ------------------------------------------------------------------ pages */
const Bar: React.FC<{w: number | string; h?: number; c?: string; mb?: number}> = ({w, h = 9, c = '#E5E9F0', mb = 9}) => <div style={{width: w, height: h, borderRadius: h / 2, background: c, marginBottom: mb}} />;

export const StartPage: React.FC<{accent?: string; tabs?: Tab[]}> = ({accent = C.indigo, tabs = TABS[1]}) => (
  <div style={{position: 'absolute', inset: 0, background: `linear-gradient(180deg,#FFFFFF 0%, ${rgba(accent, 0.05)} 100%)`, display: 'flex', flexDirection: 'column', alignItems: 'center', justifyContent: 'center'}}>
    <CompassMark size={58} ink={accent} />
    <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 34, color: C.ink, marginTop: 16, letterSpacing: '-0.035em'}}>Good morning</div>
    <div style={{marginTop: 22, width: 520, height: 50, borderRadius: 25, background: '#fff', boxShadow: `0 0 0 1px rgba(15,23,42,0.08), 0 10px 30px ${rgba(accent, 0.1)}`, display: 'flex', alignItems: 'center', padding: '0 20px', fontFamily: UI, fontSize: 15, color: C.faint}}>Search or type a command</div>
    <div style={{display: 'flex', gap: 16, marginTop: 30}}>
      {tabs.slice(0, 5).map((t, i) => (
        <div key={i} style={{width: 76, height: 76, borderRadius: 18, background: '#F6F7F9', display: 'flex', alignItems: 'center', justifyContent: 'center'}}>
          <Favicon tab={t} size={30} />
        </div>
      ))}
    </div>
  </div>
);

export const DocsPage: React.FC<{title?: string; crumb?: string; accent?: string}> = ({title = 'Roadmap Q1', crumb = 'Docs / Planning', accent = C.indigo}) => (
  <div style={{position: 'absolute', inset: 0, background: '#fff', padding: '30px 40px', boxSizing: 'border-box'}}>
    <div style={{fontFamily: UI, fontSize: 12, color: C.muted, marginBottom: 10}}>{crumb}</div>
    <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 30, color: C.ink, letterSpacing: '-0.035em', marginBottom: 18}}>{title}</div>
    {['Overview', 'Curves and control points', 'Examples'].map((s, k) => (
      <div key={k} style={{marginBottom: 20}}>
        <div style={{fontFamily: UI, fontWeight: 600, fontSize: 15, color: C.ink, marginBottom: 10}}>{s}</div>
        <Bar w="94%" />
        <Bar w="86%" />
        <Bar w="58%" />
      </div>
    ))}
    <div style={{display: 'flex', gap: 12}}>
      <div style={{flex: 1, height: 96, borderRadius: 12, background: rgba(accent, 0.08), position: 'relative', overflow: 'hidden'}}>
        <svg width="100%" height="100%" viewBox="0 0 300 96" preserveAspectRatio="none"><path d="M10 80 C 80 -10, 160 120, 290 20" stroke={accent} strokeWidth={2.5} fill="none" /></svg>
      </div>
      <div style={{flex: 1, height: 96, borderRadius: 12, background: '#ECFDF5'}} />
      <div style={{flex: 1, height: 96, borderRadius: 12, background: '#FEF3C7'}} />
    </div>
  </div>
);

export const ReviewPage: React.FC = () => (
  <div style={{position: 'absolute', inset: 0, background: '#fff', padding: '26px 30px', boxSizing: 'border-box'}}>
    <div style={{fontFamily: UI, fontSize: 12, color: C.muted, marginBottom: 8}}>Design review · v3</div>
    <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 26, color: C.ink, letterSpacing: '-0.035em', marginBottom: 16}}>Onboarding screens</div>
    <div style={{display: 'grid', gridTemplateColumns: '1fr 1fr', gap: 12}}>
      {['linear-gradient(135deg,#FCE7F3,#FBCFE8)', 'linear-gradient(135deg,#E0E7FF,#C7D2FE)', 'linear-gradient(135deg,#DCFCE7,#BBF7D0)', 'linear-gradient(135deg,#FEF3C7,#FDE68A)'].map((g, i) => (
        <div key={i} style={{height: 150, borderRadius: 12, background: g, position: 'relative'}}>
          <div style={{position: 'absolute', left: 14, bottom: 14, width: '50%', height: 10, borderRadius: 5, background: 'rgba(255,255,255,0.8)'}} />
        </div>
      ))}
    </div>
    <div style={{marginTop: 16, display: 'flex', alignItems: 'center', gap: 10}}>
      <div style={{width: 26, height: 26, borderRadius: 13, background: '#EC4899'}} />
      <Bar w="60%" mb={0} />
    </div>
  </div>
);

export const DropZone: React.FC<{accent: string; hot: number}> = ({accent, hot}) => (
  <div style={{position: 'absolute', inset: 14, borderRadius: 12, border: `2px dashed ${rgba(accent, 0.35 + 0.5 * hot)}`, background: rgba(accent, 0.03 + 0.07 * hot), display: 'flex', flexDirection: 'column', alignItems: 'center', justifyContent: 'center', gap: 10}}>
    <div style={{width: 46, height: 46, borderRadius: 23, background: rgba(accent, 0.12), display: 'flex', alignItems: 'center', justifyContent: 'center', fontFamily: UI, fontSize: 28, color: accent, transform: `scale(${1 + 0.12 * hot})`}}>+</div>
    <span style={{fontFamily: UI, fontWeight: 600, fontSize: 15, color: accent}}>Drop a tab here</span>
  </div>
);

export const StorePage: React.FC<{added: number; pressed: number}> = ({added, pressed}) => (
  <div style={{position: 'absolute', inset: 0, background: '#fff', padding: '26px 40px', boxSizing: 'border-box'}}>
    <div style={{display: 'flex', alignItems: 'center', gap: 10, marginBottom: 26}}>
      <div style={{width: 26, height: 26, borderRadius: 7, background: 'linear-gradient(135deg,#94A3B8,#475569)'}} />
      <span style={{fontFamily: UI, fontWeight: 600, fontSize: 16, color: C.ink}}>Extensions</span>
      <div style={{marginLeft: 24, flex: 1, maxWidth: 420, height: 34, borderRadius: 17, background: '#F1F5F9'}} />
    </div>
    <div style={{display: 'flex', gap: 26, alignItems: 'center', marginBottom: 26}}>
      <div style={{width: 110, height: 110, borderRadius: 26, background: 'linear-gradient(135deg,#22D3EE,#6366F1)', display: 'flex', alignItems: 'center', justifyContent: 'center', boxShadow: '0 16px 30px rgba(99,102,241,0.3)'}}>
        <div style={{width: 42, height: 42, borderRadius: 21, border: '6px solid #fff', boxSizing: 'border-box'}} />
      </div>
      <div style={{flex: 1}}>
        <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 32, color: C.ink, letterSpacing: '-0.035em'}}>Focus Timer</div>
        <div style={{fontFamily: UI, fontSize: 14, color: C.muted, marginTop: 6}}>Productivity extension</div>
      </div>
      <div style={{padding: '0 26px', height: 50, borderRadius: 25, background: added > 0.5 ? '#E2E8F0' : '#2563EB', color: added > 0.5 ? C.ink2 : '#fff', fontFamily: UI, fontWeight: 600, fontSize: 17, display: 'flex', alignItems: 'center', transform: `scale(${1 - 0.06 * pressed})`, boxShadow: added > 0.5 ? 'none' : '0 10px 24px rgba(37,99,235,0.35)'}}>
        {added > 0.5 ? 'Installed' : 'Add extension'}
      </div>
    </div>
    <div style={{display: 'flex', gap: 16}}>
      {[0, 1, 2].map((i) => (
        <div key={i} style={{flex: 1, height: 250, borderRadius: 14, background: ['#EEF2FF', '#ECFEFF', '#F5F3FF'][i]}} />
      ))}
    </div>
  </div>
);

/** Cluttered page for the Shield + Element Zapper scene. z[0..2] = remaining height of each zappable element. */
export const ClutterPage: React.FC<{z: [number, number, number]; hover: number; hot: [number, number, number]}> = ({z, hot}) => {
  const outline = (h: number): React.CSSProperties => (h > 0.01 ? {boxShadow: `0 0 0 ${2 + 1 * h}px rgba(239,68,68,${0.9 * h}), 0 0 0 9999px rgba(239,68,68,${0.0})`, outline: 'none'} : {});
  return (
    <div style={{position: 'absolute', inset: 0, background: '#fff', padding: '18px 30px', boxSizing: 'border-box', overflow: 'hidden'}}>
      <div style={{display: 'flex', alignItems: 'center', gap: 14, marginBottom: 14}}>
        <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 24, color: C.ink, letterSpacing: '-0.035em'}}>The Daily Example</div>
        <div style={{marginLeft: 'auto', display: 'flex', gap: 16, fontFamily: UI, fontSize: 13, color: C.muted}}>
          <span>World</span>
          <span>Tech</span>
          <span>Design</span>
        </div>
      </div>
      <div style={{height: 112 * z[0], marginBottom: 14 * z[0], opacity: clamp01(z[0] * 1.3), transform: `scaleY(${0.6 + 0.4 * z[0]})`, transformOrigin: '50% 0'}}>
        <div style={{height: 112, borderRadius: 12, background: 'repeating-linear-gradient(135deg,#FDE68A 0 18px,#FCD34D 18px 36px)', display: 'flex', alignItems: 'center', padding: '0 26px', gap: 18, ...outline(hot[0])}}>
          <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 30, color: '#7C2D12'}}>MEGA SALE · ENDS TONIGHT</div>
          <div style={{marginLeft: 'auto', padding: '10px 18px', borderRadius: 10, background: '#DC2626', color: '#fff', fontFamily: UI, fontWeight: 700, fontSize: 16}}>Shop now</div>
        </div>
      </div>
      <div style={{display: 'flex', gap: 22}}>
        <div style={{flex: 1}}>
          <div style={{height: 200, borderRadius: 12, background: 'linear-gradient(135deg,#E0E7FF,#F5F3FF)', marginBottom: 14}} />
          <div style={{fontFamily: DISPLAY, fontWeight: 700, fontSize: 22, color: C.ink, marginBottom: 10, letterSpacing: '-0.02em'}}>Why calm software wins</div>
          <Bar w="96%" />
          <Bar w="90%" />
          <Bar w="72%" />
          <Bar w="84%" />
        </div>
        <div style={{width: 250 * clamp01(0.15 + z[1]), opacity: clamp01(z[1] * 1.3), overflow: 'visible'}}>
          <div style={{width: 250, height: 250, borderRadius: 12, background: 'linear-gradient(160deg,#FEE2E2,#FECACA)', display: 'flex', flexDirection: 'column', alignItems: 'center', justifyContent: 'center', gap: 10, transform: `scale(${0.7 + 0.3 * z[1]})`, ...outline(hot[1])}}>
            <span style={{fontFamily: UI, fontSize: 11, fontWeight: 700, color: '#B91C1C', letterSpacing: '0.1em'}}>ADVERTISEMENT</span>
            <div style={{width: 120, height: 80, borderRadius: 10, background: 'rgba(255,255,255,0.6)'}} />
            <span style={{fontFamily: DISPLAY, fontSize: 18, fontWeight: 800, color: '#991B1B'}}>You won't believe…</span>
          </div>
        </div>
      </div>
      <div style={{position: 'absolute', left: 20, right: 20, bottom: 16, height: 74 * z[2], opacity: clamp01(z[2] * 1.3), transform: `translateY(${(1 - z[2]) * 40}px)`}}>
        <div style={{height: 74, borderRadius: 14, background: '#1F2937', display: 'flex', alignItems: 'center', padding: '0 22px', gap: 16, ...outline(hot[2])}}>
          <span style={{fontFamily: UI, fontSize: 14, color: '#E5E7EB'}}>We value your privacy. We and our 842 partners use cookies…</span>
          <div style={{marginLeft: 'auto', padding: '8px 14px', borderRadius: 8, background: '#fff', fontFamily: UI, fontWeight: 600, fontSize: 13}}>Accept all</div>
        </div>
      </div>
    </div>
  );
};

/* ------------------------------------------------------------------ compass */
/** The Atlas compass (geometry of src/ui/AtlasLogo.cpp) drawing itself; the needle swings to its 40 deg rest. */
export const CompassBuild: React.FC<{size: number; ring: number; meridian: number; needle: number; fill: number; angle?: number; ink?: string; glow?: number}> = ({size, ring, meridian, needle, fill, angle = 40, ink = C.indigo, glow = 0}) => (
  <svg width={size} height={size} viewBox="-12 -12 24 24" style={{display: 'block', overflow: 'visible'}}>
    <defs>
      <filter id="cbGlow" x="-50%" y="-50%" width="200%" height="200%">
        <feGaussianBlur stdDeviation="0.8" />
      </filter>
    </defs>
    {glow > 0.01 && (
      <g filter="url(#cbGlow)" opacity={glow}>
        <circle r={8.6} fill="none" stroke="#818CF8" strokeWidth={2.4} pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - ring} transform="rotate(-90)" />
      </g>
    )}
    <circle r={8.6} fill="none" stroke={ink} strokeWidth={1.75} pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - ring} transform="rotate(-90)" strokeLinecap="round" />
    <path d="M0 -8.6 A5.2 8.6 0 0 1 0 8.6" fill="none" stroke={ink} strokeOpacity={0.45} strokeWidth={1.31} strokeLinecap="round" pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - meridian} />
    <g transform={`rotate(${angle})`} strokeLinejoin="round" strokeLinecap="round" opacity={clamp01(needle * 3)}>
      <path d="M0 -5.6 L1.6 0 L-1.6 0 Z" fill={ink} fillOpacity={fill} stroke={ink} strokeWidth={1.22} pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - needle} />
      <path d="M1.6 0 L0 5.6 L-1.6 0" fill="none" stroke={ink} strokeWidth={1.22} pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - needle} />
    </g>
  </svg>
);
