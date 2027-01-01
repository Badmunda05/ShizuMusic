#!/usr/bin/env bash
# Download an already linked application. Never start a compiler or overwrite .env.
set -euo pipefail
cd "$(dirname "$0")"
release=cpp-linux-r2
if [[ ${PREFIX:-} == */com.termux/* ]]; then
  [[ $(uname -m) == aarch64 ]] || { echo 'Termux voice support requires ARM64.' >&2; exit 2; }
  if ! command -v proot-distro >/dev/null; then pkg install -y proot-distro; fi
  if ! proot-distro login shizu -- true >/dev/null 2>&1; then
    proot-distro install debian:13 --name shizu
  fi
  proot-distro login shizu -- mkdir -p /opt/shizu
  proot-distro login shizu --bind "$PWD:/opt/shizu" -- env -u PREFIX bash -ec '
    cd /opt/shizu
    if [[ ! -f .prebuilt/termux-debian ]]; then
      apt-get update
      DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends ca-certificates curl unzip libstdc++6 libcurl4t64 libsqlite3-0 libsodium23 libmongoc-1.0-0t64 ffmpeg yt-dlp speedtest-cli
    fi
    bash setup.sh
    touch .prebuilt/termux-debian'
  exit
fi
case $(uname -m) in
  x86_64) arch=x64; ntg=x86_64; sum=6e5904109dfe1cf95bf25f11bd0cbb20c4ecb16666ea60a65fe01e4ce6405ab4 ;;
  aarch64|arm64) arch=arm64; ntg=arm64; sum=fc7646432c9bb3093db7ffd17cd4039a3f199eb6fe89bda90d8b3f96e8d78062 ;;
  *) echo 'Expected Linux x64 or ARM64.' >&2; exit 2 ;;
esac
libc=$(getconf GNU_LIBC_VERSION 2>/dev/null || :)
[[ $(uname -s) == Linux && $libc =~ ^glibc\ 2\.([0-9]+)$ && ${BASH_REMATCH[1]} -ge 39 ]] ||
  { echo 'Requires Linux glibc 2.39+ (Debian 13 / Ubuntu 24.04).' >&2; exit 2; }
file="shizumusic-linux-$arch.tar.gz"
url="https://github.com/Badmunda05/ShizuMusic/releases/download/$release"
mkdir -p .prebuilt data downloads
tmp=$(mktemp -d "$PWD/.prebuilt/stage.XXXXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
fetch() {
  curl --proto '=https' --proto-redir '=https' -fsSL --retry 2 --connect-timeout 15 "$1" -o "$2"
}
for part in "$file.sha256" "$file"; do
  if [[ -n ${SHIZU_PACKAGE_DIR:-} ]]; then
    cp -- "$SHIZU_PACKAGE_DIR/$part" "$tmp/$part"
  else
    fetch "$url/$part" "$tmp/$part" || {
      echo "Cannot fetch $release/$part. Check Releases. No source build was started." >&2; exit 1; }
  fi
done
read -r hash _ < "$tmp/$file.sha256"
[[ $hash =~ ^[0-9a-f]{64}$ ]]
echo "$hash  $tmp/$file" | sha256sum -c -
mkdir -p "$tmp/app/lib"
tar xzf "$tmp/$file" -C "$tmp/app"
[[ $(cat "$tmp/app/PLATFORM") == linux-$arch && $(cat "$tmp/app/RELEASE") == "$release" ]]
test -x "$tmp/app/shizumusic"
if [[ ${1:-} == --heroku ]]; then
  # The buildpack already verified NTGCALLS_SHA256 and adds this location to the slug.
  cp -L .heroku/cpp/ntgcalls/lib/libntgcalls.so "$tmp/app/lib/"
else
  zip="vendor/ntgcalls/$ntg.zip"
  if ! echo "$sum  $zip" | sha256sum -c --status 2>/dev/null; then
    zip="$tmp/ntg.zip"
    fetch "https://github.com/pytgcalls/ntgcalls/releases/download/v2.1.0/ntgcalls.linux-$ntg-shared_libs.zip" "$zip"
  fi
  echo "$sum  $zip" | sha256sum -c -
  unzip -p "$zip" lib/libntgcalls.so > "$tmp/app/lib/libntgcalls.so"
fi
ldd "$tmp/app/shizumusic" > "$tmp/deps" 2>&1 || { cat "$tmp/deps"; exit 1; }
if grep -q 'not found' "$tmp/deps"; then cat "$tmp/deps"; echo 'Install runtime packages in README.' >&2; exit 1; fi
"$tmp/app/shizumusic" --version
if [[ ${1:-} == --heroku ]]; then
  mkdir -p "${2:?CMake binary directory}"
  cp "$tmp/app/shizumusic" "$2/shizumusic"
  cp -R "$tmp/app/licenses" .
else
  name="$release-${hash:0:16}"
  if [[ ! -d .prebuilt/$name ]]; then mv -T "$tmp/app" ".prebuilt/$name"; fi
  ln -s "$name" "$tmp/current"
  mv -Tf "$tmp/current" .prebuilt/current
  if [[ ! -e .env ]]; then (umask 077; cp -n config.example .env); fi
  echo "Prebuilt ShizuMusic installed. Configure .env and run bash run.sh"
fi
