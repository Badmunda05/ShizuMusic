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
from richgram import rich_esc


def _t(lang: Optional[dict], key: str, default: str) -> str:
    return (lang or {}).get(key, default)


def _tg_btn(
    text: str,
    callback_data: str,
    style: Optional[str] = None,
    emoji_id: Optional[str] = None,
) -> str:
    style_attr = f' style="{style}"' if style else ""
    icon_attr = f' icon_custom_emoji_id="{emoji_id}"' if emoji_id else ""
    return (
        f'<tg-button type="callback_data"{style_attr}{icon_attr} '
        f'data="{callback_data}">{text}</tg-button>'
    )


def _url_btn(
    text: str,
    url: str,
    style: Optional[str] = None,
    emoji_id: Optional[str] = None,
) -> str:
    """Rich-message URL button with optional custom emoji icon."""
    style_attr = f' style="{style}"' if style else ""
    icon_attr = f' icon_custom_emoji_id="{emoji_id}"' if emoji_id else ""
    return (
        f'<tg-button type="url"{style_attr}{icon_attr} '
        f'url="{url}">{text}</tg-button>'
    )


def _lbl(lang: Optional[dict], key: str, default: str) -> str:
    """Localized label, HTML-escaped (labels contain '&')."""
    return rich_esc(_t(lang, key, default))


def random_style() -> Optional[str]:
    """Random button colour — changes on every redraw."""
    return random.choice(["success", "danger", None])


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
            _tg_btn("sᴋɪᴘ", "skip", random_style(), "5929509352095354418"),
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

    html += (
        _row(
            _tg_btn(
                autoplay_label,
                "autoplay_toggle",
                random_style(),
                "5084979757905347540" if autoplay_on else "5134202243486057363",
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
    """Inline 'Support' / 'Updates' pill buttons for rich messages."""
    return (
        "<p>"
        + _url_btn(_t(lang, "pill_support", "sᴜᴘᴘᴏʀᴛ"), config.SUPPORT_GROUP, random_style(), "5933723668495470258")
        + " "
        + _url_btn(_t(lang, "pill_updates", "ᴜᴘᴅᴀᴛᴇs"), config.UPDATES_CHANNEL, random_style(), "5958472661624426340")
        + "</p>"
    )


# ═════════════════════════════════════════════════════════════════════════════
# QUEUE
# ═════════════════════════════════════════════════════════════════════════════
def skip_clear_kb(lang: Optional[dict] = None) -> str:
    return _row(
        _tg_btn(_lbl(lang, "btn_skip", "⌯ sᴋɪᴘ ⌯"), "skip", random_style(), "5929509352095354418"),
        _tg_btn(_lbl(lang, "btn_clear", "⌯ ᴄʟᴇᴀʀ ⌯"), "clear", random_style(), "5927022501606460935"),
    )


# ═════════════════════════════════════════════════════════════════════════════
# SUPPORT / REPO
# ═════════════════════════════════════════════════════════════════════════════
def support_kb(lang: Optional[dict] = None) -> str:
    return _row(
        _url_btn(_lbl(lang, "btn_support", "sᴜᴘᴘᴏʀᴛ"), config.SUPPORT_GROUP, random_style(), "5933723668495470258"),
    )


def repo_kb(source_url: str, lang: Optional[dict] = None) -> str:
    return (
        _row(
            _url_btn(_lbl(lang, "btn_source", "sᴏᴜʀᴄᴇ ᴄᴏᴅᴇ"), source_url, random_style(), "5926991217064676693"),
            _url_btn(_lbl(lang, "btn_fork", "ғᴏʀᴋ"), source_url, random_style(), "5219834485389927168"),
        )
        + _row(
            _url_btn(_lbl(lang, "btn_support", "sᴜᴘᴘᴏʀᴛ"), config.SUPPORT_GROUP, random_style(), "5933723668495470258"),
            _url_btn(_lbl(lang, "btn_updates", "ᴜᴘᴅᴀᴛᴇs"), config.UPDATES_CHANNEL, random_style(), "5958472661624426340"),
        )
    )


# ═════════════════════════════════════════════════════════════════════════════
# ADMIN INVITE
# ═════════════════════════════════════════════════════════════════════════════
def make_admin_kb(bot_id: int, styled: bool = False, lang: Optional[dict] = None) -> str:
    return _row(
        _url_btn(
            _lbl(lang, "btn_make_admin", "ᴍᴀᴋᴇ ᴍᴇ ᴀᴅᴍɪɴ"),
            f"tg://user?id={bot_id}",
            "danger",
            "5116116063188157350",
        ),
    )


def added_by_kb(user_id: int, user_name: str) -> InlineKeyboardMarkup:
    return InlineKeyboardMarkup([[
        InlineKeyboardButton(f"👤 {user_name}", user_id=user_id),
    ]])


# ═════════════════════════════════════════════════════════════════════════════
# /start
# ═════════════════════════════════════════════════════════════════════════════
def start_private_kb(lang: Optional[dict] = None) -> str:
    return (
        _row(_url_btn(_lbl(lang, "btn_add_me", "ᴧᴅᴅ мᴇ ʙᴧʙʏ"), f"{config.BOT_LINK}?startgroup=true", random_style(), "5926907555396718571"))
        + _row(
            _url_btn(_lbl(lang, "btn_support", "sᴜᴘᴘᴏʀᴛ"), config.SUPPORT_GROUP, random_style(), "5933723668495470258"),
            _url_btn(_lbl(lang, "btn_updates", "ᴜᴘᴅᴀᴛᴇs"), config.UPDATES_CHANNEL, random_style(), "5958472661624426340"),
        )
        + _row(_tg_btn(_lbl(lang, "btn_help", "ʜᴇʟᴘ & ᴄᴏᴍᴍᴀɴᴅs"), "show_help", random_style(), "5219834485389927168"))
        + _row(
            _url_btn(_lbl(lang, "btn_owner", "ᴏᴡɴᴇʀ"), f"tg://user?id={config.OWNER_ID}", random_style(), "5116116063188157350"),
            _url_btn(_lbl(lang, "btn_source_short", "sᴏᴜʀᴄᴇ"), "https://github.com/Badmunda05/ShizuMusic/fork", random_style(), "5926991217064676693"),
        )
        + _row(_tg_btn(_lbl(lang, "btn_language", "ʟᴀɴɢᴜᴀɢᴇ"), "show_lang", random_style(), "5206587423269593472"))
    )


def start_group_kb(lang: Optional[dict] = None) -> str:
    return (
        _row(
            _url_btn(_lbl(lang, "btn_add_me", "ᴧᴅᴅ мᴇ ʙᴧʙʏ"), f"{config.BOT_LINK}?startgroup=true", random_style(), "5926907555396718571"),
            _url_btn(_lbl(lang, "btn_support", "sᴜᴘᴘᴏʀᴛ"), config.SUPPORT_GROUP, random_style(), "5933723668495470258"),
        )
        + _row(_tg_btn(_lbl(lang, "btn_help", "ʜᴇʟᴘ & ᴄᴏᴍᴍᴀɴᴅs"), "show_help", random_style(), "5219834485389927168"))
    )


# ═════════════════════════════════════════════════════════════════════════════
# HELP MENU
# ═════════════════════════════════════════════════════════════════════════════
def _help_grid(lang: Optional[dict] = None) -> str:
    def b(key: str, default: str, data: str, eid: str) -> str:
        return _tg_btn(_lbl(lang, key, default), data, random_style(), eid)

    return (
        _row(
            b("help_btn_admin", "ᴧᴅᴍɪɴ", "help_admin", "5116116063188157350"),
            b("help_btn_autoplay", "ᴧ-ᴘʟᴀʏ", "help_autoplay", "5134202243486057363"),
            b("help_btn_gcast", "ɢ-ᴄᴧsᴛ", "help_gcast", "5958472661624426340"),
        )
        + _row(
            b("help_btn_blchat", "ʙʟ-ᴄʜᴧᴛ", "help_blchat", "5927022501606460935"),
            b("help_btn_blusers", "ʙʟ-ᴜsᴇʀs", "help_blusers", "5927022501606460935"),
            b("help_btn_ping", "ᴘɪɴɢ", "help_ping", "5134183530313548836"),
        )
        + _row(
            b("help_btn_play", "ᴘʟᴀʏ", "help_play", "5933749305155260825"),
            b("help_btn_speed", "sᴘᴇᴇᴅ", "help_speed", "5929229483436412274"),
            b("help_btn_info", "ɪɴғᴏ", "help_info", "5926941352494370375"),
        )
        + _row(
            b("help_btn_playlist", "ᴘʟᴀʏʟɪsᴛ", "help_playlist", "5929509352095354418"),
            b("help_btn_channel", "ᴄʜᴀɴɴᴇʟ", "help_channel", "5958472661624426340"),
        )
    )


def help_menu_kb(lang: Optional[dict] = None) -> str:
    return _help_grid(lang) + _row(
        _tg_btn(_lbl(lang, "btn_close", "⌯ ᴄʟᴏsᴇ ⌯"), "close_help", "danger", "5122933683820430249"),
    )


def help_menu_home_kb(lang: Optional[dict] = None) -> str:
    return _help_grid(lang) + _row(
        _tg_btn(_lbl(lang, "btn_home", "⌯ ʜᴏᴍᴇ ⌯"), "go_back", random_style(), "5084979757905347540"),
    )


def help_back_kb(lang: Optional[dict] = None) -> str:
    return (
        _row(_tg_btn(_lbl(lang, "btn_back", "⌯ ʙᴀᴄᴋ ⌯"), "show_help", random_style(), "5084979757905347540"))
        + _row(_tg_btn(_lbl(lang, "btn_close", "⌯ ᴄʟᴏsᴇ ⌯"), "close_help", "danger", "5122933683820430249"))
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
            "5084979757905347540" if code == current else None,
        )
        for code, name in languages_present.items()
    ]
    html = "".join(
        _row(*buttons[i:i + row_width]) for i in range(0, len(buttons), row_width)
    )
    if show_home:
        html += _row(_tg_btn(_lbl(lang, "btn_home", "⌯ ʜᴏᴍᴇ ⌯"), "go_back", random_style(), "5084979757905347540"))
    html += _row(_tg_btn(_lbl(lang, "btn_close", "⌯ ᴄʟᴏsᴇ ⌯"), "close_help", "danger", "5122933683820430249"))
    return html
