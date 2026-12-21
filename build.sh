#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
base=$PWD
ntg=${NTG_DIR:-"$base/vendor/ntgcalls"}
if [[ -z ${NTG_DIR:-} ]]; then
 case "$(uname -m)" in
 x86_64) arch=x86_64; sum=6e5904109dfe1cf95bf25f11bd0cbb20c4ecb16666ea60a65fe01e4ce6405ab4;;
 aarch64|arm64) arch=arm64; sum=fc7646432c9bb3093db7ffd17cd4039a3f199eb6fe89bda90d8b3f96e8d78062;;
 *) echo 'Unsupported architecture' >&2; exit 1;;
 esac
 mkdir -p "$ntg"
 archive="$ntg/$arch.zip"
 if ! echo "$sum  $archive" | sha256sum -c --status - 2>/dev/null; then
   curl -fsSL --retry 3 "https://github.com/pytgcalls/ntgcalls/releases/download/v2.1.0/ntgcalls.linux-$arch-shared_libs.zip" -o "$archive"
 fi
 echo "$sum  $archive" | sha256sum -c -
 unzip -qo "$archive" -d "$ntg"
fi
cmake -S . -B build -G Ninja -DCPPGRAM_DIR="${CPPGRAM_DIR:-$base/vendor/cppgram}" -DNTG_DIR="$ntg" -DCMAKE_BUILD_TYPE=MinSizeRel -DSHIZU_MONGO="${SHIZU_MONGO:-ON}" -DSHIZU_OFFLINE_ONLY="${SHIZU_OFFLINE_ONLY:-OFF}"
cmake --build build -j "${JOBS:-1}"
ctest --test-dir build --output-on-failure
