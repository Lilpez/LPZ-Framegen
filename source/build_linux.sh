#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds lpz_framegen.elf on Linux with ps5-payload-dev/sdk (tested with v0.50 and clang/lld/llvm 18).
#   PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk source/build_linux.sh [1003|1002] [output.elf]
# 1003 = GTA VI 01.003.001 (default), 1002 = 01.002.001. The flags are the ones of the official v2.0 ELF, recovered by comparing its
# symbols and strings. NO_LSFG: lsfg/lsfg_pipe_*.h is not in the public sources (Lossless comes from the player's own lossless.pack).
set -euo pipefail
G=${1:-1003}; HERE=$(cd "$(dirname "$0")" && pwd); OUT=$(realpath -m "${2:-$HERE/../install/payload/lpz_framegen.elf}")
S=${PS5_PAYLOAD_SDK:?set PS5_PAYLOAD_SDK to your ps5-payload-sdk folder}
export PS5_PAYLOAD_SDK=$S LLVM_CONFIG=${LLVM_CONFIG:-$(command -v llvm-config-18 || command -v llvm-config)}
VER=${LPZ_VERSION:-v2.0-$G}
CF=(-fno-stack-protector -fno-plt -femulated-tls -Wall -O2 "-DLPZ_GAME=$G" "-DLPZ_VERSION=\"$VER\"")
LIBS=(-lkernel_web -lSceLibcInternal -lSceNet -lSceNotification)
# build time shown by LPZ = commit time, so the same commit always gives the same file (only when source/ has no uncommitted changes)
if [ -z "${SOURCE_DATE_EPOCH:-}" ] && [ -z "$(git -C "$HERE" status --porcelain -- . 2>&1)" ]; then
  export SOURCE_DATE_EPOCH=$(git -C "$HERE" log -1 --format=%ct)
fi
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
# address tables -> generated files (both versions; the result is committed, this keeps it in step with shared/game_build.h)
export PYTHONDONTWRITEBYTECODE=1
python3 "$HERE/boot3/mkcave3.py"
python3 "$HERE/tools/port_blobs.py"
(cd "$HERE/boot3"  && "$S/bin/prospero-clang" "${CF[@]}" -DFOUR_BUF -DLPZ_LATENCY_TEST -o "$T/boot3.elf" main.c "${LIBS[@]}" -lSceRegMgr) & A=$!
(cd "$HERE/mihawk" && "$S/bin/prospero-clang" "${CF[@]}" -DMODE=2 -DAUTO -DFOUR_BUF -DLPZ_LATENCY_TEST -DLPZ_MIDPROF -DNO_LSFG -o "$T/mihawk.elf" main.c weights.c "${LIBS[@]}") & B=$!
wait $A; wait $B
(cd "$HERE/auto" && "$S/bin/prospero-clang" "${CF[@]}" "-DBOOT3_ELF=$T/boot3.elf" "-DMIHAWK_ELF=$T/mihawk.elf" -o "$T/lpz.elf" main.c "${LIBS[@]}")
mkdir -p "$(dirname "$OUT")"; mv "$T/lpz.elf" "$OUT"; chmod 755 "$OUT"
echo "$OUT ($VER)"; sha256sum "$OUT"
