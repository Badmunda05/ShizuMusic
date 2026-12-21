# ShizuMusic

Telegram group voice chat music bot in C++20. CppGram 2.0.0 handles Bot API updates and MTProto group calls. NTgCalls 2.1.0 handles WebRTC. FFmpeg supplies audio and video.

This is the native development branch. The [Python version](https://github.com/Badmunda05/ShizuMusic/tree/Bad) remains on `Bad`. The two versions use different session formats and settings stores. Run only one polling instance per bot token.

## Before you build

- Use Linux or WSL2 on x86-64 or ARM64. The reference environment is Debian 13 with CMake, GCC and Mbed TLS 3.6.
- Obtain the private **cppgram-2.0.0-source.zip** release asset from the project maintainer. The generated GitHub source archive has a different checksum. Put the asset next to the ShizuMusic checkout. The build verifies its SHA-256 and downloads the pinned NTgCalls archive. The first CppGram configure also retrieves two checksum-verified schema inputs.
- Have a bot token and an already signed-in Telegram assistant account available locally. The bot receives commands. The assistant joins the call. Use a dedicated account and keep its session private.

## Docker Compose

With Docker BuildKit and Compose v2, run these commands in the checkout.

```sh
cp -n config.example .env
chmod 600 .env
nano .env
docker compose up --build -d
docker compose logs -f music
```

Use a CppGram-format `STRING_SESSION` for the default Compose configuration. The build reads the CppGram archive as a BuildKit secret. Set `CPPGRAM_ZIP` to override its location. Keep the resulting image private because the executable links CppGram.

## Native build

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build curl ca-certificates unzip pkg-config python3 libcurl4-openssl-dev libmbedtls-dev zlib1g-dev libsqlite3-dev libsodium-dev nlohmann-json3-dev libmongoc-dev ffmpeg yt-dlp speedtest-cli
JOBS=1 bash build-zip.sh ../cppgram-2.0.0-source.zip
cp -n config.example .env
chmod 600 .env
nano .env
bash run.sh
```

On WSL, a ZIP under `D:\newupdate` is accessible at `/mnt/d/newupdate/cppgram-2.0.0-source.zip`. To reuse an extracted kit, run `CPPGRAM_DIR=/absolute/path/to/cppgram-2.0.0 bash build.sh`. To reuse an extracted NTgCalls release, set `NTG_DIR` to the directory containing `include/` and `lib/`.

## Configuration

Edit your own local copy of `config.example`. The native launcher reads `.env` as shell assignments. Use single quotes for values containing punctuation. Never share a populated configuration.

| Variable | Purpose |
| --- | --- |
| BOT_TOKEN, OWNER_ID | BotFather token and the numeric Telegram ID of the operator |
| API_ID, API_HASH | Telegram application credentials for the assistant |
| CPPGRAM_SESSION | Path to an existing CppGram user session owned by the process user, mode 600 |
| STRING_SESSION | Alternative CppGram user session, takes precedence over the file. Pyrogram strings are incompatible |
| MONGO_DB_URL | Optional MongoDB URI. Uses ShizuMusic.cppgram_v1. Otherwise settings and playlists are written to data/state.json |
| API_URL, API_KEY | Optional Shizu download provider. yt-dlp handles search and fallback downloads |
| AUTOPLAY_API_URL, AUTOPLAY_API_KEY | Optional related-track provider |
| USE_COOKIES | Set to true to use a local cookies/youtube.txt file |
| PORT | HTTP liveness endpoint, default 10000 |

## Moving from the Python branch

Stop the previous bot and back up the database first. To copy existing MongoDB settings on first startup, set `IMPORT_PYTHON_STATE=true` and supply the same `MONGO_DB_URL`. This reads supported playlists, language, channels, block lists, effects, thumbnails, autoplay, logger, play counts and served chats into a new document. The import skips an existing native snapshot and never writes to Python collections. Invalid tracks abort the import. The native snapshot must fit in one MongoDB document (under 16 MiB). Leave the option disabled for a fresh deployment.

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
SHIZU_OFFLINE_ONLY=ON bash build-zip.sh ../cppgram-2.0.0-source.zip
ctest --test-dir build -V
```

The offline build exercises command handling with a simulated Telegram transport and tests NTgCalls creation and teardown with the native library. Run the normal build afterwards to produce the bot. Live voice, hosting and provider behavior require separate testing.

English, Hindi and Punjabi catalogues are included. The native bot uses Bot API messages and inline controls. The bot prefetches one upcoming track at a time. Nextgram-specific layouts and provider-specific Python deployment files are outside this port. Active queues are in memory.

See [LICENSE](LICENSE) and [source credits](NOTICE.md).
