#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

if (( $# < 1 || $# > 2 )); then
  echo "Usage: $0 PREPARED_ISOLATED_WEST_DIR [m1|t1000|heltec-ble|heltec-wifi|heltec-acceptance|heltec-sx1262-p1|heltec-tx-lab]" >&2
  exit 2
fi
integration=$(cd -- "$(dirname -- "$0")" && pwd)
repo=$(realpath "$integration/../..")
west_dir=$(realpath -- "$1")
board_selection=${2:-all}
case "${ZP_DIAG_RING:-0}" in
  0) suffix= ;;
  1) suffix=-diag ;;
  *) echo "ZP_DIAG_RING must be 0 or 1" >&2; exit 2 ;;
esac
export ZP_SX1262_P1=0 ZP_SX1262_TX_LAB=0
if [[ "$board_selection" == heltec-acceptance || "$board_selection" == heltec-sx1262-p1 ||
      "$board_selection" == heltec-tx-lab ]]; then
  export ZP_DIAG_RING=1 ZP_RX_ACCEPTANCE=1
  suffix=-acceptance
  if [[ "$board_selection" == heltec-sx1262-p1 ]]; then
    export ZP_SX1262_P1=1
    suffix=
  elif [[ "$board_selection" == heltec-tx-lab ]]; then
    export ZP_SX1262_TX_LAB=1
    suffix=
  fi
else
  export ZP_RX_ACCEPTANCE=0
fi
case "$board_selection" in
  all|m1|t1000|heltec-ble|heltec-wifi|heltec-acceptance|heltec-sx1262-p1|heltec-tx-lab) ;;
  *) exit 2 ;;
esac
# A scratch copy is explicitly marked by prepare-candidates.sh. Never patch
# another workspace, even if it happens to contain the same pinned revision.
if [[ ! -f "$west_dir/.zephpacket-offline-candidate" ||
      "$(<"$west_dir/.zephpacket-offline-candidate")" != "$west_dir" ]]; then
  echo "Use a scratch West workspace prepared with prepare-candidates.sh" >&2
  exit 2
fi
cd "$west_dir"
# The hardware patch replaces parts of the passive patch. Check the last
# patch first so repeated builds do not try to reapply overlapping hunks.
if ! git apply --check -R --directory=zephcore "$integration/hardware/acceptance.patch" 2>/dev/null; then
  if ! git apply --check -R --directory=zephcore "$integration/hardware/zink.patch" 2>/dev/null; then
    if ! git apply --check -R --directory=zephcore "$integration/zinkcore.patch" 2>/dev/null; then
      git apply --directory=zephcore "$integration/zinkcore.patch"
    fi
    git apply --directory=zephcore "$integration/hardware/zink.patch"
  fi
  git apply --directory=zephcore "$integration/hardware/acceptance.patch"
fi
mkdir -p zephcore/patches/zephyr-new/include/zephyr/zephpacket
cad_header=zephcore/patches/zephyr-new/include/zephyr/zephpacket/cad.h
cmp -s "$integration/hardware/cad.h" "$cad_header" || cp "$integration/hardware/cad.h" "$cad_header"
p1_header=zephcore/patches/zephyr-new/include/zephyr/zephpacket/sx1262_p1.h
cmp -s "$integration/hardware/sx1262_p1.h" "$p1_header" || cp "$integration/hardware/sx1262_p1.h" "$p1_header"
spim_header=zephcore/patches/zephyr-new/include/zephyr/zephpacket/spim_nss.h
cmp -s "$integration/hardware/spim_nss.h" "$spim_header" || cp "$integration/hardware/spim_nss.h" "$spim_header"
lab_patch=zephcore/patches/zephyr/9999-zephpacket-zzzz-sx1262-tx-lab.patch
if [[ "$ZP_SX1262_TX_LAB" == 1 ]]; then
  lab_overlay="$integration/hardware/sx1262_tx_lab_overlay.patch"
  if ! git apply --check -R --directory=zephcore "$lab_overlay" 2>/dev/null; then
    git apply --directory=zephcore "$lab_overlay"
  fi
  cp "$integration/hardware/sx1262_tx_lab.h" zephcore/patches/zephyr-new/include/zephyr/zephpacket/
  cp "$integration/hardware/sx1262_tx_lab.patch" "$lab_patch"
elif [[ -e "$lab_patch" ]]; then
  echo "Build the passive candidate in a separate West workspace" >&2
  exit 2
fi
hw_patch=zephcore/patches/zephyr/9999-zephpacket-zz-hardware.patch
if [[ -f "$hw_patch" ]]; then
  cmp "$integration/hardware/zephyr.patch" "$hw_patch"
else
  cp "$integration/hardware/zephyr.patch" "$hw_patch"
fi
spim_patch=zephcore/patches/zephyr/9999-zephpacket-zzz-nrfx-spim-timeout.patch
if [[ -f "$spim_patch" ]]; then
  cmp "$integration/hardware/nrfx-spim-timeout.patch" "$spim_patch"
else
  cp "$integration/hardware/nrfx-spim-timeout.patch" "$spim_patch"
fi
sx_patch=zephcore/patches/zephyr/9999-zephpacket-offline.patch
if [[ -f "$sx_patch" ]]; then
  cmp "$integration/zephyr.patch" "$sx_patch"
else
  cp "$integration/zephyr.patch" "$sx_patch"
  cat >>zephcore/CMakeLists.txt <<'CMAKE'

set(ZP_CANDIDATE_CMAKE "$ENV{ZP_CANDIDATE_CMAKE}" CACHE FILEPATH "ZephPacket offline integration")
set(ZP_PROFILE "$ENV{ZP_CANDIDATE_PROFILE}" CACHE STRING "ZephPacket offline profile")
include("${ZP_CANDIDATE_CMAKE}")
CMAKE
fi

export ZP_CANDIDATE_CMAKE="$integration/candidate.cmake"
export PYTHONDONTWRITEBYTECODE=1 CCACHE_DISABLE=1
export ZEPHYR_TOOLCHAIN_VARIANT=zephyr
export CMAKE_BUILD_PARALLEL_LEVEL=${CMAKE_BUILD_PARALLEL_LEVEL:-3}
boards=(m1 t1000 heltec-ble heltec-wifi)
if [[ "$board_selection" != all ]]; then
  boards=("$board_selection")
fi
for name in "${boards[@]}"; do
  profiles=(meshcore dual)
  args=()
  case "$name" in
    m1) board=thinknode_m1 ;;
    t1000) board=t1000_e ;;
    heltec-ble|heltec-wifi|heltec-acceptance|heltec-sx1262-p1|heltec-tx-lab)
      board=heltec_wifi_lora32_v3/esp32s3/procpu
      args+=(--sysbuild)
      conf="$repo/docs/baseline/heltec-v3/ble/wifi_companion.conf"
      if [[ "$name" == heltec-wifi ]]; then
        conf="$repo/docs/baseline/heltec-v3/wifi/wifi-only.conf"
      elif [[ "$ZP_RX_ACCEPTANCE" == 1 ]]; then
        profiles=(dual)
        conf+=";$integration/hardware/heltec-acceptance.conf"
      fi
      args+=(-- "-DEXTRA_CONF_FILE=$conf")
      ;;
  esac
  for profile in "${profiles[@]}"; do
    build="zp-${name%-acceptance}-$profile$suffix"
    ZP_CANDIDATE_PROFILE="$profile" west build -p always -b "$board" -d "$build" zephcore "${args[@]}" \
      >"$build.log" 2>&1 || { tail -60 "$build.log" >&2; exit 1; }
    echo "$build passed"
  done
done
