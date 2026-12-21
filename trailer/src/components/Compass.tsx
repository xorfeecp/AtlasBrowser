import React from 'react';

/**
 * The Atlas compass, same geometry as src/ui/AtlasLogo.cpp in the app:
 * a 24-unit grid with a ring (r 8.6), a softer right-half meridian (5.2 x 8.6)
 * and a needle tilted 40deg with a solid north half and an outlined south half.
 */
export const CompassMark: React.FC<{size: number; ink?: string}> = ({size, ink = '#4F46E5'}) => (
  <svg width={size} height={size} viewBox="-12 -12 24 24" style={{display: 'block', flex: 'none'}}>
    <circle r={8.6} fill="none" stroke={ink} strokeWidth={1.75} />
    <path d="M0 -8.6 A5.2 8.6 0 0 1 0 8.6" fill="none" stroke={ink} strokeOpacity={0.45} strokeWidth={1.31} strokeLinecap="round" />
    <g transform="rotate(40)" strokeLinejoin="round" strokeLinecap="round">
      <path d="M0 -5.6 L1.6 0 L-1.6 0 Z" fill={ink} stroke={ink} strokeWidth={1.22} />
      <path d="M1.6 0 L0 5.6 L-1.6 0" fill="none" stroke={ink} strokeWidth={1.22} />
    </g>
  </svg>
);

/** The compass drawing itself with glowing #4F46E5 -> #111827 vector strokes. */
export const CompassDraw: React.FC<{
  size: number;
  ring: number;
  meridian: number;
  needle: number;
  fill: number;
  glow: number;
}> = ({size, ring, meridian, needle, fill, glow}) => {
  const stroke = 'url(#atlasStroke)';
  const strokes = (
    <>
      <circle r={8.6} fill="none" stroke={stroke} strokeWidth={1.75} pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - ring} transform="rotate(-50)" strokeLinecap="round" />
      <path d="M0 -8.6 A5.2 8.6 0 0 1 0 8.6" fill="none" stroke={stroke} strokeOpacity={0.5} strokeWidth={1.31} strokeLinecap="round" pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - meridian} />
      <g transform="rotate(40)" strokeLinejoin="round" strokeLinecap="round">
        <path d="M0 -5.6 L1.6 0 L-1.6 0 Z" fill="none" stroke={stroke} strokeWidth={1.22} pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - needle} />
        <path d="M1.6 0 L0 5.6 L-1.6 0" fill="none" stroke={stroke} strokeWidth={1.22} pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - needle} />
      </g>
    </>
  );
  return (
    <svg width={size} height={size} viewBox="-12 -12 24 24" style={{display: 'block', overflow: 'visible'}}>
      <defs>
        <linearGradient id="atlasStroke" x1="-9" y1="-9" x2="9" y2="9" gradientUnits="userSpaceOnUse">
          <stop offset="0" stopColor="#4F46E5" />
          <stop offset="1" stopColor="#111827" />
        </linearGradient>
        <filter id="atlasGlow" x="-50%" y="-50%" width="200%" height="200%">
          <feGaussianBlur stdDeviation="0.9" />
        </filter>
      </defs>
      <g filter="url(#atlasGlow)" opacity={glow} stroke="#6366F1">
        <circle r={8.6} fill="none" stroke="#6366F1" strokeWidth={2.4} pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - ring} transform="rotate(-50)" />
        <g transform="rotate(40)">
          <path d="M0 -5.6 L1.6 0 L-1.6 0 Z" fill="#6366F1" fillOpacity={fill} stroke="#6366F1" strokeWidth={1.6} pathLength={1} strokeDasharray="1 1" strokeDashoffset={1 - needle} />
        </g>
      </g>
      {strokes}
      <g transform="rotate(40)">
        <path d="M0 -5.6 L1.6 0 L-1.6 0 Z" fill={stroke} fillOpacity={fill} />
      </g>
    </svg>
  );
};
