"""Public ShizuBox file hosting commands."""
import asyncio
import html
import logging
import mimetypes
import tempfile
from pathlib import Path
from urllib.parse import urlsplit

import aiohttp
from pyrogram import filters
from pyrogram.types import Message
import config
from nextgram import rich_send, rich_edit, rich_heading, rich_kv_table, rich_note
from ShizuMusic.utils.buttons import _url_btn, _row, E_GLOBE

from ShizuMusic import bot
from ShizuMusic.modules.block import user_allowed

BASE_URL = "https://api.shizu.live"
MAX_BYTES = 50 * 1024 * 1024
_slots = asyncio.Semaphore(2)
_users = set()
log = logging.getLogger(__name__)


def _heading(text, emoji_id="5877495434124988415", fallback="📎"):
    icon = f'<emoji id="{emoji_id}">{fallback}</emoji>' if config.PREMIUM_EMOJI else fallback
    return rich_heading(f"{icon} {text}", level=3)


async def _send(message, text):
    return await rich_send(bot, message.chat.id, _heading(text))


async def _edit(status, text):
    return await rich_edit(status, _heading(text))


@bot.on_message(filters.command(["tgm", "tm"]) & user_allowed)
async def telegraph_cmd(client, message: Message):
    reply = message.reply_to_message
    media = next((getattr(reply, name, None) for name in
                  ("photo", "video", "animation", "document", "audio", "voice", "sticker", "video_note")
                  if getattr(reply, name, None)), None) if reply else None
    if not media:
        await _send(message, "Reply to a photo, video, GIF, audio or document with /tgm or /tm.")
        return
    if (getattr(media, "file_size", 0) or 0) > MAX_BYTES:
        await _send(message, "Maximum file size: 50 MB.")
        return
    user = message.from_user.id if message.from_user else message.chat.id
    if user in _users or _slots.locked():
        await _send(message, "Upload service busy. Please try again shortly.")
        return
    _users.add(user)
    try:
        async with _slots:
            status = await _send(message, "Downloading file…")
            try:
                with tempfile.TemporaryDirectory(prefix="shizubox-") as folder:
                    mime = getattr(media, "mime_type", None) or ("image/jpeg" if reply.photo else "application/octet-stream")
                    name = Path(getattr(media, "file_name", None) or ("file" + (mimetypes.guess_extension(mime) or ""))).name
                    path = await asyncio.wait_for(client.download_media(reply, file_name=str(Path(folder) / name)), timeout=120)
                    if not path:
                        raise ValueError("Telegram download failed")
                    size = Path(path).stat().st_size
                    if size > MAX_BYTES:
                        await _edit(status, "Maximum file size: 50 MB.")
                        return
                    await _edit(status, "Uploading to ShizuBox…")
                    async with aiohttp.ClientSession(timeout=aiohttp.ClientTimeout(total=180)) as session:
                        with open(path, "rb") as stream:
                            form = aiohttp.FormData()
                            form.add_field("file", stream, filename=name, content_type=mime)
                            async with session.post(BASE_URL + "/files", data=form, allow_redirects=False) as response:
                                if response.status == 429:
                                    await _edit(status, "ShizuBox rate limit reached. Try again in a minute.")
                                    return
                                if response.status == 413:
                                    await _edit(status, "File exceeds the server upload limit.")
                                    return
                                if response.status != 200:
                                    await _edit(status, f"ShizuBox upload failed (HTTP {response.status}).")
                                    return
                                data = await response.json(content_type=None)
                    url = data.get("url", "")
                    parsed = urlsplit(url)
                    if not data.get("success") or parsed.scheme != "https" or parsed.netloc != "api.shizu.live" or not parsed.path.startswith("/f/"):
                        raise ValueError("Invalid ShizuBox response")
                    safe_url = html.escape(url, quote=True)
                    content = (
                        _heading("ShizuBox • Upload successful", "5776375003280838798", "✅")
                        + rich_kv_table([
                            ("File", html.escape(name)),
                            ("Size", f"{size / 1048576:.2f} MB"),
                        ])
                        + f"\n<b>Copy link:</b>\n<code>{safe_url}</code>\n"
                        + rich_note("Anyone with this link can access the file.")
                        + _row(_url_btn("ᴏᴘᴇɴ ғɪʟᴇ", safe_url, "success", E_GLOBE, ""))
                    )
                    await rich_edit(status, content)
            except Exception:
                log.exception("ShizuBox command failed")
                await _edit(status, "Upload failed. Please try again later.")
    finally:
        _users.discard(user)
