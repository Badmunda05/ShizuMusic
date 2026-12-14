"""
config.py — All environment variables in one place.
Copy sample.env → .env and fill in your values.
"""
import os
from dotenv import load_dotenv

load_dotenv()

# ── Required ──────────────────────────────────────────────────────────────────
API_ID          = int(os.environ["24503270"])
API_HASH        = os.environ["53b04d58c085c3136ceda8036ee9a1da"]
BOT_TOKEN       = os.environ["9134763411:AAEyB-Ic5zATk4T1DzV7OhGUMUNTqcJvnDs"]
STRING_SESSION  = os.environ["BQCZzqEADE4_tMDQKrvGlUUXL6Q6FAQOv66T8r714dYdQclXoXK-h2TN-5Lq2aFqxjvv9dPLo3jmF02iojHufTxjlfg83ejPMKPYsdeb6XEhVRVwmL51HoSdHf4DppTVC2swnrZ9dELewKHuM9G7x5T7_8OSNqQyi9BbMhbs8bSmOoMtO1zx5JTjRUiq4rCMUyi5ybXRxN9rmxbXxcx6O9Fox3hliSZ_54-6snSGY1F6QHmoktry2W78lO2dgT41tUnd6UTNmPXs8uzAgSTOqDpvt28oDD3v12sB4IAa7S4UQJtnzx8BAppUSxRKLyuuU0tFDLaaLQr_6peXP0eFB-WywizcGAAAAAIe68jjAA"]
MONGO_DB_URL    = os.environ["mongodb+srv://New:Mahata@cluster0.ulwkfg2.mongodb.net/"]
OWNER_ID        = int(os.environ["8528069633"])

# Owner username (no @). Used for the OWNER button instead of the user id.
OWNER_USER = (
    os.getenv("OWNER_USER", "").strip()
    .replace("https://t.me/", "").replace("http://t.me/", "").replace("t.me/", "")
    .lstrip("@").strip("/")
)

# ── Optional ──────────────────────────────────────────────────────────────────
BOT_NAME         = os.getenv("BOT_NAME", "Jannat Music")
def _tg_url(name: str, default: str) -> str:
    """Turn '@chat', 'chat', 't.me/chat' or a full link into a valid
    https://t.me/... URL. Telegram rejects the WHOLE message with
    BUTTON_URL_INVALID if any button has a bad url."""
    v = (os.getenv(name) or "").strip().strip('"').strip("'")
    if not v:
        return default
    if v.startswith(("https://", "http://", "tg://")):
        return v.replace("http://", "https://", 1)
    v = v.replace("t.me/", "").replace("telegram.me/", "").lstrip("@").strip("/")
    return f"https://t.me/{v}" if v else default


BOT_LINK         = _tg_url("BOT_LINK", "https://t.me/JannatXMusicBot")
UPDATES_CHANNEL  = _tg_url("UPDATES_CHANNEL", "https://t.me/SM_ZONE")
SUPPORT_GROUP    = _tg_url("SUPPORT_GROUP", "https://t.me/GreyXSoul")
def _logger_target():
    value = os.getenv("LOGGER_ID", "0").strip()
    if not value:
        return 0
    if value.lstrip("-").isdigit():
        return int(value)
    if value.startswith(("https://t.me/", "http://t.me/")):
        value = value.split("t.me/", 1)[1].strip("/")
    return "@" + value.lstrip("@")


LOGGER_ID = _logger_target()
PING_IMG_URL     = os.getenv("PING_IMG_URL", "https://files.catbox.moe/ddzvc0.jpg",)
SESSION_NAME     = os.getenv("SESSION_NAME", "JannatMusic")
PORT             = int(os.getenv("PORT", 10000))

# ── Download config (cookies first, API as fallback) ─────────────────────────
# USE_COOKIES=True  : yt-dlp + cookies first, download API is the fallback
# USE_COOKIES=False : download API first, plain yt-dlp only if the API fails
# Default: False when API_URL + API_KEY are set, otherwise True.
# No API is hard-coded here — set your own via env (API_URL / API_KEY).
API_URL   = (os.getenv("https://apisparrow.site/") or os.getenv("YT_API_URL") or "").strip().rstrip("/")
API_KEY   = (os.getenv("sparrowcoWHQXeYd2p3nPaVpGYNYSog") or os.getenv("YT_API_KEY") or "").strip()


def _env_bool(name: str, default: bool) -> bool:
    val = os.getenv(name)
    if val is None or val.strip() == "":
        return default
    return val.strip().lower() in ("1", "true", "yes", "on")


USE_COOKIES = _env_bool("USE_COOKIES", not (API_URL and API_KEY))
# batbin.me links to cookie files (space / comma / newline separated)
COOKIES_URL = [
    u for u in os.getenv("COOKIES_URL", "").replace(",", " ").split()
    if "batbin.me" in u
]
COOKIES_DIR       = "cookies"
DOWNLOAD_DIR      = "downloads"
YT_TOKEN_TIMEOUT  = 10    # seconds — fetch download token
YT_STREAM_TIMEOUT = 900   # 15 min  — download / stream long songs

# ── NSFW Moderation API ─────────────────────────────────────────────────────
#NSFW_API_URL = os.getenv("NSFW_API_URL", "https://ai-moderation-api-khyr.onrender.com")
#NSFW_API_KEY = os.getenv("NSFW_API_KEY", "nsfwBad")

# Custom detection thresholds — sent with every /detect/upload call.
#NSFW_THRESHOLDS = {
#    "porn": float(os.getenv("NSFW_THRESHOLD_PORN", "0.7")),
#    "sexy": float(os.getenv("NSFW_THRESHOLD_SEXY", "0.8")),
#}

#── Start ───────────────────────────────────────────────────────────────────────
START_PHOTOS = [
    "https://i.ibb.co/twrhHCGg/photo-AQADyx-Vr-G-n-RAVV.jpg",
]

# ── Emoji ─────────────────────────────────────────────────────────────────────
# True  : keep <emoji id="..."> tags -> premium/custom emoji show (needs the
#         assistant account to have Telegram Premium, or at least a client
#         that supports it).
# False : strip the <emoji id="..."> wrapper -> falls back to the plain
#         emoji inside it (always works, no premium needed).
PREMIUM_EMOJI = _env_bool("PREMIUM_EMOJI", True)

# ── Limits ────────────────────────────────────────────────────────────────────
MAX_DURATION_SECONDS = 3600   # 60 minutes
QUEUE_LIMIT          = 20
COOLDOWN             = 10     # seconds between /play per chat

# ── Playlist limits ───────────────────────────────────────────────────────────
PLAYLIST_LIMIT       = 10     # playlists per user
PLAYLIST_SONG_LIMIT  = 50     # songs per playlist


#BLOCKED_EXTENSIONS = [
#    ".zip",
#    ".rar",
#    ".7z",
#    ".apk",
#    ".exe",
#    ".py",
#    ".js",
#    ".go",
#    ".php",
#]
