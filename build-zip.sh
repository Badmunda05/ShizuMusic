#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
archive=${1:-${CPPGRAM_ZIP:-../cppgram-2.0.0-source.zip}}
[[ -r "$archive" ]] || { echo "Provide the path to cppgram-2.0.0-source.zip" >&2; exit 1; }
expected=133429f3474ecd90e2fec0961a3613a0b6fe1ba363bba2e03f73683f1f381f33
actual=$(sha256sum < "$archive")
[[ ${actual%% *} == "$expected" ]] || { echo 'Unexpected CppGram archive checksum' >&2; exit 1; }
mkdir -p vendor
if [[ ! -d vendor/cppgram-2.0.0 ]]; then
    tmp=$(mktemp -d vendor/unpack.XXXXXXXX)
    trap 'rm -rf "$tmp"' EXIT
    unzip -q "$archive" -d "$tmp"
    mv "$tmp/cppgram-2.0.0" vendor/
fi
CPPGRAM_DIR="$PWD/vendor/cppgram-2.0.0" bash build.sh
