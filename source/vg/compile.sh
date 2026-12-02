#!/bin/bash
# LPZ Framegen - compila os shaders da frame gen com os vetores do jogo (gfx1030 wave32, RADV sem GPU)
set -e
cd "$(dirname "$0")"
export RADV_PERFTEST=cswave32 RADV_FORCE_FAMILY=navi21
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/radeon_icd.json
# Mesa >= 25 dropped RADV_FORCE_FAMILY: fake a NAVI21 with the AMD no-op DRM shim (package mesa-drm-shim)
SHIM=${AMDGPU_SHIM:-/usr/lib/x86_64-linux-gnu/libamdgpu_noop_drm_shim.so}
[ -f "$SHIM" ] && { export LD_PRELOAD="$SHIM" AMDGPU_GPU_ID=NAVI21; unset RADV_FORCE_FAMILY; }
mkdir -p out
c() { # nome spv bindings push spec
  RADV_DEBUG=shaders MESA_SHADER_CACHE_DISABLE=true python3 ../shaders/radvc.py $2 $3 $4 "$5" > out/$1.txt 2>&1
  python3 ../shaders/disasm2bin.py out/$1.txt out/$1.bin > /dev/null
  RADVC_CACHE=out/$1.cache python3 ../shaders/radvc.py $2 $3 $4 "$5" > /dev/null 2>&1
  printf "%-14s %6s bytes  scratch=%s lds=%s\n" $1 $(stat -c %s out/$1.bin) $(grep -c 'scratch_' out/$1.txt) $(grep -c ' ds_' out/$1.txt)
  python3 ../shaders/stats.py out/$1.txt || true   # registers, waves, texture reads (warns above 80 VGPRs)
}
# the v1.2 Guard chain (no projection passes): clear, ext, the 8x8 block mask (3 passes), Guard, motion blur, savedp.
# Bindings and push size as in source/lsfg/mklsfg.py EXTRA.
for X in vg_clear vg_ext vg_maska vg_maskb vg_maskc vg_guard vg_guard_vf vg_blur vg_savedp; do glslangValidator -V --target-env vulkan1.1 $X.comp -o out/$X.spv > /dev/null || { glslangValidator -V --target-env vulkan1.1 $X.comp -o out/$X.spv; exit 1; }; done
c vg_clear   out/vg_clear.spv   7,7,7 8 ""
c vg_ext     out/vg_ext.spv     2,2,2,2,7 8 ""
c vg_maska   out/vg_maska.spv   0,2,2,2,7,7 8 ""
c vg_maskb   out/vg_maskb.spv   7 8 ""
c vg_maskc   out/vg_maskc.spv   7 8 ""
c vg_guard   out/vg_guard.spv   0,2,2,2,2,2,2,7,7,3,7 8 ""
c vg_guard_vf out/vg_guard_vf.spv 0,2,2,2,2,2,2,7,7,3,7 8 ""   # Sharp (option bit 64): its own kernel
c vg_blur    out/vg_blur.spv    2,2,7,7,3,2 8 ""
c vg_savedp  out/vg_savedp.spv  2,3 8 ""
rm -f out/*.spv   # only the .bin/.cache/.txt are used (and committed)
