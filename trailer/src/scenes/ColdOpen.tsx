import React from 'react';
import {AbsoluteFill} from 'remotion';
import {CUES, RISERS, WORD_HITS} from '../beatMap';
import {COPY} from '../copy';
import {UI} from '../fonts';
import {clamp01, ease, pulse, shake} from '../motion';
import {GridFloor} from '../components/fx';
import {KineticWord} from '../components/type';

/** 0.0 s to 4.0 s: words slam in on 8th notes, the riser builds into the drop. */
export const ColdOpen: React.FC<{frame: number}> = ({frame}) => {
  const riser = clamp01((frame - RISERS[0].start) / (RISERS[0].peak - RISERS[0].start));
  const bass = pulse(frame, WORD_HITS, 6);
  const sh = shake(frame, 3 + 9 * bass + 6 * riser * riser);
  const phrases = COPY.coldOpen.map((p, i) => ({...p, hits: WORD_HITS.slice(i * 3, i * 3 + 3)}));
  const peak = RISERS[0].peak;
  // the last phrase pushes towards camera as the riser peaks
  const push = ease(frame, peak - 30, 36, 0, 1, (t) => t * t * t);
  const streak = riser * riser;
  return (
    <AbsoluteFill>
      <GridFloor frame={frame} speed={Math.pow(frame / 60, 2.2) * 260} opacity={0.35 + 0.5 * riser} />
      {/* horizontal light streak that grows with the riser */}
      <div
        style={{
          position: 'absolute',
          left: 960 - 960 * streak,
          width: 1920 * streak,
          top: 538,
          height: 4 + 30 * streak * streak,
          marginTop: -15 * streak * streak,
          borderRadius: 40,
          background: 'radial-gradient(ellipse at center, rgba(255,255,255,1) 0%, rgba(165,180,252,0.8) 35%, rgba(165,180,252,0) 70%)',
          opacity: streak,
          filter: 'blur(6px)',
        }}
      />
      <AbsoluteFill style={{transform: `translate(${sh.x}px, ${sh.y}px) scale(${1 + 0.02 * bass + 0.5 * push})`, opacity: 1 - push * 0.9}}>
        {phrases.map((p, i) => {
          const start = p.hits[0];
          const next = i < 2 ? phrases[i + 1].hits[0] : undefined;
          if (frame < start - 2 || (next !== undefined && frame > next + 10)) return null;
          const isAnswer = i === 2;
          return (
            <AbsoluteFill key={i} style={{alignItems: 'center', justifyContent: 'center', flexDirection: 'column'}}>
              <div
                style={{
                  fontFamily: UI,
                  fontWeight: 600,
                  fontSize: 22,
                  letterSpacing: '0.32em',
                  color: isAnswer ? '#4F46E5' : '#6B7280',
                  marginBottom: 26,
                  opacity: ease(frame, start, 10) * (next !== undefined ? 1 - ease(frame, next - 2, 6) : 1),
                }}
              >
                {p.kicker}
              </div>
              <div style={{display: 'flex', gap: 46, alignItems: 'baseline'}}>
                {p.words.map((w, k) => (
                  <KineticWord
                    key={k}
                    text={w}
                    frame={frame}
                    start={p.hits[k]}
                    size={isAnswer && k === 2 ? 176 : 150}
                    slam
                    stagger={1.1}
                    gradient={isAnswer && k === 2 ? 'linear-gradient(120deg, #6366F1 0%, #4F46E5 45%, #111827 100%)' : undefined}
                    color={!isAnswer && k === 2 ? '#111827' : isAnswer ? '#111827' : '#1F2937'}
                    exitAt={next !== undefined ? next - 2 : undefined}
                  />
                ))}
              </div>
            </AbsoluteFill>
          );
        })}
      </AbsoluteFill>
      {/* bass pulse vignette */}
      <AbsoluteFill style={{boxShadow: `inset 0 0 ${220 + 160 * bass}px rgba(99,102,241,${0.08 + 0.16 * bass})`}} />
      {/* white-out as the riser peaks into the drop */}
      <AbsoluteFill style={{background: '#fff', opacity: ease(frame, peak - 4, CUES.drop - (peak - 4), 0, 0.92, (t) => t * t)}} />
    </AbsoluteFill>
  );
};
