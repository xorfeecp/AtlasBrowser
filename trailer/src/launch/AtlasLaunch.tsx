import '../fonts';
import React from 'react';
import {AbsoluteFill, Audio, staticFile, useCurrentFrame} from 'remotion';
import {Streaks, W, kf, whip} from './lkit';
import {ColdOpen, MeetSpaces, PaletteSplit} from './scenesA';
import {Focus, Hero, Montage} from './scenesB';

/**
 * Atlas launch film: 57 s at 60 fps, 124 BPM, built from the approved 8-frame storyboard.
 * Authored at 1920 x 1080; render with --scale 2 for 3840 x 2160.
 */
const sceneAt = (f: number): React.ReactNode => {
  if (f < kf(12)) return <ColdOpen f={f} />;
  if (f < kf(40)) return <MeetSpaces f={f} />;
  if (f < kf(72)) return <PaletteSplit f={f} />;
  if (f < kf(88)) return <Focus f={f} />;
  if (f < kf(100)) return <Montage f={f} />;
  return <Hero f={f} />;
};

/** Whip-pan cuts on the downbeat: the outgoing scene leaves with motion blur, the next one arrives. */
const WHIPS = [
  {at: kf(40), dir: -1},
  {at: kf(72), dir: 1},
  {at: kf(88), dir: -1},
];

export const AtlasLaunch: React.FC = () => {
  const f = useCurrentFrame();
  const wp = WHIPS.find((w) => Math.abs(f - w.at) < 10);
  let body = sceneAt(f);
  let blur = 0;
  let streak = 0;
  let dir = 1;
  if (wp) {
    const w = whip(f, wp.at, 20);
    dir = wp.dir;
    const x = f < wp.at ? w.p * W * 0.6 * dir : -(1 - w.p) * W * 0.6 * dir;
    blur = w.v * 34;
    streak = w.v;
    body = <AbsoluteFill style={{transform: `translateX(${x}px)`}}>{body}</AbsoluteFill>;
  }
  return (
    <AbsoluteFill style={{background: '#F6F7F9'}}>
      <svg width={0} height={0} style={{position: 'absolute'}}>
        <defs>
          <filter id="wblur" x="-5%" y="-5%" width="110%" height="110%">
            <feGaussianBlur stdDeviation={`${Math.max(0.01, blur)} 0.01`} />
          </filter>
          <filter id="mblur" x="-5%" y="-5%" width="110%" height="110%">
            <feGaussianBlur stdDeviation="10 0.01" />
          </filter>
        </defs>
      </svg>
      <AbsoluteFill style={{filter: blur > 0.5 ? 'url(#wblur)' : undefined}}>{body}</AbsoluteFill>
      <Streaks v={streak * 0.7} seed={`w${wp?.at ?? 0}`} dir={-dir} />
      <Audio src={staticFile('launch_soundtrack.wav')} />
    </AbsoluteFill>
  );
};
