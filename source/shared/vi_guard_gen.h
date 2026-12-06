/* GENERADO por tools/gen_vi_guard.py desde ref/VI-Patch - no editar */
/* (0038) trazido do Kuri - LPZ (github.com/kuribox/LPZ-kuri, GPL-3.0-or-later), sem mudanca */
#pragma once
struct vi_grp { const char *name; unsigned char def, hard; };
static const struct vi_grp VI_GRPS[] = {
  {"1080p", 0, 0},
  {"120 Hz", 1, 0},
  {"40 FPS", 0, 0},
  {"60 FPS", 1, 0},
  {"720p", 0, 1},
  {"Close game fix", 0, 0},
  {"Custom radio", 0, 0},
  {"FOV", 1, 0},
  {"First person", 0, 0},
  {"Freecam", 0, 0},
  {"Gyro aim", 0, 0},
  {"Mandy replaces Lucia", 0, 0},
  {"No Bloom", 0, 0},
  {"No Camera Shake", 0, 0},
  {"No Dark Edges", 0, 0},
  {"No Motion Blur", 0, 0},
  {"No Vignette", 0, 0},
  {"No clothing", 0, 0},
  {"No depth of field", 0, 0},
  {"No lens flare", 0, 0},
  {"PS5 preset on PS5 Pro with PSSR", 0, 0},
  {"PS5 preset on PS5 Pro with TAA", 0, 0},
  {"Skip intro logos", 0, 0},
  {"Ultrawide 21:9", 0, 0},
  {"Ultrawide 32:9", 0, 0},
  {"Uncensored", 0, 0},
  {"Unlock hidden settings", 1, 0},
  {"Vicky replaces Lucia", 0, 0},
  {"Weather fix", 1, 0},
  {"Weather fix Classic", 0, 0},
};
#define VI_NGRPS (sizeof VI_GRPS / sizeof VI_GRPS[0])
