import React from 'react';
import {AbsoluteFill, random} from 'remotion';
import {DISPLAY, UI} from '../fonts';
import {CUE, KEYS, kf} from './beats';
import {BH, BW, Browser, DocsPage, Favicon, NewsPage, StorePage, TABS, TOP, VideoPage} from './Browser';
import {At, C, Cam, Caption, Cursor, KeyCombo, Shock, Streaks, Studio, clamp01, cursorPos, drift, glass, kickPulse, mix, recoil, sp, springTrack, whip} from './kit';
import {CamStage} from './scenes1';

/* =================================================================== 4. COMMAND PALETTE  0:19 - 0:26 */
const P0 = CUE.palette;
const WHIP = CUE.whipPalette;
const OPEN = CUE.paletteOpen;
const CLOSE = CUE.paletteClose;
const T1 = [27, 27.25, 27.5, 27.75, 28].map(kf);
const T2 = [32, 32.25, 32.5, 32.75, 33].map(kf);

const palCam = (f: number): Cam => {
  const w = whip(f, WHIP, 18);
  const keys = KEYS.filter((k) => k >= P0 && k < CLOSE);
  return {
    ry: mix(-34, 0, w.p) + mix(0, 1, sp(f, OPEN, {mass: 0.8, stiffness: 30, damping: 9})) * drift(f, 1, 1) + springTrack(f, [[OPEN, 0], [OPEN, -6], [kf(30.5), 4], [kf(36), -3], [CLOSE, 0]], {mass: 0.8, stiffness: 25, damping: 9}),
    rx: 10 + springTrack(f, [[OPEN, 0], [OPEN, 6], [CLOSE, 2]]) + drift(f, 2, 1.1, 2),
    x: mix(900, 0, w.p) + drift(f, 10, 1),
    y: drift(f, 8, 1, 1),
    rz: mix(3, 0, w.p),
    s: 0.95 + 0.38 * sp(f, OPEN, {mass: 0.8, stiffness: 60, damping: 13}) * (1 - 0.6 * sp(f, CLOSE, {mass: 0.8, stiffness: 60, damping: 13})) + 0.01 * recoil(f, keys),
    z: 0,
  };
};

type Row = {t: string; hint?: string; icon: string; c: string};
const R1: Row[] = [
  {t: 'Split View', hint: 'Ctrl Shift V', icon: '◧', c: '#4F46E5'},
  {t: 'Split tab to the right', icon: '⇥', c: '#0EA5E9'},
  {t: 'Split with last tab', icon: '↺', c: '#10B981'},
  {t: 'Close split', icon: '×', c: '#64748B'},
];
const R2: Row[] = [
  {t: 'Site Boosts: Hide Shorts', icon: 'B', c: '#4F46E5'},
  {t: 'Site Boosts: Ad & Tracker Shield', icon: 'S', c: '#0EA5E9'},
  {t: 'Site Boosts: Auto-fit zoom', icon: 'Z', c: '#10B981'},
  {t: 'Element Zapper', hint: 'Ctrl Shift H', icon: '⌖', c: '#F97316'},
];

/** Highlight the characters of `q` that fuzzy-match `t` in order. */
const Fuzzy: React.FC<{t: string; q: string}> = ({t, q}) => {
  const out: React.ReactNode[] = [];
  let qi = 0;
  for (let i = 0; i < t.length; i++) {
    const hit = qi < q.length && t[i].toLowerCase() === q[qi];
    if (hit) qi++;
    out.push(
      <span key={i} style={{color: hit ? C.indigo : undefined, fontWeight: hit ? 700 : undefined}}>
        {t[i]}
      </span>,
    );
  }
  return <>{out}</>;
};

const Palette: React.FC<{f: number}> = ({f}) => {
  const second = f >= CUE.clear;
  const typed = second ? T2.filter((k) => f >= k).length : T1.filter((k) => f >= k).length;
  const q = (second ? 'boost' : 'split').slice(0, typed);
  const rows = second ? R2 : R1;
  const rowBase = second ? kf(33) : kf(28);
  const sel = springTrack(f, second ? [[0, 0], [kf(34), 1], [kf(34.5), 2], [kf(35), 3], [kf(35.5), 0]] : [[0, 0], [kf(29), 1], [kf(29.5), 2], [kf(30), 0]], {mass: 0.8, stiffness: 380, damping: 26});
  const enter = second ? CUE.enter2 : CUE.enter1;
  const flash = f >= enter ? Math.exp(-(f - enter) / 10) : 0;
  const caret = Math.floor(f / 16) % 2 === 0;
  const kp = kickPulse(f);
  return (
    <div style={{width: 720, borderRadius: 22, ...glass(0.9), padding: 10, boxSizing: 'border-box', position: 'relative', overflow: 'hidden'}}>
      <div style={{display: 'flex', alignItems: 'center', gap: 14, height: 62, padding: '0 16px', borderBottom: '1px solid rgba(15,23,42,0.07)'}}>
        <svg width={22} height={22} viewBox="0 0 24 24"><circle cx={10} cy={10} r={6.5} stroke={C.indigo} strokeWidth={2.4} fill="none" /><path d="M15 15 l6 6" stroke={C.indigo} strokeWidth={2.4} strokeLinecap="round" /></svg>
        <span style={{fontFamily: UI, fontWeight: 500, fontSize: 26, color: q ? C.ink : C.faint}}>{q || 'Type a command'}</span>
        <div style={{width: 2, height: 28, background: C.indigo, opacity: caret ? 1 : 0, marginLeft: -10}} />
        <span style={{marginLeft: 'auto', fontFamily: UI, fontSize: 13, fontWeight: 600, color: C.faint, padding: '3px 8px', borderRadius: 7, boxShadow: 'inset 0 0 0 1px rgba(15,23,42,0.1)'}}>Esc</span>
      </div>
      <div style={{position: 'relative', padding: '8px 0'}}>
        <div style={{position: 'absolute', left: 0, right: 0, top: 8 + sel * 58, height: 54, borderRadius: 14, background: `rgba(99,102,241,${0.1 + 0.06 * kp + 0.25 * flash})`, boxShadow: `inset 0 0 0 1px rgba(99,102,241,${0.3 + 0.4 * flash})`, opacity: clamp01(sp(f, rowBase))}} />
        {rows.map((r, i) => {
          const s = sp(f, rowBase + i * (29 / 2));
          return (
            <div key={i} style={{position: 'relative', display: 'flex', alignItems: 'center', gap: 14, height: 54, marginBottom: 4, padding: '0 14px', opacity: clamp01(s * 1.5), transform: `translateX(${(1 - s) * 40}px) scale(${mix(0.94, 1, s)})`}}>
              <div style={{width: 32, height: 32, borderRadius: 9, background: r.c, color: '#fff', fontFamily: UI, fontWeight: 700, fontSize: 16, display: 'flex', alignItems: 'center', justifyContent: 'center'}}>{r.icon}</div>
              <span style={{fontFamily: UI, fontWeight: 500, fontSize: 19, color: C.ink2}}>
                <Fuzzy t={r.t} q={q} />
              </span>
              {r.hint && (
                <span style={{marginLeft: 'auto', display: 'flex', gap: 5}}>
                  {r.hint.split(' ').map((h) => (
                    <span key={h} style={{fontFamily: UI, fontSize: 12, fontWeight: 600, color: C.muted, padding: '3px 7px', borderRadius: 6, background: 'rgba(15,23,42,0.05)'}}>{h}</span>
                  ))}
                </span>
              )}
            </div>
          );
        })}
      </div>
    </div>
  );
};

export const PaletteScene: React.FC<{f: number}> = ({f}) => {
  const w = whip(f, WHIP, 18);
  const open = sp(f, OPEN) * (1 - sp(f, CLOSE));
  const dof = 4.5 * open;
  const overlay = (
    <>
      <At x={BW / 2} y={BH / 2 - 60} z={20 + 140 * open} rx={(1 - open) * -18} s={mix(0.82, 1, open)} w={720} h={360} style={{opacity: clamp01(open * 1.6)}}>
        <Palette f={f} />
      </At>
      <At x={BW / 2} y={BH / 2} z={10} w={BW} h={BH} style={{opacity: 0.6 * open}}>
        <div style={{width: BW, height: BH, borderRadius: 20, background: 'radial-gradient(ellipse at 50% 45%, rgba(255,255,255,0.1), rgba(15,23,42,0.18))'}} />
      </At>
    </>
  );
  return (
    <AbsoluteFill>
      <CamStage f={f} cam={palCam} id="palblur" bg={<Studio frame={f} tint={C.indigo} tintAmt={0.4 + 0.5 * open} />}>
        <At w={BW} h={BH}>
          <Browser frame={f} space={1} tabs={TABS.Work} activeTab={2} url="atlas.example/roadmap" page={<DocsPage />} dofView={dof} dofChrome={dof * 0.8} overlay={overlay} />
        </At>
        <At x={360} y={250} z={260} ry={-10} w={600} h={130} style={{display: 'flex', justifyContent: 'center'}}>
          {f > CUE.ctrlK - 30 && f < kf(29) && <KeyCombo keys={['Ctrl', 'K']} frame={f} at={CUE.ctrlK} step={OPEN - CUE.ctrlK} exitAt={kf(27.5)} />}
        </At>
      </CamStage>
      <Streaks v={w.v * 0.8} dir={-1} seed="palw" />
      <AbsoluteFill style={{perspective: 1200}}>
        <div style={{position: 'absolute', left: 110, bottom: 96, transform: 'rotateY(10deg)'}}>
          <Caption frame={f} at={kf(29)} kicker="CTRL K" title="Every action, one palette." exitAt={CLOSE} size={58} />
        </div>
      </AbsoluteFill>
    </AbsoluteFill>
  );
};

/* =================================================================== 5. SPLIT VIEW  0:26 - 0:33 */
const SP0 = CUE.split;
const GRAB = CUE.grab;
const DROPT = CUE.dropTab;
const SDRAG = CUE.splitterDrag;
const SREL = CUE.splitterRelease;

const splitCam = (f: number): Cam => {
  const settle = sp(f, DROPT + 20, {mass: 0.8, stiffness: 30, damping: 9});
  return {
    rx: mix(52, 18, settle) + drift(f, 2, 1),
    rz: mix(-30, -4, settle) + drift(f, 1.5, 0.8, 2),
    ry: mix(0, -12, settle),
    s: springTrack(f, [[SP0, 1.3], [SP0 + 1, 0.98], [DROPT, 1.04], [SDRAG, 1.12]]) + 0.02 * recoil(f, [DROPT]),
    x: drift(f, 14, 1.1, 1) + springTrack(f, [[SP0, -200], [SP0 + 1, 0]]),
    y: 30 + drift(f, 10, 1, 3),
    z: recoil(f, [DROPT, GRAB]) * 18,
  };
};

export const SplitScene: React.FC<{f: number}> = ({f}) => {
  const dragging = f >= CUE.dragStart && f < DROPT;
  const split = sp(f, DROPT);
  const splitPos = springTrack(f, [[0, 0.5], [SDRAG + 6, 0.64], [SDRAG + 30, 0.38], [SDRAG + 52, 0.5]], {mass: 0.8, stiffness: 380, damping: 26});
  const prevPos = springTrack(f - 1, [[0, 0.5], [SDRAG + 6, 0.64], [SDRAG + 30, 0.38], [SDRAG + 52, 0.5]], {mass: 0.8, stiffness: 380, damping: 26});
  const flex = Math.max(-1, Math.min(1, (splitPos - prevPos) * 60));
  const vx = 248 + 8;
  const vw = BW - vx - 10;
  const splitterX = vx + (vw - 10) * splitPos + 5;
  const tabY = TOP + 12 + 50 + 3 * 44 + 20;
  const cur = cursorPos(f, [
    [SP0, BW * 0.6, BH * 0.75],
    [GRAB - 34, 120, tabY],
    [CUE.dragStart + 4, 200, tabY + 10],
    [CUE.dragStart + 40, BW * 0.7, BH * 0.45],
    [DROPT - 20, BW * 0.76, BH * 0.52],
    [SDRAG - 30, vx + vw * 0.5, BH * 0.55],
    [SDRAG + 6, vx + (vw - 10) * 0.64 + 5, BH * 0.55],
    [SDRAG + 30, vx + (vw - 10) * 0.38 + 5, BH * 0.55],
    [SDRAG + 52, vx + (vw - 10) * 0.5 + 5, BH * 0.55],
    [SREL + 20, vx + vw * 0.62, BH * 0.7],
  ]);
  const zone = sp(f, CUE.dragStart + 20) * (1 - sp(f, DROPT));
  const kp = kickPulse(f);
  const overlay = (
    <>
      {/* glowing translucent drop zone on the right half */}
      <At x={vx + vw * 0.75 + 2} y={TOP + 4 + (BH - TOP - 14) / 2} z={50} w={vw / 2 - 8} h={BH - TOP - 14} style={{opacity: zone}}>
        <div style={{width: '100%', height: '100%', borderRadius: 12, background: `rgba(99,102,241,${0.08 + 0.06 * kp})`, boxShadow: `inset 0 0 0 2px rgba(99,102,241,${0.5 + 0.3 * kp}), 0 0 ${40 + 30 * kp}px rgba(99,102,241,0.35)`, display: 'flex', alignItems: 'center', justifyContent: 'center', fontFamily: UI, fontWeight: 600, fontSize: 20, color: C.indigo}}>
          Drop to split
        </div>
      </At>
      {/* the dragged tab card */}
      {dragging && (
        <At x={cur.x + 70} y={cur.y + 6} z={120} rz={-4 + drift(f, 3, 3)} w={210} h={48}>
          <div style={{width: 210, height: 48, borderRadius: 12, ...glass(0.95), display: 'flex', alignItems: 'center', gap: 10, padding: '0 12px', boxSizing: 'border-box', boxShadow: '0 30px 50px -10px rgba(15,23,42,0.35), inset 0 0 0 1px #fff, 0 0 0 1px rgba(99,102,241,0.35)'}}>
            <Favicon tab={TABS.Work[3]} />
            <span style={{fontFamily: UI, fontWeight: 500, fontSize: 15, color: C.ink}}>Docs</span>
          </div>
        </At>
      )}
      <At x={0} y={0} z={140} w={BW} h={BH} style={{left: 0, top: 0, transform: 'translateZ(140px)'}}>
        <Cursor frame={f} x={cur.x} y={cur.y} clicks={[GRAB, DROPT, SDRAG]} grab={dragging || (f >= SDRAG && f < SREL)} scale={0.9} />
      </At>
      <At x={splitterX} y={BH / 2} z={60} w={1} h={1}>
        <Shock frame={f} at={DROPT} x={0} y={0} size={1400} dur={36} />
      </At>
    </>
  );
  return (
    <AbsoluteFill>
      <CamStage f={f} cam={splitCam} id="splitblur" bg={<Studio frame={f} tint={C.indigo} tintAmt={0.6} />}>
        <At w={BW} h={BH}>
          <Browser
            frame={f}
            space={1}
            tabs={TABS.Work}
            activeTab={2}
            liftTab={dragging ? 3 : -1}
            url={split > 0.5 ? 'Split View · 2 tabs' : 'atlas.example/roadmap'}
            page={<DocsPage />}
            page2={<DocsPage title="Docs" />}
            split={split}
            splitPos={splitPos}
            splitFlex={flex}
            overlay={overlay}
          />
        </At>
        <At x={0} y={-500} z={200} w={700} h={130} style={{display: 'flex', justifyContent: 'center'}}>
          {f > DROPT - 30 && f < SDRAG && <KeyCombo keys={['Ctrl', 'Shift', 'V']} frame={f} at={DROPT - 10} step={5} exitAt={SDRAG - 16} />}
        </At>
      </CamStage>
      <AbsoluteFill style={{perspective: 1200}}>
        <div style={{position: 'absolute', right: 110, bottom: 96, transform: 'rotateY(-10deg)'}}>
          <Caption frame={f} at={DROPT + 10} kicker="CTRL SHIFT V" title="True Split View." size={60} align="right" />
        </div>
      </AbsoluteFill>
    </AbsoluteFill>
  );
};

/* =================================================================== 6. EXTENSIONS + ZAPPER  0:33 - 0:40 */
const E0 = CUE.extensions;
const WSTORE = CUE.whipStore;
const ADD = CUE.addClick;
const FLY = CUE.badgeFly;
const LAND = CUE.badgeLand;
const POP = CUE.popupOpen;
const ZK = CUE.zapperKeys;
const RET = CUE.reticle;
const ZAP = CUE.zap;
const NEWS = kf(60.5);

const extCam = (f: number): Cam => {
  const w = whip(f, WSTORE, 16);
  const news = sp(f, NEWS, {mass: 0.8, stiffness: 80, damping: 14});
  const pop = sp(f, POP, {mass: 0.8, stiffness: 60, damping: 12}) * (1 - news);
  return {
    s: mix(0.9, 1.25, w.p) + 0.2 * pop - 0.12 * news + 0.03 * recoil(f, [ADD, LAND, ZAP]),
    ry: mix(-26, -6, w.p) + 10 * pop + drift(f, 3, 1) + news * -4,
    rx: 12 + drift(f, 2, 1.2, 1) + 4 * pop,
    x: mix(-500, 0, w.p) - 260 * pop + drift(f, 10, 1),
    y: 140 * pop + drift(f, 8, 1, 2),
    rz: mix(-4, 0, w.p),
    z: recoil(f, [ZAP]) * 30,
  };
};

const Popup: React.FC<{f: number}> = ({f}) => {
  const kp = kickPulse(f);
  return (
    <div style={{width: 320, borderRadius: 18, ...glass(0.94), overflow: 'hidden'}}>
      <div style={{display: 'flex', alignItems: 'center', gap: 10, padding: '14px 16px', borderBottom: '1px solid rgba(15,23,42,0.06)'}}>
        <div style={{width: 24, height: 24, borderRadius: 7, background: 'linear-gradient(135deg,#22D3EE,#6366F1)'}} />
        <span style={{fontFamily: UI, fontWeight: 600, fontSize: 15, color: C.ink}}>Focus Timer</span>
      </div>
      <div style={{padding: '6px 16px 0', fontFamily: 'ui-monospace, Menlo, monospace', fontSize: 11, color: C.muted}}>chrome-extension://focus-timer/popup.html</div>
      <div style={{padding: '14px 16px 18px', display: 'flex', flexDirection: 'column', alignItems: 'center', gap: 12}}>
        <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 52, color: C.ink, letterSpacing: '-0.03em', transform: `scale(${1 + 0.03 * kp})`}}>25:00</div>
        <div style={{display: 'flex', gap: 10}}>
          <div style={{height: 38, padding: '0 22px', borderRadius: 19, background: C.indigo, color: '#fff', fontFamily: UI, fontWeight: 600, fontSize: 15, display: 'flex', alignItems: 'center'}}>Start focus</div>
          <div style={{height: 38, padding: '0 16px', borderRadius: 19, background: 'rgba(15,23,42,0.06)', color: C.ink2, fontFamily: UI, fontWeight: 600, fontSize: 15, display: 'flex', alignItems: 'center'}}>Break</div>
        </div>
      </div>
    </div>
  );
};

export const ExtensionsScene: React.FC<{f: number}> = ({f}) => {
  const w = whip(f, WSTORE, 16);
  const onStore = f >= WSTORE && f < NEWS;
  const added = f >= ADD + 4 ? 1 : 0;
  const pressed = f >= ADD && f < ADD + 10 ? Math.exp(-(f - ADD) / 4) : 0;
  const land = sp(f, LAND);
  const glow = f >= LAND ? Math.exp(-(f - LAND) / 26) : 0;
  const pop = sp(f, POP) * (1 - sp(f, NEWS - 14));
  const vx = 256;
  const vy = TOP + 4;
  const vw = BW - vx - 10;
  const btn = {x: vx + vw - 40 - 105, y: vy + 26 + 60 + 55};
  const slot = {x: BW - 150 - 18 - 10 - 13, y: 25};
  const zapped = sp(f, ZAP + 3);
  // cursor
  const cur = cursorPos(f, [
    [E0, BW * 0.5, BH * 0.8],
    [ADD - 30, btn.x - 10, btn.y + 6],
    [ADD + 30, btn.x - 60, btn.y + 120],
    [NEWS, BW * 0.5, BH * 0.85],
  ]);
  // reticle path over the cluttered page
  const ret = cursorPos(f, [
    [RET, vx + 200, vy + 420],
    [RET + 20, vx + 760, vy + 430],
    [RET + 40, vx + vw - 160, vy + 300],
    [ZAP - 18, vx + vw * 0.45, vy + 140],
  ]);
  const retOn = f >= RET && f < ZAP + 24;
  const overlay = (
    <>
      {/* badge flight: Add to Chrome -> toolbar */}
      {f >= FLY - 2 && f < LAND + 2 && (
        <>
          {Array.from({length: 8}).map((_, j) => {
            const t = clamp01((f - FLY - j * 1.2) / (LAND - FLY));
            const e = t * t * (3 - 2 * t);
            return (
              <At key={j} x={mix(btn.x, slot.x, e)} y={mix(btn.y, slot.y, e) - Math.sin(e * Math.PI) * 140} z={60 + Math.sin(e * Math.PI) * 260} s={1.6 - 0.6 * e} w={26} h={26} style={{opacity: (1 - j / 8) * (j ? 0.4 : 1)}}>
                <div style={{width: 26, height: 26, borderRadius: 8, background: 'linear-gradient(135deg,#22D3EE,#6366F1)', boxShadow: '0 0 24px rgba(99,102,241,0.9)'}} />
              </At>
            );
          })}
        </>
      )}
      <At x={slot.x} y={slot.y} z={70} w={1} h={1}>
        <Shock frame={f} at={LAND} x={0} y={0} size={240} dur={26} />
      </At>
      {/* the popup unfolds in 3D from the toolbar */}
      {pop > 0.01 && (
        <div style={{position: 'absolute', left: slot.x - 290, top: slot.y + 22, transformOrigin: '50% 0%', transform: `translateZ(${120 + 80 * pop}px) rotateX(${(1 - pop) * -95}deg)`, opacity: clamp01(pop * 2)}}>
          <Popup f={f} />
        </div>
      )}
      {/* Element Zapper reticle */}
      {retOn && (
        <At x={ret.x} y={ret.y} z={110} w={120} h={120} rz={f * 1.5} style={{opacity: 1 - clamp01((f - ZAP) / 20)}}>
          <svg width={120} height={120} viewBox="-60 -60 120 120" style={{overflow: 'visible', filter: 'drop-shadow(0 0 6px rgba(249,115,22,0.8))'}}>
            <circle r={34} fill="none" stroke="#F97316" strokeWidth={2.5} strokeDasharray="14 8" />
            <circle r={6} fill="#F97316" />
            {[0, 90, 180, 270].map((a) => (
              <path key={a} d="M0 -50 L0 -40" stroke="#F97316" strokeWidth={3} strokeLinecap="round" transform={`rotate(${a})`} />
            ))}
          </svg>
        </At>
      )}
      {/* target outline on the banner */}
      {f >= ZAP - 22 && f < ZAP + 4 && (
        <At x={vx + vw / 2} y={vy + 18 + 42 + 60} z={60} w={vw - 56} h={128}>
          <div style={{width: '100%', height: '100%', borderRadius: 14, boxShadow: '0 0 0 3px #F97316, 0 0 30px rgba(249,115,22,0.6)', background: 'rgba(249,115,22,0.08)'}} />
        </At>
      )}
      {/* vaporize */}
      {f >= ZAP && f < ZAP + 50 &&
        Array.from({length: 70}).map((_, j) => {
          const t = (f - ZAP) / 50;
          const px = vx + 40 + random(`zx${j}`) * (vw - 80);
          const py = vy + 70 + random(`zy${j}`) * 110;
          const dx = (random(`zdx${j}`) - 0.5) * 500 * t;
          const dy = -random(`zdy${j}`) * 300 * t;
          const dz = random(`zdz${j}`) * 500 * t;
          const sz = 6 + random(`zs${j}`) * 16;
          return (
            <At key={j} x={px + dx} y={py + dy} z={60 + dz} rz={t * 300 * (random(`zr${j}`) - 0.5)} w={sz} h={sz} style={{opacity: (1 - t) * (1 - t)}}>
              <div style={{width: sz, height: sz, borderRadius: 3, background: ['#FDE68A', '#FCD34D', '#DC2626', '#F97316'][j % 4]}} />
            </At>
          );
        })}
      <At x={vx + vw / 2} y={vy + 120} z={80} w={1} h={1}>
        <Shock frame={f} at={ZAP} x={0} y={0} size={1300} dur={30} color="249,115,22" />
      </At>
      {f < NEWS && (
        <At x={0} y={0} z={130} w={BW} h={BH} style={{left: 0, top: 0, transform: 'translateZ(130px)'}}>
          {f > WSTORE && <Cursor frame={f} x={cur.x} y={cur.y} clicks={[ADD]} scale={0.9} />}
        </At>
      )}
    </>
  );
  const page = f >= NEWS ? <NewsPage banner={1 - zapped} frame={f} /> : onStore ? <StorePage added={added} pressed={pressed} /> : <VideoPage frame={f} />;
  const url = f >= NEWS ? 'news.example/today' : onStore ? 'chromewebstore.google.com/detail/focus-timer' : 'atlas.example/radio';
  return (
    <AbsoluteFill>
      <CamStage f={f} cam={extCam} id="extblur" bg={<Studio frame={f} tint={f >= NEWS ? '#F97316' : '#0EA5E9'} tintAmt={0.6} />}>
        <At w={BW} h={BH}>
          <Browser frame={f} space={1} tabs={TABS.Work} activeTab={3} url={url} page={page} extBadge={land} extGlow={glow} overlay={overlay} />
        </At>
        <At x={-300} y={240} z={260} ry={10} w={800} h={130} style={{display: 'flex', justifyContent: 'center'}}>
          {f > ZK - 30 && f < ZAP + 30 && <KeyCombo keys={['Ctrl', 'Shift', 'H']} frame={f} at={ZK} step={(kf(62.5) - ZK) / 2} exitAt={ZAP + 6} />}
        </At>
      </CamStage>
      <Streaks v={w.v * 0.9} dir={1} seed="extw" />
      <AbsoluteFill style={{perspective: 1200}}>
        <div style={{position: 'absolute', left: 110, bottom: 96, transform: 'rotateY(10deg)'}}>
          {f < NEWS + 10 && <Caption frame={f} at={LAND} kicker="FULL CHROME EXTENSIONS" title="Your extensions, native." exitAt={NEWS - 10} size={56} />}
        </div>
        <div style={{position: 'absolute', right: 110, bottom: 96, transform: 'rotateY(-10deg)'}}>
          {f > NEWS && <Caption frame={f} at={ZAP + 4} kicker="ELEMENT ZAPPER · CTRL SHIFT H" title="Clutter, gone." size={56} align="right" />}
        </div>
      </AbsoluteFill>
    </AbsoluteFill>
  );
};
