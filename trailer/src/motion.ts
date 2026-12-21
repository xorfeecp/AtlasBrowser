import {Easing, interpolate, random, spring} from 'remotion';

export const FPS = 60;
/** The house curve: exponential velocity, fast out, long settle. */
export const EXPO_OUT = Easing.bezier(0.16, 1, 0.3, 1);
export const clamp01 = (v: number) => Math.max(0, Math.min(1, v));

export const ease = (
  frame: number,
  start: number,
  dur: number,
  from = 0,
  to = 1,
  easing: (t: number) => number = EXPO_OUT,
) =>
  interpolate(frame, [start, start + dur], [from, to], {
    extrapolateLeft: 'clamp',
    extrapolateRight: 'clamp',
    easing,
  });

export const springAt = (
  frame: number,
  start: number,
  config: Partial<{damping: number; stiffness: number; mass: number}> = {},
) =>
  frame < start
    ? 0
    : spring({frame: frame - start, fps: FPS, config: {damping: 14, stiffness: 180, mass: 0.9, ...config}});

/** Decaying 0..1 envelope that fires on every frame in `hits` (kick drum pulse etc). */
export const pulse = (frame: number, hits: readonly number[], decay = 8) => {
  let v = 0;
  for (const h of hits) {
    const d = frame - h;
    if (d >= 0 && d < decay * 7) v = Math.max(v, Math.exp(-d / decay));
  }
  return v;
};

export const expoInOut = (t: number) => {
  if (t <= 0) return 0;
  if (t >= 1) return 1;
  return t < 0.5 ? Math.pow(2, 20 * t - 10) / 2 : (2 - Math.pow(2, -20 * t + 10)) / 2;
};

export const WHIP_FRAMES = 14;
/**
 * A 14-frame whip-pan whose peak velocity lands exactly on `mid` (a snare hit).
 * Returns eased progress and the velocity, which drives the directional blur.
 */
export const whip = (frame: number, mid: number, dur = WHIP_FRAMES) => {
  const start = mid - dur / 2;
  const t = (frame - start) / dur;
  const p = expoInOut(t);
  const h = 0.5 / dur;
  const v = t <= 0 || t >= 1 ? 0 : (expoInOut(t + h) - expoInOut(t - h)) / (2 * h) / dur; // progress per frame
  return {start, end: start + dur, p, v, active: t > 0 && t < 1};
};

/** Deterministic camera shake. */
export const shake = (frame: number, amp: number, seed = 'cam') => ({
  x: (random(`${seed}x${Math.floor(frame / 2)}`) - 0.5) * 2 * amp,
  y: (random(`${seed}y${Math.floor(frame / 2)}`) - 0.5) * 2 * amp,
});

export const mix = (a: number, b: number, t: number) => a + (b - a) * t;
