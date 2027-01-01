# 🎵 ShizuMusic

<div align="center">

<img src="https://files.catbox.moe/f084wg.png" alt="ShizuMusic" width="100%">

**Play music and video in Telegram group voice chats with ShizuMusic for C++20.**

[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white)](CMakeLists.txt)
[![CppGram](https://img.shields.io/badge/CppGram-2.0.0-0088CC?style=flat-square)](https://github.com/Badmunda05/cppgram)
[![NTgCalls](https://img.shields.io/badge/NTgCalls-2.1.0-6A5ACD?style=flat-square)](https://github.com/pytgcalls/ntgcalls)
[![License](https://img.shields.io/badge/License-MIT-green?style=flat-square)](LICENSE)

[Setup](#setup) · [Deploy](#deploy) · [Commands](#commands) · [Support](#support) · [Python edition](https://github.com/Badmunda05/ShizuMusic/tree/Bad)

</div>

---

## ✨ Features

- 🎧 **Voice chats** • Stream audio with `/play` or video with `/vplay`. CppGram handles Telegram updates and calls, NTgCalls handles WebRTC, and FFmpeg prepares the media.
- 🎛️ **Live player** • Pause, skip, seek or switch thumbnails from the player. The progress indicator refreshes every 15 seconds during polling.
- 🔁 **AutoPlay** • Choose a language and mood. Songs added by listeners take priority over recommendations.
- 📚 **Playlists** • Save tracks and play them again. Use local storage or MongoDB.
- 🌐 **Languages** • English, Hindi and Punjabi are included. Some status messages remain in English.

<details>
<summary><strong>Rich messages and AutoPlay settings</strong></summary>

Set `RICH_MESSAGES=true` for editable panels and `CUSTOM_EMOJI=true` for custom emoji. If Telegram rejects the format, the bot retries without premium icons, then without the image, then with a standard keyboard. Set `RICH_MESSAGES=false` for plain messages.

```text
/autoplay on
/autoplay language punjabi
/autoplay mood party
```

The bot buffers up to five recommendations per active room, excludes the last 80 video IDs and gives manually queued tracks priority. One background media download runs at a time. Recommendations use AUTOPLAY_API_URL first when the key is set. Language and mood guide the yt-dlp fallback search. Active queues, recommendation buffers and history reset when the room closes.

</details>

<a id="setup"></a>

## 🔑 Setup

Use `master` for C++ and [`Bad`](https://github.com/Badmunda05/ShizuMusic/tree/Bad) for Python. Stop any other bot using the same token before starting this one.

| Setting | What to provide |
| --- | --- |
| `BOT_TOKEN` | A token from [@BotFather](https://t.me/BotFather) |
| `OWNER_ID` | Your numeric Telegram user ID |
| `API_ID`, `API_HASH` | Telegram app credentials for the assistant |
| `STRING_SESSION` | A signed-in **CppGram** user session. Pyrogram strings are incompatible. |

The bot receives commands and the assistant joins calls. On Linux you can use `CPPGRAM_SESSION` instead, pointing to an existing session file owned by the process user with mode `600`. If both are set, the string takes precedence.

> [!IMPORTANT]
> Keep tokens, API keys, database URLs and sessions private. Use your host’s environment settings or a local `.env` based on [config.example](config.example). The native launcher reads shell assignments, so single-quote values containing punctuation.

### ⚡ Shizu YT API

For API downloads, get a key from [@ShizuApiBot](https://t.me/ShizuApiBot) and set these values in your environment. The bot uses yt-dlp for search and fallback downloads.

```dotenv
API_URL=https://api.shizu.live
API_KEY=YOUR_SHIZU_API_KEY
```

<details>
<summary><strong>Optional environment variables</strong></summary>

| Variable | Purpose |
| --- | --- |
| `AUTOPLAY_API_URL`, `AUTOPLAY_API_KEY` | Related-track provider |
| `USE_COOKIES` | Set to `true` to use a local `cookies/youtube.txt` |
| `MONGO_DB_URL` | MongoDB connection URI. Leave blank to use `data/state.json` |
| `MONGO_LAYOUT` | `python` for the original collections or `snapshot` for older C++ deployments |
| `RICH_MESSAGES`, `CUSTOM_EMOJI` | Enable rich panels and custom emoji independently |
| `BOT_NAME`, `OWNER_USER` | Bot display name and public owner username |
| `SUPPORT_GROUP`, `UPDATES_CHANNEL` | Telegram community links |
| `PORT` | HTTP health endpoint port, default `10000` |
| `RENDER_BASE_URL` | Optional public HTTPS address of your Render service |

</details>

<details>
<summary><strong>Moving from Python or an older C++ deployment</strong></summary>

Back up MongoDB and stop the previous instance first. Use a **separate test database server** for your first run. The database name is ShizuMusic. The native bot reads settings on startup and writes changes directly to the selected layout. Do not run two writers against the same records.

- **Python collections** are the default with MongoDB. Supported collections are served_chats, served_users, broadcast, blocked_users, blocked_groups, banned_chats (read only), chat_lang, thumbnail_mode, channel_links, autoplay, chat_effects, bot_settings, play_stats and playlists. Invalid records can abort startup. Playlist entries need a YouTube video ID in the URL and a duration of 1–1800 seconds. No session data is imported.
- **Existing C++ deployments** that use the single cppgram_v1 document should set `MONGO_LAYOUT=snapshot` before starting. The previous snapshot remains separate. Switching layouts does not copy or merge data.
- **Local storage** needs no MongoDB. Keep the data directory on a persistent volume. For a build without the MongoDB driver set `SHIZU_MONGO=OFF`.

</details>

### Startup and playback logs

Follow the console or run §tail -f data/log.txt§ locally. Watch for bot authentication, MongoDB data loading (or local JSON), assistant login, NTgCalls initialization, each language file and command registration. The first successful poll triggers one startup message to §LOGGER_ID§ per process. No logger chat is required to run the bot.

- Set §LOGGER_ID§ to a private log group ID such as §-1001234567890§ or a public §@username§. Add the bot and allow it to post. An invalid destination produces a warning and polling continues.
- The owner can use §/logger on§ to include playback chat names or §/logger off§ to silence playback and error notifications. Startup announcements remain enabled when a destination is set. Without a saved preference, errors are enabled and playback names stay off.
- Failed commands and playback errors include the stage and a sanitized reason. Telegram error notices are limited to one per 30 seconds. Check console logs for network outages, rate limits, failed fallbacks and startup failures. Raw provider responses and user queries are excluded from diagnostics.
- §LOG_LEVEL§ controls structured messages (DEBUG, INFO, WARNING, ERROR). Local logs rotate at 10 MiB with five backups. Use §LOG_FILE=off§ on hosted services. Legacy cleanup traces go directly to stderr.

To upgrade an existing prebuilt installation, stop the old process and run §git pull --ff-only§, §bash setup.sh§ and §bash run.sh§. The installer keeps your existing §.env§.

<a id="deploy"></a>

## 🚀 Deploy

| Platform | Start here |
| --- | --- |
| Render | [Blueprint](render.yaml) · Builds the release image from master |
| Heroku | [App settings](app.json) · One Basic worker with the [C++ buildpack](https://github.com/Badmunda05/heroku-buildpack-cpp) |
| Linux or WSL2 | Build from source on x86-64 or ARM64 |
| Docker Compose | Build a local Linux amd64 image with Buildx |

<details>
<summary><strong>☁️ Render · master branch</strong></summary>

Choose a Git-backed Docker web service on §master§ with §Dockerfile.render§ or use the [master Blueprint](render.yaml). The Dockerfile installs the same verified Linux release as §setup.sh§. Set §PORT=10000§ and health check path §/§. Existing Docker Hub services stay on their old image until you switch or rebuild. Stop the previous bot before using its token on another service.

After deployment, you can set `RENDER_BASE_URL` under Environment to the public address of your own service, e.g. `https://your-service.onrender.com`. Save and restart. Leave the variable unset locally. The bot uses the existing HTTP listener on PORT and sends a GET to its root every 300 seconds with a 10-second timeout. Failures are logged without the URL and do not stop polling. This timer cannot wake a sleeping instance or guarantee uptime.

</details>

<details>
<summary><strong>🟣 Heroku · C++ worker</strong></summary>

Use the [master branch template](https://heroku.com/deploy?template=https://github.com/Badmunda05/ShizuMusic/tree/master) and enter the required settings. Review the Basic worker cost before deploying. The [Procfile](Procfile) starts one worker. The C++ buildpack runs `setup.sh --heroku` to install the prebuilt x64 worker. The binary release must exist before deployment. Live deployment still needs verification.

</details>

### Quick installation · C++ branch

[Prebuilt Linux packages](https://github.com/Badmunda05/ShizuMusic/releases/tag/cpp-linux-r2) target Ubuntu 24.04 and Debian 13 on x64 and ARM64. The installer verifies the release archive and the NTgCalls ZIP, checks dynamic libraries, and starts the executable with `--version` before switching versions. It will never silently compile the full SDK. Leave MongoDB settings empty to use local storage.

```bash
# In a checkout of the master branch, on Debian 13
sudo apt-get update
sudo apt-get install -y ca-certificates curl unzip libstdc++6 libcurl4t64 libsqlite3-0 libsodium23 libmongoc-1.0-0t64 ffmpeg yt-dlp speedtest-cli
bash setup.sh
# Edit .env to enter your credentials locally
bash run.sh
```

**Android ARM64 / Termux** — Keep the clone in your Termux home, outside shared storage. Run `bash setup.sh` there. The first setup installs proot-distro if needed and creates a Debian 13 environment named `shizu`. The voice engine requires glibc, so this runs the Linux ARM64 binary inside Debian. Initial downloads include Debian, FFmpeg and the other runtime packages. The native Termux CppGram SDK alone cannot run the Linux NTgCalls library. Use a CppGram session string or a session file visible inside Debian at `/opt/shizu`. After editing `.env` run `bash run.sh` from Termux. PRoot shares your user privileges and is not a security sandbox.

For updates, stop the bot, run `git pull --ff-only && bash setup.sh` and restart. Your existing `.env`, data and downloads stay in place. If a release is unavailable, check the Actions tab. Source builds remain available with `bash build.sh`. When CppGram's `install.sh` has already installed the SDK, omit `CPPGRAM_DIR` to link it without compiling CppGram again.

### 🖥️ Build from source

With Git and curl installed, clone the C++ branch and download the [dated CppGram SDK](https://github.com/Badmunda05/cppgram/releases/download/v2.0.0/cppgram-2.0.0-20261231-source.zip). The build scripts verify its SHA-256 before extraction. GitHub’s automatic source archives and the older undated ZIP have different contents.

```sh
git clone --branch master --single-branch https://github.com/Badmunda05/ShizuMusic.git
cd ShizuMusic
mkdir -p vendor
curl -fL --retry 3 -o vendor/cppgram-2.0.0-20261231-source.zip \
  https://github.com/Badmunda05/cppgram/releases/download/v2.0.0/cppgram-2.0.0-20261231-source.zip
cp -n config.example .env
chmod 600 .env
nano .env
```

<details>
<summary><strong>Linux or WSL2 · native build</strong></summary>

The reference environment is Debian 13 with GCC, CMake and Mbed TLS 3.6. The first full build also needs two pinned schema downloads.

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build curl ca-certificates unzip pkg-config python3 libcurl4-openssl-dev libmbedtls-dev zlib1g-dev libsqlite3-dev libsodium-dev nlohmann-json3-dev libmongoc-dev ffmpeg yt-dlp speedtest-cli
JOBS=1 bash build-zip.sh vendor/cppgram-2.0.0-20261231-source.zip
bash run.sh
```

On WSL, a ZIP under `D:\newupdate` is accessible at `/mnt/d/newupdate/cppgram-2.0.0-20261231-source.zip`. To reuse an extracted kit, run `CPPGRAM_DIR=/absolute/path/to/cppgram-2.0.0 bash build.sh`. To reuse an extracted NTgCalls release, set `NTG_DIR` to the directory containing `include/` and `lib/`.

</details>

<details>
<summary><strong>Docker Buildx and Compose v2</strong></summary>

Use `STRING_SESSION` in `.env`. Run these commands from the checkout.

```sh
bash docker-build.sh
docker compose up -d
docker compose logs -f music
```

The build script passes the ZIP in four temporary BuildKit secrets to stay below the 500 KiB limit per secret. You can also pass the ZIP path as an argument or set `CPPGRAM_ZIP`. Compose runs the local image without pulling it. Rebuild after source changes.

</details>

## 🎙️ First voice chat

Add the bot and assistant to a test group. Grant the bot the permissions it needs to check membership and invite the assistant. Start a voice chat and allow the assistant to speak. To let the assistant create calls, grant it Manage Video Chats.

1. Send `/start`, `/ping` and `/help`.
2. Reply to a short audio file with `/play`. Verify sound from a second account.
3. Add a second song, check `/queue`, then try `/pause`, `/resume`, `/skip` and `/stop`.
4. Try `/vplay` and verify both video and sound. Confirm the assistant leaves after playback.

<a id="commands"></a>

## 🎧 Commands

| Area | Commands |
| --- | --- |
| Playback | `/play` `/vplay` `/playforce` `/vplayforce` `/queue` `/pause` `/resume` `/skip` `/clear` `/stop` |
| Controls | `/seek` `/seekback` `/speed` `/speedreset` `/bass` `/bassoff` `/effects` `/autoplay` `/thumbnail` |
| Playlists | `/pcreate` `/padd` `/pview` `/pplay` `/premove` `/pdelete` |
| Channels | `/addchannel` `/delchannel` `/cplay` `/cvplay` `/cstop` |
| Settings | `/language` `/id` `/repo` `/ping` `/help` |
| Operator | `/stats` `/logger` `/broadcast` `/blocklist` `/gblock` `/gunblock` `/ublock` `/uunblock` |

The optional `/tgm` command uploads the replied file to a public file host. Use it only for media intended for public sharing.

<details>
<summary><strong>Offline tests and runtime behaviour</strong></summary>

```sh
SHIZU_OFFLINE_ONLY=ON bash build-zip.sh
ctest --test-dir build -V
```

The offline build exercises command handling with a simulated Telegram transport and tests NTgCalls creation and teardown with the native library. Run the normal build afterwards to produce the bot. Live voice, hosting and provider behavior require separate testing.

The Bot API client retries a Telegram 429 once when the requested delay fits a one-second budget. Polling keeps its own backoff, and long cleanup waits stay in the deferred deletion queue.

</details>

<a id="support"></a>

## 💬 Community & support

<div align="center">

[![Ask a question](https://img.shields.io/badge/Ask_a_question-24292f?style=for-the-badge)](https://github.com/Badmunda05/ShizuMusic/discussions/new?category=q-a)
[![Support group](https://img.shields.io/badge/Support_group-0088CC?style=for-the-badge)](https://t.me/PBXCHATS)
[![Updates](https://img.shields.io/badge/Updates-6A5ACD?style=for-the-badge)](https://t.me/PBX_UPDATE)

[MIT license](LICENSE) · [Source credits](NOTICE.md) · [Bad Munda](https://github.com/Badmunda05)

[![Stars](https://img.shields.io/github/stars/Badmunda05/ShizuMusic?style=for-the-badge&color=yellow)](https://github.com/Badmunda05/ShizuMusic/stargazers)
[![Forks](https://img.shields.io/github/forks/Badmunda05/ShizuMusic?style=for-the-badge&color=blue)](https://github.com/Badmunda05/ShizuMusic/network/members)

</div>
