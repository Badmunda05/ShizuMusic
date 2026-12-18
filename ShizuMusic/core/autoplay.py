"""
SHIZUMUSIC

(c) 2026 BAD MUNDA

Developed with love by Bad Munda

Do not remove or alter the original credits.

Copyright (c) 2026 Bad Munda. All rights reserved.
"""

import asyncio
import logging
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

AUTOPLAY_BUFFER_SIZE = 5
HISTORY_SIZE = 80             
FETCH_TIMEOUT = 35  
API_REQUEST_TIMEOUT = 20
API_MAX_RETRIES = 3
API_RETRY_DELAY = 1
API_RETRYABLE = (408, 425, 429, 500, 502, 503, 504)

_enabled: Dict[int, bool] = {}           
_buffer: Dict[int, List[dict]] = {}      
_history: Dict[int, deque] = {}          
_tasks: Dict[int, "asyncio.Task"] = {}  
_locks: Dict[int, asyncio.Lock] = {}   
_seeds = {}
_YT_ID = re.compile(r"^[A-Za-z0-9_-]{11}$")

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
    _enabled[chat_id] = True
    _db_set_enabled(chat_id, True)
    current = get_queue(chat_id)
    if current:
        schedule_prefetch(chat_id, current[0])


def stop_autoplay(chat_id: int) -> None:
    _enabled[chat_id] = False
    _db_set_enabled(chat_id, False)
    reset_autoplay_state(chat_id)


def reset_autoplay_state(chat_id: int) -> None:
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
    if not track:
        return
    vid = _seed_id(track)
    title = track.get("title") or ""
    hist = _history.setdefault(chat_id, deque(maxlen=HISTORY_SIZE))
    if hist and hist[-1]["vidid"] == vid and hist[-1]["title"] == title:
        return
    hist.append({"vidid": vid, "title": title})


def _is_dup(chat_id: int, vid: str, title: str) -> bool:
    return any(h["vidid"] == vid for h in _history.get(chat_id, ())) or any(
        _seed_id(t) == vid for t in get_queue(chat_id) or []
    )


async def fetch_candidates(chat_id: int, seed: dict) -> List[dict]:
    base = config.AUTOPLAY_API_URL
    key = config.AUTOPLAY_API_KEY
    if not base or not key:
        logger.error("[AutoPlay] AUTOPLAY_API_KEY is empty, get it from https://dash.shrutibots.in")
        return []
    vid = _seed_id(seed)
    if not vid:
        return []
    if base.endswith("/api"):
        base = base[: -len("/api")]
    params = {"video_id": vid, "api_key": key}
    seed_id = _seeds.get(chat_id)
    if seed_id and seed_id != vid:
        params["seed_id"] = seed_id
    data = None
    timeout = aiohttp.ClientTimeout(total=API_REQUEST_TIMEOUT)
    async with aiohttp.ClientSession(timeout=timeout) as client:
        for attempt in range(1, API_MAX_RETRIES + 1):
            try:
                async with client.get(f"{base}/autoplay", params=params) as response:
                    if response.status == 200:
                        data = await response.json()
                        break
                    body = (await response.text())[:200]
                    logger.warning("[AutoPlay] API HTTP %s: %s", response.status, body)
                    if response.status not in API_RETRYABLE:
                        return []
            except (asyncio.TimeoutError, aiohttp.ClientError, ValueError) as e:
                logger.warning("[AutoPlay] API request failed: %s", e)
            if attempt < API_MAX_RETRIES:
                await asyncio.sleep(API_RETRY_DELAY)
    if not isinstance(data, dict):
        return []
    tracks = data.get("tracks") or []
    taken = {b["id"] for b in _buffer.get(chat_id, [])}
    found = []
    for track in tracks:
        if not isinstance(track, dict):
            continue
        cid = track.get("video_id")
        title = track.get("title") or ""
        if not isinstance(cid, str) or not _YT_ID.fullmatch(cid) or not title:
            continue
        if cid == vid or cid in taken or _is_dup(chat_id, cid, title):
            continue
        sec = _to_seconds(track.get("duration"))
        if sec and sec > config.MAX_DURATION_SECONDS:
            continue
        taken.add(cid)
        found.append(_candidate(cid, title, sec, track.get("channel") or track.get("artist") or ""))
    logger.info("[AutoPlay] API returned %s tracks, %s usable", len(tracks), len(found))
    return found


async def _fill_buffer(chat_id: int, seed: dict):
    from ShizuMusic.utils.youtube import schedule_queue_download
    source = seed
    misses = 0
    for _ in range(AUTOPLAY_BUFFER_SIZE * 2):
        buf = _buffer.setdefault(chat_id, [])
        if len(buf) >= AUTOPLAY_BUFFER_SIZE:
            return
        try:
            cands = await fetch_candidates(chat_id, source)
        except Exception as e:
            logger.warning(f"[AutoPlay] fetch failed: {e}")
            misses += 1
            if misses >= 3:
                return
            await asyncio.sleep(1)
            continue
        if not is_autoplay(chat_id):
            return
        added = 0
        for c in cands:
            if len(buf) >= AUTOPLAY_BUFFER_SIZE:
                break
            if any(b["id"] == c["id"] for b in buf):
                continue
            buf.append(c)
            added += 1
            schedule_queue_download({"url": c["id"]})
        if added:
            misses = 0
        else:
            misses += 1
            if misses >= 2:
                return
            await asyncio.sleep(1)
        if buf:
            source = {"vidid": buf[-1]["id"], "title": buf[-1]["title"]}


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


async def autoplay_next(chat_id: int, last_track: Optional[dict]) -> bool:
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
                return True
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
            _start_fill(chat_id, last_track)
            return True
    except Exception as e:
        logger.warning(f"[AutoPlay] autoplay_next failed: {e}")
        return False


AUTOPLAY_LANGS = "auto hindi english punjabi brazilian russian korean japanese spanish arabic turkish tamil telugu bengali marathi gujarati bhojpuri haryanvi urdu french chinese".split()
AUTOPLAY_MOODS = "any romantic sad happy party chill workout bhajan retro rap acoustic funk phonk".split()
