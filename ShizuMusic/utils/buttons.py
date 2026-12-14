# ═══════════════════════════════════════════════════════════════
#                     🎵 SHIZUMUSIC
#
#                   © 2026 BAD MUNDA
#
#                Developed with ❤️ by Bad Munda
#
#             Do not remove or alter the original credits.
#
#           Copyright © 2026 Bad Munda. All rights reserved.
# ═══════════════════════════════════════════════════════════════

import random
from typing import Optional

from pyrogram.types import InlineKeyboardButton, InlineKeyboardMarkup

import config
from ShizuMusic.utils.db import is_thumbnail_enabled
from ShizuMusic.utils.formatters import progress_bar
from nextgram import rich_esc


def _t(lang: Optional[dict], key: str, default: str) -> str:
    return (lang or {}).get(key, default)


# ─── Premium emoji map (id → plain fallback) ───────────────────────────────
# All IDs sourced from your all_emojis.json (TgAndroidIcons / vector packs)
_EMOJI_ALT = {
    # ── PLAYER ──
    "6007938409857815902": "🎧",   # progress bar / play context   (TgAndroidIcons)
    "5891249688933305846": "🎵",   # music note                     (TgAndroidIcons)
    "5915480455603295660": "🎶",   # music notes double             (TgAndroidIcons)
    "5890997763331591703": "🔊",   # speaker / audio                (TgAndroidIcons)
    "5890838600433536921": "🔇",   # muted                          (TgAndroidIcons)
    "6028482475385164542": "⏩",   # skip / fast-forward            (TgAndroidIcons)
    "5222148368955877900": "🔥",   # resume / fire                  (vector_icons)
    "5377377257356537351": "🌙",   # pause / moon                   (vector_icons)
    "5872829476143894491": "🚫",   # stop / end / block             (TgAndroidIcons)
    "5359543311897998264": "⏸",   # pause symbol                   (NewsEmoji)
    "5264919878082509254": "▶️",   # play arrow                     (NewsEmoji)
    # ── STATUS / TOGGLE ──
    "5776375003280838798": "✅",   # ON / enabled                   (TgAndroidIcons)
    "5219899949281453881": "✅",   # tick (vector alt)              (vector_icons)
    "5222108309795908493": "✨",   # sparkle / help                 (vector_icons)
    "5931621672846103580": "💫",   # autoplay-off / sparkle         (TgAndroidIcons)
    "5985833664884250583": "📱",   # updates / phone                (TgAndroidIcons)
    "5878528779612639546": "🖼",   # thumbnail                      (TgAndroidIcons — alias)
    # ── NAVIGATION / UI ──
    "5289862389552919154": "🦋",   # source / butterfly             (vector_icons)
    "5391034312759980875": "🥷",   # owner / ninja                  (vector_icons)
    "5877260593903177342": "⚙",   # speed / settings               (TgAndroidIcons)
    "5877495434124988415": "📎",   # info / attachment              (TgAndroidIcons)
    "5409109841538994759": "🌈",   # language / rainbow             (NewsEmoji)
    "5879585266426973039": "🌐",   # language globe                 (TgAndroidIcons)
    "5886666250158870040": "💬",   # support / chat                 (TgAndroidIcons)
    "5872829476143894491": "🚫",   # block / ban                    (TgAndroidIcons)
    "5897607722295103204": "🧪",   # ping / lab                     (TgAndroidIcons)
    "5878528779612639546": "🖼",   # thumbnail                      (TgAndroidIcons — alias)
    # ── CLOSE / BACK ──
    "5778527486270770928": "❌",   # close / cancel                 (TgAndroidIcons)
    "5219899949281453881": "✅",   # back / home tick               (vector_icons)
    "5967822972931542886": "🏠",   # home                           (TgAndroidIcons)
    # ── BROADCAST / CHANNEL ──
    "5771695636411847302": "📢",   # gcast / announce               (TgAndroidIcons)
    "5771868281212245617": "📢",   # channel alt                    (TgAndroidIcons)
    # ── PLAYLIST ──
    "5843862283964390528": "🔖",   # playlist / bookmark            (TgAndroidIcons)
    "5929509352095354418": "🎺",   # skip (original keep)
    "5926941352494370375": "📎",   # info (original keep)
}

# Deduplicate: last-write wins (Python dict). Keep unique entries only.
_EMOJI_ALT = {
    # PLAYER
    "6007938409857815902": "🎧",
    "5891249688933305846": "🎵",
    "5915480455603295660": "🎶",
    "5890997763331591703": "🔊",
    "5890838600433536921": "🔇",
    "6028482475385164542": "⏩",
    "5222148368955877900": "🔥",
    "5377377257356537351": "🌙",
    "5872829476143894491": "🚫",
    "5359543311897998264": "⏸",
    "5264919878082509254": "▶️",
    # STATUS / TOGGLE
    "5776375003280838798": "✅",
    "5219899949281453881": "✅",
    "5222108309795908493": "✨",
    "5931621672846103580": "💫",
    "5985833664884250583": "📱",
    # NAVIGATION / UI
    "5289862389552919154": "🦋",
    "5391034312759980875": "🥷",
    "5877260593903177342": "⚙",
    "5877495434124988415": "📎",
    "5409109841538994759": "🌈",
    "5879585266426973039": "🌐",
    "5886666250158870040": "💬",
    "5897607722295103204": "🧪",
    # CLOSE / BACK / HOME
    "5778527486270770928": "❌",
    "5967822972931542886": "🏠",
    # BROADCAST / CHANNEL
    "5771695636411847302": "📢",
    "5771868281212245617": "📢",
    # PLAYLIST
    "5843862283964390528": "🔖",
    # EXTRA IDs used in yml strings
    "5274099962655816924": "❗",   # alert / siren
    "5992453811510186287": "❤️",   # heart / support
    "5963213811597970978": "🎁",   # gift / added to queue
    "5886366951067883092": "💤",   # sleep / empty queue
    "5877318502947229960": "💻",   # laptop / downloading
    "5924719252379537729": "🤔",   # thinking / dupe
    "5778550614669660455": "⏲",   # clock / cooldown
    # SKIP / MUSIC (legacy ids kept for compat)
    "5929509352095354418": "🎺",
    "5926941352494370375": "📎",
}


def _e(emoji_id: str) -> str:
    """Return rendered premium (or plain) emoji — no trailing space."""
    alt = _EMOJI_ALT.get(emoji_id, "•")
    if config.PREMIUM_EMOJI:
        return f'<emoji id="{emoji_id}">{alt}</emoji>'
    return alt


def _emoji_prefix(emoji_id: Optional[str]) -> str:
    if not emoji_id:
        return ""
    return _e(emoji_id) + " "


def _emoji_suffix(emoji_id: Optional[str]) -> str:
    if not emoji_id:
        return ""
    return " " + _e(emoji_id)


def _wrap(text: str, emoji_id: Optional[str], suffix_id: Optional[str] = None) -> str:
    """Front emoji + text + back emoji.
    suffix_id=None  → same emoji both sides
    suffix_id=''    → no suffix
    suffix_id='xxx' → different suffix emoji"""
    front = _emoji_prefix(emoji_id)
    if suffix_id is None:
        back = _emoji_suffix(emoji_id)
    elif suffix_id == "":
        back = ""
    else:
        back = _emoji_suffix(suffix_id)
    return front + text + back


def _tg_btn(
    text: str,
    callback_data: str,
    style: Optional[str] = None,
    emoji_id: Optional[str] = None,
    suffix_id: Optional[str] = None,
) -> str:
    style_attr = f' style="{style}"' if style else ""
    label = _wrap(text, emoji_id, suffix_id)
    return (
        f'<tg-button type="callback_data"{style_attr} '
        f'data="{callback_data}">{label}</tg-button>'
    )


def _url_btn(
    text: str,
    url: str,
    style: Optional[str] = None,
    emoji_id: Optional[str] = None,
    suffix_id: Optional[str] = None,
) -> str:
    style_attr = f' style="{style}"' if style else ""
    label = _wrap(text, emoji_id, suffix_id)
    return (
        f'<tg-button type="url"{style_attr} '
        f'url="{url}">{label}</tg-button>'
    )


def _lbl(lang: Optional[dict], key: str, default: str) -> str:
    return rich_esc(_t(lang, key, default))


def random_style() -> Optional[str]:
    return random.choice(["success", "danger", None])

def _row(*buttons: str) -> str:
    return "<tg-button-row>" + "".join(buttons) + "</tg-button-row>"


# ════════════════════════════════════════════════════════════════
# EMOJI CONSTANTS  (all from your all_emojis.json)
# ════════════════════════════════════════════════════════════════
# Player
E_HEADPHONES   = "6007938409857815902"   # 🎧 progress bar
E_RESUME       = "5222148368955877900"   # 🔥 resume
E_PAUSE        = "5377377257356537351"   # 🌙 pause
E_SKIP         = "6028482475385164542"   # ⏩ skip
E_STOP         = "5872829476143894491"   # 🚫 end/stop
E_AUTOPLAY_ON  = "5776375003280838798"   # ✅ autoplay on
E_AUTOPLAY_OFF = "5931621672846103580"   # 💫 autoplay off
E_THUMB_ON     = "5222108309795908493"   # ✨ thumb on
E_THUMB_OFF    = "5377377257356537351"   # 🌙 thumb off
E_CLOSE        = "5778527486270770928"   # ❌ close
E_BACK         = "5776375003280838798"   # ✅ back/home
E_HOME         = "5967822972931542886"   # 🏠 home
# Music
E_MUSIC        = "5891249688933305846"   # 🎵 play/music
E_NOTES        = "5915480455603295660"   # 🎶 music notes
E_SPEAKER      = "5890997763331591703"   # 🔊 audio
# Support / social
E_SUPPORT      = "5886666250158870040"   # 💬 support
E_UPDATES      = "5985833664884250583"   # 📱 updates
E_BROADCAST    = "5771695636411847302"   # 📢 gcast
# Source / repo
E_SOURCE       = "5289862389552919154"   # 🦋 source (double)
# Language
E_LANGUAGE     = "5409109841538994759"   # 🌈 language rainbow
E_GLOBE        = "5879585266426973039"   # 🌐 globe
# Help / sections
E_ADMIN        = "5391034312759980875"   # 🥷 admin
E_AUTOPLAY_H   = "5931621672846103580"   # 💫 autoplay help
E_BLCHAT       = "5872829476143894491"   # 🚫 bl-chat
E_BLUSERS      = "5872829476143894491"   # 🚫 bl-users
E_PING         = "5897607722295103204"   # 🧪 ping
E_PLAY_H       = "5891249688933305846"   # 🎵 play help
E_SPEED        = "5877260593903177342"   # ⚙  speed
E_INFO         = "5877495434124988415"   # 📎 info
E_PLAYLIST     = "5843862283964390528"   # 🔖 playlist
E_CHANNEL      = "5771868281212245617"   # 📢 channel
# Owner / add
E_OWNER        = "5391034312759980875"   # 🥷 owner
E_ADD          = "5222148368955877900"   # 🔥 add me baby


# ═════════════════════════════════════════════════════════════════════════════
# PLAYER CONTROLS
# ═════════════════════════════════════════════════════════════════════════════
def _bar_style(elapsed: float, total: float) -> Optional[str]:
    pct = int((elapsed / total) * 100) if total else 0
    if pct <= 10:
        return None
    if pct < 20:
        return "success"
    if pct < 30:
        return "danger"
    if pct < 40:
        return None
    if pct < 50:
        return "success"
    if pct < 60:
        return "danger"
    if pct < 70:
        return None
    if pct < 80:
        return "success"
    if pct < 95:
        return "danger"
    return None


def _row(*buttons: str) -> str:
    """One full-width row of buttons."""
    return "<tg-button-row>" + "".join(buttons) + "</tg-button-row>"


# ═════════════════════════════════════════════════════════════════════════════
# PLAYER CONTROLS  (now-playing message + /seek result)
# ═════════════════════════════════════════════════════════════════════════════
def player_controls_kb(
    elapsed: float,
    total: float,
    chat_id: Optional[int] = None,
    lang: Optional[dict] = None,
) -> str:
    bar = progress_bar(elapsed, total)
    html = (
        _row(_tg_btn(rich_esc(bar), "noop", _bar_style(elapsed, total), "5933749305155260825"))
        + _row(
            _tg_btn("ʀᴇsᴜᴍᴇ", "resume", random_style(), "5926907555396718571"),
            _tg_btn("ᴘᴀᴜsᴇ", "pause", random_style(), "5407085262675138025"),
            _tg_btn("sᴋɪᴘ", "skip", random_style(), "5926907555396718571"),
            _tg_btn("ᴇɴᴅ", "stop", random_style(), "5927022501606460935"),
        )
    )

    if chat_id is None:
        return html

    thumb_on = is_thumbnail_enabled(chat_id)
    try:
        from ShizuMusic.core.autoplay import is_autoplay
        autoplay_on = is_autoplay(chat_id)
    except Exception:
        autoplay_on = False

    autoplay_label = (
        _t(lang, "btn_autoplay_on", "ᴀᴜᴛᴏᴘʟᴀʏ | ᴏɴ") if autoplay_on
        else _t(lang, "btn_autoplay_off", "ᴀᴜᴛᴏᴘʟᴀʏ | ᴏғғ")
    )
    thumb_label = (
        _t(lang, "btn_thumb_on", "ᴛʜᴜᴍʙ | ᴏɴ") if thumb_on
        else _t(lang, "btn_thumb_off", "ᴛʜᴜᴍʙ | ᴏғғ")
    )
    close_label = _t(lang, "btn_close", "⌯ ᴄʟᴏsᴇ ⌯")

    # no emoji inside the label text (🔁 / 🖼) — just "• ᴀᴜᴛᴏᴘʟᴀʏ | ᴏғғ •"
    import re as _re
    _no_emoji = lambda t: _re.sub(r"^[^\w]+", "", t or "").strip()
    autoplay_label = _no_emoji(autoplay_label)
    thumb_label = _no_emoji(thumb_label)

    html += (
        _row(
            _tg_btn(
                autoplay_label,
                "autoplay_toggle",
                random_style(),
                "5219834485389927168" if autoplay_on else "5407085262675138025",
            ),
            _tg_btn(
                thumb_label,
                "thumb_toggle",
                random_style(),
                "5219834485389927168" if thumb_on else "5407085262675138025",
            ),
        )
        + _row(_tg_btn(close_label, "close_player", "danger", "5122933683820430249"))
    )
    return html
    



def support_updates_pills(lang: Optional[dict] = None) -> str:
    """Inline Support / Updates pill buttons — 💬 and 📱 premium emoji."""
    return (
        "<p>"
        + _url_btn(_t(lang, "pill_support", "sᴜᴘᴘᴏʀᴛ"), config.SUPPORT_GROUP, random_style(), E_SUPPORT)
        + " "
        + _url_btn(_t(lang, "pill_updates", "ᴜᴘᴅᴀᴛᴇs"), config.UPDATES_CHANNEL, random_style(), E_UPDATES)
        + "</p>"
    )


# ═════════════════════════════════════════════════════════════════════════════
# QUEUE
# ═════════════════════════════════════════════════════════════════════════════
def skip_clear_kb(lang: Optional[dict] = None) -> str:
    return _row(
        _tg_btn(_lbl(lang, "btn_skip", "⌯ sᴋɪᴘ ⌯"), "skip", random_style(), E_SKIP),
        _tg_btn(_lbl(lang, "btn_clear", "⌯ ᴄʟᴇᴀʀ ⌯"), "clear", random_style(), E_STOP),
    )


# ═════════════════════════════════════════════════════════════════════════════
# SUPPORT / REPO
# ═════════════════════════════════════════════════════════════════════════════
def support_kb(lang: Optional[dict] = None) -> str:
    return _row(
        _url_btn(_lbl(lang, "btn_support", "sᴜᴘᴘᴏʀᴛ"), config.SUPPORT_GROUP, random_style(), E_SUPPORT),
    )


def repo_kb(source_url: str, lang: Optional[dict] = None) -> str:
    # source: 🦋 both sides (double premium)
    source_btn = _url_btn(
        _lbl(lang, "btn_source", "sᴏᴜʀᴄᴇ ᴄᴏᴅᴇ"),
        source_url,
        random_style(),
        E_SOURCE, E_SOURCE,
    )
    return (
        _row(
            source_btn,
            _url_btn(_lbl(lang, "btn_fork", "ғᴏʀᴋ"), source_url, random_style(), E_NOTES),
        )
        + _row(
            _url_btn(_lbl(lang, "btn_support", "sᴜᴘᴘᴏʀᴛ"), config.SUPPORT_GROUP, random_style(), E_SUPPORT),
            _url_btn(_lbl(lang, "btn_updates", "ᴜᴘᴅᴀᴛᴇs"), config.UPDATES_CHANNEL, random_style(), E_UPDATES),
        )
    )


# ═════════════════════════════════════════════════════════════════════════════
# ADMIN INVITE
# ═════════════════════════════════════════════════════════════════════════════
def make_admin_kb(bot_id: int, styled: bool = False, lang: Optional[dict] = None) -> str:
    return _row(
        _url_btn(
            _lbl(lang, "btn_make_admin", "ᴍᴀᴋᴇ ᴍᴇ ᴀᴅᴍɪɴ"),
            f"{config.BOT_LINK}?startgroup=true&admin=delete_messages+manage_video_chats+invite_users",
            "danger",
            E_ADMIN,
        ),
    )


def added_by_kb(username: Optional[str], user_name: str) -> Optional[InlineKeyboardMarkup]:
    """Button by @username only — user-id buttons fail on privacy settings."""
    if not username:
        return None
    return InlineKeyboardMarkup([[
        InlineKeyboardButton(f"👤 {user_name}", url=f"https://t.me/{username}"),
    ]])


# ═════════════════════════════════════════════════════════════════════════════
# /start
# ═════════════════════════════════════════════════════════════════════════════
def start_private_kb(lang: Optional[dict] = None) -> str:
    return (
        # 🔥 ᴧᴅᴅ мᴇ ʙᴧʙʏ 🔥
        _row(_url_btn(_lbl(lang, "btn_add_me", "ᴧᴅᴅ мᴇ ʙᴧʙʏ"), f"{config.BOT_LINK}?startgroup=true", random_style(), E_ADD))
        # 💬 sᴜᴘᴘᴏʀᴛ 💬  |  📱 ᴜᴘᴅᴀᴛᴇs 📱
        + _row(
            _url_btn(_lbl(lang, "btn_support", "sᴜᴘᴘᴏʀᴛ"), config.SUPPORT_GROUP, random_style(), E_SUPPORT),
            _url_btn(_lbl(lang, "btn_updates", "ᴜᴘᴅᴀᴛᴇs"), config.UPDATES_CHANNEL, random_style(), E_UPDATES),
        )
        # ✨ ʜᴇʟᴘ & ᴄᴏᴍᴍᴀɴᴅs ✨
        + _row(_tg_btn(_lbl(lang, "btn_help", "ʜᴇʟᴘ & ᴄᴏᴍᴍᴀɴᴅs"), "show_help", random_style(), E_THUMB_ON))
        # 🥷 ᴏᴡɴᴇʀ 🥷  |  🦋 sᴏᴜʀᴄᴇ 🦋 (double)
        + _row(
            *([_url_btn(_lbl(lang, "btn_owner", "ᴏᴡɴᴇʀ"), f"https://t.me/{config.OWNER_USER}", random_style(), E_OWNER)] if config.OWNER_USER else []),
            _url_btn(_lbl(lang, "btn_source_short", "sᴏᴜʀᴄᴇ"), "https://github.com/Badmunda05/ShizuMusic/fork", random_style(), E_SOURCE, E_SOURCE),
        )
        # 🌈 ʟᴀɴɢᴜᴀɢᴇ 🌈
        + _row(_tg_btn(_lbl(lang, "btn_language", "ʟᴀɴɢᴜᴀɢᴇ"), "show_lang", random_style(), E_LANGUAGE))
    )


def start_group_kb(lang: Optional[dict] = None) -> str:
    return (
        _row(
            _url_btn(_lbl(lang, "btn_add_me", "ᴧᴅᴅ мᴇ ʙᴧʙʏ"), f"{config.BOT_LINK}?startgroup=true", random_style(), E_ADD),
            _url_btn(_lbl(lang, "btn_support", "sᴜᴘᴘᴏʀᴛ"), config.SUPPORT_GROUP, random_style(), E_SUPPORT),
        )
        + _row(_tg_btn(_lbl(lang, "btn_help", "ʜᴇʟᴘ & ᴄᴏᴍᴍᴀɴᴅs"), "show_help", random_style(), E_THUMB_ON))
    )


# ═════════════════════════════════════════════════════════════════════════════
# HELP MENU
# ═════════════════════════════════════════════════════════════════════════════
def _help_grid(lang: Optional[dict] = None) -> str:
    def b(key: str, default: str, data: str, eid: str) -> str:
        return _tg_btn(_lbl(lang, key, default), data, random_style(), eid)

    return (
        _row(
            b("help_btn_admin",    "ᴧᴅᴍɪɴ",    "help_admin",    E_ADMIN),
            b("help_btn_autoplay", "ᴧ-ᴘʟᴀʏ",   "help_autoplay", E_AUTOPLAY_H),
            b("help_btn_gcast",    "ɢ-ᴄᴧsᴛ",   "help_gcast",    E_BROADCAST),
        )
        + _row(
            b("help_btn_blchat",  "ʙʟ-ᴄʜᴧᴛ",  "help_blchat",  E_BLCHAT),
            b("help_btn_blusers", "ʙʟ-ᴜsᴇʀs", "help_blusers", E_BLUSERS),
            b("help_btn_ping",    "ᴘɪɴɢ",      "help_ping",    E_PING),
        )
        + _row(
            b("help_btn_play",     "ᴘʟᴀʏ",    "help_play",     E_PLAY_H),
            b("help_btn_speed",    "sᴘᴇᴇᴅ",   "help_speed",    E_SPEED),
            b("help_btn_info",     "ɪɴғᴏ",    "help_info",     E_INFO),
        )
        + _row(
            b("help_btn_playlist", "ᴘʟᴀʏʟɪsᴛ", "help_playlist", E_PLAYLIST),
            b("help_btn_channel",  "ᴄʜᴀɴɴᴇʟ",  "help_channel",  E_CHANNEL),
        )
    )


def help_menu_kb(lang: Optional[dict] = None) -> str:
    return _help_grid(lang) + _row(
        _tg_btn(_lbl(lang, "btn_close", "⌯ ᴄʟᴏsᴇ ⌯"), "close_help", "danger", E_CLOSE),
    )


def help_menu_home_kb(lang: Optional[dict] = None) -> str:
    return _help_grid(lang) + _row(
        _tg_btn(_lbl(lang, "btn_home", "⌯ ʜᴏᴍᴇ ⌯"), "go_back", random_style(), E_BACK),
    )


def help_back_kb(lang: Optional[dict] = None) -> str:
    return (
        _row(_tg_btn(_lbl(lang, "btn_back", "⌯ ʙᴀᴄᴋ ⌯"), "show_help", random_style(), E_BACK))
        + _row(_tg_btn(_lbl(lang, "btn_close", "⌯ ᴄʟᴏsᴇ ⌯"), "close_help", "danger", E_CLOSE))
    )


# ═════════════════════════════════════════════════════════════════════════════
# /language
# ═════════════════════════════════════════════════════════════════════════════
def language_kb(
    languages_present: dict,
    current: str,
    row_width: int = 2,
    lang: Optional[dict] = None,
    show_home: bool = False,
) -> str:
    buttons = [
        _tg_btn(
            rich_esc(f"✓ {name}" if code == current else name),
            f"setlang:{code}",
            random_style(),
            # 🌈 front always; selected → 🌈 back too (double rainbow)
            E_LANGUAGE,
            E_LANGUAGE if code == current else "",
        )
        for code, name in languages_present.items()
    ]
    html = "".join(
        _row(*buttons[i:i + row_width]) for i in range(0, len(buttons), row_width)
    )
    if show_home:
        html += _row(_tg_btn(_lbl(lang, "btn_home", "⌯ ʜᴏᴍᴇ ⌯"), "go_back", random_style(), E_BACK))
    html += _row(_tg_btn(_lbl(lang, "btn_close", "⌯ ᴄʟᴏsᴇ ⌯"), "close_help", "danger", E_CLOSE))
    return html
