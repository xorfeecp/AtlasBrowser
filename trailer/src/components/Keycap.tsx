import React from 'react';
import {UI} from '../fonts';
import {clamp01, springAt} from '../motion';

/**
 * 3D glass keycap. `pressAt` slams it down with a spring rebound, an indigo
 * underglow and a small shockwave.
 */
export const Keycap: React.FC<{label: string; width: number; frame: number; pressAt: number; enterAt: number}> = ({label, width, frame, pressAt, enterAt}) => {
  const enter = springAt(frame, enterAt, {damping: 14, stiffness: 170, mass: 0.8});
  const down = frame >= pressAt ? Math.exp(-(frame - pressAt) / 7) * Math.cos((frame - pressAt) / 5) : 0;
  const press = clamp01(frame >= pressAt ? Math.max(down, 0) : 0);
  const lit = frame >= pressAt ? 0.35 + 0.65 * Math.exp(-(frame - pressAt) / 18) : 0;
  const H = 150;
  const depth = 18;
  const travel = 13 * press;
  const ring = frame >= pressAt ? clamp01(1 - (frame - pressAt) / 20) : 0;
  return (
    <div style={{position: 'relative', width, height: H + depth, transform: `translateY(${(1 - enter) * 260}px) rotateX(${(1 - enter) * 40}deg)`, opacity: clamp01(enter * 1.5)}}>
      {/* underglow */}
      <div style={{position: 'absolute', left: -20, right: -20, top: 30, bottom: -26, borderRadius: 40, background: `radial-gradient(ellipse at 50% 70%, rgba(99,102,241,${0.5 * lit}) 0%, rgba(99,102,241,0) 70%)`}} />
      {/* skirt (key height) */}
      <div
        style={{
          position: 'absolute',
          left: 0,
          right: 0,
          top: depth,
          height: H,
          borderRadius: 26,
          background: 'linear-gradient(180deg, rgba(199,210,254,0.85) 0%, rgba(165,180,252,0.85) 100%)',
          boxShadow: `0 ${24 - travel}px ${40 - travel}px rgba(49,46,129,${0.28 - 0.1 * press})`,
        }}
      />
      {/* top face */}
      <div
        style={{
          position: 'absolute',
          left: 0,
          right: 0,
          top: travel,
          height: H,
          borderRadius: 26,
          background: 'linear-gradient(165deg, rgba(255,255,255,0.97) 0%, rgba(238,242,255,0.92) 60%, rgba(224,231,255,0.92) 100%)',
          boxShadow: `inset 0 0 0 1.5px rgba(255,255,255,0.95), inset 0 -6px 14px rgba(99,102,241,0.12), 0 0 0 1px rgba(99,102,241,${0.18 + 0.5 * lit})`,
          display: 'flex',
          alignItems: 'center',
          justifyContent: 'center',
          overflow: 'hidden',
        }}
      >
        <div style={{position: 'absolute', left: -30, top: -40, width: '70%', height: 80, background: 'linear-gradient(120deg, rgba(255,255,255,0.95), rgba(255,255,255,0))', transform: 'rotate(-12deg)', opacity: 0.7}} />
        <span style={{fontFamily: UI, fontWeight: 600, fontSize: 46, color: lit > 0.4 ? '#4F46E5' : '#111827', position: 'relative'}}>{label}</span>
      </div>
      {ring > 0 && <div style={{position: 'absolute', left: -14 - 30 * (1 - ring), right: -14 - 30 * (1 - ring), top: -14 - 30 * (1 - ring) + travel, height: H + 28 + 60 * (1 - ring), borderRadius: 40, border: `2px solid rgba(99,102,241,${0.7 * ring})`}} />}
    </div>
  );
};
