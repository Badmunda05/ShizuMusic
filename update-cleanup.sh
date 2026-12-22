#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
test -f build/CMakeCache.txt || { echo 'Extract in the existing ShizuMusic-master directory.' >&2; exit 1; }
grep -Fq '[cleanup v8]' src/main.cpp || { echo 'Incomplete v8 patch.' >&2; exit 1; }
# ZIP timestamps can predate the previous local object files.
touch src/main.cpp src/music.hpp src/commands.cpp tests/test.cpp
cmake --build build -j "${JOBS:-2}" --target shizumusic shizu_test ntg_smoke
ctest --test-dir build --output-on-failure
LC_ALL=C grep -aFq '[cleanup v8]' build/shizumusic || { echo 'Old executable detected.' >&2; exit 1; }
echo 'Cleanup v8 verified. Starting ShizuMusic.'
exec bash run.sh
