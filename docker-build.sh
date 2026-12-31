#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
asset=cppgram-2.0.0-20261231-source.zip
archive=${1:-${CPPGRAM_ZIP:-}}
if [[ -z "$archive" ]]; then
    archive="vendor/$asset"
    if [[ ! -f "$archive" ]]; then archive="../$asset"; fi
fi
[[ -f "$archive" ]] || { echo "Pass a path to $asset" >&2; exit 1; }
umask 077
parts=$(mktemp -d)
trap 'rm -rf "$parts"' EXIT
# Four mounts for this release. BuildKit limits each secret to 500 KiB.
split -b 409600 -d -a 1 -- "$archive" "$parts/sdk"
[[ -s "$parts/sdk3" && ! -e "$parts/sdk4" ]] || { echo "Unexpected size for $asset" >&2; exit 1; }
args=()
for i in 0 1 2 3; do
    args+=(--secret "id=sdk$i,src=$parts/sdk$i")
done
# Secret contents alone do not invalidate the BuildKit cache.
digest=$(cat "$parts"/sdk{0,1,2,3} | sha256sum)
docker buildx build --load --platform linux/amd64 --progress=plain \
    --build-arg "JOBS=${JOBS:-1}" --build-arg "SDK_SHA256=${digest%% *}" \
    "${args[@]}" -t shizumusic:latest .
