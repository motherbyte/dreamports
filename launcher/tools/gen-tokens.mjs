/*
 * Generates src/styles/tokens.css from launcher/tokens.h so colours, sizes,
 * spacing, breakpoints, and animation timings live in one C11 header and the
 * website stylesheet follows it.
 *
 * SPDX-License-Identifier: MIT
 */

import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const HERE = dirname(fileURLToPath(import.meta.url));
const REPO = resolve(HERE, '..', '..');
export const TOKENS_H_PATH = join(REPO, 'launcher', 'tokens.h');
export const TOKENS_CSS_PATH = join(REPO, 'src', 'styles', 'tokens.css');

/**
 * Parses numeric `#define DP_TOK_<NAME> <INT>` constants from `launcher/tokens.h`.
 * @param {string} headerText
 * @returns {Record<string, number>}
 */
export function parseTokens(headerText) {
  /** @type {Record<string, number>} */
  const out = {};
  for (const match of headerText.matchAll(/^[ \t]*#define[ \t]+DP_TOK_([A-Z0-9_]+)[ \t]+(-?(?:0x[0-9a-fA-F]+|\d+))\b/gm)) {
    const name = match[1];
    const raw = match[2];
    const value = raw.startsWith('0x') || raw.startsWith('0X') ? Number.parseInt(raw, 16) : Number.parseInt(raw, 10);
    if (Number.isFinite(value)) out[name] = value;
  }
  return out;
}

function need(tokens, key) {
  if (!(key in tokens)) throw new Error(`launcher/tokens.h is missing #define DP_TOK_${key}`);
  return tokens[key];
}

function hexByte(n) {
  return (n & 0xff).toString(16).padStart(2, '0');
}

function hexOf(tokens, prefix) {
  const r = need(tokens, `${prefix}_R`);
  const g = need(tokens, `${prefix}_G`);
  const b = need(tokens, `${prefix}_B`);
  return `#${hexByte(r)}${hexByte(g)}${hexByte(b)}`;
}

function pctNum(pct) {
  const s = (pct / 100).toFixed(2);
  return s.replace(/0+$/, '').replace(/\.$/, '');
}

function rgbaOf(tokens, prefix) {
  const r = need(tokens, `${prefix}_R`);
  const g = need(tokens, `${prefix}_G`);
  const b = need(tokens, `${prefix}_B`);
  const pct = need(tokens, `${prefix}_ALPHA_PCT`);
  return `rgba(${r}, ${g}, ${b}, ${pctNum(pct)})`;
}

function rgbZero(tokens, prefix) {
  const r = need(tokens, `${prefix}_R`);
  const g = need(tokens, `${prefix}_G`);
  const b = need(tokens, `${prefix}_B`);
  return `rgba(${r}, ${g}, ${b}, 0)`;
}

function pmFloat(tokens, key) {
  return (need(tokens, key) / 1000).toFixed(3).replace(/0+$/, '').replace(/\.$/, '');
}

function themeDarkRules(t) {
  const glowRx = need(t, 'DARK_GLOW_RX');
  const glowRy = need(t, 'DARK_GLOW_RY');
  const glowCx = need(t, 'DARK_GLOW_CX_PCT');
  const glowCy = need(t, 'DARK_GLOW_CY_PCT');
  const glowStop = need(t, 'DARK_GLOW_STOP_PCT');
  return [
    `  --page: ${hexOf(t, 'DARK_PAGE')};`,
    `  --page-glow: radial-gradient(${glowRx}px ${glowRy}px at ${glowCx}% ${glowCy}%, ${hexOf(t, 'DARK_PAGE_GLOW')} 0%, ${rgbZero(t, 'DARK_PAGE_GLOW')} ${glowStop}%);`,
    `  --paper: ${hexOf(t, 'DARK_PAPER')};`,
    `  --hover: ${hexOf(t, 'DARK_HOVER')};`,
    `  --line: ${hexOf(t, 'DARK_LINE')};`,
    `  --blue: ${hexOf(t, 'DARK_BLUE')};`,
    `  --ink: ${hexOf(t, 'DARK_INK')};`,
    `  --dim: ${hexOf(t, 'DARK_DIM')};`,
    `  --faint: ${rgbaOf(t, 'DARK_FAINT')};`,
    `  --chip: ${hexOf(t, 'DARK_CHIP')};`,
    `  --on-chip: ${hexOf(t, 'DARK_ON_CHIP')};`,
    `  --tint: ${rgbaOf(t, 'DARK_TINT')};`,
    `  --act: ${hexOf(t, 'DARK_ACT')};`,
    `  --on-act: ${hexOf(t, 'DARK_ON_ACT')};`,
    `  --hollow: ${rgbaOf(t, 'DARK_HOLLOW')};`,
    `  --glow-o: ${pmFloat(t, 'DARK_GLOW_O_PM')};`,
    `  --mk-b1: ${hexOf(t, 'MK_DEEP_D_B1')};`,
    `  --mk-b2: ${hexOf(t, 'MK_DEEP_D_B2')};`,
    `  --mk-b3: ${hexOf(t, 'MK_DEEP_D_B3')};`,
    `  --mk-line: ${hexOf(t, 'MK_DEEP_D_LINE')};`,
    `  --mk-s1: ${hexOf(t, 'MK_DEEP_D_S1')};`,
    `  --mk-s2: ${hexOf(t, 'MK_DEEP_D_S2')};`,
    `  --mk-s3: ${hexOf(t, 'MK_DEEP_D_S3')};`,
    `  --discord: ${hexOf(t, 'DARK_DISCORD')};`,
  ];
}

/**
 * Generates deterministic `src/styles/tokens.css` text from `launcher/tokens.h`.
 * @param {string} headerText
 * @returns {string}
 */
export function generateTokensCss(headerText) {
  const t = parseTokens(headerText);
  const lightGlowRx = need(t, 'LIGHT_GLOW_RX');
  const lightGlowRy = need(t, 'LIGHT_GLOW_RY');
  const lightGlowCx = need(t, 'LIGHT_GLOW_CX_PCT');
  const lightGlowCy = need(t, 'LIGHT_GLOW_CY_PCT');
  const lightGlowStop = need(t, 'LIGHT_GLOW_STOP_PCT');

  const darkMedia = themeDarkRules(t).map((line) => `  ${line}`).join('\n');
  const darkExplicit = themeDarkRules(t).join('\n');

  return `/* Generated from launcher/tokens.h by launcher/tools/gen-tokens.mjs. Do not edit by hand. */

:root {
  --page: ${hexOf(t, 'LIGHT_PAGE')};
  --page-glow: radial-gradient(${lightGlowRx}px ${lightGlowRy}px at ${lightGlowCx}% ${lightGlowCy}%, ${hexOf(t, 'LIGHT_PAGE_GLOW')}, ${rgbZero(t, 'LIGHT_PAGE_GLOW')} ${lightGlowStop}%);
  --paper: ${hexOf(t, 'LIGHT_PAPER')};
  --hover: ${hexOf(t, 'LIGHT_HOVER')};
  --line: ${hexOf(t, 'LIGHT_LINE')};
  --sky: ${hexOf(t, 'LIGHT_SKY')};
  --blue: ${hexOf(t, 'LIGHT_BLUE')};
  --ink: ${hexOf(t, 'LIGHT_INK')};
  --dim: ${rgbaOf(t, 'LIGHT_DIM')};
  --faint: ${rgbaOf(t, 'LIGHT_FAINT')};
  --chip: ${hexOf(t, 'LIGHT_CHIP')};
  --on-chip: ${hexOf(t, 'LIGHT_ON_CHIP')};
  --tint: ${rgbaOf(t, 'LIGHT_TINT')};
  --act: ${hexOf(t, 'LIGHT_ACT')};
  --on-act: ${hexOf(t, 'LIGHT_ON_ACT')};
  --hollow: ${hexOf(t, 'LIGHT_HOLLOW')};
  --glow-o: ${pmFloat(t, 'LIGHT_GLOW_O_PM')};
  --mk-b1: ${hexOf(t, 'MK_DEEP_L_B1')};
  --mk-b2: ${hexOf(t, 'MK_DEEP_L_B2')};
  --mk-b3: ${hexOf(t, 'MK_DEEP_L_B3')};
  --mk-w1: ${hexOf(t, 'MK_DEEP_L_W1')};
  --mk-w2: ${hexOf(t, 'MK_DEEP_L_W2')};
  --mk-line: ${hexOf(t, 'MK_DEEP_L_LINE')};
  --mk-eye: ${hexOf(t, 'MK_DEEP_L_EYE')};
  --mk-s1: ${hexOf(t, 'MK_DEEP_L_S1')};
  --mk-s2: ${hexOf(t, 'MK_DEEP_L_S2')};
  --mk-s3: ${hexOf(t, 'MK_DEEP_L_S3')};
  --discord: ${hexOf(t, 'LIGHT_DISCORD')};

  --night: ${hexOf(t, 'NIGHT')};
  --cover-sky: ${hexOf(t, 'FX_SKY')};
  --cover-sky-hover: ${hexOf(t, 'COVER_SKY_HOVER')};
  --cover-on-sky: ${hexOf(t, 'COVER_ON_SKY')};

  --col-max: ${need(t, 'COL_MAX_W')}px;
  --door-col: ${need(t, 'DOOR_COL_W')}px;
  --btn-h: ${need(t, 'BTN_H')}px;
  --bo-back-h: ${need(t, 'BO_BACK_H')}px;
  --cover-mark: ${need(t, 'COVER_MARK_PX')}px;

  --font: 'Monocraft', ui-monospace, 'SFMono-Regular', Menlo, Consolas, monospace;
  --glide: cubic-bezier(${pmFloat(t, 'GLIDE_X1_PM')}, ${pmFloat(t, 'GLIDE_Y1_PM')}, ${pmFloat(t, 'GLIDE_X2_PM')}, ${pmFloat(t, 'GLIDE_Y2_PM')});
  --ms-row: ${need(t, 'MS_ROW_GLIDE')}ms;
  --ms-tab: ${need(t, 'MS_TAB_RING')}ms;
  --ms-swap-in: ${need(t, 'MS_SWAP_IN')}ms;
  --ms-others-open: ${need(t, 'MS_OTHERS_OPEN')}ms;
  --ms-others-close: ${need(t, 'MS_OTHERS_CLOSE')}ms;
  --ms-others-bar: ${need(t, 'MS_OTHERS_BAR')}ms;
  --ms-others-bar-wait: ${need(t, 'MS_OTHERS_BAR_WAIT')}ms;
  --ms-others-row-stagger: ${need(t, 'MS_OTHERS_ROW_STAGGER')}ms;
  --ms-view-in: ${need(t, 'MS_VIEW_PART_IN')}ms;
  --ms-cover-wait: ${need(t, 'MS_COVER_WAIT')}ms;
  --ms-cover-fade: ${need(t, 'MS_COVER_FADE')}ms;
  --ms-cover-dots: ${need(t, 'MS_COVER_DOT_STEP') * 4}ms;

  color-scheme: light;
}

@media (prefers-color-scheme: dark) {
  :root:not([data-theme='light']) {
${darkMedia}

    color-scheme: dark;
  }
}

:root[data-theme='dark'] {
${darkExplicit}

  color-scheme: dark;
}

@media (prefers-contrast: more) {
  :root {
    --dim: ${rgbaOf(t, 'HC_LIGHT_DIM')};
    --faint: ${rgbaOf(t, 'HC_LIGHT_FAINT')};
    --line: ${hexOf(t, 'HC_LIGHT_LINE')};
  }

  @media (prefers-color-scheme: dark) {
    :root:not([data-theme='light']) {
      --dim: ${hexOf(t, 'HC_DARK_DIM')};
      --faint: ${hexOf(t, 'HC_DARK_FAINT')};
      --line: ${hexOf(t, 'HC_DARK_LINE')};
    }
  }

  :root[data-theme='dark'] {
    --dim: ${hexOf(t, 'HC_DARK_DIM')};
    --faint: ${hexOf(t, 'HC_DARK_FAINT')};
    --line: ${hexOf(t, 'HC_DARK_LINE')};
  }
}

:root[data-logo-colour='soft'] {
  --mk-b1: ${hexOf(t, 'MK_SOFT_B1')};
  --mk-b2: ${hexOf(t, 'MK_SOFT_B2')};
  --mk-b3: ${hexOf(t, 'MK_SOFT_B3')};
  --mk-w2: ${hexOf(t, 'MK_SOFT_W2')};
  --mk-line: ${hexOf(t, 'MK_SOFT_LINE')};
  --mk-eye: ${hexOf(t, 'MK_SOFT_EYE')};
  --mk-s1: ${hexOf(t, 'MK_SOFT_S1')};
  --mk-s2: ${hexOf(t, 'MK_SOFT_S2')};
  --mk-s3: ${hexOf(t, 'MK_SOFT_S3')};
}

:root[data-logo-colour='lagoon'] {
  --mk-b1: ${hexOf(t, 'MK_LAGOON_B1')};
  --mk-b2: ${hexOf(t, 'MK_LAGOON_B2')};
  --mk-b3: ${hexOf(t, 'MK_LAGOON_B3')};
  --mk-w2: ${hexOf(t, 'MK_LAGOON_W2')};
  --mk-line: ${hexOf(t, 'MK_LAGOON_LINE')};
  --mk-eye: ${hexOf(t, 'MK_LAGOON_EYE')};
  --mk-s1: ${hexOf(t, 'MK_LAGOON_S1')};
  --mk-s2: ${hexOf(t, 'MK_LAGOON_S2')};
  --mk-s3: ${hexOf(t, 'MK_LAGOON_S3')};
}

:root:not([data-logo-colour]) .game-cover {
  --mk-b1: ${hexOf(t, 'MK_DEEP_D_B1')};
  --mk-b2: ${hexOf(t, 'MK_DEEP_D_B2')};
  --mk-b3: ${hexOf(t, 'MK_DEEP_D_B3')};
  --mk-line: ${hexOf(t, 'MK_DEEP_D_LINE')};
  --mk-s1: ${hexOf(t, 'MK_DEEP_D_S1')};
  --mk-s2: ${hexOf(t, 'MK_DEEP_D_S2')};
  --mk-s3: ${hexOf(t, 'MK_DEEP_D_S3')};
}
`;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const args = new Set(process.argv.slice(2));
  const checkOnly = args.has('--check');
  const nextCss = generateTokensCss(readFileSync(TOKENS_H_PATH, 'utf8'));
  if (checkOnly) {
    let cur = '';
    try {
      cur = readFileSync(TOKENS_CSS_PATH, 'utf8');
    } catch {
      console.error('src/styles/tokens.css is missing. Run: node launcher/tools/gen-tokens.mjs --write');
      process.exit(1);
    }
    if (cur !== nextCss) {
      console.error('src/styles/tokens.css is out of date with launcher/tokens.h. Run: node launcher/tools/gen-tokens.mjs --write');
      process.exit(1);
    }
    console.log('src/styles/tokens.css matches launcher/tokens.h.');
  } else {
    writeFileSync(TOKENS_CSS_PATH, nextCss, 'utf8');
    console.log('Wrote src/styles/tokens.css from launcher/tokens.h.');
  }
}
