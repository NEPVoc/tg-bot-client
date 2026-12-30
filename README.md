Built with **Claude Opus 5.6**.

# TG Bot Client

A **native Windows desktop client for Telegram bots** — sign in with a bot token from [@BotFather](https://t.me/BotFather) and use your bot like a real Telegram Desktop app. The same idea as [aiko-chan-ai/DiscordBotClient](https://github.com/aiko-chan-ai/DiscordBotClient), but for Telegram.

Since **v2.0.0** this is no longer a web wrapper. It is a true native app:

| | v1.0.0 (legacy) | v2.0.0 (native) |
|---|---|---|
| Engine | Telegram Web A (JS) over WebSocket | **TDLib 1.8.73** (C++ MTProto engine, direct TCP) |
| UI | Electron / Chromium | **Win32 + Direct2D / DirectWrite** |
| Local history | browser IndexedDB | TDLib SQLite + local search cache in `tdata/` |
| Downloads | browser blob downloads | TDLib multi-connection parallel downloads |
| Distribution | 190 MB Electron ZIP | single tiny exe + `tdjson.dll` |

![Main window](docs/native/main-photo.png)
![TG Bot Preferences](docs/native/prefs-dark.png)

| | |
|---|---|
| ![Deleted & Edited viewer](docs/native/deleted-viewer.png) | ![Message Info](docs/native/message-info.png) |
| ![Accounts](docs/native/accounts.png) | ![Light theme](docs/native/main-light.png) |

## What you get

- **AyuGram-level speed**: direct TCP MTProto through TDLib (no WebSocket relay, no browser), instant startup, tiny memory footprint, local-first rendering.
- **Persistent local history**: every message sent or received while the client is running is stored permanently in `tdata/` (TDLib database + `search.sqlite`). Close the app, reopen it — all your chats and messages are still there.
- **Instant search**: a local SQLite free-text search across saved chats and messages that answers as you type, plus fast `@username` resolution (`searchPublicChat`) over the persistent TDLib connection. Click a search hit to jump straight to that message.
- **Real Telegram Desktop look**: dark and light themes, chat list with avatars/unread badges, date pills, crisp message bubbles, photos with thumbnails, documents with live download progress, stickers, inline keyboard buttons (callback, URL, Web App), a clean composer with file attach and drag-and-drop.
- **Bot accounts**: sign in with API ID, API Hash and Bot Token; clear error messages for wrong credentials; **multi-account** support with fast switching from the hamburger menu (or `Ctrl+1…9`). Each account has its own session under `tdata/td/<id>/`, so switching never loses history.
- **Bot-mode cleanup**: user-only UI (stories, calls, contacts, folders, secret chats) is simply not there — no broken spinners. Your bot's real profile photo and `@username` are shown in the empty-state card and hamburger menu.
- **Portable, AyuGram-style folder**:

```
TG-Bot-Client/
  TG-Bot-Client.exe      native client (~2 MB, static CRT)
  log.txt                runtime log, tokens / API hashes always masked
  modules/
    tdjson.dll           TDLib 1.8.73 (self-contained)
  tdata/                 created next to the exe; move the folder and everything follows
    accounts.json        saved bot accounts (API ID/hash, no bot tokens)
    settings.json        TG Bot Preferences
    td/<account>/        TDLib session + message database + search.sqlite
    files/               downloaded media cache
```

The log rotates at 2 MB (`log.txt.1`). Bot tokens are never written anywhere — not to disk, not to `log.txt` — and API hashes are masked in every log line.

## TG Bot Preferences

The hamburger menu (top-left) → **TG Bot Preferences** holds the AyuGram-style extras that actually work on bot accounts:

**Messages**
- **Save Deleted Messages** (Anti-Delete, default ON) — when Telegram sends a delete update for a message, it is kept in the local SQLite database, marked as deleted, and still shown in the chat with a subtle `deleted` marker.
- **Save Edit History** (default ON) — when a message is edited, the previous version is stored in a local `message_edits` table. Open it from a message's right-click menu → **Edit History**.
- **Keep Deleted Media** (default ON) — photos and files of deleted messages stay on disk; when OFF, their cached copies are released.

**Appearance**
- **Theme**: Dark / Light (Telegram Desktop palettes).
- **Compact Chat List**: tighter sidebar rows.
- **Font Scale**: − / + from 85% to 130%.

**Timestamps & IDs**
- **Show Seconds in Timestamps** (`HH:MM:SS`).
- **Show Message / Chat IDs** — message IDs in bubbles, chat IDs in the sidebar and header (handy for bot admins).

**Data**
- **Deleted & Edited Messages** viewer — a cross-chat list of everything saved; click an entry to jump to the message. *Clear Deleted History* removes saved deleted rows.
- **Export Local Chat History** — save everything in `tdata/` to JSON (with edit history and deleted flags) or TXT.
- **Open Data Folder** (`tdata/`).

**Message context menu (right-click)** — Message Info (exact Message ID, Chat ID, Sender ID, timestamp with seconds, type, file info, inline buttons with decoded `callback_data` / URLs), Edit History, Copy Text, Copy Message JSON, Copy Message ID, Copy Chat ID, Copy Username, Save File As…

### AyuGram features included vs intentionally skipped

| AyuGram feature | In TG Bot Client | Why |
|---|---|---|
| Save deleted messages (anti-delete) | ✅ `Save Deleted Messages` + viewer | TDLib delivers delete updates for bot chats |
| Edit history | ✅ `Save Edit History` + `message_edits` | TDLib delivers edit updates |
| Keep deleted media | ✅ `Keep Deleted Media` | Local file cache is ours |
| Message details / dev info | ✅ `Message Info` | Message JSON is fully available |
| Copy ID / JSON / links | ✅ context menu | — |
| Local chat history export | ✅ JSON / TXT | — |
| Streamer mode / hidden chat | ✅ local deleted-history viewer, IDs off by default, log masking always on | — |
| Multi-account switcher | ✅ menu + `Ctrl+1…9` | separate `tdata/td/<id>` sessions |
| Appearance options | ✅ theme, compact list, font scale, seconds, IDs | — |
| Ghost mode / hide online & read receipts | ❌ skipped | Bots have no online/read status to hide; no fake toggles |
| Stories, voice calls, contacts sync | ❌ skipped | Not available to bot accounts (Telegram rejects user-only methods) |
| Save restricted content from private channels | ❌ skipped | Bots cannot access channels they are not in |

## Honest bot limits

Telegram rejects user-only MTProto methods for bot sessions with `BOT_METHOD_INVALID`:

- **No server-side history for a bot**: when the bot token is connected for the first time, Telegram cannot return messages from before that moment. Everything exchanged **while the client is connected** is saved locally forever (and stays searchable/exportable), but older history from before the bot was added to this client cannot be fetched by any client — Telegram blocks it at the server.
- No server-side dialog list; the chat list is built from the chats the bot has actually seen.
- A bot can only message users who have talked to it first, exactly as Telegram's bot policy requires.

## Build from source

The native client lives in [`native/`](native/) (C++20, no third-party framework):

- `native/src/` — `app` (controller), `td` (TDLib JSON client), `store` (SQLite cache, anti-delete, edit history), `models`, `json`, `log` (masking), `gfx` (Direct2D/DirectWrite/WIC), `ui_login`, `ui_main` + `ui_main_panels`, `main`.
- Dependencies are fetched at build time by CI and pinned by SHA-256:
  - `tdjson-x64.dll` — TDLib **v1.8.73** prebuilt (`AlexXanderGrib/prebuilt-tdlib`, static CRT/OpenSSL/zlib).
  - SQLite **3.55.0** amalgamation (`sqlite3.c/h`).

```powershell
# from the repo root, in a VS 2022 x64 developer prompt
cmake -S native -B build-native -G "Visual Studio 17 2022" -A x64
cmake --build build-native --config Release --parallel
# self-test + offscreen UI screenshots (no account needed)
build-native\Release\TG-Bot-Client.exe --selftest report.json
build-native\Release\TG-Bot-Client.exe --demo-shot docs\native
```

`.github/workflows/release-native-win.yml` builds, self-tests (TDLib init, SQLite anti-delete/edit-history/search, log masking), renders the UI screenshots offscreen, packs `TG-Bot-Client-Portable.zip`, and uploads it to a release (`v2.0.0`).

`--selftest` checks core logic plus a live TDLib session start (dummy credentials) and writes a JSON report. `--demo-shot <dir>` renders every screen with sample data into PNGs using the same Direct2D paint code as the live window.

## Releases

- **[v2.0.0](https://github.com/NEPVoc/tg-bot-client/releases/tag/v2.0.0)** — native client, `TG-Bot-Client-Portable.zip`.
- [v1.0.0](https://github.com/NEPVoc/tg-bot-client/releases/tag/v1.0.0) — legacy Electron + Telegram Web A build, kept as is.

## License

GPL-3.0-or-later. The original `LICENSE` (GNU General Public License v3.0) is kept unchanged. Uses [TDLib](https://github.com/tdlib/td) (Boost Software License 1.0) and [SQLite](https://sqlite.org) (public domain). The v1.0.0 line was a fork of [telegram-tt](https://github.com/Ajaxy/telegram-tt) by Alexander Zinchuk and contributors; its sources remain in this repository for reference.
