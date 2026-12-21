#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
if [[ -f .env ]]; then
    set -a
    source ./.env
    set +a
fi
: "${BOT_TOKEN:?Set BOT_TOKEN}" "${OWNER_ID:?Set OWNER_ID}" "${API_ID:?Set API_ID}" "${API_HASH:?Set API_HASH}"
[[ -n ${STRING_SESSION:-} || -n ${CPPGRAM_SESSION:-} ]] || { echo 'Provide an existing CppGram assistant session' >&2; exit 1; }
exec ./build/shizumusic
