Built with **Claude Opus 5.6**.

# TG Bot Client (v3.0.0)

A Telegram client for **bot accounts**, built directly on the original **Telegram Desktop C++/Qt source code** — the exact original Telegram Desktop interface, not a re-created look-alike. (This branch is based on the AyuGram Desktop fork of Telegram Desktop; see Credits & license below.)

Sign in with a bot token from [@BotFather](https://t.me/BotFather) and use your bot in the real Telegram Desktop UI, with the AyuGram extras that work for bots (deleted message saving, edit history, message seconds, peer IDs, regex filters and more).

| | v1.0.0 (legacy) | v2.0.0 (native) | **v3.0.0 (original Telegram Desktop source)** |
|---|---|---|---|
| UI | Telegram Web A (Electron) | custom Win32 + Direct2D | **100% original Telegram Desktop Qt UI** |
| Engine | WebSocket MTProto | TDLib 1.8.73 | **original tdesktop MTProto engine (C++/Qt)** |
| Login | bot token | bot token | **phone/QR (original) + "Log in as a bot" (bot token)** |
| Extras | — | deleted/edit history (custom) | **anti-delete, edit history, filters, preferences (from the AyuGram Desktop base)** |

## Download

- **v3.0.0** — https://github.com/NEPVoc/tg-bot-client/releases/tag/v3.0.0 (`TG-Bot-Client-Portable.zip`)
- v2.0.0 — https://github.com/NEPVoc/tg-bot-client/releases/tag/v2.0.0
- v1.0.0 — https://github.com/NEPVoc/tg-bot-client/releases/tag/v1.0.0

Portable layout (AyuGram style):

```
TG-Bot-Client/
  TG-Bot-Client.exe      Telegram Desktop / AyuGram Desktop client (x64, static runtime)
  log.txt                runtime log (starts empty)
  modules/               bundled runtime modules (e.g. x64/d3d/d3dcompiler_47.dll for ANGLE)
  tdata/                 real Telegram Desktop multi-account storage (sessions, local history, settings)
```

`tdata/` is the native Telegram Desktop storage: accounts (phone or bot) live side by side and can be switched from the main menu (multi-account, `Ctrl+1…9`). Copy the folder and everything follows.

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

Known limits (same as Telegram's own restrictions for bots): only chats seen in updates (or already saved in `tdata/`) are listed, and private-chat history is limited to message ids the client has seen (up to 200 ids per chat, up to 500 chats persisted).

## TG Bot Preferences

Open the main menu (top-left) → **TG Bot Preferences**. The same page also appears in Settings → **TG Bot Preferences**.

Bot accounts only see the options that actually work on bots:

- **Bot Features → Message Saving**
  - **Save Deleted Messages** — anti-delete: deleted messages are kept locally and shown with the deleted mark.
  - **Save Edit History** — edits are kept locally and can be viewed from the message context menu.
  - **Save in Bot Dialogs** — keep messages in bot dialogs as well.
  - **Local Telegram Premium**, **Disable Ads** — client-side cosmetic switches.
- **General**
  - **Show Message Seconds** — timestamps with seconds (`HH:mm:ss`).
  - **Show Peer ID** — shows the peer chat ID (including the Bot API form) in the interface.
  - plus translator, Zalgo filter, link previews, confirmations and webview options.
- **Chats / Appearance / Filters / Other** — message bubble radius, deleted/edited marks, context-menu entries, app icon, avatar corners, monospace font, regex message filters, etc.
- **Copy ID** — right-click any message → Copy ID (`ayu_ContextCopyID`).

Ghost-mode toggles (ghost mode, read receipts, online packets, scheduled ghost sending, story ghost hints) and user-only drawer/tray entries (contacts, calls, saved messages, new group/channel, wallet, news, ghost toggle) are hidden for bot accounts, because Telegram ignores or refuses them for bots.

For normal (phone) accounts the original AyuGram interface and all AyuGram features remain unchanged.

## Build

The Windows x64 Release build runs on GitHub Actions `windows-latest` using the same dependency preparation as upstream Telegram Desktop / AyuGram Desktop (`Telegram/build/prepare/win.bat`, MSVC 14.44, SDK 10.0.26100.0, Ninja Multi-Config):

- Workflow: `.github/workflows/ayugram-bot-win.yml` (`workflow_dispatch`, ref `ayugram-bot`)
- Local build: follow `docs/building-win.md`, then run the app in `Release` configuration.

## Credits & license

- [telegramdesktop/tdesktop](https://github.com/telegramdesktop/tdesktop) — original Telegram Desktop (GPL-3.0 with OpenSSL exception).
- [AyuGram/AyuGramDesktop](https://github.com/AyuGram/AyuGramDesktop) — AyuGram Desktop fork this branch is based on (`dev` @ `b4ae06c3`, version 7.5.1, GPL-3.0).
- Bot token login / bot session support is adapted from [AyuGramDesktop PR #591](https://github.com/AyuGram/AyuGramDesktop/pull/591) by [@rzlamrr](https://github.com/rzlamrr), with additional bot-mode fixes and the `TG Bot Preferences` changes in this branch.

Licensed under **GPL-3.0** (see `LICENSE`). This is an unofficial community fork and is not affiliated with Telegram or Radolyn Labs.
