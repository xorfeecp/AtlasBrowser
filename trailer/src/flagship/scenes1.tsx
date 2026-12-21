import React from 'react';
import {AbsoluteFill, random} from 'remotion';
import {DISPLAY, UI} from '../fonts';
import {CUE, KEYS, kf} from './beats';
import {BH, BW, Browser, Favicon, MediaPill, StartPage, TABS, TOP, VideoPage, spaceIdx} from './Browser';
import {
  At,
  BlurDefs,
  C,
  Cam,
  Caption,
  Cursor,
  KeyCombo,
  SPACES,
  Shock,
  Stage,
  Studio,
  W,
  H,
  clamp01,
  cursorPos,
  drift,
  glass,
  kickPulse,
  level,
  mix,
  recoil,
  sp,
  springTrack,
} from './kit';

/** Screen-space motion blur from camera velocity. */
export const camBlur = (a: Cam, b: Cam) => {
  const s = a.s ?? 1;
  const dx = ((a.x ?? 0) - (b.x ?? 0)) * s + ((a.ry ?? 0) - (b.ry ?? 0)) * 24 + ((a.rz ?? 0) - (b.rz ?? 0)) * 14;
  const dy = ((a.y ?? 0) - (b.y ?? 0)) * s + ((a.rx ?? 0) - (b.rx ?? 0)) * 24;
  const dz = Math.abs((a.s ?? 1) - (b.s ?? 1)) * 600 + Math.abs((a.z ?? 0) - (b.z ?? 0)) * 0.6;
  return {x: Math.min(34, Math.abs(dx) * 0.32 + dz * 0.25), y: Math.min(34, Math.abs(dy) * 0.32 + dz * 0.25)};
};

export const CamStage: React.FC<{f: number; cam: (f: number) => Cam; id: string; bg: React.ReactNode; children: React.ReactNode}> = ({f, cam, id, bg, children}) => {
  const c = cam(f);
  const b = camBlur(c, cam(f - 1));
  const on = b.x > 0.6 || b.y > 0.6;
  return (
    <>
      <BlurDefs id={id} x={b.x} y={b.y} />
      <Stage cam={c} bg={bg} blurX={on ? Math.max(b.x, b.y) : 0} blurId={id}>
        {children}
      </Stage>
    </>
  );
};

/* =================================================================== 1. THE HOOK  0:00 - 0:07 */
const hookCam = (f: number): Cam => ({
  x: springTrack(f, [[0, 900], [0, 900], [4, 520], [110, 20], [250, -40], [380, -160]]) + drift(f, 24, 1.4),
  y: 30 + drift(f, 10, 1.1, 2),
  rx: springTrack(f, [[0, 30], [4, 22], [250, 16], [380, 26]]) + drift(f, 2, 0.9, 1),
  ry: springTrack(f, [[0, -34], [4, -26], [200, -14], [380, -6]]),
  rz: -2 + drift(f, 1.2, 0.7, 4),
  s: springTrack(f, [[0, 4.2], [4, 3.2], [110, 1.55], [250, 1.45], [380, 2.4]]),
  z: 0,
});

export const Hook: React.FC<{f: number}> = ({f}) => {
  const lv = level(f);
  const glow = 0.7 + 1.1 * lv + 0.9 * clamp01((f - 330) / 90);
  const spec = ((f * 9) % 3400) - 1700;
  return (
    <AbsoluteFill>
      <CamStage
        f={f}
        cam={hookCam}
        id="hookblur"
        bg={<Studio frame={f} dim={0.0} />}
      >
        {/* ghost glass layers drifting in depth: the browser before it exists */}
        {[0, 1, 2, 3, 4].map((i) => (
          <At key={i} x={-1400 + i * 700 + drift(f, 40, 0.6, i)} y={-520 + (i % 2) * 120} z={-500 - i * 160} w={[260, 900, 520, 340, 700][i]} h={[540, 60, 380, 300, 60][i]} rz={drift(f, 2, 0.5, i)}>
            <div style={{width: '100%', height: '100%', borderRadius: 18, ...glass(0.42), opacity: 0.55}} />
          </At>
        ))}
        {/* the glass slab whose top edge is the hairline */}
        <At x={0} y={360} z={0} w={3600} h={720}>
          <div style={{width: '100%', height: '100%', background: 'linear-gradient(180deg, rgba(255,255,255,0.9) 0%, rgba(241,245,249,0.6) 25%, rgba(241,245,249,0) 90%)', boxShadow: 'inset 0 1px 0 rgba(255,255,255,1)'}} />
        </At>
        {/* the 1px hairline, lit by the heartbeat */}
        <At x={0} y={0} z={2} w={3600} h={1}>
          <div style={{position: 'absolute', inset: 0, background: `linear-gradient(90deg, rgba(99,102,241,0) 0%, rgba(99,102,241,${clamp01(0.6 + 0.3 * glow)}) 20%, rgba(129,140,248,1) 50%, rgba(99,102,241,${clamp01(0.6 + 0.3 * glow)}) 80%, rgba(99,102,241,0) 100%)`, boxShadow: `0 0 ${3 + 6 * glow}px rgba(99,102,241,${clamp01(0.7 * glow)}), 0 0 ${16 + 26 * glow}px rgba(129,140,248,${clamp01(0.45 * glow)}), 0 0 ${60 + 60 * glow}px rgba(129,140,248,${clamp01(0.2 * glow)})`}} />
          <div style={{position: 'absolute', left: 1800 + spec - 160, top: -14, width: 320, height: 29, background: 'radial-gradient(ellipse at center, rgba(255,255,255,1) 0%, rgba(199,210,254,0.7) 25%, rgba(255,255,255,0) 70%)'}} />
        </At>
        {/* words rise out of the hairline */}
        <At x={0} y={-118} z={1} w={1600} h={236} flat>
          <div style={{position: 'absolute', left: 0, bottom: 0, width: 1600, height: 150, overflow: 'hidden'}}>
            {[
              {t: 'Not just a window.', at: 120, out: 250},
              {t: 'A workspace.', at: 262, out: 9999},
            ].map((l, i) => {
              const sOut = sp(f, l.out);
              if (f < l.at - 2 || sOut > 0.999) return null;
              return (
                <div key={i} style={{position: 'absolute', left: 0, right: 0, bottom: 0, display: 'flex', justifyContent: 'center', gap: 30}}>
                  {l.t.split(' ').map((w, j) => {
                    const s = sp(f, l.at + j * 5);
                    const y = (1 - s) * 120 - sOut * 130;
                    return (
                      <span key={j} style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 112, letterSpacing: '-0.045em', lineHeight: 1.05, color: C.ink, transform: `translateY(${y}%)`, display: 'inline-block', whiteSpace: 'nowrap'}}>
                        {j === l.t.split(' ').length - 1 && i === 1 ? <span style={{color: 'transparent', backgroundImage: 'linear-gradient(90deg,#4F46E5,#818CF8)', WebkitBackgroundClip: 'text', backgroundClip: 'text'}}>{w}</span> : w}
                      </span>
                    );
                  })}
                </div>
              );
            })}
          </div>
        </At>
        {/* fine particles along the edge */}
        {Array.from({length: 40}).map((_, i) => {
          const px = (random(`p${i}`) - 0.5) * 3200;
          const py = -6 - random(`q${i}`) * 260;
          const pz = -40 + random(`z${i}`) * 200;
          const tw = 0.3 + 0.7 * Math.abs(Math.sin(f * 0.05 + i));
          return (
            <At key={i} x={px + drift(f, 30, 0.8, i)} y={py + drift(f, 20, 0.5, i * 2)} z={pz} w={4} h={4}>
              <div style={{width: 4, height: 4, borderRadius: 2, background: '#A5B4FC', opacity: tw * 0.7 * (0.4 + lv)}} />
            </At>
          );
        })}
      </CamStage>
    </AbsoluteFill>
  );
};

/* =================================================================== 2. TOUR + SPACES  0:07 - 0:13 */
const A1 = CUE.assemble1;
const A2 = CUE.assemble2;
const A3 = CUE.assemble3;
const FAN = CUE.tourFan;
const STREAK = CUE.importStreak;
const TILT = CUE.spacesTilt;
const SZ = [CUE.spaceZen, CUE.spaceWork, CUE.spacePersonal];

const tourCam = (f: number): Cam => {
  const out = sp(f, A1, {mass: 0.8, stiffness: 120, damping: 17});
  const tilt = sp(f, TILT, {mass: 0.8, stiffness: 70, damping: 13});
  return {
    s: mix(3.6, 0.86, out) + tilt * 0.62 + 0.02 * Math.sin(f * 0.02),
    rx: mix(30, 14, out) - 6 * tilt + drift(f, 2, 1, 3),
    ry: mix(-6, -18, out) + 52 * tilt + drift(f, 3, 0.8),
    rz: mix(-4, 0, out),
    x: mix(0, 0, out) + tilt * 470 + drift(f, 10, 1.2, 1),
    y: mix(-380, 0, out) + tilt * 30,
    z: recoil(f, [A1, A2, A3]) * 14,
  };
};

const TourCard: React.FC<{n: number; title: string; body: string; icon: React.ReactNode}> = ({n, title, body, icon}) => (
  <div style={{width: 300, height: 360, borderRadius: 24, ...glass(0.86), padding: 26, boxSizing: 'border-box', position: 'relative', overflow: 'hidden'}}>
    <div style={{position: 'absolute', right: -30, top: -40, fontFamily: DISPLAY, fontWeight: 800, fontSize: 190, color: 'rgba(99,102,241,0.07)', lineHeight: 1}}>{n}</div>
    <div style={{fontFamily: UI, fontWeight: 600, fontSize: 13, letterSpacing: '0.14em', color: C.indigo, marginBottom: 16}}>STEP {n} OF 3</div>
    <div style={{height: 110, display: 'flex', alignItems: 'center'}}>{icon}</div>
    <div style={{fontFamily: DISPLAY, fontWeight: 800, fontSize: 30, color: C.ink, letterSpacing: '-0.03em', marginTop: 18}}>{title}</div>
    <div style={{fontFamily: UI, fontWeight: 500, fontSize: 16, color: C.muted, marginTop: 8, lineHeight: 1.4}}>{body}</div>
    <div style={{position: 'absolute', left: 26, right: 26, bottom: 24, display: 'flex', gap: 6}}>
      {[1, 2, 3].map((i) => (
        <div key={i} style={{flex: 1, height: 4, borderRadius: 2, background: i <= n ? C.indigo : '#E2E8F0'}} />
      ))}
    </div>
  </div>
);

const Bubble: React.FC<{l: string; bg: string}> = ({l, bg}) => (
  <div style={{width: 64, height: 64, borderRadius: 32, background: bg, color: '#fff', fontFamily: DISPLAY, fontWeight: 800, fontSize: 28, display: 'flex', alignItems: 'center', justifyContent: 'center', boxShadow: '0 10px 20px rgba(15,23,42,0.15)'}}>{l}</div>
);

export const Tour: React.FC<{f: number}> = ({f}) => {
  // Work -> Personal -> Zen -> Work: the prism always turns forward
  const space = springTrack(f, [[0, 1], [SZ[0], 2], [SZ[1], 3], [SZ[2], 4]], {mass: 0.8, stiffness: 380, damping: 26});
  const sIdx = spaceIdx(space);
  const tabs = f < SZ[0] ? TABS.Work : TABS[SPACES[sIdx].name];
  const lastFlip = f >= SZ[2] ? SZ[2] : f >= SZ[1] ? SZ[1] : f >= SZ[0] ? SZ[0] : STREAK;
  const tabIn = f < SZ[0] ? sp(f, STREAK + 6, {mass: 0.8, stiffness: 120, damping: 18}) : sp(f, lastFlip + 2, {mass: 0.8, stiffness: 160, damping: 20});
  const cardsOut = sp(f, TILT - 4);
  const tint = f < SZ[0] ? C.indigo : SPACES[sIdx].tint;

  const cards = [
    {title: 'Import', body: 'Bring your Firefox and Chrome tabs.', icon: <div style={{display: 'flex', gap: 12}}><Bubble l="F" bg="linear-gradient(135deg,#F97316,#DC2626)" /><Bubble l="C" bg="linear-gradient(135deg,#22C55E,#0EA5E9)" /></div>},
    {title: 'Spaces', body: 'Zen, Work and Personal, each its own login.', icon: <div style={{display: 'flex', gap: 10}}>{SPACES.map((s) => <div key={s.name} style={{width: 46, height: 64, borderRadius: 12, background: s.tint, opacity: 0.85}} />)}</div>},
    {title: 'Shortcuts', body: 'Ctrl K opens every action.', icon: <div style={{display: 'flex', gap: 10}}>{['Ctrl', 'K'].map((k) => <div key={k} style={{height: 56, padding: '0 16px', borderRadius: 14, ...glass(0.95), display: 'flex', alignItems: 'center', fontFamily: UI, fontWeight: 600, fontSize: 22, color: C.ink}}>{k}</div>)}</div>},
  ];

  // streak of light: from card 1 into the sidebar
  const st = clamp01((f - STREAK + 8) / 26);
  const streakOn = f > STREAK - 8 && f < STREAK + 30;

  const overlay = (
    <>
      {/* tour title */}
      <At x={BW / 2} y={140} z={120 + 40 * cardsOut} w={420} h={50} style={{opacity: clamp01(sp(f, FAN - 10) - cardsOut)}}>
        <div style={{display: 'flex', justifyContent: 'center'}}>
          <div style={{height: 44, padding: '0 20px', borderRadius: 22, ...glass(0.9), display: 'flex', alignItems: 'center', gap: 10, fontFamily: UI, fontWeight: 600, fontSize: 18, color: C.indigo}}>
            <div style={{width: 8, height: 8, borderRadius: 4, background: C.indigo}} />3-Step Welcome Tour
          </div>
        </div>
      </At>
      {cards.map((c, i) => {
        const s = sp(f, FAN + i * 14.5);
        const fan = i - 1;
        return (
          <At
            key={i}
            x={BW / 2 + 80 + fan * 330 * s + cardsOut * fan * 300}
            y={BH / 2 + 50 + Math.abs(fan) * 26 * s - cardsOut * 500}
            z={100 + 60 * s + i * 6 + cardsOut * 300}
            rz={fan * 9 * s}
            ry={-fan * 14 * s + (1 - s) * 70}
            rx={(1 - s) * 30}
            s={mix(0.55, 1, s)}
            w={300}
            h={360}
            style={{opacity: clamp01(s * 2) * (1 - cardsOut)}}
          >
            <TourCard n={i + 1} title={c.title} body={c.body} icon={c.icon} />
          </At>
        );
      })}
      {streakOn && (
        <>
          {Array.from({length: 7}).map((_, j) => {
            const t = clamp01(st - j * 0.05);
            const sx = mix(BW / 2 - 250, 120, t);
            const sy = mix(BH / 2, TOP + 80 + j * 30, t) - Math.sin(t * Math.PI) * 120;
            return (
              <At key={j} x={sx} y={sy} z={mix(160, 60, t) + 30 * Math.sin(t * Math.PI)} w={180} h={34} style={{opacity: (1 - Math.abs(t - 0.5) * 1.6) * (1 - j * 0.1)}}>
                <div style={{width: 180, height: 34, borderRadius: 17, background: 'linear-gradient(90deg, rgba(99,102,241,0), rgba(165,180,252,0.9) 70%, #fff)', boxShadow: '0 0 30px rgba(99,102,241,0.7)'}} />
              </At>
            );
          })}
        </>
      )}
      {[A1, A2, A3].map((a, i) => (
        <At key={i} x={[BW / 2, 124, BW / 2][i]} y={[BH / 2, BH / 2, 26][i]} z={[20, 60, 80][i]} w={1} h={1}>
          <Shock frame={f} at={a} x={0} y={0} size={[1500, 700, 1100][i]} dur={34} />
        </At>
      ))}
    </>
  );

  return (
    <AbsoluteFill>
      <CamStage f={f} cam={tourCam} id="tourblur" bg={<Studio frame={f} tint={tint} tintAmt={f < SZ[0] ? 0.4 : 0.9} />}>
        <At w={BW} h={BH} x={0} y={0}>
          <Browser
            frame={f}
            space={space}
            tabs={tabs}
            tabIn={tabIn}
            url="atlas.example/welcome"
            page={<StartPage tint={tint} />}
            asmBase={sp(f, A1)}
            asmView={sp(f, A1 + 7)}
            asmSide={sp(f, A2)}
            asmTop={sp(f, A3)}
            explode={clamp01(1 - sp(f, A3 + 6)) * 0.6}
            overlay={overlay}
          />
        </At>
      </CamStage>
      <AbsoluteFill style={{perspective: 1200}}>
        <div style={{position: 'absolute', right: 110, bottom: 96, transform: 'rotateY(-12deg)'}}>
          {f > SZ[0] - 10 && <Caption frame={f} at={SZ[0]} kicker="MULTI-ACCOUNT SPACES" title="Zen. Work. Personal." size={58} align="right" />}
        </div>
        <div style={{position: 'absolute', left: 110, bottom: 96, transform: 'rotateY(10deg)'}}>
          {f > FAN && f < TILT + 20 && <Caption frame={f} at={FAN + 8} kicker="WELCOME" title="Set up in three steps." exitAt={TILT} size={58} />}
        </div>
      </AbsoluteFill>
    </AbsoluteFill>
  );
};

/* =================================================================== 3. SIDEBAR + MINI PLAYER  0:13 - 0:19 */
const S0 = CUE.sidebar;
const COLLAPSE = CUE.collapse;
const RACK = CUE.rackFocus;
const HOVER = CUE.mediaHover;
const MUTE = CUE.mediaMute;
const DISMISS = CUE.mediaDismiss;

const sideCam = (f: number): Cam => {
  const rack = sp(f, RACK, {mass: 0.8, stiffness: 50, damping: 11});
  const follow = sp(f, COLLAPSE, {mass: 0.8, stiffness: 90, damping: 15});
  return {
    s: mix(mix(1.95, 2.05, follow), 2.7, rack) + springTrack(f, [[S0, 0.35], [S0 + 1, 0]]),
    x: mix(mix(500, 580, follow), -380, rack) + drift(f, 12, 1.3),
    y: mix(80, 330, rack) + drift(f, 8, 1, 2),
    rx: mix(12, 18, rack) + drift(f, 1.5, 1, 1),
    ry: mix(28, -12, rack) + drift(f, 2, 0.9, 3),
    rz: mix(-2, 1, rack),
    z: recoil(f, [CUE.ctrlS, COLLAPSE, MUTE]) * 10,
  };
};

export const SidebarScene: React.FC<{f: number}> = ({f}) => {
  const col = sp(f, COLLAPSE);
  const w = mix(248, 52, col);
  const rack = sp(f, RACK, {mass: 0.8, stiffness: 60, damping: 12});
  const hover = sp(f, HOVER) * (1 - sp(f, DISMISS));
  const muted = sp(f, MUTE);
  const gone = sp(f, DISMISS);
  // cursor in browser coordinates, heading for the pill
  const pillX = BW - 150 - 175;
  const cur = cursorPos(f, [
    [S0, BW * 0.55, BH * 0.7],
    [HOVER - 26, pillX - 30, 32],
    [MUTE - 12, pillX + 104, 26],
    [DISMISS - 12, pillX + 130, 26],
    [DISMISS + 20, pillX + 60, 120],
  ]);
  const media = <MediaPill frame={f} hover={hover} muted={muted} scale={1 - gone} />;
  return (
    <AbsoluteFill>
      <CamStage f={f} cam={sideCam} id="sideblur" bg={<Studio frame={f} tint={C.indigo} tintAmt={0.5} />}>
        <At w={BW} h={BH}>
          <Browser
            frame={f}
            sidebarW={w}
            space={1}
            tabs={TABS.Work}
            activeTab={1}
            url="atlas.example/radio"
            page={<VideoPage frame={f} />}
            media={media}
            dofView={mix(1.5, 3.5, rack)}
            dofSide={mix(0, 4, rack)}
            dofTop={mix(3, 0, rack)}
            overlay={
              <At x={0} y={0} z={90} w={BW} h={BH} style={{left: 0, top: 0, transform: 'translateZ(90px)'}}>
                {f > HOVER - 60 && <Cursor frame={f} x={cur.x} y={cur.y} clicks={[MUTE, DISMISS]} scale={0.8} />}
              </At>
            }
          />
        </At>
        {/* Ctrl + S keycaps floating beside the sidebar */}
        <At x={-300} y={20} z={220} w={360} h={130} ry={-18} style={{display: 'flex', justifyContent: 'center'}}>
          {f > CUE.ctrlS - 30 && f < RACK + 40 && <KeyCombo keys={['Ctrl', 'S']} frame={f} at={CUE.ctrlS} step={COLLAPSE - CUE.ctrlS} exitAt={RACK - 10} />}
        </At>
      </CamStage>
      {/* captions sit in their own shallow 3D space */}
      <AbsoluteFill style={{perspective: 1200}}>
        <div style={{position: 'absolute', left: 120, bottom: 110, transform: `rotateY(${8 - 6 * rack}deg)`}}>
          {f < RACK + 30 && <Caption frame={f} at={COLLAPSE + 6} kicker="CTRL S" title="248 px to 52 px." exitAt={RACK} size={60} />}
        </div>
        <div style={{position: 'absolute', right: 120, bottom: 110, transform: 'rotateY(-8deg)'}}>
          {f > RACK && <Caption frame={f} at={RACK + 24} kicker="MINI MEDIA PLAYER" title="Mute in one click." size={60} align="right" />}
        </div>
      </AbsoluteFill>
    </AbsoluteFill>
  );
};

export {W, H, KEYS, kf, Favicon, kickPulse};
