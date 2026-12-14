# 🎵 ShizuMusic
<div align="center">

<img src="https://files.catbox.moe/f084wg.png" alt="ShizuMusic" width="100%">

**Open-source Telegram voice chat music bot powered by Shizu YT API.**
Fast • Smooth • Powerful — runs on Render, Koyeb, Railway, Heroku, Voroa & any VPS.

Powered by [Pyrogram](https://github.com/pyrogram/pyrogram), [Py-TgCalls](https://github.com/pytgcalls/pytgcalls) & [Nextgram](https://github.com/Badmunda05/nextgram)

![Python](https://img.shields.io/badge/Python-3.10%2B-3776AB?style=flat-square&logo=python&logoColor=white)
![Pyrogram](https://img.shields.io/badge/Pyrogram-2.x-00BFFF?style=flat-square)
![PyTgCalls](https://img.shields.io/badge/Py--TgCalls-VC-6A5ACD?style=flat-square)
![License](https://img.shields.io/badge/License-MIT-green?style=flat-square)

</div>

---

## ⚡ Official Shizu YT API

<div align="center">

[![Shizu API](https://img.shields.io/badge/Shizu_API-api.shizu.live-6A5ACD?style=for-the-badge)](https://api.shizu.live)
[![Get API Key](https://img.shields.io/badge/Get_API_Key-%40ShizuApiBot-0088CC?style=for-the-badge&logo=telegram&logoColor=white)](https://t.me/ShizuApiBot)

</div>

ShizuMusic integrates with Shizu YT API for media downloads and related-song autoplay. Configure the API for the recommended API-first playback mode.

1. Open [@ShizuApiBot](https://t.me/ShizuApiBot) on Telegram and press **Start**.
2. Follow the bot instructions to obtain your personal API key.
3. Add these variables to your `.env` or hosting provider's environment settings:

```env
API_URL=https://api.shizu.live
API_KEY=YOUR_SHIZU_API_KEY
USE_COOKIES=False
```

Use the base URL exactly as shown, without a trailing `/api` or `/download`. The API key is separate from your Telegram `BOT_TOKEN` and `API_HASH`.

| Integration | Endpoint |
|---|---|
| Media download | `GET /download` |
| Related-song autoplay | `GET /api/autoplay/next` |
| Authentication | `x-api-key` header |

Keep your API key, bot token, session string and MongoDB URL private. Never commit your real `.env` to GitHub. API availability, quotas and download speed depend on the service and upstream providers.

---

## ✨ Features

- 🎵 High-quality voice chat audio and video streaming
- ✨ Nextgram rich text, custom/premium message emojis, styled inline buttons, and premium button emojis
- 🔁 Queue system with API-powered related-song autoplay
- ⚡ Background audio prefetch for upcoming tracks and manual queues
- ☁️ Shizu API integration with API-first download mode
- 💾 Local audio preparation to reduce waiting between tracks
- ⏯ Pause, resume, skip, stop & seek controls
- 🎚 Speed and bass boost effects
- 📂 Personal playlists
- 📡 Channel play
- 🌐 Multi-language (English, Hindi, Punjabi)
- 🔒 Admin-only controls, owner block lists & broadcast

---

## 🎨 Rich Messages & Premium Emojis

ShizuMusic uses [Nextgram](https://github.com/Badmunda05/nextgram) for rich Telegram messages, including formatted headings, structured text, standard and custom/premium emojis, styled inline buttons, and custom/premium emojis inside buttons.

```env
PREMIUM_EMOJI=True
```

Premium emojis are enabled by default. Set `PREMIUM_EMOJI=False` to use standard emoji fallbacks in the bot's configurable emoji helpers. Custom emoji rendering and rich button styles depend on Telegram support and account permissions.

The same default is included in the Heroku, Render, Railway, and Koyeb configuration files. On Railway or any host that does not import environment variables from the repository, set the variable manually in the service settings.

---

## 🚀 Deploy

<div align="center">

[![Heroku](https://img.shields.io/badge/Deploy-Heroku-430098?style=for-the-badge&logo=heroku&logoColor=white)](https://dashboard.heroku.com/new?template=https://github.com/Badmunda05/ShizuMusic)
[![Koyeb](https://img.shields.io/badge/Deploy-Koyeb-121212?style=for-the-badge&logo=koyeb&logoColor=white)](https://app.koyeb.com/deploy?type=git&repository=github.com/Badmunda05/ShizuMusic&branch=main&name=shizumusic)
[![Render](https://img.shields.io/badge/Deploy-Render-46E3B7?style=for-the-badge&logo=render&logoColor=black)](https://render.com/deploy?repo=https://github.com/Badmunda05/ShizuMusic)
[![Railway](https://img.shields.io/badge/Deploy-Railway-0B0D0E?style=for-the-badge&logo=railway&logoColor=white)](https://railway.app/new/template?template=https://github.com/Badmunda05/ShizuMusic)

</div>

### ☁️ Voroa ([app.getvoroa.com](https://app.getvoroa.com/))

Voroa deploys straight from GitHub and uses this repo's `Dockerfile` automatically — no extra config file needed.

1. Fork this repo, then in Voroa connect GitHub → **New service** → pick the repo & branch.
2. Service type: **Background worker** (or Web service — the built-in health server binds `0.0.0.0:$PORT` so both work).
3. **Environment → paste `.env`** — use the environment variables documented below and fill in your values *before* the first deploy.
4. Deploy. Logs show up in the Voroa dashboard.

### 🖥️ VPS (Ubuntu 20.04+ / Debian 11+)

```bash
sudo apt update && sudo apt upgrade -y
sudo apt install -y python3 python3-pip python3-venv git ffmpeg screen

git clone https://github.com/Badmunda05/ShizuMusic
cd ShizuMusic
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt

nano .env                      # fill in the variables below
screen -S shizu                # keep it running after closing terminal
python3 -m ShizuMusic          # detach: Ctrl+A then D
```

---

## 🔑 Environment Variables

Create a `.env` file in the project root.

### Required

```env
API_ID=             # my.telegram.org
API_HASH=           # my.telegram.org
BOT_TOKEN=          # @BotFather
OWNER_ID=           # your Telegram user ID
STRING_SESSION=     # Pyrogram session of the assistant account
MONGO_DB_URL=       # MongoDB connection string
```

### Shizu API (recommended; required for API-powered autoplay)

```env
API_URL=https://api.shizu.live
API_KEY=YOUR_SHIZU_API_KEY
USE_COOKIES=False
```

Get your key from [@ShizuApiBot](https://t.me/ShizuApiBot). With `USE_COOKIES=False`, the download API is preferred; local yt-dlp may be used as a fallback.

### Optional

```env
LOGGER_ID=          # log group/channel ID
BOT_NAME=           # default: Shizu Music
BOT_LINK=           # your bot's t.me link
SUPPORT_GROUP=      # support group link
UPDATES_CHANNEL=    # updates channel link
PING_IMG_URL=       # image shown in /ping
OWNER_USER=         # owner username without @
PREMIUM_EMOJI=True  # enable custom/premium emojis
SESSION_NAME=       # default: ShizuMusic
COOKIES_URL=        # batbin.me cookie links, space separated (for yt-dlp)
PORT=               # default: 10000 (Render / Koyeb / Voroa set it automatically)
```

> ⚙️ Limits like `MAX_DURATION_SECONDS` (30 min), `QUEUE_LIMIT` (20), `COOLDOWN` (10s) and playlist limits are set directly in `config.py`.

| Get this | From |
|---|---|
| `API_KEY` | [@ShizuApiBot](https://t.me/ShizuApiBot) |
| `API_URL` | [https://api.shizu.live](https://api.shizu.live) |
| `API_ID` / `API_HASH` | [my.telegram.org](https://my.telegram.org) |
| `BOT_TOKEN` | [@BotFather](https://t.me/BotFather) |
| `STRING_SESSION` | [telegram.tools](https://telegram.tools/session-string-generator#pyrogram) |
| `MONGO_DB_URL` | [MongoDB Atlas](https://www.mongodb.com/cloud/atlas/register) (free) |

---
## 🎧 Bot Commands

### 🎧 Playback

| Command | What it does |
|---|---|
| `/play <name or link>` | Play audio in VC (or reply to an audio/video file) |
| `/vplay <name or link>` | Play video in VC |
| `/playforce <name or link>` | Play now, keep the queue |
| `/pause` | Pause the stream |
| `/resume` | Resume the stream |
| `/skip` | Skip to next song |
| `/stop` · `/end` | Stop and clear the queue |
| `/clear` | Clear the queue |
| `/autoplay` | Auto-play related songs on/off |
| `/thumbnail on` · `off` | Show or hide the song thumbnail |

### File hosting

Reply to a media file with `/tgm` or `/tm` to upload it to [ShizuBox](https://api.shizu.live/shizubox). No API key is needed. Maximum 50 MB; links are public.

### ⏩ Seek & Effects

| Command | What it does |
|---|---|
| `/seek 30` | Forward 30 seconds |
| `/seekback 30` | Backward 30 seconds |
| `/speed 1.5` | Set speed (0.25 – 4.0) |
| `/speedreset` | Back to normal speed |
| `/bass 10` | Bass boost (1 – 20 dB) |
| `/bassoff` | Remove bass boost |
| `/effecton` · `/effectoff` | Apply effects to all songs / manual mode |
| `/effects` | Show effect settings |

### 📂 Playlists

| Command | What it does |
|---|---|
| `/pcreate` | Create a playlist |
| `/padd` | Add a song to a playlist |
| `/premove` | Remove a song from a playlist |
| `/pview` | View your playlists |
| `/pplay` | Play a playlist |
| `/pdelete` | Delete a playlist |

### 📡 Channel

| Command | What it does |
|---|---|
| `/addchannel` · `/setchannel` | Link a channel for channel play |
| `/delchannel` · `/removechannel` | Unlink the channel |
| `/cplay` · `/cvplay` | Play audio / video in the channel VC |
| `/cpause` `/cresume` `/cskip` `/cstop` | Control the channel stream |

### ℹ️ General

| Command | What it does |
|---|---|
| `/start` | Start the bot |
| `/help` | Help menu |
| `/ping` | Bot status, uptime, RAM & CPU |
| `/id` | Get chat / user ID |
| `/language` · `/lang` | Change bot language |
| `/repo` | Source code |

### 👑 Owner Only

| Command | What it does |
|---|---|
| `/stats` | Bot & database stats |
| `/speedtest` · `/spt` | Server speed test |
| `/broadcast` · `/gcast` | Broadcast a message. Flags: `-pin` `-pinloud` `-nogroup` `-user` |
| `/logger` | Check or toggle logging |
| `/gblock` · `/gunblock` | Block / unblock a group |
| `/ublock` · `/uunblock` | Block / unblock a user |
| `/blocklist` | View blocked chats & users |
| `/reboot` | Restart the bot |

---

## 💬 Community & Support

<p align="center">
  <a href="https://t.me/PBXCHATS">
    <img src="https://img.shields.io/badge/Support_Group-Telegram-0088cc?style=for-the-badge&logo=telegram&logoColor=white" />
  </a>
  <a href="https://t.me/PBX_UPDATE">
    <img src="https://img.shields.io/badge/Updates_Channel-Telegram-6A5ACD?style=for-the-badge&logo=telegram&logoColor=white" />
  </a>
  <a href="mailto:munda.bad1322@gmail.com">
    <img src="https://img.shields.io/badge/Contact-Email-D14836?style=for-the-badge&logo=gmail&logoColor=white" />
  </a>
  <a href="https://t.me/Badmundaxd">
    <img src="https://img.shields.io/badge/Contact_Owner-Telegram-4CAF50?style=for-the-badge&logo=telegram&logoColor=white" />
  </a>
</p>

---

## 🙏 Credits

- [**Nextgram**](https://github.com/Badmunda05/nextgram) — rich text, standard and premium emojis, styled inline buttons, and premium button emoji support.
- [Pyrogram](https://github.com/pyrogram/pyrogram) — Telegram MTProto framework.
- [Py-TgCalls](https://github.com/pytgcalls/pytgcalls) — voice chat streaming.

---

## 📜 License

Licensed under the [MIT License](LICENSE) © 2026 ShizuMusic™

<div align="center">

**Made with ❤️ by PBX — ShizuMusic™**

[![Stars](https://img.shields.io/github/stars/Badmunda05/ShizuMusic?style=for-the-badge&color=yellow)](https://github.com/Badmunda05/ShizuMusic/stargazers)
[![Forks](https://img.shields.io/github/forks/Badmunda05/ShizuMusic?style=for-the-badge&color=blue)](https://github.com/Badmunda05/ShizuMusic/network/members)

</div>
