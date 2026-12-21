// All on-screen words in one place, so wording can change without touching motion.
export const COPY = {
  coldOpen: [
    {kicker: 'THE PROBLEM', words: ['CHROME', 'EATS', 'RAM.']},
    {kicker: 'THE PROBLEM', words: ['ELECTRON', 'IS', 'BLOATED.']},
    {kicker: 'THE ANSWER', words: ['MEET', 'PURE', 'C++20.']},
  ],
  layers: ['Shadow plate', 'Unified #F6F7F9 chrome', 'Floating 12 px web viewport', 'Active Site Boosts HUD'],
  modes: [
    {name: 'Normal', detail: '248 px sidebar'},
    {name: 'Optimized', detail: '54 px icon rail'},
    {name: 'Minimalistic', detail: 'Edge-to-edge canvas'},
  ],
  split: {title: 'Split View', keys: ['Ctrl', 'Shift', 'V']},
  boosts: {title: 'Site Boosts', hideShorts: 'Hide Shorts', shield: 'Ad & Tracker Shield', zoom: 'Auto-fit zoom'},
  memory: {label: 'RAM, 12 tabs', from: 1480, to: 210, unit: 'MB'},
  latency: {label: 'Tab switch', value: 28, unit: 'ms'},
  telemetry: ['210 MB RAM', '0 ADS', '120 FPS'],
  brand: 'Atlas',
  subtitle: 'Built different. Built in C++20.',
  cta: 'Download Atlas.exe • Free',
};
