#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Create a new West tree using the local Baseline 0A cache and its checked
# module and blob inventories. All source repositories are read-only.
set -euo pipefail

if (( $# != 2 )); then
  echo "Usage: $0 ZINKCORE_GIT_CHECKOUT BASELINE_0A_WEST_DIR" >&2
  exit 2
fi
zinkcore=$(realpath -- "$1")
baseline=$(realpath -- "$2")
root=$(mktemp -d "${TMPDIR:-/tmp}/zephpacket-candidates.XXXXXX")
echo "$root"
git -C "$zinkcore" archive 015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4 | tar -xf - -C "$root"
mkdir "$root/.west"
cp "$baseline/.west/config" "$root/.west/config"

# zinkcore-west-resolved.yml supplies the immutable module revisions. Use
# the cache's filesystem locations and verify each cached HEAD against them.
integration=$(cd -- "$(dirname -- "$0")" && pwd)
manifest="$integration/../../docs/baseline/zinkcore-west-resolved.yml"
python3 - "$manifest" "$baseline/modules-used.tsv" <<'PY' >"$root/module-pins.tsv"
import sys
import yaml

with open(sys.argv[1]) as manifest_file:
    pins = {project['name']: (project.get('path', project['name']), project['revision'])
            for project in yaml.safe_load(manifest_file)['manifest']['projects']}
with open(sys.argv[2]) as cache:
    for row in cache:
        name, path, revision = row.rstrip('\n').split('|')
        if pins[name] != (path, revision):
            raise SystemExit(f'Unexpected module pin: {name}')
        print(row.rstrip('\n'))
PY
while IFS='|' read -r name path rev; do
  mkdir -p "$root/$(dirname "$path")"
  git -c init.defaultBranch=main clone -q --shared --no-checkout "$baseline/$path" "$root/$path"
  git -C "$root/$path" checkout -q --detach "$rev"
  git -C "$root/$path" branch -f manifest-rev "$rev"
done <"$root/module-pins.tsv"
(
  cd "$baseline"
  sha256sum --quiet -c espressif-blobs.sha256
  while read -r digest file; do
    cp --parents -- "$file" "$root"
  done <espressif-blobs.sha256
)
printf '%s\n' "$root" >"$root/.zephpacket-offline-candidate"
