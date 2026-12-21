import React from 'react';
import {DISPLAY, UI} from '../fonts';
import {CompassMark} from '../components/Compass';
import {C, SPACES, Sheen, Waveform, clamp01, glass, mix} from './kit';

export const spaceIdx = (space: number) => ((Math.round(space) % 3) + 3) % 3;
export const BW = 1280;
export const BH = 780;
export const TOP = 52;
const R = 20;

export type Tab = {t: string; c: string; l: string};
export const TABS: Record<string, Tab[]> = {
  Zen: [
    {t: 'Reading list', c: '#14B8A6', l: 'R'},
    {t: 'Lo-fi radio', c: '#8B5CF6', l: 'L'},
    {t: 'Journal', c: '#F59E0B', l: 'J'},
    {t: 'Weather', c: '#0EA5E9', l: 'W'},
  ],
  Work: [
    {t: 'Inbox', c: '#4F46E5', l: 'I'},
    {t: 'Design review', c: '#EC4899', l: 'D'},
    {t: 'Roadmap Q1', c: '#10B981', l: 'R'},
    {t: 'Docs', c: '#0EA5E9', l: 'D'},
    {t: 'Pull requests', c: '#334155', l: 'P'},
    {t: 'Calendar', c: '#F97316', l: 'C'},
  ],
  Personal: [
    {t: 'Music', c: '#EF4444', l: 'M'},
    {t: 'Recipes', c: '#F59E0B', l: 'R'},
    {t: 'Travel ideas', c: '#0EA5E9', l: 'T'},
    {t: 'Photos', c: '#8B5CF6', l: 'P'},
    {t: 'Shopping', c: '#10B981', l: 'S'},
  ],
};

export const Favicon: React.FC<{tab: Tab; size?: number; dim?: number}> = ({tab, size = 22, dim = 0}) => (
  <div
    style={{
      width: size,
      height: size,
      borderRadius: size * 0.3,
      background: tab.c,
      color: '#fff',
      fontFamily: UI,
      fontWeight: 600,
      fontSize: size * 0.55,
      display: 'flex',
      alignItems: 'center',
      justifyContent: 'center',
      flex: 'none',
      filter: dim > 0.01 ? `grayscale(${dim})` : undefined,
      opacity: 1 - 0.45 * dim,
    }}
  >
    {tab.l}
  </div>
);

/* ------------------------------------------------------------------ space prism */
/** The Space switcher: a triangular prism that turns 120 degrees per space. */
export const SpacePrism: React.FC<{turn: number; w: number}> = ({turn, w}) => {
  const hgt = 36;
  const apothem = hgt / (2 * Math.tan(Math.PI / 3));
  return (
    <div style={{position: 'relative', width: w, height: hgt, perspective: 600, transformStyle: 'preserve-3d'}}>
      <div style={{position: 'absolute', inset: 0, transformStyle: 'preserve-3d', transform: `translateZ(${-apothem}px) rotateX(${turn * 120}deg)`}}>
        {SPACES.map((s, i) => (
          <div
            key={i}
            style={{
              position: 'absolute',
              inset: 0,
              borderRadius: 10,
              backfaceVisibility: 'hidden',
              transform: `rotateX(${-i * 120}deg) translateZ(${apothem}px)`,
              background: `linear-gradient(120deg, ${s.soft}0.16), ${s.soft}0.06))`,
              boxShadow: `inset 0 0 0 1px ${s.soft}0.35), inset 0 1px 0 rgba(255,255,255,0.9)`,
              display: 'flex',
              alignItems: 'center',
              gap: 9,
              padding: w > 120 ? '0 12px' : 0,
              justifyContent: w > 120 ? 'flex-start' : 'center',
              boxSizing: 'border-box',
            }}
          >
            <div style={{width: 10, height: 10, borderRadius: 5, background: s.tint, boxShadow: `0 0 10px ${s.tint}`}} />
            {w > 120 && <span style={{fontFamily: UI, fontWeight: 600, fontSize: 14, color: C.ink}}>{s.name}</span>}
            {w > 160 && <span style={{marginLeft: 'auto', fontFamily: UI, fontSize: 11, color: C.muted}}>Space</span>}
          </div>
        ))}
      </div>
    </div>
  );
};

/* ------------------------------------------------------------------ sidebar */
export const Sidebar: React.FC<{
  frame: number;
  width: number;
  space: number; // 0..2 (fractional while flipping)
  tabs: Tab[];
  active?: number;
  tabIn?: number; // 0..1 import streak fill
  liftTab?: number; // index of the tab being dragged out (hidden here)
}> = ({frame, width, space, tabs, active = 0, tabIn = 1, liftTab = -1}) => {
  const icon = width < 120;
  const textOp = clamp01((width - 130) / 90);
  const s = SPACES[spaceIdx(space)];
  return (
    <div style={{position: 'absolute', inset: 0, padding: icon ? '12px 0' : '12px 12px', boxSizing: 'border-box', overflow: 'hidden'}}>
      <div style={{display: 'flex', justifyContent: 'center', marginBottom: 14, padding: icon ? '0 8px' : 0}}>
        <SpacePrism turn={space} w={Math.max(36, width - (icon ? 16 : 24))} />
      </div>
      {tabs.map((tab, i) => {
        const vis = clamp01(tabIn * tabs.length - i);
        if (i === liftTab) return <div key={i} style={{height: 40, marginBottom: 4, borderRadius: 10, boxShadow: 'inset 0 0 0 1px rgba(99,102,241,0.35)', background: 'rgba(99,102,241,0.05)', margin: icon ? '0 8px 4px' : '0 0 4px'}} />;
        return (
          <div
            key={i}
            style={{
              display: 'flex',
              alignItems: 'center',
              gap: 10,
              height: 40,
              marginBottom: 4,
              padding: icon ? 0 : '0 10px',
              margin: icon ? '0 8px 4px' : '0 0 4px',
              justifyContent: icon ? 'center' : 'flex-start',
              borderRadius: 10,
              background: i === active ? 'rgba(255,255,255,0.95)' : 'transparent',
              boxShadow: i === active ? `0 1px 2px rgba(15,23,42,0.06), 0 6px 14px rgba(15,23,42,0.06), inset 0 0 0 1px ${s.soft}0.25)` : 'none',
              opacity: vis,
              transform: `translateX(${(1 - vis) * -30}px)`,
            }}
          >
            <Favicon tab={tab} />
            {textOp > 0.01 && <span style={{fontFamily: UI, fontWeight: 500, fontSize: 14, color: i === active ? C.ink : C.ink2, opacity: textOp, whiteSpace: 'nowrap'}}>{tab.t}</span>}
          </div>
        );
      })}
      <div
        style={{
          position: 'absolute',
          left: icon ? 8 : 12,
          right: icon ? 8 : 12,
          bottom: 12,
          height: 46,
          borderRadius: 12,
          background: 'rgba(255,255,255,0.7)',
          boxShadow: `inset 0 0 0 1px ${s.soft}0.25)`,
          display: 'flex',
          alignItems: 'center',
          justifyContent: icon ? 'center' : 'flex-start',
          gap: 10,
          padding: icon ? 0 : '0 10px',
        }}
      >
        <div style={{width: 26, height: 26, borderRadius: 13, background: s.tint, color: '#fff', fontFamily: UI, fontWeight: 600, fontSize: 13, display: 'flex', alignItems: 'center', justifyContent: 'center', flex: 'none'}}>{s.letter}</div>
        {textOp > 0.01 && (
          <div style={{opacity: textOp, whiteSpace: 'nowrap'}}>
            <div style={{fontFamily: UI, fontWeight: 600, fontSize: 13, color: C.ink}}>{s.name}</div>
            <div style={{fontFamily: UI, fontSize: 11, color: C.muted}}>{s.account} · isolated</div>
          </div>
        )}
      </div>
    </div>
  );
};

/* ------------------------------------------------------------------ media pill */
export const MediaPill: React.FC<{frame: number; hover?: number; muted?: number; scale?: number}> = ({frame, hover = 0, muted = 0, scale = 1}) => (
  <div
    style={{
      height: 28,
      borderRadius: 14,
      display: 'flex',
      alignItems: 'center',
      gap: 8,
      padding: '0 6px 0 4px',
      background: 'rgba(255,255,255,0.96)',
      boxShadow: `inset 0 0 0 1px rgba(15,23,42,0.08), 0 4px 12px rgba(15,23,42,0.08), 0 0 0 ${hover * 2}px rgba(99,102,241,${0.25 * hover})`,
      transform: `scale(${scale})`,
      transformOrigin: '100% 50%',
    }}
  >
    <div style={{width: 20, height: 20, borderRadius: 10, background: 'conic-gradient(from 40deg, #EF4444, #F97316, #EC4899, #EF4444)', flex: 'none'}} />
    <span style={{fontFamily: UI, fontWeight: 500, fontSize: 11.5, color: C.ink, whiteSpace: 'nowrap'}}>Lo-fi radio</span>
    <Waveform frame={frame} bars={12} w={48} h={16} color={muted > 0.5 ? C.faint : '#EF4444'} muted={muted} gap={1.5} />
    {/* mute */}
    <div style={{width: 20, height: 20, borderRadius: 10, display: 'flex', alignItems: 'center', justifyContent: 'center', background: muted > 0.5 ? 'rgba(239,68,68,0.12)' : 'rgba(15,23,42,0.05)'}}>
      <svg width={12} height={12} viewBox="0 0 24 24">
        <path d="M4 9 h4 l5 -4 v14 l-5 -4 h-4 z" fill={C.ink2} />
        {muted > 0.5 ? <path d="M16 9 l6 6 M22 9 l-6 6" stroke="#EF4444" strokeWidth={2.4} strokeLinecap="round" /> : <path d="M16 8.5 q3 3.5 0 7" stroke={C.ink2} strokeWidth={2} fill="none" strokeLinecap="round" />}
      </svg>
    </div>
    {/* hover dismiss */}
    <div style={{width: 20 * hover, overflow: 'hidden', opacity: hover, flex: 'none'}}>
      <div style={{width: 20, height: 20, borderRadius: 10, background: 'rgba(15,23,42,0.07)', display: 'flex', alignItems: 'center', justifyContent: 'center', fontFamily: UI, fontSize: 14, color: C.ink2, lineHeight: 1}}>×</div>
    </div>
  </div>
);

/* ------------------------------------------------------------------ top bar */
export const TopBar: React.FC<{
  frame: number;
  left: number;
  url: string;
  media?: React.ReactNode;
  extBadge?: number; // 0..1 the new extension icon in the toolbar
  extGlow?: number;
}> = ({frame, left, url, media, extBadge = 0, extGlow = 0}) => (
  <div style={{position: 'absolute', inset: 0}}>
    <div style={{position: 'absolute', left: 18, top: 14, display: 'flex', alignItems: 'center', gap: 9}}>
      <CompassMark size={24} ink={C.indigo} />
      <span style={{fontFamily: DISPLAY, fontWeight: 700, fontSize: 16, color: C.ink, opacity: clamp01((left - 120) / 80)}}>Atlas</span>
    </div>
    <div
      style={{
        position: 'absolute',
        left: Math.max(left + 14, 150),
        right: 330,
        top: 10,
        height: 32,
        borderRadius: 16,
        background: '#fff',
        boxShadow: 'inset 0 0 0 1px rgba(15,23,42,0.08)',
        display: 'flex',
        alignItems: 'center',
        padding: '0 14px',
        gap: 9,
      }}
    >
      <svg width={12} height={12} viewBox="0 0 24 24"><rect x={5} y={10} width={14} height={11} rx={2.5} fill={C.faint} /><path d="M8 10 v-3 a4 4 0 0 1 8 0 v3" stroke={C.faint} strokeWidth={2.4} fill="none" /></svg>
      <span style={{fontFamily: UI, fontSize: 13.5, color: C.ink2, whiteSpace: 'nowrap'}}>{url}</span>
      <span style={{marginLeft: 'auto', fontFamily: UI, fontSize: 11, fontWeight: 600, color: C.faint, padding: '2px 7px', borderRadius: 6, boxShadow: 'inset 0 0 0 1px rgba(15,23,42,0.1)'}}>Ctrl K</span>
    </div>
    <div style={{position: 'absolute', right: 150, top: 12, display: 'flex', alignItems: 'center', gap: 10}}>
      {media}
      {extBadge > 0.01 && (
        <div style={{width: 26 * extBadge, height: 26, overflow: 'visible', flex: 'none'}}>
          <div style={{width: 26, height: 26, borderRadius: 8, background: 'linear-gradient(135deg,#22D3EE,#6366F1)', transform: `scale(${extBadge})`, boxShadow: `0 0 ${18 * extGlow}px rgba(99,102,241,${0.8 * extGlow})`, display: 'flex', alignItems: 'center', justifyContent: 'center'}}>
            <div style={{width: 10, height: 10, borderRadius: 5, border: '2px solid #fff', boxSizing: 'border-box'}} />
          </div>
        </div>
      )}
      <svg width={18} height={18} viewBox="0 0 24 24" style={{flex: 'none'}}>
        <path d="M9 3 h3 a2 2 0 0 1 2 2 v1 h3 a2 2 0 0 1 2 2 v3 h-1 a2 2 0 0 0 0 4 h1 v4 a2 2 0 0 1 -2 2 h-4 v-1 a2 2 0 0 0 -4 0 v1 h-4 a2 2 0 0 1 -2 -2 v-4 h1 a2 2 0 0 0 0 -4 h-1 v-3 a2 2 0 0 1 2 -2 h3 v-1 a2 2 0 0 1 2 -2" fill="none" stroke={C.muted} strokeWidth={1.7} strokeLinejoin="round" />
      </svg>
    </div>
    <div style={{position: 'absolute', right: 20, top: 19, display: 'flex', gap: 24}}>
      <div style={{width: 13, height: 1.6, background: C.muted, marginTop: 6}} />
      <div style={{width: 12, height: 12, border: `1.6px solid ${C.muted}`, boxSizing: 'border-box', borderRadius: 2}} />
      <svg width={13} height={13} viewBox="0 0 13 13"><path d="M1 1 L12 12 M12 1 L1 12" stroke={C.muted} strokeWidth={1.6} /></svg>
    </div>
  </div>
);

/* ------------------------------------------------------------------ the 3D browser */
export type BrowserProps = {
  frame: number;
  sidebarW?: number;
  space?: number;
  tabs?: Tab[];
  activeTab?: number;
  tabIn?: number;
  liftTab?: number;
  url?: string;
  page: React.ReactNode;
  /** Split view: second page and 0..1 split amount, splitter position 0..1. */
  page2?: React.ReactNode;
  split?: number;
  splitPos?: number;
  splitFlex?: number;
  media?: React.ReactNode;
  extBadge?: number;
  extGlow?: number;
  /** Extra Z separation 0..1 on top of the resting 20 to 80 px stack. */
  explode?: number;
  /** Per-layer assembly 0..1 (1 = locked in place). */
  asmBase?: number;
  asmSide?: number;
  asmTop?: number;
  asmView?: number;
  dofView?: number;
  dofChrome?: number;
  dofSide?: number;
  dofTop?: number;
  overlay?: React.ReactNode; // floats at translateZ(80px+)
  tint?: string;
};

export const Browser: React.FC<BrowserProps> = ({
  frame,
  sidebarW = 248,
  space = 1,
  tabs = TABS.Work,
  activeTab = 0,
  tabIn = 1,
  liftTab = -1,
  url = 'atlas.example/start',
  page,
  page2,
  split = 0,
  splitPos = 0.5,
  splitFlex = 0,
  media,
  extBadge = 0,
  extGlow = 0,
  explode = 0,
  asmBase = 1,
  asmSide = 1,
  asmTop = 1,
  asmView = 1,
  dofView = 0,
  dofChrome = 0,
  dofSide,
  dofTop,
  overlay,
  tint,
}) => {
  const zs = (base: number, extra: number) => base + extra * explode;
  const sideZ = zs(40, 120) + (1 - asmSide) * 420;
  const topZ = zs(60, 180) + (1 - asmTop) * 520;
  const viewZ = zs(20, 60) + (1 - asmView) * 700;
  const vx = sidebarW + 8;
  const vy = TOP + 4;
  const vw = BW - vx - 10;
  const vh = BH - vy - 10;
  const s = SPACES[spaceIdx(space)];
  const t = tint ?? s.tint;
  const lay: React.CSSProperties = {position: 'absolute', transformStyle: 'flat'};
  const aoShadow = (z: number) => `0 ${8 + z * 0.25}px ${18 + z * 0.5}px -6px rgba(15,23,42,${0.1 + z * 0.0006})`;

  // split panes
  const gap = 10 * split;
  const leftW = mix(vw, (vw - gap) * splitPos, split);
  const rightW = vw - leftW - gap;

  return (
    <div style={{position: 'relative', width: BW, height: BH, transformStyle: 'preserve-3d'}}>
      {/* floor shadow */}
      <div style={{...lay, left: 60, right: 60, top: BH - 30, height: 90, borderRadius: '50%', background: 'radial-gradient(ellipse at center, rgba(30,27,75,0.22), rgba(30,27,75,0) 70%)', transform: `translateZ(-60px) translateY(${60 + explode * 40}px)`, opacity: asmBase}} />
      {/* base plate: frosted acrylic chrome */}
      <div
        style={{
          ...lay,
          left: 0,
          top: 0,
          width: BW,
          height: BH,
          borderRadius: R,
          ...glass(0.7),
          background: `linear-gradient(160deg, rgba(255,255,255,0.86) 0%, rgba(246,247,249,0.8) 50%, ${t}14 100%)`,
          transform: `translateZ(0px) scale(${mix(0.85, 1, asmBase)})`,
          opacity: asmBase,
          filter: dofChrome > 0.2 ? `blur(${dofChrome}px)` : undefined,
        }}
      >
        <Sheen frame={frame} radius={R} strength={0.35} />
      </div>
      {/* viewport layer */}
      <div style={{...lay, left: vx, top: vy, width: vw, height: vh, transform: `translateZ(${viewZ}px)`, opacity: clamp01(asmView * 1.5), filter: dofView > 0.2 ? `blur(${dofView}px)` : undefined}}>
        <div style={{position: 'absolute', left: 0, top: 0, width: leftW, height: vh, borderRadius: 12, overflow: 'hidden', background: '#fff', boxShadow: `0 0 0 1px rgba(15,23,42,0.07), ${aoShadow(viewZ)}`}}>{page}</div>
        {split > 0.002 && page2 && (
          <div style={{position: 'absolute', left: leftW + gap, top: 0, width: rightW, height: vh, borderRadius: 12, overflow: 'hidden', background: '#fff', boxShadow: `0 0 0 1px rgba(15,23,42,0.07), ${aoShadow(viewZ)}`, opacity: clamp01(split * 2)}}>{page2}</div>
        )}
        {split > 0.002 && (
          <svg width={40} height={vh} style={{position: 'absolute', left: leftW + gap / 2 - 20, top: 0, overflow: 'visible'}}>
            <path d={`M20 6 Q ${20 + splitFlex * 26} ${vh / 2} 20 ${vh - 6}`} stroke="#6366F1" strokeWidth={1} fill="none" opacity={clamp01(split)} style={{filter: 'drop-shadow(0 0 4px #818CF8) drop-shadow(0 0 10px rgba(99,102,241,0.8))'}} />
            <rect x={17} y={vh / 2 - 22} width={6} height={44} rx={3} fill="#fff" stroke="#6366F1" strokeWidth={1} opacity={clamp01(split)} />
          </svg>
        )}
      </div>
      {/* sidebar layer */}
      <div style={{...lay, left: 0, top: TOP, width: sidebarW, height: BH - TOP, transform: `translateZ(${sideZ}px) translateX(${(1 - asmSide) * -260}px)`, opacity: clamp01(asmSide * 1.4), filter: (dofSide ?? dofChrome) > 0.2 ? `blur(${dofSide ?? dofChrome}px)` : undefined}}>
        <div style={{position: 'absolute', inset: '0 0 8px 6px', borderRadius: 14, background: `linear-gradient(180deg, rgba(255,255,255,0.55), ${t}10)`, boxShadow: `inset 0 0 0 1px rgba(255,255,255,0.9), ${aoShadow(sideZ - viewZ)}`}} />
        <Sidebar frame={frame} width={sidebarW} space={space} tabs={tabs} active={activeTab} tabIn={tabIn} liftTab={liftTab} />
      </div>
      {/* top bar layer */}
      <div style={{...lay, left: 0, top: 0, width: BW, height: TOP, transform: `translateZ(${topZ}px) translateY(${(1 - asmTop) * -200}px)`, opacity: clamp01(asmTop * 1.4)}}>
        <div style={{position: 'absolute', inset: '0 0 0 0', borderRadius: `${R}px ${R}px 8px 8px`, background: 'rgba(255,255,255,0.35)', boxShadow: `inset 0 -1px 0 rgba(15,23,42,0.06), ${aoShadow(topZ - viewZ)}`}} />
        <div style={{position: 'absolute', inset: 0, filter: (dofTop ?? dofChrome) > 0.2 ? `blur(${dofTop ?? dofChrome}px)` : undefined}}>
          <TopBar frame={frame} left={sidebarW} url={url} media={media} extBadge={extBadge} extGlow={extGlow} />
        </div>
      </div>
      {/* 1px specular hairline rim */}
      <div style={{...lay, left: 0, top: 0, width: BW, height: BH, borderRadius: R, boxShadow: `inset 0 0 0 1px rgba(255,255,255,0.95), 0 0 0 1px ${t}38`, transform: `translateZ(${zs(1, 0)}px)`, opacity: asmBase, pointerEvents: 'none'}} />
      {overlay && <div style={{position: 'absolute', left: 0, top: 0, width: BW, height: BH, transformStyle: 'preserve-3d'}}>{overlay}</div>}
    </div>
  );
};

/* ------------------------------------------------------------------ pages */
const Bar: React.FC<{w: number | string; h?: number; c?: string; mb?: number}> = ({w, h = 9, c = '#E2E8F0', mb = 9}) => <div style={{width: w, height: h, borderRadius: h / 2, background: c, marginBottom: mb}} />;

export const StartPage: React.FC<{tint?: string}> = ({tint = C.indigo}) => (
  <div style={{position: 'absolute', inset: 0, background: `linear-gradient(180deg,#FFFFFF 0%, ${tint}0A 100%)`, display: 'flex', flexDirection: 'column', alignItems: 'center', justifyContent: 'center'}}>
    <CompassMark size={60} ink={tint} />
    <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 34, color: C.ink, marginTop: 16, letterSpacing: '-0.03em'}}>Good morning</div>
    <div style={{marginTop: 22, width: 520, height: 50, borderRadius: 25, background: '#fff', boxShadow: '0 0 0 1px rgba(15,23,42,0.08), 0 10px 30px rgba(79,70,229,0.08)', display: 'flex', alignItems: 'center', padding: '0 20px', fontFamily: UI, fontSize: 15, color: C.faint}}>
      Search or type a command
    </div>
    <div style={{display: 'flex', gap: 16, marginTop: 30}}>
      {TABS.Work.slice(0, 5).map((t, i) => (
        <div key={i} style={{width: 76, height: 76, borderRadius: 18, background: '#F6F7F9', display: 'flex', alignItems: 'center', justifyContent: 'center'}}>
          <Favicon tab={t} size={30} />
        </div>
      ))}
    </div>
  </div>
);

export const DocsPage: React.FC<{title?: string}> = ({title = 'Roadmap Q1'}) => (
  <div style={{position: 'absolute', inset: 0, background: '#fff', padding: '30px 40px', boxSizing: 'border-box'}}>
    <div style={{fontFamily: UI, fontSize: 12, color: C.muted, marginBottom: 10}}>Docs / Planning</div>
    <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 30, color: C.ink, letterSpacing: '-0.03em', marginBottom: 18}}>{title}</div>
    {[0, 1, 2].map((s) => (
      <div key={s} style={{marginBottom: 22}}>
        <div style={{fontFamily: UI, fontWeight: 600, fontSize: 15, color: C.ink, marginBottom: 10}}>{['Goals', 'Milestones', 'Open questions'][s]}</div>
        <Bar w="94%" />
        <Bar w="88%" />
        <Bar w="62%" />
      </div>
    ))}
    <div style={{display: 'flex', gap: 12}}>
      {['#EEF2FF', '#ECFDF5', '#FEF3C7'].map((c, i) => (
        <div key={i} style={{flex: 1, height: 90, borderRadius: 12, background: c}} />
      ))}
    </div>
  </div>
);

export const VideoPage: React.FC<{frame: number}> = ({frame}) => (
  <div style={{position: 'absolute', inset: 0, background: '#fff', padding: 22, boxSizing: 'border-box'}}>
    <div style={{aspectRatio: '16 / 9', borderRadius: 14, background: 'linear-gradient(135deg,#0F172A 0%,#312E81 60%,#6366F1 100%)', position: 'relative', overflow: 'hidden'}}>
      <div style={{position: 'absolute', left: '50%', top: '50%', width: 60, height: 60, marginLeft: -30, marginTop: -30, borderRadius: 30, background: 'rgba(255,255,255,0.18)'}}>
        <div style={{position: 'absolute', left: 23, top: 18, borderLeft: '19px solid #fff', borderTop: '12px solid transparent', borderBottom: '12px solid transparent'}} />
      </div>
      <div style={{position: 'absolute', left: 16, right: 16, bottom: 14, height: 4, borderRadius: 2, background: 'rgba(255,255,255,0.25)'}}>
        <div style={{width: `${30 + (frame % 600) / 20}%`, height: 4, borderRadius: 2, background: '#fff'}} />
      </div>
    </div>
    <div style={{fontFamily: UI, fontWeight: 600, fontSize: 17, color: C.ink, margin: '14px 0 8px'}}>Designing for flow</div>
    <Bar w="70%" />
    <Bar w="45%" />
  </div>
);

export const NewsPage: React.FC<{banner: number; frame: number}> = ({banner}) => (
  <div style={{position: 'absolute', inset: 0, background: '#fff', padding: '18px 30px', boxSizing: 'border-box', overflow: 'hidden'}}>
    <div style={{display: 'flex', alignItems: 'center', gap: 14, marginBottom: 14}}>
      <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 24, color: C.ink, letterSpacing: '-0.03em'}}>The Daily Example</div>
      <div style={{marginLeft: 'auto', display: 'flex', gap: 16, fontFamily: UI, fontSize: 13, color: C.muted}}>
        <span>World</span>
        <span>Tech</span>
        <span>Design</span>
      </div>
    </div>
    {/* the annoying banner, removed by the Element Zapper */}
    <div style={{height: 120 * banner, marginBottom: 16 * banner, overflow: 'hidden', opacity: banner}}>
      <div style={{height: 120, borderRadius: 12, background: 'repeating-linear-gradient(135deg,#FDE68A 0 18px,#FCD34D 18px 36px)', display: 'flex', alignItems: 'center', padding: '0 26px', gap: 18}}>
        <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 30, color: '#7C2D12'}}>BIG SALE!!! CLICK NOW</div>
        <div style={{marginLeft: 'auto', padding: '10px 18px', borderRadius: 10, background: '#DC2626', color: '#fff', fontFamily: UI, fontWeight: 700, fontSize: 16}}>Subscribe</div>
      </div>
    </div>
    <div style={{display: 'flex', gap: 22}}>
      <div style={{flex: 1}}>
        <div style={{height: 210, borderRadius: 12, background: 'linear-gradient(135deg,#E0E7FF,#F5F3FF)', marginBottom: 14}} />
        <div style={{fontFamily: DISPLAY, fontWeight: 700, fontSize: 22, color: C.ink, marginBottom: 10}}>Why calm software wins</div>
        <Bar w="96%" />
        <Bar w="90%" />
        <Bar w="70%" />
      </div>
      <div style={{width: 250}}>
        <div style={{height: 160, borderRadius: 12, background: '#FEE2E2', marginBottom: 12, display: 'flex', alignItems: 'center', justifyContent: 'center', fontFamily: UI, fontSize: 12, fontWeight: 700, color: '#B91C1C'}}>AD</div>
        <Bar w="90%" />
        <Bar w="70%" />
      </div>
    </div>
  </div>
);

export const StorePage: React.FC<{added: number; pressed: number}> = ({added, pressed}) => (
  <div style={{position: 'absolute', inset: 0, background: '#fff', padding: '26px 40px', boxSizing: 'border-box'}}>
    <div style={{display: 'flex', alignItems: 'center', gap: 10, marginBottom: 26}}>
      <div style={{width: 26, height: 26, borderRadius: 7, background: 'linear-gradient(135deg,#94A3B8,#475569)'}} />
      <span style={{fontFamily: UI, fontWeight: 600, fontSize: 16, color: C.ink}}>Chrome Web Store</span>
      <div style={{marginLeft: 24, flex: 1, maxWidth: 420, height: 34, borderRadius: 17, background: '#F1F5F9'}} />
    </div>
    <div style={{display: 'flex', gap: 26, alignItems: 'center', marginBottom: 26}}>
      <div style={{width: 110, height: 110, borderRadius: 26, background: 'linear-gradient(135deg,#22D3EE,#6366F1)', display: 'flex', alignItems: 'center', justifyContent: 'center', boxShadow: '0 16px 30px rgba(99,102,241,0.3)'}}>
        <div style={{width: 42, height: 42, borderRadius: 21, border: '6px solid #fff', boxSizing: 'border-box'}} />
      </div>
      <div style={{flex: 1}}>
        <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 32, color: C.ink, letterSpacing: '-0.03em'}}>Focus Timer</div>
        <div style={{fontFamily: UI, fontSize: 14, color: C.muted, marginTop: 6}}>Productivity · 4.8 ★</div>
      </div>
      <div
        style={{
          padding: '0 26px',
          height: 50,
          borderRadius: 25,
          background: added > 0.5 ? '#E2E8F0' : '#2563EB',
          color: added > 0.5 ? C.ink2 : '#fff',
          fontFamily: UI,
          fontWeight: 600,
          fontSize: 17,
          display: 'flex',
          alignItems: 'center',
          transform: `scale(${1 - 0.06 * pressed})`,
          boxShadow: added > 0.5 ? 'none' : '0 10px 24px rgba(37,99,235,0.35)',
        }}
      >
        {added > 0.5 ? 'Remove from Chrome' : 'Add to Chrome'}
      </div>
    </div>
    <div style={{display: 'flex', gap: 16}}>
      {[0, 1, 2].map((i) => (
        <div key={i} style={{flex: 1, height: 250, borderRadius: 14, background: ['#EEF2FF', '#ECFEFF', '#F5F3FF'][i]}} />
      ))}
    </div>
  </div>
);
