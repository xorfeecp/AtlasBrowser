import React from 'react';
import {DISPLAY} from '../fonts';
import {EXPO_OUT, clamp01, ease, springAt} from '../motion';

/**
 * Kinetic word: characters rise through a clipped baseline with a 4deg -> 0deg
 * micro-rotation and a spring settle, staggered one by one.
 */
export const KineticWord: React.FC<{
  text: string;
  frame: number;
  start: number;
  size: number;
  weight?: number;
  color?: string;
  gradient?: string;
  stagger?: number;
  tracking?: number;
  font?: string;
  slam?: boolean;
  exitAt?: number;
}> = ({text, frame, start, size, weight = 800, color = '#111827', gradient, stagger = 1.4, tracking = -0.03, font = DISPLAY, slam = false, exitAt}) => {
  const chars = Array.from(text);
  const slamS = slam ? springAt(frame, start, {damping: 11, stiffness: 260, mass: 0.7}) : 1;
  const scale = slam ? 1.22 - 0.22 * slamS : 1;
  const exit = exitAt !== undefined ? ease(frame, exitAt, 9) : 0;
  return (
    <span
      style={{
        display: 'inline-flex',
        overflow: 'hidden',
        paddingTop: size * 0.12,
        paddingBottom: size * 0.16,
        marginTop: -size * 0.12,
        marginBottom: -size * 0.16,
        transform: `scale(${scale}) translateY(${-exit * size * 0.5}px)`,
        opacity: 1 - exit,
        filter: exit > 0.01 ? `blur(${exit * 10}px)` : undefined,
        transformOrigin: '50% 60%',
      }}
    >
      {chars.map((c, i) => {
        const s = springAt(frame, start + i * stagger, {damping: 13, stiffness: 210, mass: 0.6});
        const y = (1 - s) * 112;
        const rot = (1 - s) * 4;
        return (
          <span
            key={i}
            style={{
              display: 'inline-block',
              fontFamily: font,
              fontWeight: weight,
              fontSize: size,
              lineHeight: 1,
              letterSpacing: `${tracking}em`,
              color: gradient ? 'transparent' : color,
              backgroundImage: gradient,
              WebkitBackgroundClip: gradient ? 'text' : undefined,
              backgroundClip: gradient ? 'text' : undefined,
              transform: `translateY(${y}%) rotate(${rot}deg)`,
              transformOrigin: '0% 100%',
              whiteSpace: 'pre',
              opacity: frame < start + i * stagger ? 0 : 1,
            }}
          >
            {c}
          </span>
        );
      })}
    </span>
  );
};

/** A line of words, each word starting at its own frame. */
export const KineticLine: React.FC<{
  words: string[];
  starts: number[];
  frame: number;
  size: number;
  gap?: number;
  weight?: number;
  color?: string;
  font?: string;
  exitAt?: number;
}> = ({words, starts, frame, size, gap = 0.28, weight = 600, color = '#4B5563', font, exitAt}) => (
  <div style={{display: 'flex', gap: size * gap, justifyContent: 'center', alignItems: 'baseline'}}>
    {words.map((w, i) => (
      <KineticWord key={i} text={w} frame={frame} start={starts[i]} size={size} weight={weight} color={color} font={font} stagger={0.8} tracking={-0.01} exitAt={exitAt} />
    ))}
  </div>
);

const DIGIT_H = 1.12; // em per digit cell

/** One mechanical digit wheel; `pos` is a continuous wheel position (0..10 wraps). */
const Wheel: React.FC<{pos: number; size: number; color: string; opacity?: number; blur?: number}> = ({pos, size, color, opacity = 1, blur = 0}) => {
  const p = ((pos % 10) + 10) % 10;
  const cells = Array.from({length: 11}, (_, i) => i % 10);
  return (
    <span
      style={{
        display: 'inline-block',
        height: `${DIGIT_H}em`,
        overflow: 'hidden',
        fontSize: size,
        lineHeight: `${DIGIT_H}em`,
        opacity,
        WebkitMaskImage: 'linear-gradient(to bottom, transparent 0%, #000 22%, #000 78%, transparent 100%)',
      }}
    >
      <span style={{display: 'block', transform: `translateY(${-p * DIGIT_H}em)`, filter: blur > 0.05 ? `blur(${blur}px)` : undefined}}>
        {cells.map((d, i) => (
          <span key={i} style={{display: 'block', height: `${DIGIT_H}em`, textAlign: 'center', color, fontVariantNumeric: 'tabular-nums', width: '0.62em'}}>
            {d}
          </span>
        ))}
      </span>
    </span>
  );
};

/**
 * Odometer-style roller from `from` to `to`. Each column rolls with its own
 * slight delay and a spring settle, so it reads as a mechanical counter.
 */
export const RollerNumber: React.FC<{
  frame: number;
  start: number;
  dur: number;
  from: number;
  to: number;
  size: number;
  color?: string;
  font?: string;
  weight?: number;
  group?: boolean;
}> = ({frame, start, dur, from, to, size, color = '#111827', font = DISPLAY, weight = 800, group = true}) => {
  const digits = Math.max(String(Math.round(from)).length, String(Math.round(to)).length);
  const cols: React.ReactNode[] = [];
  for (let c = digits - 1; c >= 0; c--) {
    const delay = (digits - 1 - c) * 3; // most significant column moves first
    const t = clamp01((frame - start - delay) / dur);
    const e = EXPO_OUT(t);
    const v = from + (to - from) * e;
    const place = Math.pow(10, c);
    const wheelPos = v / place;
    const speed = Math.abs((to - from) / place) * (1 - e) * 0.12;
    const visible = Math.max(v, to) >= place || c === 0 ? 1 : 0;
    const fade = c === 0 ? 1 : clamp01((v - place * 0.9) / (place * 0.1));
    cols.push(
      <span key={c} style={{display: 'inline-flex', width: visible || fade > 0 ? undefined : 0, opacity: fade}}>
        <Wheel pos={wheelPos} size={size} color={color} blur={Math.min(4, speed)} />
      </span>,
    );
    if (group && c === 3) {
      const commaOp = clamp01((v - 950) / 100);
      cols.push(
        <span key="comma" style={{fontSize: size, color, opacity: commaOp, width: `${0.28 * commaOp}em`, display: 'inline-block', overflow: 'hidden', lineHeight: `${DIGIT_H}em`}}>
          ,
        </span>,
      );
    }
  }
  return <span style={{display: 'inline-flex', fontFamily: font, fontWeight: weight, alignItems: 'center'}}>{cols}</span>;
};

/** Slot-machine digits: every wheel spins several full turns, then locks right to left. */
export const SlotNumber: React.FC<{
  frame: number;
  start: number;
  value: number;
  size: number;
  spins?: number;
  color?: string;
  font?: string;
  weight?: number;
}> = ({frame, start, value, size, spins = 3, color = '#111827', font = DISPLAY, weight = 800}) => {
  const ds = String(value).split('').map(Number);
  return (
    <span style={{display: 'inline-flex', fontFamily: font, fontWeight: weight}}>
      {ds.map((d, i) => {
        const lock = start + 26 + (ds.length - 1 - i) * 10;
        const s = springAt(frame, lock, {damping: 12, stiffness: 200, mass: 0.6});
        const spin = frame < start ? 0 : frame < lock ? (frame - start) * 0.55 : 0;
        const pos = frame < lock ? d - spins * 10 + spin : d + (1 - s) * -0.6;
        const blur = frame >= start && frame < lock ? 3 : 0;
        return <Wheel key={i} pos={pos} size={size} color={color} blur={blur} opacity={frame < start ? 0 : 1} />;
      })}
    </span>
  );
};
