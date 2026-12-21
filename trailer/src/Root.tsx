import React from 'react';
import {Composition} from 'remotion';
import {AtlasLaunchFilm} from './AtlasLaunchFilm';
import {DURATION_FRAMES, FPS} from './beatMap';
import {AtlasFlagshipFilm} from './flagship/AtlasFlagshipFilm';
import {DURATION_FRAMES as FLAGSHIP_FRAMES} from './flagship/beats';

export const RemotionRoot: React.FC = () => (
  <>
    <Composition id="AtlasLaunchFilm" component={AtlasLaunchFilm} durationInFrames={DURATION_FRAMES} fps={FPS} width={1920} height={1080} />
    {/* 50 s flagship film. Render with --scale 2 for 3840 x 2160 (see scripts/render_flagship.sh). */}
    <Composition id="AtlasFlagshipFilm" component={AtlasFlagshipFilm} durationInFrames={FLAGSHIP_FRAMES} fps={60} width={1920} height={1080} />
  </>
);
