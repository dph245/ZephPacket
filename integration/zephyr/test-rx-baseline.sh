#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

if (( $# != 1 )); then
  echo "Usage: $0 ZINKCORE_GIT_CHECKOUT" >&2
  exit 2
fi
suite=$(cd -- "$(dirname -- "$0")/baseline-tests" && pwd)
scratch=$(mktemp -d "${TMPDIR:-/tmp}/zephpacket-rx-replay.XXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
git -C "$1" archive 015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4 | tar -xf - -C "$scratch"
printf '\ninclude([==[%s/CMakeLists.txt]==])\n' "$suite" >>"$scratch/tests/CMakeLists.txt"
CMAKE_BUILD_PARALLEL_LEVEL=${CMAKE_BUILD_PARALLEL_LEVEL:-3} \
  python3 "$scratch/tests/run.py" run
