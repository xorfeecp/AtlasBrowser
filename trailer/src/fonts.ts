import '@fontsource/plus-jakarta-sans/600.css';
import '@fontsource/plus-jakarta-sans/700.css';
import '@fontsource/plus-jakarta-sans/800.css';
import '@fontsource/inter/400.css';
import '@fontsource/inter/500.css';
import '@fontsource/inter/600.css';
import {continueRender, delayRender} from 'remotion';

export const DISPLAY = '"Plus Jakarta Sans", "Inter", system-ui, sans-serif';
export const UI = '"Inter", system-ui, sans-serif';

const handle = delayRender('Loading fonts');
Promise.all(
  [
    '600 40px "Plus Jakarta Sans"',
    '700 40px "Plus Jakarta Sans"',
    '800 40px "Plus Jakarta Sans"',
    '400 20px "Inter"',
    '500 20px "Inter"',
    '600 20px "Inter"',
  ].map((f) => document.fonts.load(f)),
)
  .then(() => continueRender(handle))
  .catch(() => continueRender(handle));
