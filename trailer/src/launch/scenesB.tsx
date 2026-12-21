import React from 'react';
import {AbsoluteFill} from 'remotion';
import {DISPLAY, UI} from '../fonts';
import {
  AtlasWin,
  At,
  BEAT,
  BH,
  BOUNCE,
  BW,
  Burst,
  C,
  ClutterPage,
  CompassBuild,
  Cursor,
  DocsPage,
  Headline,
  Keys,
  Kicker,
  MediaPill,
  ReviewPage,
  SOFT,
  SPACES,
  ShieldIcon,
  Shock,
  Silk,
  Stage,
  StartPage,
  StorePage,
  Streaks,
  TABS,
  TINTS,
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
  sp,
  track,
  whip,
} from './lkit';

/* ================================================================== F6 focus tools, beats 72..88 */
const ZAPS = [kf(77.5), kf(79), kf(80.5)];
const TICKS = Array.from({length: 8}, (_, i) => kf(72.5 + i * 0.375));
const COUNTS = [2, 3, 5, 6, 8, 9, 11, 12];

export const Focus: React.FC<{f: number}> = ({f}) => {
  const accent = SPACES[1].accent;
  const z = ZAPS.map((t) => 1 - sp(f, t, {stiffness: 220, damping: 24})) as [number, number, number];
  const n = TICKS.filter((t) => f >= t).length;
  const count = n ? COUNTS[n - 1] : 0;
  const tickPulse = n && f - TICKS[n - 1] < 12 ? Math.exp(-(f - TICKS[n - 1]) / 4) : 0;
  // geometry (window space)
  const vx = 256;
  const vy = TOP + 4;
  const vw = BW - vx - 8;
  const vh = BH - vy - 8;
  const pageCx = vx + 30 + (vw - 60) / 2;
  const targets = [
    {x: pageCx, y: vy + 18 + 38 + 56, w: vw - 60, h: 112, colors: ['#FDE68A', '#FCD34D', '#DC2626', '#7C2D12']},
    {x: vx + vw - 30 - 125, y: vy + 18 + 38 + 125, w: 250, h: 250, colors: ['#FECACA', '#FEE2E2', '#B91C1C', '#FFFFFF']},
    {x: vx + vw / 2, y: vy + vh - 16 - 37, w: vw - 40, h: 74, colors: ['#1F2937', '#374151', '#E5E7EB', '#FFFFFF']},
  ];
  const pts: [number, number, number][] = [
    [0, 980, 620],
    [kf(76), 900, 520],
    [kf(76.9), targets[0].x + 80, targets[0].y],
    [kf(78.4), targets[1].x, targets[1].y - 40 * (1 - z[0])],
    [kf(79.9), targets[2].x + 120, targets[2].y],
    [kf(81.6), 1080, 520],
  ];
  const cur = cursorAt(f, pts);
  const hot = ZAPS.map((t, i) => (f >= t - BEAT * 0.75 && f < t ? clamp01((f - (t - BEAT * 0.75)) / 8) : 0)) as [number, number, number];
  const zapper = f >= kf(76) && f < kf(82);
  const shieldCard = sp(f, kf(72.6), BOUNCE) * (1 - sp(f, kf(75.8)));
  const pill = sp(f, kf(84), {stiffness: 260, damping: 11});
  const glow = f >= kf(84) ? 0.4 + 0.6 * Math.exp(-(f - kf(84)) / 20) : 0;
  const zoom = ease(f, kf(84.4), kf(88));
  const cam = {
    rx: mix(track(f, [[0, 7], [kf(76), 3]], SOFT), 0, zoom) + drift(f, 0.6),
    ry: mix(track(f, [[0, -9], [kf(76), -4]], SOFT), 0, zoom) + drift(f, 0.8, 1, 4),
    s: mix(0.88, 2.15, zoom),
    x: mix(0, -(1067 - 640), zoom),
    y: mix(0, 364, zoom) + kick(f) * 2,
  };
  const overlay = (
    <>
      {shieldCard > 0.01 && (
        <div style={{position: 'absolute', left: 760, top: 52, transform: `translateZ(${140 * shieldCard}px) translateY(${(1 - shieldCard) * -20}px)`, opacity: clamp01(shieldCard * 1.5)}}>
          <div style={{width: 300, borderRadius: 16, background: 'rgba(255,255,255,0.97)', boxShadow: '0 0 0 1px rgba(15,23,42,0.08), 0 24px 50px -12px rgba(15,23,42,0.3)', padding: '16px 18px', boxSizing: 'border-box'}}>
            <div style={{display: 'flex', alignItems: 'center', gap: 10}}>
              <ShieldIcon size={22} />
              <span style={{fontFamily: UI, fontWeight: 600, fontSize: 15, color: C.ink}}>Ad &amp; Tracker Shield</span>
            </div>
            <div style={{display: 'flex', alignItems: 'baseline', gap: 8, marginTop: 10}}>
              <span style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 40, color: '#15803D', letterSpacing: '-0.04em', fontVariantNumeric: 'tabular-nums', transform: `scale(${1 + 0.08 * tickPulse})`, display: 'inline-block', transformOrigin: '0 80%'}}>{count}</span>
              <span style={{fontFamily: UI, fontSize: 13, color: C.muted}}>blocked on this page</span>
            </div>
          </div>
        </div>
      )}
      {targets.map((t, i) => (
        <React.Fragment key={i}>
          <div style={{position: 'absolute', inset: 0, transform: 'translateZ(90px)', pointerEvents: 'none'}}>
            <Burst f={f} at={ZAPS[i]} x={t.x} y={t.y} w={t.w * 0.8} h={t.h * 0.8} colors={t.colors} seed={`z${i}`} />
            <Shock f={f} at={ZAPS[i]} x={t.x} y={t.y} size={260} color="#EF4444" />
          </div>
        </React.Fragment>
      ))}
      {zapper && (
        <div style={{position: 'absolute', inset: 0, transform: 'translateZ(150px)'}}>
          <Cursor f={f} x={cur.x} y={cur.y} clicks={ZAPS} mode="cross" color="#EF4444" />
          {hot.map((h, i) =>
            h > 0.01 ? (
              <div key={i} style={{position: 'absolute', left: cur.x + 24, top: cur.y + 22, opacity: h, transform: `scale(${0.9 + 0.1 * h})`, transformOrigin: '0 0', padding: '5px 10px', borderRadius: 8, background: '#EF4444', color: '#fff', fontFamily: UI, fontWeight: 600, fontSize: 13, whiteSpace: 'nowrap'}}>
                Zap · {['div.promo-banner', 'aside.ad-slot', 'div.cookie-wall'][i]}
              </div>
            ) : null,
          )}
        </div>
      )}
    </>
  );
  return (
    <AbsoluteFill>
      <Silk f={f} surface={SPACES[1].surface} accent={zapper ? '#EF4444' : accent} />
      <Stage cam={cam}>
        <At w={BW} h={BH}>
          <AtlasWin
            f={f}
            space={1}
            tabs={TABS[1]}
            active={0}
            url="news.example/today"
            shield={count}
            page={<ClutterWrap z={z} hot={hot} />}
            media={pill > 0.01 ? <MediaPill f={f} scale={pill} glow={glow} /> : undefined}
            dofView={4 * zoom}
            overlay={overlay}
          />
        </At>
      </Stage>
      {zapper && <AbsoluteFill style={{boxShadow: 'inset 0 0 0 6px rgba(239,68,68,0.35)', pointerEvents: 'none'}} />}
      <div style={{position: 'absolute', left: 110, top: 84}}>
        <Kicker text="SHIELD · SITE BOOSTS" f={f} at={kf(72.6)} exitAt={kf(82)} color="#15803D" />
        <Headline text="Zap it." f={f} at={kf(73)} size={140} exitAt={kf(82)} accentLast="linear-gradient(120deg,#EF4444,#F97316)" />
      </div>
      <div style={{position: 'absolute', left: 110, bottom: 110}}>
        <Keys keys={['Ctrl', 'Shift', 'H']} f={f} at={kf(75)} exitAt={kf(77.3)} tint="#EF4444" />
      </div>
      <div style={{position: 'absolute', left: 110, bottom: 120}}>
        <Kicker text="MINI MEDIA PLAYER" f={f} at={kf(82.6)} exitAt={kf(87.6)} color="#F43F5E" />
        <Headline text="Play it." f={f} at={kf(83)} size={150} exitAt={kf(87.6)} accentLast="linear-gradient(120deg,#F43F5E,#F97316)" />
      </div>
    </AbsoluteFill>
  );
};

const ClutterWrap: React.FC<{z: [number, number, number]; hot: [number, number, number]}> = ({z, hot}) => <ClutterPage z={z} hot={hot} hover={0} />;

/* ================================================================== F7 montage, beats 88..100 */
const SHOTS = [
  {label: 'Five space tints.', kicker: 'APPEARANCE'},
  {label: 'Zen mode.', kicker: 'ULTRA-LOW RAM'},
  {label: 'Tabs on top.', kicker: 'CTRL+SHIFT+S'},
  {label: 'AI panel.', kicker: 'CTRL+E'},
  {label: 'Sleeping tabs.', kicker: 'BACKGROUND TABS REST'},
  {label: 'Chrome extensions.', kicker: 'ONE-CLICK INSTALL'},
];

const Shot: React.FC<{i: number; f: number; t: number}> = ({i, f, t}) => {
  const accent = SPACES[1].accent;
  const win = (props: Partial<React.ComponentProps<typeof AtlasWin>>, page: React.ReactNode) => <AtlasWin f={f} space={1} tabs={TABS[1]} page={page} {...props} />;
  if (i === 0) {
    return (
      <>
        {TINTS.map((tint, j) => {
          const s = sp(t, j * 3, {stiffness: 260, damping: 20});
          return (
            <At key={j} w={BW} h={BH} x={(j - 2) * 400} y={(1 - s) * 200} z={-Math.abs(j - 2) * 120} ry={(j - 2) * -14} s={0.34}>
              <div style={{opacity: clamp01(s * 1.5)}}>
                <AtlasWin f={f} space={1} surface={tint.c} accent={j === 1 ? '#F43F5E' : j === 3 ? '#22A06B' : j === 4 ? '#7C3AED' : accent} tabs={TABS[1]} page={<StartPage accent={accent} />} />
              </div>
              <div style={{position: 'absolute', left: 0, right: 0, top: BH + 40, textAlign: 'center', fontFamily: UI, fontWeight: 600, fontSize: 46, color: C.ink2, opacity: clamp01(s * 1.5)}}>{tint.name}</div>
            </At>
          );
        })}
      </>
    );
  }
  if (i === 1) return <At w={BW} h={BH} s={0.86}>{win({zen: 1, url: 'docs.example/roadmap'}, <DocsPage />)}</At>;
  if (i === 2) return <At w={BW} h={BH} s={0.86}>{win({sidebarW: 0, topTabs: sp(t, 2, {stiffness: 300, damping: 24}), active: 1, url: 'design.example/review'}, <ReviewPage />)}</At>;
  if (i === 3) return <At w={BW} h={BH} s={0.86}>{win({ai: sp(t, 4, {stiffness: 260, damping: 24}), active: 2, url: 'docs.example/roadmap'}, <DocsPage />)}</At>;
  if (i === 4) return <At w={BW} h={BH} s={0.86}>{win({sleeping: clamp01((t - 4) / 40), url: 'atlas://start'}, <StartPage accent={accent} />)}</At>;
  // i === 5: install an extension, its badge flies to the toolbar
  const pressed = t >= 12 && t < 22 ? Math.exp(-(t - 12) / 5) : 0;
  const added = t >= 18 ? 1 : 0;
  const fly = ease(t, 16, 38);
  const bx = mix(256 + 40 + 150, BW - 118 - 20, fly);
  const by = mix(56 + 26 + 60 + 55, 26, fly) - Math.sin(fly * Math.PI) * 120;
  return (
    <At w={BW} h={BH} s={0.86}>
      {win(
        {
          url: 'extensions.example/focus-timer',
          media: fly >= 1 ? <div style={{width: 26, height: 26, borderRadius: 8, background: 'linear-gradient(135deg,#22D3EE,#6366F1)', transform: `scale(${sp(t, 38, BOUNCE)})`, boxShadow: '0 0 18px rgba(99,102,241,0.6)'}} /> : undefined,
          overlay:
            t >= 16 && fly < 1 ? (
              <div style={{position: 'absolute', left: bx - 20, top: by - 20, width: 40, height: 40, borderRadius: 11, background: 'linear-gradient(135deg,#22D3EE,#6366F1)', transform: `translateZ(120px) scale(${mix(1.4, 0.7, fly)})`, boxShadow: '0 10px 30px rgba(99,102,241,0.5)'}} />
            ) : undefined,
        },
        <StorePage added={added} pressed={pressed} />,
      )}
    </At>
  );
};

export const Montage: React.FC<{f: number}> = ({f}) => {
  const i = Math.min(5, Math.floor((f - kf(88)) / (2 * BEAT)));
  const start = kf(88 + 2 * i);
  const t = f - start;
  const step = Math.min(2, Math.floor(t / (BEAT / 4)));
  const cut = [0.84, 0.92, 1][step];
  const dir = i % 2 ? -1 : 1;
  const w = whip(f, start + 1, 12);
  const off = f >= start ? (1 - w.p) * dir * 300 : 0;
  const white = ease(f, kf(99.35), kf(99.85));
  const cam = {
    rx: 6 + drift(f, 1),
    ry: dir * (10 - t * 0.08),
    s: cut * (1 + t * 0.0015),
    x: off,
  };
  const s = SHOTS[i];
  return (
    <AbsoluteFill>
      <Silk f={f} surface={i === 0 ? '#F6F7F9' : SPACES[1].surface} accent={SPACES[1].accent} />
      <AbsoluteFill style={{filter: w.v > 0.3 ? `url(#mblur)` : undefined}}>
        <Stage cam={cam}>
          <Shot i={i} f={f} t={t} />
        </Stage>
      </AbsoluteFill>
      <Streaks v={w.v * 0.5} seed={`m${i}`} dir={dir} />
      <div style={{position: 'absolute', left: 110, bottom: 90}} key={i}>
        <Kicker text={s.kicker} f={f} at={start + 2} />
        <Headline text={s.label} f={f} at={start + 3} size={92} stagger={3} />
      </div>
      <AbsoluteFill style={{background: '#fff', opacity: white}} />
    </AbsoluteFill>
  );
};

/* ================================================================== F8 hero + end card, beats 100.. */
export const Hero: React.FC<{f: number}> = ({f}) => {
  const accent = SPACES[1].accent;
  const t0 = kf(100);
  const enter = sp(f, t0, {stiffness: 120, damping: 16});
  const pull = ease(f, kf(101), kf(104.2));
  const winOp = 1 - ease(f, kf(102.2), kf(103.6));
  const whiteIn = 1 - ease(f, t0, t0 + 14);
  const ring = ease(f, kf(102), kf(103.8));
  const meridian = ease(f, kf(102.7), kf(104.2));
  const needle = ease(f, kf(103.5), kf(104.4));
  const angle = track(f, [[0, -150], [kf(104), 40]], {stiffness: 90, damping: 8});
  const fill = ease(f, kf(104.4), kf(105.2));
  const up = sp(f, kf(105), SOFT);
  const chime = f >= kf(112) ? Math.exp(-(f - kf(112)) / 30) : 0;
  const push = 1 + 0.025 * ease(f, kf(105), kf(118));
  const bgW = ease(f, kf(101.5), kf(103.5));
  const pillS = sp(f, kf(109), BOUNCE);
  return (
    <AbsoluteFill>
      <Silk f={f} surface="#F6F7F9" accent={accent} />
      <AbsoluteFill style={{background: '#FFFFFF', opacity: bgW * 0.85}} />
      {winOp > 0.01 && (
        <Stage cam={{s: mix(1.12, 1, enter) * mix(1, 0.4, pull), rx: mix(8, 0, enter) + 4 * pull, z: -200 * pull}}>
          <At w={BW} h={BH} s={0.86}>
            <div style={{opacity: winOp}}>
              <AtlasWin f={f} space={1} tabs={TABS[1]} page={<StartPage accent={accent} />} />
            </div>
          </At>
        </Stage>
      )}
      <AbsoluteFill style={{transform: `scale(${push})`}}>
        <div style={{position: 'absolute', left: W / 2 - 150, top: 540 - 150 - 190 * up, width: 300, height: 300, transform: `scale(${mix(1, 0.6, up)})`, filter: `drop-shadow(0 0 ${30 * chime}px rgba(99,102,241,${0.6 * chime}))`}}>
          <CompassBuild size={300} ring={ring} meridian={meridian} needle={needle} fill={fill} angle={angle} ink={accent} glow={0.5 * ring * (1 - fill) + chime} />
        </div>
        <div style={{position: 'absolute', left: 0, right: 0, top: 470}}>
          <Headline text="Atlas." f={f} at={kf(105)} size={178} align="center" stagger={0} />
        </div>
        <div style={{position: 'absolute', left: 0, right: 0, top: 690}}>
          <Headline text="Built for flow." f={f} at={kf(107)} size={60} align="center" color={C.muted} stagger={3} />
        </div>
        <div style={{position: 'absolute', left: 0, right: 0, top: 820, display: 'flex', justifyContent: 'center'}}>
          <div style={{height: 64, padding: '0 30px', borderRadius: 32, background: accent, display: 'flex', alignItems: 'center', gap: 12, transform: `scale(${pillS}) translateY(${(1 - pillS) * 20}px)`, opacity: clamp01(pillS * 2), boxShadow: `0 16px 36px ${rgba(accent, 0.35)}, inset 0 1px 0 rgba(255,255,255,0.25)`}}>
            <svg width={20} height={20} viewBox="0 0 24 24"><path d="M12 4 V15 M7 10.5 L12 15.5 L17 10.5 M5 20 H19" fill="none" stroke="#fff" strokeWidth={2.4} strokeLinecap="round" strokeLinejoin="round" /></svg>
            <span style={{fontFamily: UI, fontWeight: 600, fontSize: 24, color: '#fff'}}>Free for Windows</span>
          </div>
        </div>
      </AbsoluteFill>
      {whiteIn > 0.01 && <AbsoluteFill style={{background: '#fff', opacity: whiteIn}} />}
    </AbsoluteFill>
  );
};
