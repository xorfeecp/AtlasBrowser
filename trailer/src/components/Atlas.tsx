import React from 'react';
import {COPY} from '../copy';
import {DISPLAY, UI} from '../fonts';
import {clamp01, mix, springAt} from '../motion';
import {BorderGlint} from './fx';
import {CompassMark} from './Compass';

export const WIN_W = 1480;
export const WIN_H = 900;
const R = 22; // window corner radius
const INK = '#111827';
const MUTED = '#6B7280';
const INDIGO = '#4F46E5';

export type AtlasProps = {
  frame: number;
  /** 0 = Normal (248 px sidebar), 1 = Optimized (54 px icon rail), 2 = Minimalistic (edge to edge). */
  mode: number;
  /** 0..1 Z-axis layer separation. */
  explode?: number;
  content?: 'start' | 'split' | 'video';
  split?: number;
  laserLeft?: number;
  laserRight?: number;
  hideShorts?: number;
  shield?: number;
  boosts?: number;
  hudScale?: number;
  dof?: number;
  glintAngle?: number;
  glint?: number;
  toggleShortsAt?: number;
  toggleShieldAt?: number;
};

const Favicon: React.FC<{letter: string; color: string; size?: number}> = ({letter, color, size = 22}) => (
  <div
    style={{
      width: size,
      height: size,
      borderRadius: size * 0.3,
      background: color,
      color: '#fff',
      fontFamily: UI,
      fontWeight: 600,
      fontSize: size * 0.55,
      display: 'flex',
      alignItems: 'center',
      justifyContent: 'center',
      flex: 'none',
    }}
  >
    {letter}
  </div>
);

const TABS = [
  {l: 'A', c: INDIGO, t: 'Atlas Start'},
  {l: 'S', c: '#0EA5E9', t: 'Search results'},
  {l: 'V', c: '#EF4444', t: 'Video'},
  {l: 'D', c: '#10B981', t: 'Design notes'},
  {l: 'M', c: '#F59E0B', t: 'Inbox'},
  {l: 'P', c: '#8B5CF6', t: 'Pull requests'},
];

const Sidebar: React.FC<{width: number; top: number}> = ({width, top}) => {
  if (width < 2) return null;
  const textOp = clamp01((width - 140) / 90);
  const iconOnly = width < 140;
  return (
    <div style={{position: 'absolute', left: 0, top, width, bottom: 0, overflow: 'hidden', padding: iconOnly ? '10px 0' : '10px 12px', boxSizing: 'border-box'}}>
      <div
        style={{
          display: 'flex',
          alignItems: 'center',
          gap: 8,
          height: 34,
          padding: iconOnly ? 0 : '0 10px',
          justifyContent: iconOnly ? 'center' : 'flex-start',
          borderRadius: 10,
          background: iconOnly ? 'transparent' : 'rgba(79,70,229,0.08)',
          marginBottom: 14,
        }}
      >
        <div style={{width: 9, height: 9, borderRadius: 5, background: '#6366F1'}} />
        {!iconOnly && <span style={{fontFamily: UI, fontWeight: 600, fontSize: 14, color: INK, opacity: textOp, whiteSpace: 'nowrap'}}>Personal</span>}
      </div>
      {TABS.map((tab, i) => (
        <div
          key={i}
          style={{
            display: 'flex',
            alignItems: 'center',
            gap: 10,
            height: 40,
            padding: iconOnly ? 0 : '0 10px',
            justifyContent: iconOnly ? 'center' : 'flex-start',
            borderRadius: 10,
            marginBottom: 4,
            marginLeft: iconOnly ? 7 : 0,
            marginRight: iconOnly ? 7 : 0,
            background: i === 2 ? '#FFFFFF' : 'transparent',
            boxShadow: i === 2 ? '0 1px 2px rgba(17,24,39,0.06), 0 4px 12px rgba(17,24,39,0.05)' : 'none',
          }}
        >
          <Favicon letter={tab.l} color={tab.c} />
          {!iconOnly && <span style={{fontFamily: UI, fontWeight: 500, fontSize: 14, color: i === 2 ? INK : '#374151', opacity: textOp, whiteSpace: 'nowrap'}}>{tab.t}</span>}
        </div>
      ))}
    </div>
  );
};

const TopBar: React.FC<{height: number; left: number}> = ({height, left}) => {
  if (height < 2) return null;
  const op = clamp01(height / 52);
  return (
    <div style={{position: 'absolute', left: 0, right: 0, top: 0, height, overflow: 'hidden', opacity: op}}>
      <div style={{position: 'absolute', left: 18, top: 15, display: 'flex', alignItems: 'center', gap: 9}}>
        <CompassMark size={22} ink={INDIGO} />
        <span style={{fontFamily: DISPLAY, fontWeight: 700, fontSize: 15, color: INK, opacity: clamp01((left - 120) / 80)}}>Atlas</span>
      </div>
      <div
        style={{
          position: 'absolute',
          left: Math.max(left + 10, 160),
          right: 160,
          top: 9,
          height: 34,
          borderRadius: 17,
          background: '#FFFFFF',
          boxShadow: 'inset 0 0 0 1px rgba(17,24,39,0.07)',
          display: 'flex',
          alignItems: 'center',
          padding: '0 16px',
          gap: 10,
        }}
      >
        <div style={{width: 12, height: 12, borderRadius: 6, border: '2px solid #9CA3AF', boxSizing: 'border-box'}} />
        <span style={{fontFamily: UI, fontSize: 14, color: '#374151'}}>video.example</span>
        <div style={{marginLeft: 'auto', display: 'flex', gap: 6}}>
          <div style={{height: 20, padding: '0 8px', borderRadius: 10, background: 'rgba(79,70,229,0.1)', color: INDIGO, fontFamily: UI, fontSize: 11, fontWeight: 600, display: 'flex', alignItems: 'center'}}>
            Boosts
          </div>
        </div>
      </div>
      <div style={{position: 'absolute', right: 18, top: 18, display: 'flex', gap: 22}}>
        {[0, 1, 2].map((i) => (
          <div key={i} style={{width: 14, height: 14, border: i === 1 ? '1.6px solid #6B7280' : undefined, borderBottom: i === 0 ? '1.6px solid #6B7280' : undefined, boxSizing: 'border-box', position: 'relative'}}>
            {i === 2 && (
              <>
                <div style={{position: 'absolute', left: 6, top: -2, width: 1.6, height: 18, background: '#6B7280', transform: 'rotate(45deg)'}} />
                <div style={{position: 'absolute', left: 6, top: -2, width: 1.6, height: 18, background: '#6B7280', transform: 'rotate(-45deg)'}} />
              </>
            )}
          </div>
        ))}
      </div>
    </div>
  );
};

/* ------------------------------------------------------------------ page content */
const Bar: React.FC<{w: number | string; h?: number; c?: string; mb?: number}> = ({w, h = 10, c = '#E5E7EB', mb = 8}) => (
  <div style={{width: w, height: h, borderRadius: h / 2, background: c, marginBottom: mb}} />
);

const StartPage: React.FC = () => (
  <div style={{position: 'absolute', inset: 0, display: 'flex', flexDirection: 'column', alignItems: 'center', justifyContent: 'center', background: 'linear-gradient(180deg,#FFFFFF 0%,#F8FAFF 100%)'}}>
    <CompassMark size={64} ink={INDIGO} />
    <div style={{fontFamily: DISPLAY, fontWeight: 700, fontSize: 34, color: INK, marginTop: 18, letterSpacing: '-0.02em'}}>Good morning</div>
    <div
      style={{
        marginTop: 26,
        width: 560,
        height: 54,
        borderRadius: 27,
        background: '#fff',
        boxShadow: '0 0 0 1px rgba(17,24,39,0.08), 0 10px 30px rgba(79,70,229,0.08)',
        display: 'flex',
        alignItems: 'center',
        padding: '0 22px',
        fontFamily: UI,
        fontSize: 16,
        color: '#9CA3AF',
      }}
    >
      Search or enter address
    </div>
    <div style={{display: 'flex', gap: 18, marginTop: 34}}>
      {TABS.map((t, i) => (
        <div key={i} style={{width: 84, height: 84, borderRadius: 20, background: '#F6F7F9', display: 'flex', alignItems: 'center', justifyContent: 'center'}}>
          <Favicon letter={t.l} color={t.c} size={34} />
        </div>
      ))}
    </div>
  </div>
);

const SearchPage: React.FC = () => (
  <div style={{position: 'absolute', inset: 0, background: '#fff', padding: '26px 30px', boxSizing: 'border-box'}}>
    <div style={{height: 44, borderRadius: 22, boxShadow: '0 0 0 1px rgba(17,24,39,0.1), 0 2px 8px rgba(17,24,39,0.05)', display: 'flex', alignItems: 'center', padding: '0 18px', fontFamily: UI, fontSize: 15, color: INK, maxWidth: 520}}>
      atlas browser c++20
    </div>
    <div style={{display: 'flex', gap: 18, marginTop: 14, marginBottom: 20, fontFamily: UI, fontSize: 13, color: MUTED}}>
      <span style={{color: INDIGO, fontWeight: 600}}>All</span>
      <span>Images</span>
      <span>News</span>
      <span>Videos</span>
    </div>
    {[
      ['atlas.example', 'Atlas: a native browser for Windows'],
      ['github.com', 'C++20 and Qt 6 browser shell on WebView2'],
      ['blog.example', 'Why native apps feel faster'],
      ['docs.example', 'Split View, Site Boosts and modes'],
    ].map(([u, t], i) => (
      <div key={i} style={{marginBottom: 22}}>
        <div style={{display: 'flex', alignItems: 'center', gap: 8, marginBottom: 6}}>
          <div style={{width: 18, height: 18, borderRadius: 9, background: ['#EEF2FF', '#F3F4F6', '#ECFDF5', '#FEF3C7'][i]}} />
          <span style={{fontFamily: UI, fontSize: 12, color: MUTED}}>{u}</span>
        </div>
        <div style={{fontFamily: UI, fontSize: 18, color: '#3730A3', fontWeight: 500, marginBottom: 8}}>{t}</div>
        <Bar w="92%" h={8} />
        <Bar w="70%" h={8} />
      </div>
    ))}
  </div>
);

const VideoPage: React.FC<{hideShorts: number; shield: number; compact?: boolean}> = ({hideShorts, shield, compact}) => {
  const shelfH = 236 * (1 - hideShorts);
  const adH = 92 * (1 - shield);
  return (
    <div style={{position: 'absolute', inset: 0, background: '#fff', padding: compact ? '18px 18px' : '22px 26px', boxSizing: 'border-box', overflow: 'hidden'}}>
      <div style={{display: 'flex', alignItems: 'center', gap: 12, marginBottom: 18}}>
        <div style={{width: 30, height: 22, borderRadius: 6, background: '#111827', position: 'relative'}}>
          <div style={{position: 'absolute', left: 12, top: 6, borderLeft: '8px solid #fff', borderTop: '5px solid transparent', borderBottom: '5px solid transparent'}} />
        </div>
        <div style={{flex: 1, maxWidth: 420, height: 34, borderRadius: 17, boxShadow: '0 0 0 1px rgba(17,24,39,0.1)'}} />
      </div>
      <div style={{display: 'flex', gap: 18}}>
        <div style={{flex: 1, minWidth: 0}}>
          <div style={{display: 'flex', gap: 16, alignItems: 'stretch'}}>
            <div style={{flex: compact ? 1 : 'none', width: compact ? undefined : 720}}>
              <div style={{aspectRatio: '16 / 9', borderRadius: 14, background: 'linear-gradient(135deg,#1E1B4B 0%,#312E81 55%,#4F46E5 100%)', position: 'relative', overflow: 'hidden'}}>
                <div style={{position: 'absolute', left: '50%', top: '50%', width: 64, height: 64, marginLeft: -32, marginTop: -32, borderRadius: 32, background: 'rgba(255,255,255,0.18)'}}>
                  <div style={{position: 'absolute', left: 25, top: 20, borderLeft: '20px solid #fff', borderTop: '12px solid transparent', borderBottom: '12px solid transparent'}} />
                </div>
                <div style={{position: 'absolute', left: 16, right: 16, bottom: 14, height: 4, borderRadius: 2, background: 'rgba(255,255,255,0.25)'}}>
                  <div style={{width: '38%', height: 4, borderRadius: 2, background: '#fff'}} />
                </div>
              </div>
              <div style={{fontFamily: UI, fontWeight: 600, fontSize: 18, color: INK, margin: '14px 0 8px'}}>Building a browser in C++20</div>
              <Bar w="60%" h={8} />
            </div>
            {/* sponsored card, removed by the Ad & Tracker Shield */}
            {!compact && (
              <div style={{width: 260 * (1 - shield), overflow: 'hidden', opacity: 1 - shield, flex: 'none'}}>
                <div style={{width: 260, height: 405, borderRadius: 14, background: '#FEF3C7', padding: 16, boxSizing: 'border-box'}}>
                  <div style={{display: 'inline-block', fontFamily: UI, fontSize: 11, fontWeight: 600, color: '#92400E', padding: '2px 6px', borderRadius: 4, background: '#FDE68A', marginBottom: 14}}>Sponsored</div>
                  <div style={{height: 200, borderRadius: 10, background: '#FDE68A', marginBottom: 14}} />
                  <Bar w="90%" h={10} c="#FCD34D" />
                  <Bar w="60%" h={10} c="#FCD34D" />
                </div>
              </div>
            )}
          </div>
          {compact && (
            <div style={{height: adH, overflow: 'hidden', opacity: 1 - shield, marginTop: 10 * (1 - shield)}}>
              <div style={{height: 80, borderRadius: 12, background: '#FEF3C7', display: 'flex', alignItems: 'center', padding: '0 16px', gap: 12}}>
                <div style={{fontFamily: UI, fontSize: 11, fontWeight: 600, color: '#92400E', padding: '2px 6px', borderRadius: 4, background: '#FDE68A'}}>Sponsored</div>
                <Bar w={220} h={10} c="#FCD34D" mb={0} />
              </div>
            </div>
          )}
          {/* Shorts shelf, collapsed by Hide Shorts */}
          <div style={{height: shelfH, overflow: 'hidden', opacity: 1 - hideShorts * 0.9, marginTop: 14 * (1 - hideShorts), transform: `scaleY(${1 - 0.3 * hideShorts})`, transformOrigin: '50% 0%'}}>
            <div style={{fontFamily: UI, fontWeight: 600, fontSize: 15, color: INK, marginBottom: 10}}>Shorts</div>
            <div style={{display: 'flex', gap: 12}}>
              {[0, 1, 2, 3, 4, 5, 6].map((i) => (
                <div key={i} style={{width: 112, height: 196, borderRadius: 12, background: ['#FCE7F3', '#E0E7FF', '#DCFCE7', '#FFE4E6', '#E0F2FE', '#FEF3C7', '#EDE9FE'][i], flex: 'none'}} />
              ))}
            </div>
          </div>
          <div style={{marginTop: 16}}>
            <Bar w="85%" h={8} />
            <Bar w="72%" h={8} />
            <Bar w="64%" h={8} />
          </div>
        </div>
        {!compact && (
          <div style={{width: 300}}>
            {[0, 1, 2, 3, 4].map((i) => (
              <div key={i} style={{display: 'flex', gap: 10, marginBottom: 14}}>
                <div style={{width: 128, height: 72, borderRadius: 10, background: ['#E0E7FF', '#F3F4F6', '#EDE9FE', '#F3F4F6', '#E0F2FE'][i], flex: 'none'}} />
                <div style={{flex: 1, paddingTop: 4}}>
                  <Bar w="95%" h={8} />
                  <Bar w="60%" h={8} />
                </div>
              </div>
            ))}
          </div>
        )}
      </div>
    </div>
  );
};

/** Laser-drawn active border: a glowing #6366F1 stroke that draws itself around the pane. */
const LaserBorder: React.FC<{w: number; h: number; p: number}> = ({w, h, p}) => {
  if (p <= 0.001) return null;
  const head = p < 1 ? 1 : 0;
  return (
    <svg width={w + 8} height={h + 8} style={{position: 'absolute', left: -4, top: -4, overflow: 'visible', pointerEvents: 'none'}}>
      <rect x={4} y={4} width={w} height={h} rx={12} fill="none" stroke="#6366F1" strokeWidth={2.5} pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - p} style={{filter: 'drop-shadow(0 0 5px rgba(99,102,241,0.85))'}} />
      {head > 0 && (
        <rect x={4} y={4} width={w} height={h} rx={12} fill="none" stroke="#FFFFFF" strokeWidth={4} strokeLinecap="round" pathLength={1} strokeDasharray="0.012 0.988" strokeDashoffset={-(p - 0.012)} style={{filter: 'drop-shadow(0 0 8px #818CF8) drop-shadow(0 0 3px #fff)'}} />
      )}
    </svg>
  );
};

/* ------------------------------------------------------------------ Site Boosts HUD */
export const Toggle: React.FC<{frame: number; at?: number; on: number}> = ({frame, at, on}) => {
  const s = at !== undefined ? springAt(frame, at, {damping: 12, stiffness: 320, mass: 0.6}) : on;
  const v = at !== undefined ? s : on;
  const ring = at !== undefined && frame >= at ? clamp01(1 - (frame - at) / 22) : 0;
  return (
    <div style={{position: 'relative', width: 46, height: 26, borderRadius: 13, background: v > 0.5 ? INDIGO : '#E5E7EB', transition: 'none', flex: 'none'}}>
      <div style={{position: 'absolute', inset: 0, borderRadius: 13, background: INDIGO, opacity: clamp01(v)}} />
      <div style={{position: 'absolute', top: 3, left: 3 + 20 * Math.min(1.08, v), width: 20, height: 20, borderRadius: 10, background: '#fff', boxShadow: '0 1px 3px rgba(17,24,39,0.25)'}} />
      {ring > 0 && <div style={{position: 'absolute', inset: -8 - 10 * (1 - ring), borderRadius: 30, border: `2px solid rgba(99,102,241,${ring})`}} />}
    </div>
  );
};

export const BoostsPanel: React.FC<{frame: number; hideShorts: number; shield: number; shortsAt?: number; shieldAt?: number}> = ({frame, hideShorts, shield, shortsAt, shieldAt}) => (
  <div
    style={{
      width: 360,
      borderRadius: 20,
      background: 'linear-gradient(160deg, rgba(255,255,255,0.97) 0%, rgba(248,250,255,0.92) 100%)',
      boxShadow: '0 0 0 1px rgba(255,255,255,0.9) inset, 0 0 0 1px rgba(99,102,241,0.14), 0 24px 60px rgba(49,46,129,0.18), 0 6px 16px rgba(17,24,39,0.08)',
      padding: '18px 20px',
      boxSizing: 'border-box',
      position: 'relative',
      overflow: 'hidden',
    }}
  >
    <div style={{position: 'absolute', left: -40, top: -60, width: 260, height: 120, background: 'radial-gradient(ellipse at center, rgba(255,255,255,0.9), rgba(255,255,255,0))', transform: 'rotate(-18deg)'}} />
    <div style={{display: 'flex', alignItems: 'center', gap: 10, marginBottom: 16, position: 'relative'}}>
      <div style={{width: 28, height: 28, borderRadius: 8, background: 'linear-gradient(135deg,#6366F1,#4F46E5)', display: 'flex', alignItems: 'center', justifyContent: 'center'}}>
        <div style={{width: 10, height: 14, background: '#fff', clipPath: 'polygon(60% 0, 0 58%, 45% 58%, 35% 100%, 100% 40%, 55% 40%)'}} />
      </div>
      <div style={{fontFamily: DISPLAY, fontWeight: 700, fontSize: 18, color: INK}}>{COPY.boosts.title}</div>
      <div style={{marginLeft: 'auto', fontFamily: UI, fontSize: 12, color: MUTED}}>video.example</div>
    </div>
    {[
      {label: COPY.boosts.hideShorts, on: hideShorts, at: shortsAt},
      {label: COPY.boosts.shield, on: shield, at: shieldAt},
      {label: COPY.boosts.zoom, on: 1, at: undefined},
    ].map((row, i) => (
      <div key={i} style={{display: 'flex', alignItems: 'center', height: 46, borderTop: i ? '1px solid rgba(17,24,39,0.06)' : undefined, position: 'relative'}}>
        <span style={{fontFamily: UI, fontWeight: 500, fontSize: 15, color: INK}}>{row.label}</span>
        <div style={{marginLeft: 'auto'}}>
          <Toggle frame={frame} at={row.at} on={row.on} />
        </div>
      </div>
    ))}
  </div>
);

/* ------------------------------------------------------------------ the rig */
/**
 * The Atlas window as four stacked glass layers that can separate along Z:
 * shadow plate, unified #F6F7F9 chrome, floating 12px web viewport, Site Boosts HUD.
 */
export const AtlasWindow: React.FC<AtlasProps> = ({
  frame,
  mode,
  explode = 0,
  content = 'start',
  split = 0,
  laserLeft = 0,
  laserRight = 0,
  hideShorts = 0,
  shield = 0,
  boosts = 0,
  hudScale = 1,
  dof = 0,
  glintAngle = 0,
  glint = 0,
  toggleShortsAt,
  toggleShieldAt,
}) => {
  const m1 = clamp01(mode);
  const m2 = clamp01(mode - 1);
  const sidebar = mix(mix(248, 54, m1), 0, m2);
  const top = mix(52, 0, m2);
  const inset = mix(10, 0, m2);
  const vRadius = mix(12, R, m2);
  const vx = sidebar > 1 ? sidebar + (sidebar > 100 ? 0 : 2) : inset;
  const vy = top;
  const vw = WIN_W - vx - inset;
  const vh = WIN_H - vy - inset;

  // Z steps from the spec (0 / 40 / 80 / 120 px), multiplied so the separation reads on a 1480 px rig.
  const DEPTH = 3.2;
  const z = (i: number) => i * 40 * DEPTH * explode;
  const glass = explode;
  const layerBase: React.CSSProperties = {position: 'absolute', left: 0, top: 0, width: WIN_W, height: WIN_H, transformStyle: 'flat'};
  const label = (i: number, y: number) =>
    glass > 0.02 ? (
      <div style={{position: 'absolute', left: WIN_W + 34, top: y, display: 'flex', alignItems: 'center', gap: 12, opacity: clamp01(glass * 1.4), whiteSpace: 'nowrap'}}>
        <div style={{width: 46, height: 1.5, background: 'rgba(79,70,229,0.6)'}} />
        <div style={{fontFamily: UI, fontWeight: 600, fontSize: 22, color: INDIGO, padding: '6px 12px', borderRadius: 10, background: 'rgba(255,255,255,0.85)', boxShadow: '0 0 0 1px rgba(99,102,241,0.25)'}}>
          {COPY.layers[i]}
        </div>
      </div>
    ) : null;

  // panes
  const gap = 10;
  const leftW = content === 'split' ? mix(vw, (vw - gap) / 2, split) : vw;
  const rightW = content === 'split' ? (vw - gap) / 2 : 0;
  const rightX = content === 'split' ? mix(vw + gap, (vw + gap) / 2, split) : vw;

  const pane = (x: number, w: number, node: React.ReactNode, laser: number) => (
    <div style={{position: 'absolute', left: x, top: 0, width: w, height: vh}}>
      <div
        style={{
          position: 'absolute',
          inset: 0,
          borderRadius: vRadius,
          overflow: 'hidden',
          background: '#fff',
          boxShadow: '0 0 0 1px rgba(17,24,39,0.06), 0 1px 2px rgba(17,24,39,0.05), 0 12px 32px rgba(17,24,39,0.06)',
          filter: dof > 0.05 ? `blur(${dof}px)` : undefined,
        }}
      >
        {node}
      </div>
      <LaserBorder w={w} h={vh} p={laser} />
    </div>
  );

  return (
    <div style={{position: 'relative', width: WIN_W, height: WIN_H, transformStyle: 'preserve-3d'}}>
      {/* 1. shadow plate */}
      <div style={{...layerBase, transform: `translateZ(${z(0) - 1}px)`}}>
        <div
          style={{
            position: 'absolute',
            inset: 0,
            borderRadius: R,
            background: `rgba(30,27,75,${0.05 + 0.08 * glass})`,
            boxShadow: `0 ${50 + 40 * glass}px ${110 + 40 * glass}px rgba(30,27,75,${0.2 + 0.06 * glass}), 0 12px 30px rgba(17,24,39,0.1)`,
          }}
        />
        {label(0, WIN_H - 60)}
      </div>
      {/* 2. unified chrome */}
      <div style={{...layerBase, transform: `translateZ(${z(1)}px)`}}>
        <div
          style={{
            position: 'absolute',
            inset: 0,
            borderRadius: R,
            background: `rgba(246,247,249,${1 - 0.18 * glass})`,
            boxShadow: `inset 0 0 0 1px rgba(17,24,39,0.08), inset 0 1px 0 rgba(255,255,255,0.9)${glass > 0 ? `, 0 0 0 1.5px rgba(99,102,241,${0.45 * glass})` : ''}`,
            overflow: 'hidden',
            filter: dof > 0.05 ? `blur(${dof * 0.7}px)` : undefined,
          }}
        >
          <TopBar height={top} left={sidebar} />
          <Sidebar width={sidebar} top={top} />
        </div>
        <BorderGlint angle={glintAngle} radius={R} intensity={glint} />
        {label(1, 40)}
      </div>
      {/* 3. floating web viewport */}
      <div style={{...layerBase, transform: `translateZ(${z(2)}px)`}}>
        <div style={{position: 'absolute', left: vx, top: vy, width: vw, height: vh, opacity: 1 - 0.08 * glass}}>
          {content === 'start' && pane(0, vw, <StartPage />, 0)}
          {content === 'split' && (
            <>
              {pane(0, leftW, <SearchPage />, laserLeft)}
              {split > 0.001 && pane(rightX, rightW, <VideoPage hideShorts={0} shield={0} compact />, laserRight)}
            </>
          )}
          {content === 'video' && pane(0, vw, <VideoPage hideShorts={hideShorts} shield={shield} />, 0)}
          {glass > 0.02 && <div style={{position: 'absolute', inset: -1, borderRadius: vRadius + 1, boxShadow: `0 0 0 1.5px rgba(99,102,241,${0.5 * glass}), 0 0 40px rgba(99,102,241,${0.18 * glass})`}} />}
        </div>
        {label(2, vy + vh * 0.45)}
      </div>
      {/* 4. Site Boosts HUD */}
      <div style={{...layerBase, transform: `translateZ(${z(3) + 1}px)`}}>
        {boosts > 0.01 && (
          <div
            style={{
              position: 'absolute',
              left: WIN_W - inset - 360 - 28,
              top: vy + 22,
              opacity: clamp01(boosts),
              transform: `translateY(${(1 - clamp01(boosts)) * -16}px) scale(${hudScale})`,
              transformOrigin: '100% 0%',
            }}
          >
            <BoostsPanel frame={frame} hideShorts={hideShorts} shield={shield} shortsAt={toggleShortsAt} shieldAt={toggleShieldAt} />
          </div>
        )}
        {label(3, vy + 150)}
      </div>
    </div>
  );
};
