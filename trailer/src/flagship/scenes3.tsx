import React from 'react';
import {AbsoluteFill, random} from 'remotion';
import {DISPLAY, UI} from '../fonts';
import {CompassMark} from '../components/Compass';
import {CUE, FOLEY, kf} from './beats';
import {BH, BW, Browser, Favicon, StartPage, TABS} from './Browser';
import {At, C, Cam, Caption, Extruded, Shock, Studio, Waveform, clamp01, drift, glass, kickPulse, level, mix, sp, springTrack} from './kit';
import {CamStage} from './scenes1';

/* =================================================================== 7. TAB SLEEPING + SHIELD HUD  0:40 - 0:45 */
const SL0 = CUE.sleep;
const DIM = CUE.sleepDim;
const CS = CUE.counterStart;
const CEND = CUE.counterEnd;
const SH = CUE.shield;
const COLS = 6;
const ROWS = 3;
const DEPTH = 3;
const ALL_TABS = [...TABS.Work, ...TABS.Zen, ...TABS.Personal];
const HITS = FOLEY.filter((e) => e.type === 'ping' && e.frame >= SH && e.frame < kf(75)).map((e) => e.frame);

const sleepCam = (f: number): Cam => ({
  ry: springTrack(f, [[SL0, -46], [SL0 + 1, -26], [DIM, -14], [CEND, -6]]) + drift(f, 2, 1),
  rx: springTrack(f, [[SL0, 30], [SL0 + 1, 16], [CEND, 10]]) + drift(f, 1.5, 1, 2),
  s: springTrack(f, [[SL0, 0.7], [SL0 + 1, 0.86], [DIM, 1.0], [CUE.swell, 1.06]]),
  x: drift(f, 12, 1, 1),
  y: 20 + drift(f, 8, 1.2, 3),
  z: 0,
});

const MiniTab: React.FC<{i: number; dim: number}> = ({i, dim}) => {
  const tab = ALL_TABS[i % ALL_TABS.length];
  return (
    <div style={{width: 170, height: 104, borderRadius: 14, ...glass(0.86 - 0.25 * dim), padding: 12, boxSizing: 'border-box', filter: dim > 0.02 ? `grayscale(${dim}) brightness(${1 - 0.12 * dim})` : undefined, position: 'relative'}}>
      <div style={{display: 'flex', alignItems: 'center', gap: 8, marginBottom: 12}}>
        <Favicon tab={tab} size={20} dim={dim} />
        <span style={{fontFamily: UI, fontWeight: 500, fontSize: 12, color: C.ink2, whiteSpace: 'nowrap', overflow: 'hidden'}}>{tab.t}</span>
      </div>
      <div style={{height: 7, width: '90%', borderRadius: 4, background: '#E2E8F0', marginBottom: 7}} />
      <div style={{height: 7, width: '60%', borderRadius: 4, background: '#E2E8F0'}} />
      {dim > 0.05 && (
        <div style={{position: 'absolute', right: 10, bottom: 8, fontFamily: UI, fontWeight: 700, fontSize: 12, color: C.indigo, opacity: dim}}>
          z<span style={{fontSize: 9}}>z</span>
        </div>
      )}
    </div>
  );
};

const fmtMem = (mb: number) => (mb >= 1000 ? `${(mb / 1000).toFixed(1)} GB` : `${Math.round(mb)} MB`);

export const SleepScene: React.FC<{f: number}> = ({f}) => {
  const ticks = Array.from({length: 12}).map((_, i) => kf(70.5 + i * 0.25));
  const step = ticks.reduce((acc, t) => acc + sp(f, t), 0) / 12;
  const mem = mix(2400, 142, step);
  const done = sp(f, CEND);
  const n = COLS * ROWS * DEPTH;
  const blocked = Math.round(mix(0, 1284, clamp01((f - SH) / (CUE.swell - SH))));
  return (
    <AbsoluteFill>
      <CamStage f={f} cam={sleepCam} id="sleepblur" bg={<Studio frame={f} tint={C.indigo} tintAmt={0.9} />}>
        {/* 54 tab cards stacked in depth */}
        {Array.from({length: n}).map((_, i) => {
          const d = Math.floor(i / (COLS * ROWS));
          const r = Math.floor((i % (COLS * ROWS)) / COLS);
          const c = i % COLS;
          const s = sp(f, SL0 + 4 + (i % 18) * 2.2 + d * 6);
          const dim = sp(f, DIM + (c + r * 2) * 2 + d * 5);
          return (
            <At key={i} x={(c - (COLS - 1) / 2) * 196 - 150} y={(r - 1) * 128 + 10} z={-d * 170 + (1 - s) * -900} rx={(1 - s) * 40} s={1 - 0.04 * dim} w={170} h={104} style={{opacity: clamp01(s * 1.6) * (1 - 0.25 * d)}}>
              <MiniTab i={i} dim={dim} />
            </At>
          );
        })}
        {/* telemetry HUD */}
        <At x={-240} y={300} z={260} ry={-4} w={640} h={180} s={mix(0.9, 1, sp(f, CS - 10))} style={{opacity: clamp01(sp(f, CS - 10) * 1.5)}}>
          <div style={{width: 640, height: 180, borderRadius: 24, ...glass(0.9), padding: '20px 28px', boxSizing: 'border-box', position: 'relative', overflow: 'hidden'}}>
            <div style={{fontFamily: UI, fontWeight: 600, fontSize: 15, letterSpacing: '0.16em', color: C.indigo}}>TAB SLEEPING · 54 TABS · 51 ASLEEP</div>
            <div style={{display: 'flex', alignItems: 'baseline', gap: 16, marginTop: 8}}>
              <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 84, letterSpacing: '-0.04em', color: done > 0.5 ? C.indigo : C.ink, textShadow: done > 0.5 ? `0 0 ${30 * done}px rgba(99,102,241,0.45)` : undefined, fontVariantNumeric: 'tabular-nums'}}>{fmtMem(mem)}</div>
              <div style={{fontFamily: UI, fontWeight: 600, fontSize: 26, color: C.muted}}>RAM</div>
              <div style={{marginLeft: 'auto'}}>
                <Waveform frame={f} bars={18} w={150} h={56} color={C.indigo} />
              </div>
            </div>
            <div style={{position: 'absolute', left: 28, right: 28, bottom: 18, height: 6, borderRadius: 3, background: '#E2E8F0'}}>
              <div style={{width: `${(mem / 2400) * 100}%`, height: 6, borderRadius: 3, background: 'linear-gradient(90deg,#6366F1,#22D3EE)'}} />
            </div>
          </div>
        </At>
        {/* Ad & Tracker Shield */}
        <At x={540} y={-40} z={220} ry={-18} w={300} h={340} style={{opacity: clamp01(sp(f, SH - 10) * 1.5)}}>
          <div style={{position: 'relative', width: 300, height: 340, display: 'flex', flexDirection: 'column', alignItems: 'center'}}>
            <svg width={190} height={220} viewBox="-50 -58 100 116" style={{overflow: 'visible'}}>
              <defs>
                <linearGradient id="shieldG" x1="0" y1="-1" x2="0" y2="1">
                  <stop offset="0" stopColor="#818CF8" />
                  <stop offset="1" stopColor="#4F46E5" />
                </linearGradient>
              </defs>
              <path d="M0 -52 L44 -34 L44 6 Q44 38 0 56 Q-44 38 -44 6 L-44 -34 Z" fill="url(#shieldG)" opacity={0.92} style={{filter: `drop-shadow(0 0 ${10 + 30 * HITS.reduce((a, h) => Math.max(a, f >= h ? Math.exp(-(f - h) / 8) : 0), 0)}px rgba(99,102,241,0.9))`}} />
              <path d="M-16 2 L-4 14 L18 -12" stroke="#fff" strokeWidth={7} fill="none" strokeLinecap="round" strokeLinejoin="round" />
            </svg>
            <div style={{fontFamily: UI, fontWeight: 600, fontSize: 17, color: C.ink, marginTop: 10}}>Ad &amp; Tracker Shield</div>
            <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 34, color: C.indigo, fontVariantNumeric: 'tabular-nums'}}>{blocked.toLocaleString('en-US')} blocked</div>
            {HITS.map((h, i) => (
              <Shock key={i} frame={f} at={h} x={150} y={110} size={260} dur={22} />
            ))}
          </div>
        </At>
        {/* tracker particles deflected by the shield */}
        {Array.from({length: 26}).map((_, j) => {
          const hit = j < HITS.length ? HITS[j] : SH + 20 + j * 7;
          const t = (f - hit) / 30;
          const sx = 1500 + random(`tx${j}`) * 400;
          const sy = -300 + random(`ty${j}`) * 520;
          const hx = 540 - 60;
          const hy = -60 + (random(`hy${j}`) - 0.5) * 140;
          let x: number;
          let y: number;
          let op = 1;
          if (t < 0) {
            const u = clamp01(1 + t);
            x = mix(sx, hx, u);
            y = mix(sy, hy, u);
            op = clamp01(u * 3);
          } else {
            x = hx + t * (200 + random(`ox${j}`) * 300);
            y = hy + (random(`oy${j}`) - 0.5) * 600 * t;
            op = 1 - clamp01(t);
          }
          if (f < SH - 10) return null;
          return (
            <At key={j} x={x} y={y} z={260 + 40 * Math.sin(j)} w={14} h={14} style={{opacity: op}}>
              <div style={{width: 14, height: 14, borderRadius: 7, background: j % 2 ? '#EF4444' : '#F97316', boxShadow: '0 0 12px rgba(239,68,68,0.8)'}} />
            </At>
          );
        })}
      </CamStage>
      <AbsoluteFill style={{perspective: 1200}}>
        <div style={{position: 'absolute', left: 110, top: 90, transform: 'rotateY(10deg)'}}>
          <Caption frame={f} at={DIM} kicker="TAB SLEEPING + PRIVACY SHIELD" title="Fifty tabs. Featherweight." size={56} exitAt={CUE.finale - 20} />
        </div>
      </AbsoluteFill>
    </AbsoluteFill>
  );
};

/* =================================================================== 8. HERO FINALE  0:45 - 0:50 */
const FIN = CUE.finale;
const HL1 = CUE.headline;
const HL2 = CUE.headline2;
const CUT = CUE.cut;

const finCam = (f: number): Cam => ({
  s: springTrack(f, [[FIN, 1.7], [FIN + 1, 0.74]], {mass: 0.8, stiffness: 22, damping: 8}),
  ry: springTrack(f, [[FIN, 40], [FIN + 1, 0]], {mass: 0.8, stiffness: 22, damping: 8}) + drift(f, 1.5, 1),
  rx: springTrack(f, [[FIN, 24], [FIN + 1, 6]], {mass: 0.8, stiffness: 22, damping: 8}),
  x: springTrack(f, [[FIN, 500], [FIN + 1, 0]], {mass: 0.8, stiffness: 22, damping: 8}) + drift(f, 8, 1),
  y: drift(f, 6, 1, 2),
  z: 0,
});

export const Finale: React.FC<{f: number}> = ({f}) => {
  const kp = kickPulse(f);
  return (
    <AbsoluteFill>
      <CamStage f={f} cam={finCam} id="finblur" bg={<Studio frame={f} warm={sp(f, FIN, {mass: 0.8, stiffness: 30, damping: 10})} tint="#F59E0B" tintAmt={0.3} />}>
        {/* sun beams */}
        {[0, 1, 2].map((i) => (
          <At key={i} x={500 + i * 260} y={-500} z={-600} rz={28} w={160 + i * 60} h={2400} style={{opacity: 0.35 + 0.2 * Math.sin(f * 0.03 + i)}}>
            <div style={{width: '100%', height: '100%', background: 'linear-gradient(180deg, rgba(255,247,237,0.9), rgba(255,255,255,0))'}} />
          </At>
        ))}
        <At x={-470} y={10} z={0} ry={26} rx={2} w={BW} h={BH} s={0.95}>
          <Browser frame={f} space={1} tabs={TABS.Work} url="atlas.example/start" page={<StartPage />} explode={0.25 + 0.1 * kp} />
        </At>
        <At x={520} y={-90} z={200} ry={-14} w={760} h={190}>
          {f >= HL1 - 2 && (
            <div style={{transform: `translateY(${(1 - sp(f, HL1)) * 120}px) scale(${mix(1.25, 1, sp(f, HL1))})`, opacity: clamp01(sp(f, HL1) * 2), transformStyle: 'preserve-3d', transformOrigin: '0% 60%'}}>
              <Extruded text="Atlas." size={176} depth={22} face="linear-gradient(180deg,#1E1B4B 0%,#4F46E5 100%)" side="#C7D2FE" />
            </div>
          )}
        </At>
        <At x={520} y={90} z={200} ry={-14} w={760} h={120}>
          {f >= HL2 - 6 && <Caption frame={f} at={HL2} kicker="" title="Built for flow." size={86} />}
        </At>
      </CamStage>
    </AbsoluteFill>
  );
};

/* =================================================================== the mark  0:47.6 - 0:50 */
export const LogoCard: React.FC<{f: number}> = ({f}) => {
  const t = f - CUT;
  const push = 1 + t * 0.00045;
  const flash = Math.exp(-t / 10);
  const lv = level(f);
  return (
    <AbsoluteFill style={{background: 'radial-gradient(ellipse 80% 75% at 50% 45%, #FFFFFF 0%, #F8FAFC 55%, #EEF2F7 100%)', perspective: 1400}}>
      <AbsoluteFill style={{transformStyle: 'preserve-3d', transform: `scale(${push}) rotateX(${2 - t * 0.012}deg) rotateY(${-3 + t * 0.03}deg)`, display: 'flex', alignItems: 'center', justifyContent: 'center'}}>
        <div style={{display: 'flex', alignItems: 'center', gap: 44}}>
          <div style={{filter: `drop-shadow(0 0 ${12 + 40 * lv}px rgba(99,102,241,${0.25 + 0.5 * lv}))`}}>
            <CompassMark size={230} ink={C.indigo} />
          </div>
          <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 190, letterSpacing: '-0.05em', color: C.ink, lineHeight: 1}}>Atlas</div>
        </div>
      </AbsoluteFill>
      <div style={{position: 'absolute', left: '50%', top: '50%', width: 0, height: 0}}>
        <Shock frame={f} at={CUT} x={-330} y={0} size={700} dur={60} />
      </div>
      <AbsoluteFill style={{background: '#fff', opacity: flash * 0.85}} />
    </AbsoluteFill>
  );
};
