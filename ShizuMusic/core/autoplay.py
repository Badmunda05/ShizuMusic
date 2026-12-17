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
#
#              
# ═══════════════════════════════════════════════════════════════

import asyncio
import logging
import uuid
import aiohttp
import re
from collections import deque
from typing import Dict, List, Optional

import config

from ShizuMusic.core.queue import add_to_queue, get_queue
from ShizuMusic.utils.db import (
    get_autoplay_lang as _db_get_lang,
    get_autoplay_mood as _db_get_mood,
    is_autoplay_enabled as _db_get_enabled,
    set_autoplay_enabled as _db_set_enabled,
    set_autoplay_lang as _db_set_lang,
    set_autoplay_mood as _db_set_mood,
)
from ShizuMusic.utils.youtube import extract_video_id

logger = logging.getLogger(__name__)
AUTOPLAY_TAG = "🔁 AutoPlay"

# ==========================================
# CONFIGURATION
# ==========================================
AUTOPLAY_BUFFER_SIZE = 5
HISTORY_SIZE = 80             
FETCH_TIMEOUT = 35  

# ==========================================
# STATE 
# ==========================================
_enabled: Dict[int, bool] = {}           
_buffer: Dict[int, List[dict]] = {}      
_history: Dict[int, deque] = {}          
_tasks: Dict[int, "asyncio.Task"] = {}  
_locks: Dict[int, asyncio.Lock] = {}   
_sessions = {}
_seeds = {}
_YT_ID = re.compile(r"^[A-Za-z0-9_-]{11}$")

# ==========================================
# ON / OFF + LANG / MOOD 
# ==========================================
def is_autoplay(chat_id: int) -> bool:
    mode = _enabled.get(chat_id)
    if mode is not None:
        return mode
    mode = _db_get_enabled(chat_id)
    _enabled[chat_id] = mode
    return mode


def get_autoplay_lang(chat_id: int) -> str:
    return _db_get_lang(chat_id) or "auto"


def set_autoplay_lang(chat_id: int, lang: str) -> None:
    _db_set_lang(chat_id, lang)
    reset_autoplay_state(chat_id)


def get_autoplay_mood(chat_id: int) -> str:
    return _db_get_mood(chat_id) or "any"


def set_autoplay_mood(chat_id: int, mood: str) -> None:
    _db_set_mood(chat_id, mood)
    reset_autoplay_state(chat_id)


def start_autoplay(chat_id: int) -> None:
    """Turn AutoPlay ON for this chat."""
    _enabled[chat_id] = True
    _db_set_enabled(chat_id, True)
    current = get_queue(chat_id)
    if current:
        schedule_prefetch(chat_id, current[0])


def stop_autoplay(chat_id: int) -> None:
    """Turn AutoPlay OFF for this chat — only /autoplay off (or the toggle) calls this."""
    _enabled[chat_id] = False
    _db_set_enabled(chat_id, False)
    reset_autoplay_state(chat_id)


def reset_autoplay_state(chat_id: int) -> None:
    _sessions.pop(chat_id, None)
    _seeds.pop(chat_id, None)
    _buffer.pop(chat_id, None)
    task = _tasks.pop(chat_id, None)
    if task and not task.done():
        task.cancel()


def toggle_autoplay(chat_id: int) -> bool:
    enable = not is_autoplay(chat_id)
    if enable:
        start_autoplay(chat_id)
    else:
        stop_autoplay(chat_id)
    return enable


def _seed_id(track: Optional[dict]) -> Optional[str]:
    """YouTube id of a queue item (None if it can't be determined)."""
    if not track:
        return None
    vid = track.get("vidid")
    if isinstance(vid, str) and _YT_ID.match(vid):
        return vid
    vid = extract_video_id(track.get("url") or "")
    return vid if isinstance(vid, str) and _YT_ID.match(vid) else None


def _to_seconds(value) -> int:
    if value is None:
        return 0
    if isinstance(value, (int, float)):
        return int(value)
    try:
        return sum(
            int(x) * 60 ** i
            for i, x in enumerate(reversed(str(value).strip().split(":")))
        )
    except Exception:
        return 0


def _fmt_duration(sec: int) -> str:
    sec = int(sec)
    h, rest = divmod(sec, 3600)
    m, s = divmod(rest, 60)
    return f"{h}:{m:02d}:{s:02d}" if h else f"{m}:{s:02d}"


def _candidate(vid, title, duration, channel="") -> Optional[dict]:
    if not vid or not title:
        return None
    sec = _to_seconds(duration)
    return {
        "id": vid,
        "title": str(title).strip(),
        "duration_sec": sec,
        "duration_min": _fmt_duration(sec) if sec else "0:00",
        "channel": (channel or "").lower(),
    }


def remember(chat_id: int, track: Optional[dict]):
    """Remember a played song so autoplay never repeats it."""
    if not track:
        return
    vid = _seed_id(track)
    title = track.get("title") or ""
    hist = _history.setdefault(chat_id, deque(maxlen=HISTORY_SIZE))
    if hist and hist[-1]["vidid"] == vid and hist[-1]["title"] == title:
        return
    hist.append({"vidid": vid, "title": title})


def _is_dup(chat_id: int, vid: str, title: str) -> bool:
    # Playback safety only; recommendation filtering belongs to the API.
    return any(h["vidid"] == vid for h in _history.get(chat_id, ())) or any(
        _seed_id(t) == vid for t in get_queue(chat_id) or []
    )



async def fetch_candidates(chat_id: int, seed: dict) -> List[dict]:
    """Fetch suggestions exclusively from Shizu API's per-chat session."""
    if not config.AUTOPLAY_API_URL or not config.AUTOPLAY_API_KEY:
        logger.error("[AutoPlay] AUTOPLAY_API_URL or AUTOPLAY_API_KEY missing")
        return []

    vid = _seed_id(seed)
    if not vid:
        return []

    session_id = _sessions.setdefault(chat_id, uuid.uuid4().hex)
    base = config.AUTOPLAY_API_URL.rstrip("/")
    endpoint = base + ("/autoplay/next" if base.endswith("/api") else "/api/autoplay/next")

    params = {
        "session": session_id,
        "videoId": vid,
        "lang": get_autoplay_lang(chat_id),
        "mood": get_autoplay_mood(chat_id),
        "title": seed.get("title") or "",
        "exclude": ",".join(dict.fromkeys(
            [h["vidid"] for h in _history.get(chat_id, ()) if h["vidid"]]
            + [v for t in get_queue(chat_id) or [] if (v := _seed_id(t))]
            + [b["id"] for b in _buffer.get(chat_id, [])]
        ))
    }

    async with aiohttp.ClientSession(
        timeout=aiohttp.ClientTimeout(total=30)
    ) as client:
        for attempt in range(4):
            async with client.get(
                endpoint,
                params=params,
                headers={"x-api-key": config.AUTOPLAY_API_KEY},
            ) as response:
                if response.status != 200:
                    logger.warning(
                        "[AutoPlay] API HTTP %s: %s",
                        response.status,
                        (await response.text())[:200]
                    )
                    return []

                data = await response.json()

            if not data.get("success"):
                logger.warning("[AutoPlay] API returned no suggestion")
                return []

            track = data.get("track") or {}
            cid = track.get("videoId")
            title = track.get("title") or ""
            sec = _to_seconds(
                track.get("durationSec") or track.get("duration")
            )

            params.pop("videoId", None)
            params.pop("title", None)

            if not isinstance(cid, str) or not _YT_ID.fullmatch(cid) or not title:
                continue

            if cid == vid or _is_dup(chat_id, cid, title) or any(
                b["id"] == cid for b in _buffer.get(chat_id, [])
            ):
                continue

            if sec and sec > config.MAX_DURATION_SECONDS:
                continue

            logger.info(
                "[AutoPlay] API next: %s (server buffer=%s)",
                cid,
                data.get("buffered")
            )
            return [_candidate(cid, title, sec, track.get("artist") or "")]

    return []


# ==========================================
# BUFFER + BACKGROUND PREFETCH
# ==========================================
async def _fill_buffer(chat_id: int, seed: dict):
    """Keep AUTOPLAY_BUFFER_SIZE related songs ready, warming each one at once."""
    from ShizuMusic.utils.youtube import schedule_queue_download
    for _ in range(AUTOPLAY_BUFFER_SIZE * 2):
        if len(_buffer.get(chat_id, [])) >= AUTOPLAY_BUFFER_SIZE:
            return
        try:
            cands = await fetch_candidates(chat_id, seed)
        except Exception as e:
            logger.warning(f"[AutoPlay] fetch failed: {e}")
            await asyncio.sleep(1)
            continue
        if not is_autoplay(chat_id):
            return
        if not cands:
            await asyncio.sleep(1)
            continue
        buf = _buffer.setdefault(chat_id, [])
        for c in cands:
            if any(b["id"] == c["id"] for b in buf):
                continue
            buf.append(c)
            schedule_queue_download({"url": c["id"]})


def _start_fill(chat_id: int, seed: dict) -> "asyncio.Task":
    task = _tasks.get(chat_id)
    if task and not task.done():
        return task
    task = asyncio.create_task(_fill_buffer(chat_id, seed))
    _tasks[chat_id] = task

    def _cleanup(t, cid=chat_id):
        if _tasks.get(cid) is t:
            _tasks.pop(cid, None)

    task.add_done_callback(_cleanup)
    return task


def schedule_prefetch(chat_id: int, track: Optional[dict]):
    """Call whenever a new song STARTS playing. Non-blocking, never raises."""
    try:
        if not track or not is_autoplay(chat_id):
            return
        remember(chat_id, track)
        if str(track.get("requester")) != AUTOPLAY_TAG and _seeds.get(chat_id) != _seed_id(track):
            reset_autoplay_state(chat_id)
            _seeds[chat_id] = _seed_id(track)
        if len(_buffer.get(chat_id, [])) >= AUTOPLAY_BUFFER_SIZE:
            return
        _start_fill(chat_id, track)
    except Exception as e:
        logger.warning(f"[AutoPlay] prefetch error: {e}")


def _pop_valid(chat_id: int) -> Optional[dict]:
    buf = _buffer.get(chat_id) or []
    from ShizuMusic.utils.youtube import _cached
    for i, c in enumerate(buf):
        if not _is_dup(chat_id, c["id"], c["title"]) and _cached(c["id"], False):
            return buf.pop(i)
    while buf:
        c = buf.pop(0)
        if not _is_dup(chat_id, c["id"], c["title"]):
            return c
    return None


# ==========================================
# MAIN ENTRY
# ==========================================
async def autoplay_next(chat_id: int, last_track: Optional[dict]) -> bool:
    """
    Call when the queue is empty (song ended / last song skipped).
    Puts one related song in the queue and returns True, else returns False.
    """
    try:
        if not last_track or not is_autoplay(chat_id):
            return False
        lock = _locks.setdefault(chat_id, asyncio.Lock())
        async with lock:
            remember(chat_id, last_track)
            item = _pop_valid(chat_id)
            if not item:
                task = _start_fill(chat_id, last_track)
                deadline = asyncio.get_running_loop().time() + FETCH_TIMEOUT
                while (not _buffer.get(chat_id) and not task.done()
                       and asyncio.get_running_loop().time() < deadline):
                    await asyncio.sleep(0.2)
                item = _pop_valid(chat_id)
            if get_queue(chat_id):
                return True  # manual request arrived while waiting
            if not item or not is_autoplay(chat_id):
                return False
            add_to_queue(chat_id, {
                "url": f"https://www.youtube.com/watch?v={item['id']}",
                "title": item["title"],
                "duration": item["duration_min"],
                "duration_seconds": item["duration_sec"],
                "requester": AUTOPLAY_TAG,
                "requester_id": last_track.get("requester_id") or 0,
                "thumbnail": f"https://i.ytimg.com/vi/{item['id']}/hqdefault.jpg",
                "vidid": item["id"],
            })
            remember(chat_id, {"vidid": item["id"], "title": item["title"]})
            _start_fill(chat_id, last_track)  # top the buffer back up
            return True
    except Exception as e:
        logger.warning(f"[AutoPlay] autoplay_next failed: {e}")
        return False


AUTOPLAY_LANGS = "auto hindi english punjabi brazilian russian korean japanese spanish arabic turkish tamil telugu bengali marathi gujarati bhojpuri haryanvi urdu french chinese".split()
AUTOPLAY_MOODS = "any romantic sad happy party chill workout bhajan retro rap acoustic funk phonk".split()
