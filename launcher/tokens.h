/*
 * Dreamports single source of truth for design tokens (colours, sizes,
 * spacing, breakpoints, easing curves, and animation timings).
 *
 * Pure ISO C11 requiring only <stdint.h>: zero OS headers, zero heap use,
 * zero float static initializers, and portable pixel packing helpers for
 * 32-bit desktop/mobile framebuffers (Linux, Windows, macOS, Android) and
 * 15/16-bit handheld/console targets (PSP, PS Vita, 3DS, Nintendo DS, GBA).
 *
 * The website stylesheet (src/styles/tokens.css) is generated directly from
 * this header by launcher/tools/gen-tokens.mjs.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_TOKENS_H
#define DREAMPORTS_LAUNCHER_TOKENS_H

#include <stdint.h>

/* ---- Portable multi-platform pixel format packing helpers ---- */

/* 32-bit R|G<<8|B<<16|A<<24 little-endian RGBA (SDL3 ABGR8888, OpenGL, Android, Vita, PSP 8888) */
#define DP_TOK_RGBA8888(r, g, b, a) \
  (((uint32_t)(uint8_t)(a) << 24) | ((uint32_t)(uint8_t)(b) << 16) | \
   ((uint32_t)(uint8_t)(g) << 8)  | (uint32_t)(uint8_t)(r))

/* 32-bit B|G<<8|R<<16|A<<24 BGRA (Windows GDI/D3D, macOS CoreGraphics/Metal) */
#define DP_TOK_BGRA8888(r, g, b, a) \
  (((uint32_t)(uint8_t)(a) << 24) | ((uint32_t)(uint8_t)(r) << 16) | \
   ((uint32_t)(uint8_t)(g) << 8)  | (uint32_t)(uint8_t)(b))

/* 16-bit 5-6-5 RGB (PSP 5650, embedded LCD panels) */
#define DP_TOK_RGB565(r, g, b) \
  ((uint16_t)((((uint16_t)((r) >> 3)) << 11) | (((uint16_t)((g) >> 2)) << 5) | ((uint16_t)((b) >> 3))))

/* 15-bit 5-5-5 BGR (Nintendo DS & Game Boy Advance hardware framebuffer) */
#define DP_TOK_BGR555(r, g, b) \
  ((uint16_t)((((uint16_t)((b) >> 3)) << 10) | (((uint16_t)((g) >> 3)) << 5) | ((uint16_t)((r) >> 3))))

/* 16-bit 5-5-5-1 RGBA (PSP 5551, PS1/N64 16-bit) */
#define DP_TOK_RGB5551(r, g, b, a) \
  ((uint16_t)((((a) >= 128u ? 1u : 0u) << 15) | \
              (((uint16_t)((b) >> 3)) << 10) | (((uint16_t)((g) >> 3)) << 5) | ((uint16_t)((r) >> 3))))

#define DP_TOK_RGBA(prefix) \
  DP_TOK_RGBA8888(prefix##_R, prefix##_G, prefix##_B, prefix##_A)

#define DP_TOK_BGRA(prefix) \
  DP_TOK_BGRA8888(prefix##_R, prefix##_G, prefix##_B, prefix##_A)

#define DP_TOK_RGB565_OF(prefix) \
  DP_TOK_RGB565(prefix##_R, prefix##_G, prefix##_B)

#define DP_TOK_BGR555_OF(prefix) \
  DP_TOK_BGR555(prefix##_R, prefix##_G, prefix##_B)

#define DP_TOK_RGB5551_OF(prefix) \
  DP_TOK_RGB5551(prefix##_R, prefix##_G, prefix##_B, prefix##_A)

/* ---- Light theme colours (:root) ---- */

#define DP_TOK_LIGHT_PAGE_R 255
#define DP_TOK_LIGHT_PAGE_G 255
#define DP_TOK_LIGHT_PAGE_B 255
#define DP_TOK_LIGHT_PAGE_A 255

#define DP_TOK_LIGHT_PAPER_R 255
#define DP_TOK_LIGHT_PAPER_G 255
#define DP_TOK_LIGHT_PAPER_B 255
#define DP_TOK_LIGHT_PAPER_A 255

#define DP_TOK_LIGHT_HOVER_R 238
#define DP_TOK_LIGHT_HOVER_G 247
#define DP_TOK_LIGHT_HOVER_B 255
#define DP_TOK_LIGHT_HOVER_A 255

#define DP_TOK_LIGHT_LINE_R 205
#define DP_TOK_LIGHT_LINE_G 227
#define DP_TOK_LIGHT_LINE_B 248
#define DP_TOK_LIGHT_LINE_A 255

#define DP_TOK_LIGHT_SKY_R 143
#define DP_TOK_LIGHT_SKY_G 209
#define DP_TOK_LIGHT_SKY_B 255
#define DP_TOK_LIGHT_SKY_A 255

#define DP_TOK_LIGHT_BLUE_R 26
#define DP_TOK_LIGHT_BLUE_G 79
#define DP_TOK_LIGHT_BLUE_B 176
#define DP_TOK_LIGHT_BLUE_A 255

#define DP_TOK_LIGHT_INK_R 10
#define DP_TOK_LIGHT_INK_G 23
#define DP_TOK_LIGHT_INK_B 56
#define DP_TOK_LIGHT_INK_A 255

/* CSS rgba(10, 23, 56, 0.68) and its opaque premultiplied #ffffff equivalent for unblended C text */
#define DP_TOK_LIGHT_DIM_R 10
#define DP_TOK_LIGHT_DIM_G 23
#define DP_TOK_LIGHT_DIM_B 56
#define DP_TOK_LIGHT_DIM_A 173
#define DP_TOK_LIGHT_DIM_ALPHA_PCT 68
#define DP_TOK_LIGHT_DIM_SOLID_R 88
#define DP_TOK_LIGHT_DIM_SOLID_G 97
#define DP_TOK_LIGHT_DIM_SOLID_B 120
#define DP_TOK_LIGHT_DIM_SOLID_A 255

#define DP_TOK_LIGHT_FAINT_R 10
#define DP_TOK_LIGHT_FAINT_G 23
#define DP_TOK_LIGHT_FAINT_B 56
#define DP_TOK_LIGHT_FAINT_A 133
#define DP_TOK_LIGHT_FAINT_ALPHA_PCT 52

#define DP_TOK_LIGHT_CHIP_R 205
#define DP_TOK_LIGHT_CHIP_G 227
#define DP_TOK_LIGHT_CHIP_B 248
#define DP_TOK_LIGHT_CHIP_A 255

#define DP_TOK_LIGHT_ON_CHIP_R 10
#define DP_TOK_LIGHT_ON_CHIP_G 23
#define DP_TOK_LIGHT_ON_CHIP_B 56
#define DP_TOK_LIGHT_ON_CHIP_A 255

#define DP_TOK_LIGHT_TINT_R 10
#define DP_TOK_LIGHT_TINT_G 23
#define DP_TOK_LIGHT_TINT_B 56
#define DP_TOK_LIGHT_TINT_A 26
#define DP_TOK_LIGHT_TINT_ALPHA_PCT 10

#define DP_TOK_LIGHT_ACT_R 26
#define DP_TOK_LIGHT_ACT_G 79
#define DP_TOK_LIGHT_ACT_B 176
#define DP_TOK_LIGHT_ACT_A 255

#define DP_TOK_LIGHT_ON_ACT_R 255
#define DP_TOK_LIGHT_ON_ACT_G 255
#define DP_TOK_LIGHT_ON_ACT_B 255
#define DP_TOK_LIGHT_ON_ACT_A 255

#define DP_TOK_LIGHT_HOLLOW_R 238
#define DP_TOK_LIGHT_HOLLOW_G 247
#define DP_TOK_LIGHT_HOLLOW_B 255
#define DP_TOK_LIGHT_HOLLOW_A 255

#define DP_TOK_LIGHT_PAGE_GLOW_R 221
#define DP_TOK_LIGHT_PAGE_GLOW_G 239
#define DP_TOK_LIGHT_PAGE_GLOW_B 255
#define DP_TOK_LIGHT_PAGE_GLOW_A 255
#define DP_TOK_LIGHT_GLOW_O_PM 620
#define DP_TOK_LIGHT_GLOW_RX 900
#define DP_TOK_LIGHT_GLOW_RY 560
#define DP_TOK_LIGHT_GLOW_CX_PCT 50
#define DP_TOK_LIGHT_GLOW_CY_PCT 0
#define DP_TOK_LIGHT_GLOW_STOP_PCT 80

#define DP_TOK_LIGHT_DISCORD_R 88
#define DP_TOK_LIGHT_DISCORD_G 101
#define DP_TOK_LIGHT_DISCORD_B 242
#define DP_TOK_LIGHT_DISCORD_A 255

#define DP_TOK_LIGHT_OK_R 15
#define DP_TOK_LIGHT_OK_G 118
#define DP_TOK_LIGHT_OK_B 66
#define DP_TOK_LIGHT_OK_A 255

#define DP_TOK_LIGHT_WARN_R 168
#define DP_TOK_LIGHT_WARN_G 72
#define DP_TOK_LIGHT_WARN_B 6
#define DP_TOK_LIGHT_WARN_A 255

#define DP_TOK_LIGHT_ERR_R 185
#define DP_TOK_LIGHT_ERR_G 28
#define DP_TOK_LIGHT_ERR_B 28
#define DP_TOK_LIGHT_ERR_A 255

#define DP_TOK_LIGHT_LISTEN_BG_R 143
#define DP_TOK_LIGHT_LISTEN_BG_G 209
#define DP_TOK_LIGHT_LISTEN_BG_B 255
#define DP_TOK_LIGHT_LISTEN_BG_A 255

#define DP_TOK_LIGHT_LISTEN_FG_R 10
#define DP_TOK_LIGHT_LISTEN_FG_G 23
#define DP_TOK_LIGHT_LISTEN_FG_B 56
#define DP_TOK_LIGHT_LISTEN_FG_A 255

/* ---- Dark theme colours (:root[data-theme='dark']) ---- */

#define DP_TOK_DARK_PAGE_R 5
#define DP_TOK_DARK_PAGE_G 10
#define DP_TOK_DARK_PAGE_B 36
#define DP_TOK_DARK_PAGE_A 255

#define DP_TOK_DARK_PAPER_R 11
#define DP_TOK_DARK_PAPER_G 18
#define DP_TOK_DARK_PAPER_B 64
#define DP_TOK_DARK_PAPER_A 255

#define DP_TOK_DARK_HOVER_R 18
#define DP_TOK_DARK_HOVER_G 27
#define DP_TOK_DARK_HOVER_B 79
#define DP_TOK_DARK_HOVER_A 255

#define DP_TOK_DARK_LINE_R 38
#define DP_TOK_DARK_LINE_G 58
#define DP_TOK_DARK_LINE_B 102
#define DP_TOK_DARK_LINE_A 255

#define DP_TOK_DARK_SKY_R 143
#define DP_TOK_DARK_SKY_G 209
#define DP_TOK_DARK_SKY_B 255
#define DP_TOK_DARK_SKY_A 255

#define DP_TOK_DARK_BLUE_R 122
#define DP_TOK_DARK_BLUE_G 167
#define DP_TOK_DARK_BLUE_B 255
#define DP_TOK_DARK_BLUE_A 255

#define DP_TOK_DARK_INK_R 238
#define DP_TOK_DARK_INK_G 244
#define DP_TOK_DARK_INK_B 255
#define DP_TOK_DARK_INK_A 255

#define DP_TOK_DARK_DIM_R 169
#define DP_TOK_DARK_DIM_G 184
#define DP_TOK_DARK_DIM_B 230
#define DP_TOK_DARK_DIM_A 255

#define DP_TOK_DARK_FAINT_R 169
#define DP_TOK_DARK_FAINT_G 184
#define DP_TOK_DARK_FAINT_B 230
#define DP_TOK_DARK_FAINT_A 153
#define DP_TOK_DARK_FAINT_ALPHA_PCT 60

#define DP_TOK_DARK_CHIP_R 31
#define DP_TOK_DARK_CHIP_G 45
#define DP_TOK_DARK_CHIP_B 99
#define DP_TOK_DARK_CHIP_A 255

#define DP_TOK_DARK_ON_CHIP_R 238
#define DP_TOK_DARK_ON_CHIP_G 244
#define DP_TOK_DARK_ON_CHIP_B 255
#define DP_TOK_DARK_ON_CHIP_A 255

#define DP_TOK_DARK_TINT_R 238
#define DP_TOK_DARK_TINT_G 244
#define DP_TOK_DARK_TINT_B 255
#define DP_TOK_DARK_TINT_A 31
#define DP_TOK_DARK_TINT_ALPHA_PCT 12

#define DP_TOK_DARK_ACT_R 191
#define DP_TOK_DARK_ACT_G 230
#define DP_TOK_DARK_ACT_B 255
#define DP_TOK_DARK_ACT_A 255

#define DP_TOK_DARK_ON_ACT_R 10
#define DP_TOK_DARK_ON_ACT_G 23
#define DP_TOK_DARK_ON_ACT_B 56
#define DP_TOK_DARK_ON_ACT_A 255

#define DP_TOK_DARK_HOLLOW_R 127
#define DP_TOK_DARK_HOLLOW_G 180
#define DP_TOK_DARK_HOLLOW_B 255
#define DP_TOK_DARK_HOLLOW_A 13
#define DP_TOK_DARK_HOLLOW_ALPHA_PCT 5

#define DP_TOK_DARK_PAGE_GLOW_R 26
#define DP_TOK_DARK_PAGE_GLOW_G 60
#define DP_TOK_DARK_PAGE_GLOW_B 184
#define DP_TOK_DARK_PAGE_GLOW_A 255
#define DP_TOK_DARK_GLOW_O_PM 340
#define DP_TOK_DARK_GLOW_RX 1200
#define DP_TOK_DARK_GLOW_RY 600
#define DP_TOK_DARK_GLOW_CX_PCT 50
#define DP_TOK_DARK_GLOW_CY_PCT -10
#define DP_TOK_DARK_GLOW_STOP_PCT 60

#define DP_TOK_DARK_DISCORD_R 140
#define DP_TOK_DARK_DISCORD_G 149
#define DP_TOK_DARK_DISCORD_B 255
#define DP_TOK_DARK_DISCORD_A 255

#define DP_TOK_DARK_OK_R 56
#define DP_TOK_DARK_OK_G 214
#define DP_TOK_DARK_OK_B 138
#define DP_TOK_DARK_OK_A 255

#define DP_TOK_DARK_WARN_R 255
#define DP_TOK_DARK_WARN_G 168
#define DP_TOK_DARK_WARN_B 96
#define DP_TOK_DARK_WARN_A 255

#define DP_TOK_DARK_ERR_R 255
#define DP_TOK_DARK_ERR_G 126
#define DP_TOK_DARK_ERR_B 126
#define DP_TOK_DARK_ERR_A 255

#define DP_TOK_DARK_LISTEN_BG_R 26
#define DP_TOK_DARK_LISTEN_BG_G 79
#define DP_TOK_DARK_LISTEN_BG_B 176
#define DP_TOK_DARK_LISTEN_BG_A 255

#define DP_TOK_DARK_LISTEN_FG_R 238
#define DP_TOK_DARK_LISTEN_FG_G 244
#define DP_TOK_DARK_LISTEN_FG_B 255
#define DP_TOK_DARK_LISTEN_FG_A 255

/* ---- High contrast (prefers-contrast: more) overrides ---- */

#define DP_TOK_HC_LIGHT_DIM_R 10
#define DP_TOK_HC_LIGHT_DIM_G 23
#define DP_TOK_HC_LIGHT_DIM_B 56
#define DP_TOK_HC_LIGHT_DIM_A 214
#define DP_TOK_HC_LIGHT_DIM_ALPHA_PCT 84
#define DP_TOK_HC_LIGHT_DIM_SOLID_R 49
#define DP_TOK_HC_LIGHT_DIM_SOLID_G 60
#define DP_TOK_HC_LIGHT_DIM_SOLID_B 88
#define DP_TOK_HC_LIGHT_DIM_SOLID_A 255

#define DP_TOK_HC_LIGHT_FAINT_R 10
#define DP_TOK_HC_LIGHT_FAINT_G 23
#define DP_TOK_HC_LIGHT_FAINT_B 56
#define DP_TOK_HC_LIGHT_FAINT_A 163
#define DP_TOK_HC_LIGHT_FAINT_ALPHA_PCT 64
#define DP_TOK_HC_LIGHT_FAINT_SOLID_R 98
#define DP_TOK_HC_LIGHT_FAINT_SOLID_G 107
#define DP_TOK_HC_LIGHT_FAINT_SOLID_B 128
#define DP_TOK_HC_LIGHT_FAINT_SOLID_A 255

#define DP_TOK_HC_LIGHT_LINE_R 156
#define DP_TOK_HC_LIGHT_LINE_G 196
#define DP_TOK_HC_LIGHT_LINE_B 234
#define DP_TOK_HC_LIGHT_LINE_A 255

#define DP_TOK_HC_LIGHT_BLUE_R 16
#define DP_TOK_HC_LIGHT_BLUE_G 59
#define DP_TOK_HC_LIGHT_BLUE_B 140
#define DP_TOK_HC_LIGHT_BLUE_A 255

#define DP_TOK_HC_DARK_DIM_R 212
#define DP_TOK_HC_DARK_DIM_G 221
#define DP_TOK_HC_DARK_DIM_B 246
#define DP_TOK_HC_DARK_DIM_A 255

#define DP_TOK_HC_DARK_FAINT_R 169
#define DP_TOK_HC_DARK_FAINT_G 184
#define DP_TOK_HC_DARK_FAINT_B 230
#define DP_TOK_HC_DARK_FAINT_A 255

#define DP_TOK_HC_DARK_LINE_R 74
#define DP_TOK_HC_DARK_LINE_G 100
#define DP_TOK_HC_DARK_LINE_B 160
#define DP_TOK_HC_DARK_LINE_A 255

#define DP_TOK_HC_DARK_BLUE_R 158
#define DP_TOK_HC_DARK_BLUE_G 192
#define DP_TOK_HC_DARK_BLUE_B 255
#define DP_TOK_HC_DARK_BLUE_A 255

/* ---- La Plata dolphin mark palettes ---- */

/* Deep (default) — Light theme */
#define DP_TOK_MK_DEEP_L_B1_R 124
#define DP_TOK_MK_DEEP_L_B1_G 203
#define DP_TOK_MK_DEEP_L_B1_B 255
#define DP_TOK_MK_DEEP_L_B1_A 255

#define DP_TOK_MK_DEEP_L_B2_R 31
#define DP_TOK_MK_DEEP_L_B2_G 95
#define DP_TOK_MK_DEEP_L_B2_B 208
#define DP_TOK_MK_DEEP_L_B2_A 255

#define DP_TOK_MK_DEEP_L_B3_R 10
#define DP_TOK_MK_DEEP_L_B3_G 42
#define DP_TOK_MK_DEEP_L_B3_B 102
#define DP_TOK_MK_DEEP_L_B3_A 255

#define DP_TOK_MK_DEEP_L_W1_R 255
#define DP_TOK_MK_DEEP_L_W1_G 255
#define DP_TOK_MK_DEEP_L_W1_B 255
#define DP_TOK_MK_DEEP_L_W1_A 255

#define DP_TOK_MK_DEEP_L_W2_R 185
#define DP_TOK_MK_DEEP_L_W2_G 220
#define DP_TOK_MK_DEEP_L_W2_B 255
#define DP_TOK_MK_DEEP_L_W2_A 255

#define DP_TOK_MK_DEEP_L_LINE_R 10
#define DP_TOK_MK_DEEP_L_LINE_G 42
#define DP_TOK_MK_DEEP_L_LINE_B 102
#define DP_TOK_MK_DEEP_L_LINE_A 255

#define DP_TOK_MK_DEEP_L_EYE_R 6
#define DP_TOK_MK_DEEP_L_EYE_G 26
#define DP_TOK_MK_DEEP_L_EYE_B 68
#define DP_TOK_MK_DEEP_L_EYE_A 255

#define DP_TOK_MK_DEEP_L_S1_R 217
#define DP_TOK_MK_DEEP_L_S1_G 240
#define DP_TOK_MK_DEEP_L_S1_B 255
#define DP_TOK_MK_DEEP_L_S1_A 255

#define DP_TOK_MK_DEEP_L_S2_R 143
#define DP_TOK_MK_DEEP_L_S2_G 209
#define DP_TOK_MK_DEEP_L_S2_B 255
#define DP_TOK_MK_DEEP_L_S2_A 255

#define DP_TOK_MK_DEEP_L_S3_R 79
#define DP_TOK_MK_DEEP_L_S3_G 157
#define DP_TOK_MK_DEEP_L_S3_B 240
#define DP_TOK_MK_DEEP_L_S3_A 255

/* Deep (default) — Dark theme */
#define DP_TOK_MK_DEEP_D_B1_R 181
#define DP_TOK_MK_DEEP_D_B1_G 226
#define DP_TOK_MK_DEEP_D_B1_B 255
#define DP_TOK_MK_DEEP_D_B1_A 255

#define DP_TOK_MK_DEEP_D_B2_R 79
#define DP_TOK_MK_DEEP_D_B2_G 141
#define DP_TOK_MK_DEEP_D_B2_B 240
#define DP_TOK_MK_DEEP_D_B2_A 255

#define DP_TOK_MK_DEEP_D_B3_R 26
#define DP_TOK_MK_DEEP_D_B3_G 79
#define DP_TOK_MK_DEEP_D_B3_B 176
#define DP_TOK_MK_DEEP_D_B3_A 255

#define DP_TOK_MK_DEEP_D_LINE_R 18
#define DP_TOK_MK_DEEP_D_LINE_G 58
#define DP_TOK_MK_DEEP_D_LINE_B 140
#define DP_TOK_MK_DEEP_D_LINE_A 255

#define DP_TOK_MK_DEEP_D_S1_R 255
#define DP_TOK_MK_DEEP_D_S1_G 255
#define DP_TOK_MK_DEEP_D_S1_B 255
#define DP_TOK_MK_DEEP_D_S1_A 255

#define DP_TOK_MK_DEEP_D_S2_R 191
#define DP_TOK_MK_DEEP_D_S2_G 230
#define DP_TOK_MK_DEEP_D_S2_B 255
#define DP_TOK_MK_DEEP_D_S2_A 255

#define DP_TOK_MK_DEEP_D_S3_R 143
#define DP_TOK_MK_DEEP_D_S3_G 209
#define DP_TOK_MK_DEEP_D_S3_B 255
#define DP_TOK_MK_DEEP_D_S3_A 255

/* Soft logo colour */
#define DP_TOK_MK_SOFT_B1_R 159
#define DP_TOK_MK_SOFT_B1_G 230
#define DP_TOK_MK_SOFT_B1_B 242
#define DP_TOK_MK_SOFT_B1_A 255

#define DP_TOK_MK_SOFT_B2_R 90
#define DP_TOK_MK_SOFT_B2_G 165
#define DP_TOK_MK_SOFT_B2_B 236
#define DP_TOK_MK_SOFT_B2_A 255

#define DP_TOK_MK_SOFT_B3_R 66
#define DP_TOK_MK_SOFT_B3_G 99
#define DP_TOK_MK_SOFT_B3_B 207
#define DP_TOK_MK_SOFT_B3_A 255

#define DP_TOK_MK_SOFT_W2_R 196
#define DP_TOK_MK_SOFT_W2_G 224
#define DP_TOK_MK_SOFT_W2_B 247
#define DP_TOK_MK_SOFT_W2_A 255

#define DP_TOK_MK_SOFT_LINE_R 60
#define DP_TOK_MK_SOFT_LINE_G 85
#define DP_TOK_MK_SOFT_LINE_B 196
#define DP_TOK_MK_SOFT_LINE_A 255

#define DP_TOK_MK_SOFT_EYE_R 31
#define DP_TOK_MK_SOFT_EYE_G 44
#define DP_TOK_MK_SOFT_EYE_B 128
#define DP_TOK_MK_SOFT_EYE_A 255

#define DP_TOK_MK_SOFT_S1_R 255
#define DP_TOK_MK_SOFT_S1_G 241
#define DP_TOK_MK_SOFT_S1_B 184
#define DP_TOK_MK_SOFT_S1_A 255

#define DP_TOK_MK_SOFT_S2_R 255
#define DP_TOK_MK_SOFT_S2_G 210
#define DP_TOK_MK_SOFT_S2_B 77
#define DP_TOK_MK_SOFT_S2_A 255

#define DP_TOK_MK_SOFT_S3_R 242
#define DP_TOK_MK_SOFT_S3_G 174
#define DP_TOK_MK_SOFT_S3_B 46
#define DP_TOK_MK_SOFT_S3_A 255

/* Lagoon logo colour */
#define DP_TOK_MK_LAGOON_B1_R 168
#define DP_TOK_MK_LAGOON_B1_G 245
#define DP_TOK_MK_LAGOON_B1_B 228
#define DP_TOK_MK_LAGOON_B1_A 255

#define DP_TOK_MK_LAGOON_B2_R 34
#define DP_TOK_MK_LAGOON_B2_G 191
#define DP_TOK_MK_LAGOON_B2_B 208
#define DP_TOK_MK_LAGOON_B2_A 255

#define DP_TOK_MK_LAGOON_B3_R 26
#define DP_TOK_MK_LAGOON_B3_G 95
#define DP_TOK_MK_LAGOON_B3_B 192
#define DP_TOK_MK_LAGOON_B3_A 255

#define DP_TOK_MK_LAGOON_W2_R 201
#define DP_TOK_MK_LAGOON_W2_G 243
#define DP_TOK_MK_LAGOON_W2_B 238
#define DP_TOK_MK_LAGOON_W2_A 255

#define DP_TOK_MK_LAGOON_LINE_R 14
#define DP_TOK_MK_LAGOON_LINE_G 111
#define DP_TOK_MK_LAGOON_LINE_B 146
#define DP_TOK_MK_LAGOON_LINE_A 255

#define DP_TOK_MK_LAGOON_EYE_R 11
#define DP_TOK_MK_LAGOON_EYE_G 58
#define DP_TOK_MK_LAGOON_EYE_B 92
#define DP_TOK_MK_LAGOON_EYE_A 255

#define DP_TOK_MK_LAGOON_S1_R 255
#define DP_TOK_MK_LAGOON_S1_G 241
#define DP_TOK_MK_LAGOON_S1_B 184
#define DP_TOK_MK_LAGOON_S1_A 255

#define DP_TOK_MK_LAGOON_S2_R 255
#define DP_TOK_MK_LAGOON_S2_G 210
#define DP_TOK_MK_LAGOON_S2_B 77
#define DP_TOK_MK_LAGOON_S2_A 255

#define DP_TOK_MK_LAGOON_S3_R 242
#define DP_TOK_MK_LAGOON_S3_G 174
#define DP_TOK_MK_LAGOON_S3_B 46
#define DP_TOK_MK_LAGOON_S3_A 255

/* ---- Launch transitions, delayed opening cover, and trophies ---- */

#define DP_TOK_NIGHT_R 5
#define DP_TOK_NIGHT_G 10
#define DP_TOK_NIGHT_B 36
#define DP_TOK_NIGHT_A 255

#define DP_TOK_FX_BLUE_R 31
#define DP_TOK_FX_BLUE_G 95
#define DP_TOK_FX_BLUE_B 208
#define DP_TOK_FX_BLUE_A 255

#define DP_TOK_FX_SKY_R 143
#define DP_TOK_FX_SKY_G 209
#define DP_TOK_FX_SKY_B 255
#define DP_TOK_FX_SKY_A 255

#define DP_TOK_COVER_SKY_HOVER_R 191
#define DP_TOK_COVER_SKY_HOVER_G 230
#define DP_TOK_COVER_SKY_HOVER_B 255
#define DP_TOK_COVER_SKY_HOVER_A 255

#define DP_TOK_COVER_ON_SKY_R 10
#define DP_TOK_COVER_ON_SKY_G 23
#define DP_TOK_COVER_ON_SKY_B 56
#define DP_TOK_COVER_ON_SKY_A 255

#define DP_TOK_TROPHY_GOLD_R 255
#define DP_TOK_TROPHY_GOLD_G 197
#define DP_TOK_TROPHY_GOLD_B 16
#define DP_TOK_TROPHY_GOLD_A 255

#define DP_TOK_TROPHY_SHADE_R 181
#define DP_TOK_TROPHY_SHADE_G 115
#define DP_TOK_TROPHY_SHADE_B 8
#define DP_TOK_TROPHY_SHADE_A 255

#define DP_TOK_TROPHY_LIGHT_R 255
#define DP_TOK_TROPHY_LIGHT_G 255
#define DP_TOK_TROPHY_LIGHT_B 165
#define DP_TOK_TROPHY_LIGHT_A 255

#define DP_TOK_TROPHY_LOCK_R 139
#define DP_TOK_TROPHY_LOCK_G 147
#define DP_TOK_TROPHY_LOCK_B 166
#define DP_TOK_TROPHY_LOCK_A 255

#define DP_TOK_TROPHY_LOCK_SHADE_R 93
#define DP_TOK_TROPHY_LOCK_SHADE_G 101
#define DP_TOK_TROPHY_LOCK_SHADE_B 120
#define DP_TOK_TROPHY_LOCK_SHADE_A 255

#define DP_TOK_TROPHY_LOCK_LIGHT_R 195
#define DP_TOK_TROPHY_LOCK_LIGHT_G 201
#define DP_TOK_TROPHY_LOCK_LIGHT_B 214
#define DP_TOK_TROPHY_LOCK_LIGHT_A 255

/* ---- C-only launcher UI tokens ---- */

/* Dark navy ink drawn on light sky (#8fd1ff) controls such as active segments and switches */
#define DP_TOK_ON_SKY DP_TOK_RGBA(DP_TOK_LIGHT_INK)

/* Dreamports pixel star palette (public/images/star.png) */
#define DP_TOK_STAR_EDGE_R 10
#define DP_TOK_STAR_EDGE_G 10
#define DP_TOK_STAR_EDGE_B 10
#define DP_TOK_STAR_EDGE_A 255

#define DP_TOK_STAR_GOLD_R 245
#define DP_TOK_STAR_GOLD_G 184
#define DP_TOK_STAR_GOLD_B 0
#define DP_TOK_STAR_GOLD_A 255

#define DP_TOK_STAR_LIGHT_R 255
#define DP_TOK_STAR_LIGHT_G 255
#define DP_TOK_STAR_LIGHT_B 255
#define DP_TOK_STAR_LIGHT_A 255

#define DP_TOK_STAR_SHADE_R 180
#define DP_TOK_STAR_SHADE_G 124
#define DP_TOK_STAR_SHADE_B 0
#define DP_TOK_STAR_SHADE_A 255

#define DP_TOK_STAR_EDGE DP_TOK_RGBA(DP_TOK_STAR_EDGE)
#define DP_TOK_STAR_GOLD DP_TOK_RGBA(DP_TOK_STAR_GOLD)
#define DP_TOK_STAR_LIGHT DP_TOK_RGBA(DP_TOK_STAR_LIGHT)
#define DP_TOK_STAR_SHADE DP_TOK_RGBA(DP_TOK_STAR_SHADE)

/* Focus outline geometry and touch target floor */
#define DP_TOK_FOCUS_THICK 2
#define DP_TOK_FOCUS_OFFSET 4
#define DP_TOK_FOCUS_OFFSET_TIGHT 2
#define DP_TOK_TOUCH_BTN_MIN_H 38

/* ---- Breakpoints, layout sizes, and spacing ---- */

#define DP_TOK_BP_COMPACT_W 315
#define DP_TOK_BP_TINY_W 387
#define DP_TOK_BP_NARROW_W 560
#define DP_TOK_BP_PHONE_W 640
#define DP_TOK_BP_LANDSCAPE_H 520
#define DP_TOK_BP_TALL_H 860

#define DP_TOK_TOP_BAR_H 56
#define DP_TOK_TOP_BAR_NARROW_H 50
#define DP_TOK_BOT_BAR_H 68
#define DP_TOK_BOT_BAR_NARROW_H 60

#define DP_TOK_CORNER_H 38
#define DP_TOK_CORNER_ICON_PX 15
#define DP_TOK_FRAME_PX 2
#define DP_TOK_KEYCAP_H 18
#define DP_TOK_KEYCAP_MIN_W 20
#define DP_TOK_SWITCH_W 32
#define DP_TOK_SWITCH_H 16
#define DP_TOK_SWITCH_KNOB_PX 12
#define DP_TOK_COL_MAX_W 760
#define DP_TOK_COL_PAD_X 24
#define DP_TOK_COL_PAD_NARROW_X 18
#define DP_TOK_COL_PAD_PHONE_X 16
#define DP_TOK_BAR_MARK_X 20
#define DP_TOK_ROW_PAD_X 16
#define DP_TOK_ROW_PAD_Y 14
#define DP_TOK_ROW_PAD_Y_TIGHT 10
#define DP_TOK_ROW_PAD_Y_COMPACT 8
#define DP_TOK_SECTION_GAP 16
#define DP_TOK_ITEM_GAP 12
#define DP_TOK_SHEET_PAD_X 24
#define DP_TOK_SHEET_PAD_NARROW_X 16
#define DP_TOK_SHEET_HEAD_H 60
#define DP_TOK_SHEET_HEAD_COMPACT_H 48
#define DP_TOK_SHEET_FOOT_H 48
#define DP_TOK_DOOR_COL_W 452
#define DP_TOK_DOOR_INNER_W 404
#define DP_TOK_BTN_H 48
#define DP_TOK_BO_BACK_H 46
#define DP_TOK_COVER_MARK_PX 64
#define DP_TOK_SETTINGS_MARK_PX 96
#define DP_TOK_BAR_MARK_PX 26

#define DP_TOK_CARD_MIN_W 120
#define DP_TOK_CARD_MAX_W 560
#define DP_TOK_CARD_W_DESKTOP_PCT 34
#define DP_TOK_CARD_W_PHONE_PCT 68
#define DP_TOK_CARD_ASPECT_NUM 5
#define DP_TOK_CARD_ASPECT_DEN 8
#define DP_TOK_CARD_BEZEL_PM 28
#define DP_TOK_CARD_BEZEL_MIN 4
#define DP_TOK_CARD_RISE_PM 20
#define DP_TOK_CARD_GAP_PM 30
#define DP_TOK_CARD_GAP_MIN 8
#define DP_TOK_CARD_ARM_PM 70
#define DP_TOK_CARD_ARM_MIN 12
#define DP_TOK_CARD_SIDE_PM 60
#define DP_TOK_CARD_SIDE_MIN 18
#define DP_TOK_CARD_NEXT_PM 50
#define DP_TOK_CARD_NEXT_MIN 14
#define DP_TOK_SLOT_NEIGHBOUR_PM 600
#define DP_TOK_STAGE_HEAD_H 28
#define DP_TOK_STAGE_CLEAR_H 110
#define DP_TOK_NP_NAME_LINE_H 18
#define DP_TOK_NP_DETAIL_LINE_H 14
#define DP_TOK_NP_GAP_BELOW_CURSOR 16

#define DP_TOK_LABEL_ROW_H 60
#define DP_TOK_LABEL_PLACE_W 240
#define DP_TOK_LABEL_SPEED_PX 6
#define DP_TOK_LABEL_ACTIVE_DAYS 30
#define DP_TOK_LABEL_SETTLE_MS 250
#define DP_TOK_LABEL_OPACITY_LIGHT_PM 320
#define DP_TOK_LABEL_OPACITY_DARK_PM 300

#define DP_TOK_FADE_PROSE_TOP_PX 26
#define DP_TOK_FADE_PROSE_BOT_PX 36
#define DP_TOK_FADE_TROPHIES_TOP_PX 20
#define DP_TOK_FADE_TROPHIES_BOT_PX 36

/* ---- Easing curve and motion durations (ms) ---- */

/* --glide: cubic-bezier(0.22, 1, 0.36, 1) */
#define DP_TOK_GLIDE_X1_PM 220
#define DP_TOK_GLIDE_Y1_PM 1000
#define DP_TOK_GLIDE_X2_PM 360
#define DP_TOK_GLIDE_Y2_PM 1000

#define DP_TOK_MS_ROW_GLIDE 420
#define DP_TOK_MS_CURSOR_GRAB 380
#define DP_TOK_MS_GLOW_WAIT 80
#define DP_TOK_MS_GLOW_FADE 450
#define DP_TOK_MS_BUMP 360
#define DP_TOK_MS_TAB_RING 400
#define DP_TOK_MS_PLATE_GLIDE 300
#define DP_TOK_MS_PLATE_TEXT 240
#define DP_TOK_MS_SWAP_OUT 170
#define DP_TOK_MS_SWAP_IN 450
#define DP_TOK_MS_SWAP_FADE 300
#define DP_TOK_MS_LIFT_FADE 300    /* .lift's opacity: a card brightening as it is chosen, dimming to 0.55 as it is left */
#define DP_TOK_MS_TAB_COLOUR 200   /* .tab's colour */
#define DP_TOK_MS_TAB_GONE 260     /* a tab going on out of sight as the ring wraps (tabGoesOn()) */
#define DP_TOK_MS_SHOULDER_PRESS 100 /* L and R going down 2 px as they are pressed (.shoulder's transform) */
#define DP_TOK_MS_SHOULDER_HELD 130  /* and how long a key that turned the ring keeps one down (press()) */

#define DP_TOK_MS_HERO_IN 560
#define DP_TOK_MS_HERO_OUT 380
#define DP_TOK_MS_VIEW_PART_IN 480
#define DP_TOK_MS_VIEW_PART_WAIT 60
#define DP_TOK_MS_VIEW_PART_OUT 160
#define DP_TOK_MS_VIEW_MENU_FADE 250
#define DP_TOK_MS_VIEW_MENU_FADE_CARD 300
#define DP_TOK_MS_VIEW_MENU_FADE_OVERLAY 200
#define DP_TOK_MS_VIEW_BAR_IN 240
#define DP_TOK_MS_VIEW_CALM_IN 160
#define DP_TOK_MS_VIEW_CALM_OUT 120
#define DP_TOK_MS_VIEW_CALM_ROW 60

#define DP_TOK_MS_SWITCH_KNOB 120
#define DP_TOK_MS_MARK_MORPH 760
#define DP_TOK_MS_MARK_COLOUR_FLOW 500
#define DP_TOK_MS_MARK_CALM_OUT 150
#define DP_TOK_MS_MARK_CALM_IN 140
#define DP_TOK_MS_EXTRA_PANEL 220
#define DP_TOK_MS_GATE_NUDGE 360
#define DP_TOK_MS_EMPTY_SHAKE 300
#define DP_TOK_MS_OTHERS_OPEN 520
#define DP_TOK_MS_OTHERS_CLOSE 320
#define DP_TOK_MS_OTHERS_BAR 760
#define DP_TOK_MS_OTHERS_BAR_WAIT 180
#define DP_TOK_MS_OTHERS_ROW_STAGGER 70

/* a game's progress moving to another language's numbers (progressOf() in the site's first launcher): each bar glides
   on cubic-bezier(.4, 0, .2, 1), the second this long after the first, and each number counts with its bar */
#define DP_TOK_MS_PROGRESS_GLIDE 700
#define DP_TOK_MS_PROGRESS_STAGGER 90
#define DP_TOK_PROGRESS_X1_PM 400
#define DP_TOK_PROGRESS_Y1_PM 0
#define DP_TOK_PROGRESS_X2_PM 200
#define DP_TOK_PROGRESS_Y2_PM 1000

/* a fold's triangle turning as it opens or shuts (.parts summary::before, .mk-earlier summary svg: rotate 0.2s ease;
   .mk-others > summary svg turns on --glide over DP_TOK_MS_VIEW_PART_IN) */
#define DP_TOK_MS_FOLD_TURN 200
#define DP_TOK_MS_COPY_ICON 150 /* the Make page's copy icon fading in and out (.mk-icon, linear) */
#define DP_TOK_MS_INSIDE_IN 300  /* Back and a system's name fading in as the system is entered (showInside()), ease */
#define DP_TOK_MS_INSIDE_OUT 170 /* and fading out as it is left, Back standing where it was */
#define DP_TOK_MS_CORNER_GLIDE 300 /* Settings and About gliding over for Back, cubic-bezier(.2,.9,.3,1) */
#define DP_TOK_MS_WAKE_WAIT 150 /* a game's screen waking a moment after the row settles on it (wakeRow()) */
#define DP_TOK_MS_SCAN 540      /* and the one pass of light down it as it does, cubic-bezier(.4,0,.3,1) (scan()) */
#define DP_TOK_MS_CORNER_HOVER 150 /* a corner button's colour as the pointer comes and goes (.corner's background) */

#define DP_TOK_MS_FX_PIXELS 460
#define DP_TOK_MS_FX_POWER_COVER 190
#define DP_TOK_MS_FX_POWER_REVEAL 520
#define DP_TOK_MS_FX_POWER_HIDE 420
#define DP_TOK_MS_FX_POWER_UNCOVER 260
#define DP_TOK_MS_FX_DIVE_LIFT 90
#define DP_TOK_MS_FX_DIVE_GLIDE 500
#define DP_TOK_MS_FX_DIVE_REVEAL 180
#define DP_TOK_MS_FX_DIVE_HIDE 140
#define DP_TOK_MS_FX_DIVE_LAND 180
#define DP_TOK_MS_FX_FADE 180

#define DP_TOK_MS_COVER_WAIT 700
#define DP_TOK_MS_COVER_FADE 300
#define DP_TOK_MS_COVER_DOT_STEP 300
#define DP_TOK_MS_COVER_BACK_WAIT 6000

#define DP_TOK_MS_LABELS_OUT 300
#define DP_TOK_MS_LABELS_IN 600
#define DP_TOK_MS_LABELS_BACK 110
#define DP_TOK_MS_LABELS_BACK_CALM 60

#endif /* DREAMPORTS_LAUNCHER_TOKENS_H */
