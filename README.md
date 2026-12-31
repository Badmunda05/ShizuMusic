# ShizuMusic

Telegram group voice chat music bot in C++20. CppGram 2.0.0 handles Bot API updates and MTProto group calls. NTgCalls 2.1.0 handles WebRTC. FFmpeg supplies audio and video.

This is the native development branch. The [Python version](https://github.com/Badmunda05/ShizuMusic/tree/Bad) remains on `Bad`. The two versions use different Telegram session formats. Run only one polling instance per bot token.

## Before you build

- Use Linux or WSL2 on x86-64 or ARM64. The reference environment is Debian 13 with CMake, GCC and Mbed TLS 3.6.
- Use [cppgram-2.0.0-20261231-source.zip](https://github.com/Badmunda05/cppgram/releases/download/v2.0.0/cppgram-2.0.0-20261231-source.zip) from the 31 December update (CppGram commit `38fe829`). The original undated ZIP and GitHub's automatic archives have different contents. The build checks SHA-256 before extraction and keeps the old SDK directory intact. The first full build also needs the two pinned schema downloads.
- Have a bot token and an already signed-in Telegram assistant account available locally. The bot receives commands. The assistant joins the call. Use a dedicated account and keep its session private.

## Docker image and Compose

Place the dated ZIP in `vendor/` or next to the checkout. Build a local Linux amd64 image with Docker Buildx. You can also pass the ZIP path as the first argument or set `CPPGRAM_ZIP`.

```sh
bash docker-build.sh
```

The script splits the archive into four temporary BuildKit secrets below the 500 KiB limit. The builder reassembles them in memory and verifies the pinned checksum before extraction. Keep the image and build cache private. Rebuild with this script after source changes. Compose runs the local image without pulling it.

For local testing with Docker Compose v2, set a CppGram-format `STRING_SESSION` and stop any existing bot instance first.

```sh
cp -n config.example .env
chmod 600 .env
nano .env
docker compose up -d
docker compose logs -f music
```

## Native build

Run `bash build-zip.sh` with GitHub CLI signed in to an account with CppGram access. The script checks the parent directory and `vendor/` before downloading. Alternatively, pass the dated ZIP path as the first argument. Stop the old bot before rebuilding. Keep your existing `.env` and session private.

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build curl ca-certificates unzip pkg-config python3 libcurl4-openssl-dev libmbedtls-dev zlib1g-dev libsqlite3-dev libsodium-dev nlohmann-json3-dev libmongoc-dev ffmpeg yt-dlp speedtest-cli
JOBS=1 bash build-zip.sh
cp -n config.example .env
chmod 600 .env
nano .env
bash run.sh
```

On WSL, a ZIP under `D:\newupdate` is accessible at `/mnt/d/newupdate/cppgram-2.0.0-20261231-source.zip`. To reuse an extracted kit, run `CPPGRAM_DIR=/absolute/path/to/cppgram-2.0.0 bash build.sh`. To reuse an extracted NTgCalls release, set `NTG_DIR` to the directory containing `include/` and `lib/`.

The Bot API client retries a Telegram 429 once when the requested delay fits a one-second budget. Polling keeps its own backoff, and long cleanup waits stay in the deferred deletion queue.

## Configuration

Edit your own local copy of `config.example`. The native launcher reads `.env` as shell assignments. Use single quotes for values containing punctuation. Never share a populated configuration.

| Variable | Purpose |
| --- | --- |
| BOT_TOKEN, OWNER_ID | BotFather token and the numeric Telegram ID of the operator |
| API_ID, API_HASH | Telegram application credentials for the assistant |
| CPPGRAM_SESSION | Path to an existing CppGram user session owned by the process user, mode 600 |
| STRING_SESSION | Alternative CppGram user session, takes precedence over the file. Pyrogram strings are incompatible |
| MONGO_DB_URL | Optional MongoDB URI. Leave empty for local data/state.json |
| API_URL, API_KEY | Optional Shizu download provider. yt-dlp handles search and fallback downloads |
| AUTOPLAY_API_URL, AUTOPLAY_API_KEY | Optional related-track provider |
| USE_COOKIES | Set to true to use a local cookies/youtube.txt file |
| MONGO_LAYOUT | python for the original ShizuMusic collections or snapshot for the earlier C++ cppgram_v1 document |
| RICH_MESSAGES | true enables CppGram sendRichMessage and editable player panels. false uses plain messages and inline keyboards |
| CUSTOM_EMOJI | Set to false to disable custom emoji in rich messages |
| OWNER_USER | Optional public owner username for the private start menu |
| PORT | HTTP liveness endpoint, default 10000 |
| RENDER_BASE_URL | Optional HTTPS origin of this service, entered manually |

## Render health checks

After deploying the updated executable, set `RENDER_BASE_URL` under Environment to the public address of your own service, e.g. `https://your-service.onrender.com`. Save and restart. Leave the variable unset locally. The bot uses the existing HTTP listener on PORT and sends a GET to its root every 300 seconds with a 10-second timeout. Failures are logged without the URL and do not stop polling. This timer cannot wake a sleeping instance or guarantee uptime. The Docker build still requires the private CppGram source archive.

## Moving from the Python branch

Back up MongoDB and stop the previous instance first. Use a **separate test database server** for your first run. The database name is ShizuMusic. The native bot reads settings on startup and writes changes directly to the selected layout. Do not run two writers against the same records.

- **Python collections** are the default with MongoDB. Supported collections are served_chats, served_users, broadcast, blocked_users, blocked_groups, banned_chats (read only), chat_lang, thumbnail_mode, channel_links, autoplay, chat_effects, bot_settings, play_stats and playlists. Invalid records can abort startup. Playlist entries need a YouTube video ID in the URL and a duration of 1–1800 seconds. No session data is imported.
- **Existing C++ deployments** that use the single cppgram_v1 document should set `MONGO_LAYOUT=snapshot` before starting. The previous snapshot remains separate. Switching layouts does not copy or merge data.
- **Local storage** needs no MongoDB. Keep the data directory on a persistent volume. For a build without the MongoDB driver set `SHIZU_MONGO=OFF`.

## Player and AutoPlay

The private start menu links to support, updates, source, language and help. The rich player combines the thumbnail, progress button, pause, resume, skip, end, AutoPlay, thumbnail switch, seek, queue, clear and close. Progress refreshes every 15 seconds during polling. An explicit Telegram format rejection triggers a retry without premium icons, then without the image, then with a standard keyboard. To test fallback deliberately, set `RICH_MESSAGES=false`.

Use `/autoplay on`, `/autoplay language punjabi` and `/autoplay mood party`. The bot buffers up to five recommendations per active room, excludes the last 80 video IDs and gives manually queued tracks priority. One background media download runs at a time. Recommendations use AUTOPLAY_API_URL first when the key is set. Language and mood guide the yt-dlp fallback search. Active queues, recommendation buffers and history reset when the room closes.

## First voice chat

Add the bot and assistant to a test group. Grant the bot the permissions it needs to check membership and invite the assistant. Start a voice chat and allow the assistant to speak. To let the assistant create calls, grant it Manage Video Chats.

1. Send `/start`, `/ping` and `/help`.
2. Reply to a short audio file with `/play`. Verify sound from a second account.
3. Add a second song, check `/queue`, then try `/pause`, `/resume`, `/skip` and `/stop`.
4. Try `/vplay` and verify both video and sound. Confirm the assistant leaves after playback.

## Commands

| Area | Commands |
| --- | --- |
| Playback | /play /vplay /playforce /vplayforce /queue /pause /resume /skip /clear /stop |
| Controls | /seek /seekback /speed /speedreset /bass /bassoff /effects /autoplay /thumbnail |
| Playlists | /pcreate /padd /pview /pplay /premove /pdelete |
| Channels | /addchannel /delchannel /cplay /cvplay /cstop |
| Settings | /language /id /repo /ping /help |
| Operator | /stats /logger /broadcast /blocklist /gblock /gunblock /ublock /uunblock |

The optional /tgm command uploads the replied file to a public file host. Use it only for media intended for public sharing.

## Verification and differences

```sh
SHIZU_OFFLINE_ONLY=ON bash build-zip.sh
ctest --test-dir build -V
```

The offline build exercises command handling with a simulated Telegram transport and tests NTgCalls creation and teardown with the native library. Run the normal build afterwards to produce the bot. Live voice, hosting and provider behavior require separate testing.

English, Hindi and Punjabi catalogues are included. Some status text is still in English. The C++ version uses native Telegram rich blocks. Exact styling depends on the Telegram client and bot permissions. Use Linux or Docker Compose for this branch.

See [LICENSE](LICENSE) and [source credits](NOTICE.md).
