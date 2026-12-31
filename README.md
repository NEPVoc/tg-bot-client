Built with **Claude Opus 5.6**.

# TG Bot Client (v3.0.0)

A native Windows desktop client for **Telegram bot accounts** — sign in with a bot token from [@BotFather](https://t.me/BotFather) and use your bot in the real Telegram Desktop interface.

**TG Bot Client is built on [AyuGram Desktop](https://github.com/AyuGram/AyuGramDesktop)** (AyuGramDesktop 7.5.1, Qt 6.12, GPL-3.0), which is itself a fork of the original [Telegram Desktop](https://github.com/telegramdesktop/tdesktop). v3.0.0 is not a re-created look-alike: it is the original Telegram Desktop C++/Qt client with bot-account support added, released under **GPL-3.0** (see [Credits & license](#credits--license)).

![Bot token login](docs/v3/bot-token-login.png)
*Bot token login screen.*

![Main window with a fictional English demo conversation](docs/v3/main-chat-demo.png)
*Main window with a fictional English demo conversation — names, avatars and messages are invented for this illustration.*

![TG Bot Preferences](docs/v3/tg-bot-preferences.png)
*TG Bot Preferences over the same fictional English demo chat list — illustration, demo data only.*

| | v1.0.0 (legacy) | v2.0.0 (native) | **v3.0.0 (latest) — AyuGram Desktop base** |
|---|---|---|---|
| UI | Telegram Web A (Electron) | custom Win32 + Direct2D | **original Telegram Desktop Qt UI** |
| Engine | WebSocket MTProto | TDLib 1.8.73 | **original tdesktop MTProto engine (C++/Qt)** |
| Login | bot token | bot token | **phone/QR (original) + "Log in as a bot" (bot token)** |
| Extras | — | deleted/edit history (custom) | **anti-delete, edit history, filters, preferences (from the AyuGram Desktop base)** |

## Download

**Latest — v3.0.0**

- Direct download: [`TG-Bot-Client-Portable.zip`](https://github.com/NEPVoc/tg-bot-client/releases/download/v3.0.0/TG-Bot-Client-Portable.zip) — **93.4 MiB** (`97,982,436` bytes)
- Release page: <https://github.com/NEPVoc/tg-bot-client/releases/tag/v3.0.0>
- SHA-256: `d3ec66f83f43f928fb8ba32eabddf21c246c8d4ba65d26377af04c45f07d1b6c`
- Platform: **Windows x64**

The portable ZIP is AyuGram-style — unzip and run, no installer:

```
TG-Bot-Client/
  TG-Bot-Client.exe      Telegram Desktop / AyuGram Desktop client (x64, static runtime)
  log.txt                runtime log (starts empty)
  modules/               bundled runtime modules (e.g. x64/d3d/d3dcompiler_47.dll for ANGLE)
  tdata/                 real Telegram Desktop multi-account storage (sessions, local history, settings)
```

`tdata/` is the native Telegram Desktop storage: accounts (phone or bot) live side by side and can be switched from the main menu (multi-account, `Ctrl+1…9`). Copy the folder and everything follows. `log.txt` starts empty and is written next to the exe.

**Earlier releases**

- [v2.0.0](https://github.com/NEPVoc/tg-bot-client/releases/tag/v2.0.0) — native client on TDLib 1.8.73 + Direct2D.
- [v1.0.0](https://github.com/NEPVoc/tg-bot-client/releases/tag/v1.0.0) — legacy Electron + Telegram Web A build, kept as is.

## v3.0.0 features

- Native Windows desktop client built on **AyuGram Desktop** (upstream base 7.5.1, Qt 6.12) — the real Telegram Desktop window, themes and engine.
- Telegram blue paper-plane icon and branding.
- **Bot token login** through the original login flow ("Log in as a bot"), using `auth.importBotAuthorization`.
- **`@username` resolution** through `contacts.resolveUsername` (bots cannot call `contacts.search`).
- **TG Bot Preferences** page with six categories — Bot Features, Filters, General, Appearance, Chats, Other — showing only what actually works for bot accounts.
- **Anti-delete and edit history** (AyuGram message saving) that work for bot accounts, plus regex message filters, message seconds, peer IDs and other AyuGram extras.
- User-only toggles and menu entries (ghost mode, read receipts, stories, calls, folders, contacts, pinning, etc.) are hidden for bots — no dead switches.
- Portable folder with real Telegram Desktop `tdata/` storage and multi-account switching.

## Bot token login

1. Start `TG-Bot-Client.exe`.
2. On the phone / QR login screen press **Log in as a bot**.
3. Paste the token you received from @BotFather.

The token is used once for `auth.importBotAuthorization` and is never written to disk or logged — the account is kept afterwards by its real Telegram authorization key in `tdata/`.

## How bot mode works

Telegram does not let bot accounts call `messages.getDialogs`, `messages.getHistory`, `messages.getPeerDialogs`, `messages.getPinnedDialogs`, `contacts.search`, `contacts.getContacts` and a number of other user-only methods (they answer `BOT_METHOD_INVALID`). In v3.0.0:

- Requests Telegram refuses for bots are failed **locally** before sending, so the real UI never spins waiting for an answer that will never come.
- Chats are rebuilt from Telegram updates and `messages.getMessages` by id, with locally counted unread badges; the known chat ids are saved so they come back after a restart.
- Message history loads in private chats, basic groups and channels (`messages.getMessages` / `channels.getMessages`) instead of `messages.getHistory`.
- **@username search** resolves exact usernames through `contacts.resolveUsername` (bots cannot use `contacts.search`).
- User-only actions that cannot work for bots are hidden: ghost mode / read receipts / online hiding, stories, calls, folders, contacts, pinning, muting, archiving, reactions panel actions and similar.
- Sending and receiving messages works as the bot; incoming chats from new users appear through the normal update pipeline.

## TG Bot Preferences

Open the main menu (top-left) → **TG Bot Preferences**. The same page also appears in Settings → **TG Bot Preferences**, and the entry point shows the Telegram paper-plane icon with **TG Bot Client v3.0.0**.

Bot accounts only see the options that actually work on bots:

- **Bot Features → Message Saving**
  - **Save Deleted Messages** — anti-delete: deleted messages are kept locally and shown with the deleted mark.
  - **Save Edit History** — edits are kept locally and can be viewed from the message context menu.
  - **Save in Bot Dialogs** — keep messages in bot dialogs as well.
  - **Local Telegram Premium**, **Disable Ads** — client-side cosmetic switches.
- **Filters** — regex message filters from the AyuGram base.
- **General**
  - **Show Message Seconds** — timestamps with seconds (`HH:mm:ss`).
  - **Show Peer ID** — shows the peer chat ID (including the Bot API form) in the interface.
  - plus translator, Zalgo filter, link previews, confirmations and webview options.
- **Appearance / Chats / Other** — message bubble radius, deleted/edited marks, context-menu entries, app icon, avatar corners, monospace font, etc.
- **Copy ID** — right-click any message → Copy ID (`ayu_ContextCopyID`).

Ghost-mode toggles (ghost mode, read receipts, online packets, scheduled ghost sending, story ghost hints) and user-only drawer/tray entries (contacts, calls, saved messages, new group/channel, wallet, news, ghost toggle) are hidden for bot accounts, because Telegram ignores or refuses them for bots.

For normal (phone) accounts the original AyuGram interface and all AyuGram features remain unchanged.

## Known limits

Same as Telegram's own restrictions for bots: only chats seen in updates (or already saved in `tdata/`) are listed, and private-chat history is limited to message ids the client has seen (up to 200 ids per chat, up to 500 chats persisted).

You may also see a few non-critical `BOT_METHOD_INVALID` (for example `BOT_METHOD_INVALID: not sent`) or `USER_NOT_PARTICIPANT` lines in `log.txt`. These are optional user-only requests that the client skips or fails locally for bot accounts and do not affect normal operation of the UI.

## Build

The v3.0.0 source lives on the `ayugram-bot` branch (tagged `v3.0.0`); the default `main` branch still holds the earlier v1/v2 sources for reference. The Windows x64 Release build runs on GitHub Actions `windows-latest` using the same dependency preparation as upstream Telegram Desktop / AyuGram Desktop (`Telegram/build/prepare/win.bat`, MSVC 14.44, SDK 10.0.26100.0, Qt 6.12.0, Ninja Multi-Config):

- Workflow: `.github/workflows/ayugram-bot-win.yml` (`workflow_dispatch`, ref `ayugram-bot`; optional `release_tag` publishes the ZIP to a release).
- Local build: follow `docs/building-win.md`, then run the app in `Release` configuration.

## Credits & license

- [AyuGram/AyuGramDesktop](https://github.com/AyuGram/AyuGramDesktop) — AyuGram Desktop fork that **TG Bot Client is based on** (`dev` @ `b4ae06c3`, version 7.5.1, GPL-3.0).
- [telegramdesktop/tdesktop](https://github.com/telegramdesktop/tdesktop) — original Telegram Desktop, which AyuGram Desktop forked (GPL-3.0 with OpenSSL exception).
- Bot token login / bot session support is adapted from [AyuGramDesktop PR #591](https://github.com/AyuGram/AyuGramDesktop/pull/591) by [@rzlamrr](https://github.com/rzlamrr), with additional bot-mode fixes and the `TG Bot Preferences` changes in this branch.

Licensed under **[GPL-3.0](https://www.gnu.org/licenses/gpl-3.0.html)** — see [`LICENSE`](LICENSE). This is an unofficial community fork and is not affiliated with Telegram or Radolyn Labs.
