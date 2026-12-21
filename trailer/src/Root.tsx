import React from 'react';
import {Composition} from 'remotion';
import {AtlasLaunchFilm} from './AtlasLaunchFilm';
import {DURATION_FRAMES, FPS} from './beatMap';

export const RemotionRoot: React.FC = () => (
  <Composition
    id="AtlasLaunchFilm"
    component={AtlasLaunchFilm}
    durationInFrames={DURATION_FRAMES}
    fps={FPS}
    width={1920}
    height={1080}
  />
);
