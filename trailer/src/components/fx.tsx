import React from 'react';
import {AbsoluteFill} from 'remotion';
import {KICKS, WORD_HITS} from '../beatMap';
import {clamp01, pulse} from '../motion';

/**
 * Animated multi-stop radial aurora mesh. Each blob drifts on its own slow orbit;
 * a bloom layer brightens on every kick drum (and on the cold-open bass pulses).
 */
export const Aurora: React.FC<{frame: number; boost?: number}> = ({frame, boost = 0}) => {
  const t = frame / 60;
  const kick = Math.max(pulse(frame, KICKS, 9), 0.7 * pulse(frame, WORD_HITS, 8));
  const blobs = [
    {c: 'rgba(224,231,255,1)', x: 28 + 7 * Math.sin(t * 0.55), y: 30 + 6 * Math.cos(t * 0.4), r: 58},
    {c: 'rgba(245,243,255,1)', x: 74 + 6 * Math.cos(t * 0.47), y: 26 + 7 * Math.sin(t * 0.61), r: 52},
    {c: 'rgba(238,242,255,1)', x: 62 + 8 * Math.sin(t * 0.36 + 1), y: 78 + 5 * Math.cos(t * 0.5), r: 60},
    {c: 'rgba(199,210,254,0.55)', x: 18 + 6 * Math.cos(t * 0.42 + 2), y: 82 + 4 * Math.sin(t * 0.7), r: 46},
    {c: 'rgba(221,214,254,0.45)', x: 88 + 4 * Math.sin(t * 0.33), y: 70 + 6 * Math.cos(t * 0.29), r: 40},
  ];
  const bg = blobs.map((b) => `radial-gradient(circle at ${b.x}% ${b.y}%, ${b.c} 0%, rgba(248,250,252,0) ${b.r}%)`).join(',');
  return (
    <AbsoluteFill>
      <AbsoluteFill style={{background: '#F8FAFC'}} />
      <AbsoluteFill style={{background: bg}} />
      <AbsoluteFill
        style={{
          background: 'radial-gradient(ellipse 60% 55% at 50% 48%, rgba(199,210,254,0.9) 0%, rgba(238,242,255,0.5) 45%, rgba(248,250,252,0) 75%)',
          opacity: clamp01(0.18 + 0.55 * kick + boost),
        }}
      />
      <AbsoluteFill
        style={{
          background: 'radial-gradient(ellipse 80% 70% at 50% 50%, rgba(255,255,255,0) 55%, rgba(226,232,240,0.55) 100%)',
        }}
      />
    </AbsoluteFill>
  );
};

/** Expanding shockwave ring. */
export const Shockwave: React.FC<{frame: number; at: number; x?: number; y?: number; size?: number; color?: string; dur?: number}> = ({
  frame,
  at,
  x = 960,
  y = 540,
  size = 900,
  color = '99,102,241',
  dur = 34,
}) => {
  const t = (frame - at) / dur;
  if (t < 0 || t > 1) return null;
  const e = 1 - Math.pow(1 - t, 3);
  const s = 0.1 + e * 1.0;
  const op = (1 - t) * (1 - t);
  return (
    <div
      style={{
        position: 'absolute',
        left: x - size / 2,
        top: y - size / 2,
        width: size,
        height: size,
        borderRadius: '50%',
        transform: `scale(${s})`,
        border: `${Math.max(1, 14 * (1 - t))}px solid rgba(${color},${0.55 * op})`,
        boxShadow: `0 0 ${60 * (1 - t)}px rgba(${color},${0.45 * op}), inset 0 0 ${50 * (1 - t)}px rgba(255,255,255,${0.8 * op})`,
        pointerEvents: 'none',
      }}
    />
  );
};

export const Flash: React.FC<{value: number}> = ({value}) =>
  value <= 0.001 ? null : <AbsoluteFill style={{background: '#FFFFFF', opacity: clamp01(value)}} />;

/**
 * Specular light glint that travels around a rounded 1px glass border.
 * `angle` moves the highlight around the perimeter, starting at 45 degrees.
 */
export const BorderGlint: React.FC<{angle: number; radius: number; intensity?: number; width?: number}> = ({
  angle,
  radius,
  intensity = 1,
  width = 1.5,
}) => {
  if (intensity <= 0.01) return null;
  return (
    <div style={{position: 'absolute', inset: -1, borderRadius: radius + 1, filter: 'drop-shadow(0 0 6px rgba(129,140,248,0.9))', opacity: intensity, pointerEvents: 'none'}}>
      <div
        style={{
          position: 'absolute',
          inset: 0,
          borderRadius: radius + 1,
          padding: width,
          background: `conic-gradient(from ${45 + angle}deg, rgba(255,255,255,0) 0deg, rgba(255,255,255,0) 300deg, rgba(165,180,252,0.9) 330deg, #FFFFFF 348deg, rgba(165,180,252,0.9) 354deg, rgba(255,255,255,0) 360deg)`,
          WebkitMask: 'linear-gradient(#000 0 0) content-box, linear-gradient(#000 0 0)',
          WebkitMaskComposite: 'xor',
          maskComposite: 'exclude',
        }}
      />
    </div>
  );
};

/** Horizontal directional blur filters (SVG feGaussianBlur with an X-only deviation). */
export const MotionBlurDefs: React.FC<{blurs: Record<string, number>}> = ({blurs}) => (
  <svg style={{position: 'absolute', width: 0, height: 0}}>
    <defs>
      {Object.entries(blurs).map(([id, v]) => (
        <filter key={id} id={id} x="-10%" y="0%" width="120%" height="100%" colorInterpolationFilters="sRGB">
          <feGaussianBlur stdDeviation={`${v.toFixed(2)} 0`} />
        </filter>
      ))}
    </defs>
  </svg>
);

/** Perspective grid floor used under the cold open, speeding up with the riser. */
export const GridFloor: React.FC<{frame: number; speed: number; opacity: number}> = ({frame, speed, opacity}) => (
  <div style={{position: 'absolute', left: -400, right: -400, top: 560, height: 900, perspective: 700, opacity}}>
    <div
      style={{
        position: 'absolute',
        inset: 0,
        transform: 'rotateX(72deg)',
        transformOrigin: '50% 0%',
        backgroundImage:
          'linear-gradient(rgba(99,102,241,0.22) 1.5px, transparent 1.5px), linear-gradient(90deg, rgba(99,102,241,0.16) 1.5px, transparent 1.5px)',
        backgroundSize: '90px 90px',
        backgroundPosition: `0px ${speed}px`,
        WebkitMaskImage: 'linear-gradient(to bottom, rgba(0,0,0,0) 0%, #000 35%, #000 70%, rgba(0,0,0,0) 100%)',
      }}
    />
  </div>
);
