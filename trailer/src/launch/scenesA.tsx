import React from 'react';
import {AbsoluteFill, random} from 'remotion';
import {DISPLAY, UI} from '../fonts';
import {
  AtlasWin,
  At,
  BEAT,
  BOUNCE,
  BlurWord,
  BW,
  BH,
  C,
  CAM_SPRING,
  Cursor,
  DocsPage,
  DropZone,
  Favicon,
  H,
  Headline,
  Keys,
  Kicker,
  ReviewPage,
  SOFT,
  SPACES,
  Silk,
  Stage,
  StartPage,
  TABS,
  TOP,
  W,
  clamp01,
  cursorAt,
  drift,
  ease,
  kf,
  kick,
  mix,
  rgba,
  rowY,
  sp,
  spaceAt,
  track,
} from './lkit';

/* ================================================================== F1 cold open, beats 0..12 */
export const ColdOpen: React.FC<{f: number}> = ({f}) => {
  const e = ease(f, 0, kf(11.6));
  const s = mix(2.5, 1.12, e);
  const tx = mix(640, 0, e);
  const ty = mix(-210, 0, e);
  const rx = mix(8, 0, e);
  const R = 300;
  const cx = 960;
  const cy = 540;
  const u = R / 8.6;
  const curve = ease(f, kf(0.2), kf(5.5));
  const ring = ease(f, kf(4.2), kf(8.4));
  const meridian = ease(f, kf(6.5), kf(9.5));
  const needle = ease(f, kf(8), kf(10.5));
  const ang = 40 + (1 - ease(f, kf(8), kf(11))) * -160;
  const wordsOut = ease(f, kf(11), kf(11.5));
  const dim = 1 - 0.55 * ease(f, kf(5.8), kf(7.5));
  const black = ease(f, kf(11.35), kf(11.6));
  const hb = Math.max(...[0, 2, 4, 6, 8, 9, 10, 11].map((k) => (f >= kf(k) ? Math.exp(-(f - kf(k)) / 9) : 0)));
  const words = ['Your', 'browser', 'should', 'keep', 'up.'];
  const curveD = `M -220 ${cy + 470} C 260 ${cy + 520}, ${cx - R - 40} ${cy + 260}, ${cx - R} ${cy}`;
  const ringD = `M ${cx - R} ${cy} A ${R} ${R} 0 1 1 ${cx + R} ${cy} A ${R} ${R} 0 1 1 ${cx - R} ${cy}`;
  return (
    <AbsoluteFill style={{background: '#0B0D12', overflow: 'hidden'}}>
      <AbsoluteFill style={{background: `radial-gradient(ellipse 50% 45% at 50% 50%, rgba(79,70,229,${0.16 + 0.1 * hb + 0.12 * ring}) 0%, rgba(11,13,18,0) 70%)`}} />
      {/* dust motes, slow and out of focus */}
      {Array.from({length: 36}).map((_, i) => {
        const r = 2 + random(`m${i}`) * 9;
        const x = (random(`mx${i}`) * W + f * (0.2 + random(`mv${i}`) * 0.6)) % W;
        const y = (random(`my${i}`) * H - f * (0.15 + random(`mu${i}`) * 0.4) + H) % H;
        return <div key={i} style={{position: 'absolute', left: x, top: y, width: r * 2, height: r * 2, borderRadius: '50%', background: `rgba(165,180,252,${0.05 + 0.12 * random(`mo${i}`)})`, filter: `blur(${r > 7 ? 3 : 1}px)`}} />;
      })}
      <AbsoluteFill style={{perspective: '1400px'}}>
        <AbsoluteFill style={{transform: `rotateX(${rx}deg) scale(${s}) translate(${tx}px, ${ty}px)`, opacity: dim}}>
          <svg width={W} height={H} style={{position: 'absolute', overflow: 'visible'}}>
            <defs>
              <linearGradient id="hl" x1="0" y1="1" x2="1" y2="0">
                <stop offset="0" stopColor="#6366F1" />
                <stop offset="0.6" stopColor="#A5B4FC" />
                <stop offset="1" stopColor="#FFFFFF" />
              </linearGradient>
              <filter id="hlGlow" x="-20%" y="-20%" width="140%" height="140%">
                <feGaussianBlur stdDeviation="7" />
              </filter>
            </defs>
            <g filter="url(#hlGlow)" opacity={0.85}>
              <path d={curveD} stroke="#818CF8" strokeWidth={5} fill="none" pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - curve} />
              <path d={ringD} stroke="#818CF8" strokeWidth={6} fill="none" pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - ring} />
            </g>
            <path d={curveD} stroke="url(#hl)" strokeWidth={1.6} fill="none" strokeLinecap="round" pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - curve} />
            <path d={ringD} stroke="url(#hl)" strokeWidth={2.2} fill="none" strokeLinecap="round" pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - ring} />
            <path d={`M ${cx} ${cy - R} A ${5.2 * u} ${R} 0 0 1 ${cx} ${cy + R}`} stroke="#A5B4FC" strokeOpacity={0.5} strokeWidth={1.4} fill="none" pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - meridian} />
            <g transform={`translate(${cx} ${cy}) rotate(${ang})`} opacity={clamp01(needle * 3)}>
              <path d={`M0 ${-5.6 * u} L${1.6 * u} 0 L${-1.6 * u} 0 Z`} fill="#A5B4FC" fillOpacity={0.25 * needle} stroke="#E0E7FF" strokeWidth={1.8} strokeLinejoin="round" pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - needle} />
              <path d={`M${1.6 * u} 0 L0 ${5.6 * u} L${-1.6 * u} 0`} fill="none" stroke="#A5B4FC" strokeWidth={1.4} strokeLinejoin="round" pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - needle} />
            </g>
          </svg>
        </AbsoluteFill>
      </AbsoluteFill>
      <AbsoluteFill style={{display: 'flex', flexDirection: 'row', alignItems: 'center', justifyContent: 'center', gap: 30}}>
        {words.map((w, i) => (
          <BlurWord key={i} text={w} f={f} at={kf(6 + i)} size={116} out={wordsOut} gradient={i === 4 ? 'linear-gradient(120deg,#C7D2FE 0%,#FFFFFF 60%)' : undefined} color="#F1F5F9" />
        ))}
      </AbsoluteFill>
      <AbsoluteFill style={{background: '#05060A', opacity: black}} />
    </AbsoluteFill>
  );
};

/* ================================================================== F2 + F3: Meet Atlas, Spaces, Ctrl+S, beats 12..40 */
const SWITCHES = [kf(25.25), kf(28.25), kf(31.25)];

export const MeetSpaces: React.FC<{f: number}> = ({f}) => {
  const space = track(f, [[0, 1], [SWITCHES[0], 0], [SWITCHES[1], 1], [SWITCHES[2], 2]], SOFT);
  const sa = spaceAt(space);
  const last = SWITCHES.filter((s) => f >= s).pop();
  const tabIn = last === undefined ? 1 : sp(f, last, {stiffness: 200, damping: 22});
  const k = kick(f);
  const cam = {
    rz: track(f, [[0, 6], [kf(12), 0]], CAM_SPRING) + drift(f, 0.4, 1, 3),
    rx: track(f, [[0, 12], [kf(12), 4], [kf(24), 7], [kf(35.5), 3]], CAM_SPRING) + drift(f, 0.8),
    ry: track(f, [[0, -18], [kf(12), -12], [kf(24), 9], [kf(35.5), -4]], CAM_SPRING) + drift(f, 1.2, 0.8, 1),
    z: track(f, [[0, -380], [kf(12), 0], [kf(24), 40]], CAM_SPRING),
    y: k * 3,
  };
  const asm: [number, number, number, number] = [sp(f, kf(12), BOUNCE), sp(f, kf(12.5), BOUNCE), sp(f, kf(13), BOUNCE), sp(f, kf(13.5), BOUNCE)];
  const explode = 0.7 * (1 - sp(f, kf(13.75), {stiffness: 190, damping: 17}));
  const sidebarW = track(f, [[0, 248], [kf(35.5), 52]], {stiffness: 300, damping: 23});
  const winX = track(f, [[0, 270], [kf(38.4), 120]], SOFT);
  const winS = track(f, [[0, 0.8], [kf(35.5), 0.84]], SOFT);
  const flash = f < kf(12) + 14 ? 0.9 * Math.exp(-(f - kf(12)) / 4) : 0;
  const tabs = TABS[sa.idx];
  const labelOut = kf(34.4);
  return (
    <AbsoluteFill>
      <Silk f={f} surface={f < kf(24) ? '#F6F7F9' : sa.surface} accent={sa.accent} glow={tabIn} />
      <Stage cam={cam}>
        <At w={BW} h={BH} x={winX} s={winS}>
          <AtlasWin f={f} space={space} sidebarW={sidebarW} tabs={tabs} tabIn={tabIn} active={0} url={f < kf(25) ? 'atlas://start' : `atlas://start · ${SPACES[sa.idx].name}`} page={<StartPage accent={sa.accent} tabs={tabs} />} asm={asm} explode={explode} />
        </At>
      </Stage>
      {/* F2 type */}
      <div style={{position: 'absolute', left: 120, top: 380}}>
        <Kicker text="INTRODUCING" f={f} at={kf(15.4)} exitAt={kf(22.5)} />
        <Headline text="Meet Atlas." f={f} at={kf(16)} size={148} exitAt={kf(22.5)} accentLast="linear-gradient(120deg,#4F46E5 0%,#7C3AED 100%)" />
      </div>
      {/* F3 type: the workspace stack */}
      <div style={{position: 'absolute', left: 120, top: 250}}>
        <Kicker text="WORKSPACES · CTRL+1–3" f={f} at={kf(24.6)} exitAt={labelOut} color={sa.accent} />
        {SPACES.map((s, i) => {
          const on = clamp01(1 - Math.abs(space - i));
          return (
            <div key={i} style={{opacity: 0.22 + 0.78 * on, transform: `translateX(${on * 10}px)`}}>
              <Headline text={`${s.name}.`} f={f} at={SWITCHES[i] - 2} size={112} exitAt={labelOut + i * 3} color={mixColor(on, s.accent)} />
            </div>
          );
        })}
      </div>
      <div style={{position: 'absolute', left: 120, top: 400}}>
        <Kicker text="CTRL+S · 248 → 52 PX" f={f} at={kf(35.6)} exitAt={kf(39.1)} color={sa.accent} />
        <Headline text="Compact." f={f} at={kf(35.75)} size={140} exitAt={kf(39.1)} />
      </div>
      <div style={{position: 'absolute', left: 120, top: 830}}>
        <Keys keys={['Ctrl', '1']} f={f} at={kf(25)} exitAt={kf(26.9)} tint={SPACES[0].accent} />
      </div>
      <div style={{position: 'absolute', left: 120, top: 830}}>
        <Keys keys={['Ctrl', '2']} f={f} at={kf(28)} exitAt={kf(29.9)} tint={SPACES[1].accent} />
      </div>
      <div style={{position: 'absolute', left: 120, top: 830}}>
        <Keys keys={['Ctrl', '3']} f={f} at={kf(31)} exitAt={kf(32.9)} tint={SPACES[2].accent} />
      </div>
      <div style={{position: 'absolute', left: 120, top: 830}}>
        <Keys keys={['Ctrl', 'S']} f={f} at={kf(35)} exitAt={kf(38.6)} tint={sa.accent} />
      </div>
      {flash > 0.01 && <AbsoluteFill style={{background: '#fff', opacity: flash}} />}
    </AbsoluteFill>
  );
};
const mixColor = (on: number, accent: string) => (on > 0.5 ? accent : C.ink);

/* ================================================================== F4 + F5: palette, then split view, beats 40..72 */
type Row = {title: string; kind: string; icon: 'cmd' | 'tab' | 'gear'; tab?: number; kbd?: string};
const ROWS: Row[] = [
  {title: 'Split View', kind: 'Command', icon: 'cmd', kbd: 'Ctrl Shift V'},
  {title: 'Splash screen mockups', kind: 'Tab · Work', icon: 'tab', tab: 1},
  {title: 'Spline docs', kind: 'Tab · Work', icon: 'tab', tab: 3},
  {title: 'Display settings', kind: 'Setting', icon: 'gear'},
  {title: 'Split tab into new window', kind: 'Command', icon: 'cmd'},
];

const Hi: React.FC<{text: string; q: string; accent: string}> = ({text, q, accent}) => {
  if (!q) return <>{text}</>;
  const i = text.toLowerCase().indexOf(q.toLowerCase());
  if (i < 0) return <>{text}</>;
  return (
    <>
      {text.slice(0, i)}
      <span style={{color: accent, fontWeight: 700}}>{text.slice(i, i + q.length)}</span>
      {text.slice(i + q.length)}
    </>
  );
};

const Palette: React.FC<{f: number; accent: string}> = ({f, accent}) => {
  const typed = 'spl'.slice(0, [kf(45), kf(45.5), kf(46)].filter((t) => f >= t).length);
  const sel = track(f, [[0, 0], [kf(48), 1], [kf(49), 2]], {stiffness: 420, damping: 30});
  const press = f >= kf(50) ? Math.exp(-(f - kf(50)) / 6) : 0;
  const done = f >= kf(50) ? clamp01((f - kf(50)) / 8) : 0;
  const rowsOn = f >= kf(46.25);
  const caret = Math.floor(f / 16) % 2 === 0 || (f > kf(44.5) && f < kf(46.5));
  return (
    <div style={{width: 720, borderRadius: 18, background: 'rgba(255,255,255,0.97)', boxShadow: `0 0 0 1px rgba(15,23,42,0.08), 0 40px 90px -20px rgba(15,23,42,0.35), 0 0 0 6px ${rgba(accent, 0.06)}`, overflow: 'hidden'}}>
      <div style={{height: 66, display: 'flex', alignItems: 'center', gap: 14, padding: '0 22px', borderBottom: '1px solid rgba(15,23,42,0.07)'}}>
        <svg width={20} height={20} viewBox="0 0 24 24"><circle cx={11} cy={11} r={7} fill="none" stroke={C.muted} strokeWidth={2.2} /><path d="M16.5 16.5 L21 21" stroke={C.muted} strokeWidth={2.2} strokeLinecap="round" /></svg>
        <span style={{fontFamily: UI, fontSize: 22, color: typed ? C.ink : C.faint, letterSpacing: '-0.01em'}}>{typed || 'Search tabs, commands, settings…'}</span>
        {caret && <div style={{width: 2, height: 26, background: accent, marginLeft: typed ? -10 : 0, display: typed ? 'block' : 'none'}} />}
        <span style={{marginLeft: 'auto', fontFamily: UI, fontSize: 12, fontWeight: 600, color: C.faint, padding: '3px 8px', borderRadius: 6, boxShadow: 'inset 0 0 0 1px rgba(15,23,42,0.1)'}}>Esc</span>
      </div>
      <div style={{position: 'relative', padding: 8, height: rowsOn ? 5 * 58 + 16 : 0, overflow: 'hidden'}}>
        {rowsOn && (
          <div style={{position: 'absolute', left: 8, right: 8, top: 8 + sel * 58, height: 54, borderRadius: 12, background: rgba(accent, 0.09 + 0.08 * press), boxShadow: `inset 0 0 0 1px ${rgba(accent, 0.25)}`, transform: `scale(${1 - 0.015 * press})`}} />
        )}
        {ROWS.map((r, i) => {
          const v = rowsOn ? sp(f, kf(46.25) + i * 2, {stiffness: 420, damping: 28}) : 0;
          const tab = r.tab !== undefined ? TABS[1][r.tab] : undefined;
          return (
            <div key={i} style={{position: 'relative', height: 54, marginBottom: 4, display: 'flex', alignItems: 'center', gap: 14, padding: '0 14px', opacity: v, transform: `translateY(${(1 - v) * 14}px)`}}>
              {tab ? (
                <Favicon tab={tab} size={26} />
              ) : (
                <div style={{width: 26, height: 26, borderRadius: 8, background: 'rgba(15,23,42,0.05)', display: 'flex', alignItems: 'center', justifyContent: 'center'}}>
                  {r.icon === 'cmd' ? (
                    <svg width={14} height={14} viewBox="0 0 24 24"><rect x={3} y={4} width={18} height={16} rx={3} fill="none" stroke={C.ink2} strokeWidth={2} /><path d="M12 4 V20" stroke={C.ink2} strokeWidth={2} /></svg>
                  ) : (
                    <svg width={14} height={14} viewBox="0 0 24 24"><circle cx={12} cy={12} r={3.5} fill="none" stroke={C.ink2} strokeWidth={2} /><circle cx={12} cy={12} r={8.5} fill="none" stroke={C.ink2} strokeWidth={2} strokeDasharray="3 3" /></svg>
                  )}
                </div>
              )}
              <span style={{fontFamily: UI, fontSize: 17, fontWeight: 500, color: C.ink}}>
                <Hi text={r.title} q={typed} accent={accent} />
              </span>
              <span style={{fontFamily: UI, fontSize: 13, color: C.muted}}>{r.kind}</span>
              {r.kbd && <span style={{marginLeft: 'auto', fontFamily: UI, fontSize: 12, fontWeight: 600, color: C.muted, padding: '3px 8px', borderRadius: 6, boxShadow: 'inset 0 0 0 1px rgba(15,23,42,0.1)'}}>{r.kbd}</span>}
              {i === 2 && done > 0 && (
                <div style={{marginLeft: 'auto', width: 24, height: 24, borderRadius: 12, background: accent, display: 'flex', alignItems: 'center', justifyContent: 'center', transform: `scale(${sp(f, kf(50), BOUNCE)})`}}>
                  <svg width={14} height={14} viewBox="0 0 24 24"><path d="M5 12.5 L10 17 L19 7" fill="none" stroke="#fff" strokeWidth={3} strokeLinecap="round" strokeLinejoin="round" /></svg>
                </div>
              )}
            </div>
          );
        })}
      </div>
    </div>
  );
};

const PALETTE_Y = 250;

export const PaletteSplit: React.FC<{f: number}> = ({f}) => {
  const accent = SPACES[1].accent;
  const surface = SPACES[1].surface;
  const open = sp(f, kf(44), {stiffness: 300, damping: 22});
  const close = sp(f, kf(51), {stiffness: 300, damping: 26});
  const vis = open * (1 - close);
  const docs = clamp01((f - kf(50.4)) / 10);
  const m = sp(f, kf(44), {stiffness: 220, damping: 24});
  const findBlur = sp(f, kf(40.8), SOFT) * (1 - m);
  const cam = {
    rx: track(f, [[0, 10], [kf(54), 30]], {stiffness: 60, damping: 13}) + drift(f, 0.6),
    rz: track(f, [[0, 0], [kf(54), -16], [kf(60), -9], [kf(66), -3]], {stiffness: 50, damping: 12}),
    ry: drift(f, 1.5, 0.8, 2),
    s: track(f, [[0, 0.88], [kf(54), 0.78]], {stiffness: 60, damping: 13}),
    y: track(f, [[0, 0], [kf(54), 30]], {stiffness: 60, damping: 13}) + kick(f) * 2,
    z: track(f, [[0, 0], [kf(44), -40], [kf(51), 0]], SOFT),
  };
  // split view
  const split = sp(f, kf(60), {stiffness: 260, damping: 15});
  const c0 = f - kf(60);
  const cleaveFlex = c0 > 0 ? 40 * Math.exp(-c0 / 11) * Math.sin(c0 / 3) : 0;
  const posKeys: [number, number][] = [[0, 0.5], [kf(67), 0.6], [kf(69.5), 0.56]];
  const splitPos = track(f, posKeys, {stiffness: 140, damping: 14});
  const vel = splitPos - track(f - 2, posKeys, {stiffness: 140, damping: 14});
  const splitFlex = cleaveFlex + Math.max(-40, Math.min(40, vel * 2400));
  const dropAt = kf(65);
  const dropped = f >= dropAt;
  const activePane = track(f, [[0, 0], [dropAt, 1]], {stiffness: 300, damping: 24});
  // geometry (window space)
  const vx = 248 + 8;
  const vy = TOP + 4;
  const vw = BW - vx - 8;
  const vh = BH - vy - 8;
  const leftW = mix(vw, (vw - 10) * splitPos, split);
  const rightCx = vx + leftW + 10 + (vw - leftW - 10) / 2;
  const splitterX = vx + leftW + 5;
  const cy = vy + vh / 2;
  const row1 = rowY(1) + 20;
  const pts: [number, number, number][] = [
    [0, 900, 640],
    [kf(60.6), 760, 560],
    [kf(61.4), 140, row1],
    [kf(62.6), 140, row1],
    [kf(64.6), rightCx, cy],
    [kf(65.6), rightCx + 30, cy + 40],
    [kf(66.4), splitterX, cy],
  ];
  const cur0 = cursorAt(f, pts);
  const dragging = f >= kf(67) && f < kf(69.5);
  const cur = dragging ? {x: splitterX, y: cur0.y} : f >= kf(69.5) ? cursorAt(f, [[0, splitterX, cy], [kf(69.8), splitterX + 140, cy + 180]]) : cur0;
  const grabbing = (f >= kf(62) && f < dropAt) || dragging;
  const lift = f >= kf(62) && f < dropAt + 6 ? 1 : -1;
  const liftS = sp(f, kf(62), BOUNCE) * (1 - sp(f, dropAt, {stiffness: 400, damping: 30}));
  const hot = clamp01((f - kf(63.6)) / BEAT) * (dropped ? 0 : 1);
  const cursorOn = f >= kf(60.4) && f < kf(71);
  const page = (
    <>
      <StartPage accent={accent} />
      {docs > 0 && (
        <div style={{position: 'absolute', inset: 0, opacity: docs, transform: `scale(${mix(0.98, 1, docs)})`}}>
          <DocsPage title="Spline docs" crumb="Docs / Graphics" accent={accent} />
        </div>
      )}
    </>
  );
  const page2 = dropped ? (
    <div style={{position: 'absolute', inset: 0, opacity: clamp01((f - dropAt) / 6), transform: `scale(${mix(0.96, 1, sp(f, dropAt, BOUNCE))})`}}>
      <ReviewPage />
    </div>
  ) : (
    <DropZone accent={accent} hot={hot} />
  );
  const overlay = (
    <>
      {vis > 0.01 && (
        <div style={{position: 'absolute', left: (BW - 720) / 2 + 124, top: PALETTE_Y - 150, transform: `translateZ(${200 + 80 * close}px) scale(${0.94 + 0.06 * open - 0.04 * close})`, opacity: clamp01(vis * 1.3)}}>
          <Palette f={f} accent={accent} />
        </div>
      )}
      {liftS > 0.01 && (
        <div style={{position: 'absolute', left: cur.x - 100, top: cur.y - 22, transform: `translateZ(${120 * liftS}px) rotate(${-3 * liftS}deg) scale(${1 + 0.06 * liftS})`, opacity: clamp01(liftS * 2)}}>
          <div style={{width: 220, height: 44, borderRadius: 11, background: '#fff', display: 'flex', alignItems: 'center', gap: 10, padding: '0 12px', boxSizing: 'border-box', boxShadow: `0 0 0 1px ${rgba(accent, 0.3)}, 0 20px 40px -8px rgba(15,23,42,0.35)`}}>
            <Favicon tab={TABS[1][1]} />
            <span style={{fontFamily: UI, fontWeight: 500, fontSize: 14, color: C.ink}}>Design review</span>
          </div>
        </div>
      )}
      {cursorOn && (
        <div style={{position: 'absolute', inset: 0, transform: 'translateZ(160px)'}}>
          <Cursor f={f} x={cur.x} y={cur.y} clicks={[kf(62), dropAt]} mode={grabbing ? 'grab' : 'arrow'} color={accent} />
        </div>
      )}
    </>
  );
  // "Find it." morphs into the search field
  return (
    <AbsoluteFill>
      <Silk f={f} surface={surface} accent={accent} />
      <Stage cam={cam}>
        <At w={BW} h={BH}>
          <AtlasWin
            f={f}
            space={1}
            tabs={TABS[1]}
            active={docs > 0.5 ? 3 : 0}
            url={docs > 0.5 ? 'docs.example/spline' : 'atlas://start'}
            page={page}
            page2={page2}
            split={split}
            splitPos={splitPos}
            splitFlex={splitFlex}
            activePane={activePane}
            lift={lift === 1 ? 1 : -1}
            dofView={Math.max(6 * vis, 7 * findBlur)}
            dofChrome={Math.max(3.5 * vis, 4 * findBlur)}
            overlay={overlay}
          />
        </At>
      </Stage>
      {f < kf(45) && (
        <AbsoluteFill style={{display: 'flex', flexDirection: 'row', alignItems: 'center', justifyContent: 'center', transform: `translateY(${mix(0, -300, m)}px) scale(${mix(1, 0.16, m)})`, opacity: 1 - clamp01(m * 1.25)}}>
          <Headline text="Find it." f={f} at={kf(41)} size={190} align="center" accentLast="linear-gradient(120deg,#4F46E5,#7C3AED)" />
        </AbsoluteFill>
      )}
      <div style={{position: 'absolute', left: 0, right: 0, bottom: 90, display: 'flex', justifyContent: 'center'}}>
        <Keys keys={['Ctrl', 'K']} f={f} at={kf(43.5)} exitAt={kf(45.8)} tint={accent} />
      </div>
      <div style={{position: 'absolute', left: 110, top: 84}}>
        <Kicker text="SPLIT VIEW" f={f} at={kf(56.5)} exitAt={kf(70.6)} />
        <Headline text="Split it." f={f} at={kf(57)} size={140} exitAt={kf(70.6)} accentLast="linear-gradient(120deg,#4F46E5,#7C3AED)" />
      </div>
      <div style={{position: 'absolute', right: 110, bottom: 90}}>
        <Keys keys={['Ctrl', 'Shift', 'V']} f={f} at={kf(59)} exitAt={kf(61.6)} tint={accent} />
      </div>
    </AbsoluteFill>
  );
};

export const fontsReady = DISPLAY;
