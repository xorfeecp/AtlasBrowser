import React from 'react';
import {AbsoluteFill} from 'remotion';
import {CUES, HATS, SNARES} from '../beatMap';
import {COPY} from '../copy';
import {DISPLAY, UI} from '../fonts';
import {clamp01, ease, pulse, shake} from '../motion';
import {AtlasWindow, WIN_H, WIN_W} from '../components/Atlas';
import {Shockwave} from '../components/fx';
import {KineticWord, RollerNumber, SlotNumber} from '../components/type';

const glassCard: React.CSSProperties = {
  borderRadius: 24,
  background: 'linear-gradient(160deg, rgba(255,255,255,0.94) 0%, rgba(245,243,255,0.86) 100%)',
  boxShadow: '0 0 0 1px rgba(255,255,255,0.9) inset, 0 0 0 1px rgba(99,102,241,0.16), 0 30px 70px rgba(49,46,129,0.16)',
};

/** 14.9 s to 21.5 s: macro depth-of-field dive onto Site Boosts, toggles on snares, speed flex. */
export const Boosts: React.FC<{frame: number}> = ({frame}) => {
  const f = frame;
  const dive = ease(f, CUES.diveStart, 56);
  const rollU = clamp01((f - CUES.rollStart) / (CUES.rollEnd - CUES.rollStart));
  const gapU = clamp01((f - CUES.rollEnd) / (CUES.impact - CUES.rollEnd));
  const implode = gapU * gapU;
  const snare = pulse(f, SNARES, 6);
  const hat = pulse(f, HATS, 4);
  const sh = shake(f, 1.5 + 10 * rollU * rollU + 4 * snare * rollU, 'roll');

  const base = 0.76;
  const S = base * (1 + 0.42 * dive) * (1 + 0.05 * rollU) * (1 - 0.14 * implode);
  // keep the Site Boosts panel travelling towards the centre while the camera dives
  const panel = {x: WIN_W - 10 - 28 - 180 - WIN_W / 2, y: 52 + 22 + 110 - WIN_H / 2};
  const tx = -panel.x * S * 0.78 * dive;
  const ty = -panel.y * S * 0.55 * dive;

  const hideShorts = ease(f, CUES.toggleShorts + 2, 22);
  const shield = ease(f, CUES.toggleShield + 2, 22);
  const memIn = ease(f, CUES.rollerStart - 14, 16);
  const telIn = ease(f, CUES.telemetry, 14);
  const titleIn = CUES.diveStart + 8;

  return (
    <AbsoluteFill style={{transform: `translate(${sh.x}px, ${sh.y}px)`, filter: implode > 0.02 ? `blur(${implode * 10}px)` : undefined, opacity: 1 - implode * 0.35}}>
      <AbsoluteFill style={{perspective: 2600}}>
        <div style={{position: 'absolute', left: 960 + tx, top: 520 + ty, transformStyle: 'preserve-3d', transform: `rotateY(${-6 * (1 - dive) - 3 * dive}deg) rotateX(${3 * (1 - dive)}deg) scale(${S})`}}>
          <div style={{position: 'absolute', left: -WIN_W / 2, top: -WIN_H / 2, transformStyle: 'preserve-3d'}}>
            <AtlasWindow
              frame={f}
              mode={1}
              content="video"
              boosts={ease(f, CUES.whip2, 14)}
              hudScale={1 + 0.22 * dive + 0.03 * snare}
              dof={8 * dive}
              hideShorts={hideShorts}
              shield={shield}
              toggleShortsAt={CUES.toggleShorts}
              toggleShieldAt={CUES.toggleShield}
              glintAngle={(f / 60) * 360 * (1 + 2 * rollU)}
              glint={0.35 + 0.6 * rollU}
            />
          </div>
        </div>
      </AbsoluteFill>

      {/* title */}
      {f >= titleIn && (
        <div style={{position: 'absolute', left: 150, top: 230}}>
          <div style={{fontFamily: UI, fontWeight: 600, fontSize: 20, letterSpacing: '0.3em', color: '#6366F1', opacity: ease(f, titleIn, 12), marginBottom: 12}}>PER-SITE</div>
          <KineticWord text={COPY.boosts.title} frame={f} start={titleIn} size={92} />
        </div>
      )}

      {/* speed flex: memory roller and latency slot */}
      {memIn > 0.01 && (
        <div style={{position: 'absolute', left: 150, top: 430, width: 560, padding: '26px 30px', boxSizing: 'border-box', ...glassCard, opacity: memIn, transform: `translateY(${(1 - memIn) * 40}px) scale(${0.96 + 0.04 * memIn})`}}>
          <div style={{fontFamily: UI, fontWeight: 600, fontSize: 18, color: '#6B7280', marginBottom: 6}}>{COPY.memory.label}</div>
          <div style={{display: 'flex', alignItems: 'baseline', gap: 14}}>
            <RollerNumber frame={f} start={CUES.rollerStart} dur={CUES.rollerEnd - CUES.rollerStart} from={COPY.memory.from} to={COPY.memory.to} size={110} />
            <span style={{fontFamily: DISPLAY, fontWeight: 700, fontSize: 40, color: '#4F46E5'}}>{COPY.memory.unit}</span>
          </div>
          <div style={{height: 1, background: 'rgba(17,24,39,0.08)', margin: '16px 0'}} />
          <div style={{display: 'flex', alignItems: 'center', gap: 14}}>
            <div style={{fontFamily: UI, fontWeight: 600, fontSize: 18, color: '#6B7280', width: 150}}>{COPY.latency.label}</div>
            <span style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 56, color: '#111827'}}>&lt;</span>
            <SlotNumber frame={f} start={CUES.rollerStart + 6} value={COPY.latency.value} size={64} />
            <span style={{fontFamily: DISPLAY, fontWeight: 700, fontSize: 30, color: '#4F46E5'}}>{COPY.latency.unit}</span>
          </div>
        </div>
      )}

      {/* live telemetry HUD */}
      {telIn > 0.01 && (
        <div style={{position: 'absolute', left: 0, right: 0, top: 920, display: 'flex', justifyContent: 'center'}}>
          <div style={{...glassCard, borderRadius: 40, padding: '16px 30px', display: 'flex', alignItems: 'center', gap: 18, opacity: telIn, transform: `scale(${(0.9 + 0.1 * telIn) * (1 + 0.035 * hat + 0.05 * snare)})`, boxShadow: `${glassCard.boxShadow}, 0 0 ${30 + 40 * snare}px rgba(99,102,241,${0.2 + 0.35 * snare})`}}>
            <div style={{width: 12, height: 12, borderRadius: 6, background: '#22C55E', boxShadow: `0 0 ${6 + 10 * hat}px rgba(34,197,94,0.9)`}} />
            {COPY.telemetry.map((t, i) => (
              <React.Fragment key={i}>
                {i > 0 && <span style={{color: '#A5B4FC', fontFamily: DISPLAY, fontWeight: 800, fontSize: 28}}>•</span>}
                <span style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 30, color: '#111827', letterSpacing: '0.02em', opacity: ease(f, CUES.telemetry + i * 4, 10)}}>{t}</span>
              </React.Fragment>
            ))}
          </div>
        </div>
      )}

      <Shockwave frame={f} at={CUES.toggleShorts} x={1180} y={420} size={600} dur={24} />
      <Shockwave frame={f} at={CUES.toggleShield} x={1180} y={480} size={600} dur={24} />
      {/* white veil pulled in during the pre-drop gap */}
      <AbsoluteFill style={{background: 'radial-gradient(circle at 50% 50%, #FFFFFF 0%, rgba(255,255,255,0.6) 50%, rgba(255,255,255,0.3) 100%)', opacity: implode * 0.95 + rollU * 0.12}} />
    </AbsoluteFill>
  );
};
