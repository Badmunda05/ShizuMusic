import os
from dotenv import load_dotenv

load_dotenv()

API_ID          = int(os.environ["API_ID"])
API_HASH        = os.environ["API_HASH"]
BOT_TOKEN       = os.environ["BOT_TOKEN"]
STRING_SESSION  = os.environ["STRING_SESSION"]
MONGO_DB_URL    = os.environ["MONGO_DB_URL"]
OWNER_ID        = int(os.environ["OWNER_ID"])

OWNER_USER = (
    os.getenv("OWNER_USER", "").strip()
    .replace("https://t.me/", "").replace("http://t.me/", "").replace("t.me/", "")
    .lstrip("@").strip("/")
)

BOT_NAME         = os.getenv("BOT_NAME", "ᴊ𝛂𝛈𝛈𝛂𝛕 𝛘 𐌼ᴜ𝛅𑜼ᴄ꧊)
def _tg_url(name: str, default: str) -> str:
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
SESSION_NAME     = os.getenv("SESSION_NAME", "ShizuMusic")
PORT             = int(os.getenv("PORT", 10000))

API_URL   = (os.getenv("API_URL") or os.getenv("YT_API_URL") or "").strip().rstrip("/")
API_KEY   = (os.getenv("API_KEY") or os.getenv("YT_API_KEY") or "").strip()
AUTOPLAY_API_URL = (os.getenv("AUTOPLAY_API_URL") or "https://api.riteshyt.in").strip().rstrip("/")
AUTOPLAY_API_KEY = (os.getenv("AUTOPLAY_API_KEY") or "").strip()  # Get this key from https://dash.shrutibots.in


def _env_bool(name: str, default: bool) -> bool:
    val = os.getenv(name)
    if val is None or val.strip() == "":
        return default
    return val.strip().lower() in ("1", "true", "yes", "on")


USE_COOKIES = _env_bool("USE_COOKIES", not (API_URL and API_KEY))
COOKIES_URL = [
    u for u in os.getenv("COOKIES_URL", "").replace(",", " ").split()
    if "batbin.me" in u
]
COOKIES_DIR       = "cookies"
DOWNLOAD_DIR      = "downloads"
YT_TOKEN_TIMEOUT  = 10
YT_STREAM_TIMEOUT = 900


START_PHOTOS = [
    "https://i.ibb.co/twrhHCGg/photo-AQADyx-Vr-G-n-RAVV.jpg",
]

PREMIUM_EMOJI = _env_bool("PREMIUM_EMOJI", True)

MAX_DURATION_SECONDS = 7200
QUEUE_LIMIT          = 20
COOLDOWN             = 10

PLAYLIST_LIMIT       = 10
PLAYLIST_SONG_LIMIT  = 50
