#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
asset=cppgram-2.0.0-20261231-source.zip
expected=9b529d8808da292cf8f2d1c1cd469149a324b19ec9cb4a2876ca5cb541862230
archive=${1:-${CPPGRAM_ZIP:-}}
mkdir -p vendor
tmp=$(mktemp -d vendor/unpack.XXXXXXXX)
trap 'rm -rf "$tmp"' EXIT
verify() {
    local actual
    actual=$(sha256sum < "$1")
    [[ ${actual%% *} == "$expected" ]] || {
        echo "Unexpected CppGram checksum. Use $asset from v2.0.0." >&2
        exit 1
    }
}
if [[ -z "$archive" ]]; then
    archive="../$asset"
    if [[ ! -f "$archive" ]]; then
        archive="vendor/$asset"
        if [[ ! -f "$archive" ]]; then
            command -v gh >/dev/null || { echo "Provide $asset or install and sign in to GitHub CLI." >&2; exit 1; }
            gh release download v2.0.0 --repo Badmunda05/cppgram --pattern "$asset" --dir "$tmp"
            verify "$tmp/$asset"
            mv "$tmp/$asset" "$archive"
        fi
    fi
fi
[[ -r "$archive" ]] || { echo "Cannot read $archive" >&2; exit 1; }
verify "$archive"
# The original and updated ZIPs both extract to cppgram-2.0.0.
sdk="vendor/cppgram-2.0.0-${expected:0:12}"
if [[ ! -d "$sdk" ]]; then
    unzip -q "$archive" -d "$tmp"
    mv -T "$tmp/cppgram-2.0.0" "$sdk"
fi
CPPGRAM_DIR="$PWD/$sdk" bash build.sh
