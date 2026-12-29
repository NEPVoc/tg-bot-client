Built with **Claude Opus 5.6**.

# Telegram Bot Client

The **real Telegram Web A UI** ([Ajaxy/telegram-tt](https://github.com/Ajaxy/telegram-tt)), adapted so you can sign in with a **Telegram Bot Token** from [@BotFather](https://t.me/BotFather) — the same idea as [aiko-chan-ai/DiscordBotClient](https://github.com/aiko-chan-ai/DiscordBotClient), but for Telegram.

Signing in uses Telegram's own MTProto method `auth.importBotAuthorization`, so once you are in, the actual Telegram Web client is running as your bot: the real sidebar, chat list, bubbles, inline keyboard buttons, context menus, media viewer, settings, themes, and animations — not a look-alike.

![Login screen](docs/login.png)
![Chat view](docs/chat.png)

> The chat screenshot is rendered by the app's `?preview=bot` sample-data mode (see [Preview mode](#preview-mode)); no Telegram account or bot token is embedded in this repository.

## Signing in

1. Create a bot with [@BotFather](https://t.me/BotFather) and copy its token (`123456789:AA...`).
2. Create an application at [my.telegram.org/apps](https://my.telegram.org/apps) and copy its **API ID** and **API hash**. Telegram requires your own API credentials for bot sign-in over MTProto; the token alone is not enough.
3. Open the app, paste the **Bot Token**, **API ID** and **API Hash**, and press **Next**.

The API ID and API hash are kept only in your browser's local storage so the session keeps working after a reload. No server is involved, and nothing is sent anywhere except Telegram's own servers.

## What works as a bot over MTProto

- **Live updates** — messages sent to the bot arrive through Telegram's MTProto update stream and are stored locally in IndexedDB.
- **Chats and history build up locally** — new messages bring their users and chats with them; the app then keeps them in the normal Telegram Web chat list and message view, with unread badges, order by last message, and persistence across reloads.
- **Sending** — replies, edits, deletes and inline keyboard buttons work through the standard Telegram Web composer and message actions.
- **Search** — the left-column search resolves an exact `@username` (or `t.me/...` link) with `contacts.resolveUsername` and matches chats and users already known locally, so you can open a chat by username.
- **Settings, themes, appearance** — everything in Telegram Web's settings UI is the real upstream code.

## Bot limits (honest notes)

Telegram rejects user-only MTProto methods for bot sessions with `BOT_METHOD_INVALID`. This fork handles that without error popups:

- No server-side dialog list (`messages.getDialogs`) and no server-side history (`messages.getHistory`) — the chat list and message history are what this browser has collected from updates, not the bot's entire past.
- No global message search or contact search; only exact username resolution and local matches.
- A bot can only message users who have interacted with it, exactly as Telegram's bot policy requires.

## Preview mode

Append `?preview=bot` to the URL (optionally with a chat hash, e.g. `?preview=bot#771001`) to render the signed-in chat UI with sample chats and messages. It does not start the API worker or connect to Telegram, and exists for screenshots and UI checks.

## Development

Requires Node.js 24.15+ (or 26) and npm.

```bash
npm ci
npm run dev       # Vite dev server on http://localhost:1234
npm run build     # production build into dist/
npm test          # upstream Vitest suite
```

`TELEGRAM_API_ID` / `TELEGRAM_API_HASH` are optional at build time: this fork ships a non-functional placeholder pair, and bot sign-in carries the user's own API ID and API hash at runtime (sent to `auth.importBotAuthorization`). If you also want the stock QR/phone flows, put your own credentials in `.env` (see `.env.example`).

## Windows desktop app

Each release on the [Releases](https://github.com/NEPVoc/tg-bot-client/releases) page ships a single portable build: **`TG-Bot-Client-Portable.zip`**.

Extract it anywhere and run `TG-Bot-Client.exe`. Like AyuGram, the folder stays tidy:

```
TG-Bot-Client/
  TG-Bot-Client.exe   native launcher (opens modules/TG-Bot-Client-Core.exe)
  log.txt             runtime log, with bot tokens and API hashes redacted
  modules/            Electron runtime, DLLs, locales and resources/app.asar (the whole web bundle inside one archive)
  tdata/              your session, chats and settings (IndexedDB/localStorage)
```

The launcher points the app at `tdata/` and `log.txt` next to it, so the bot stays signed in across restarts and multiple bot accounts (hamburger menu → **Add Account** / switch account) keep working. The log rotates at 2 MB (`log.txt.1`, `log.txt.2`). Moving the whole folder keeps everything; delete `tdata/` to start fresh.

## Deploying

`.github/workflows/deploy.yml` builds the app and publishes `dist/` to GitHub Pages on every push to `main`. In the repository settings, set **Pages → Source** to **GitHub Actions**. The build uses relative asset paths (`base: './'`), and the workflow sets `BASE_URL` to `https://<owner>.github.io/<repo>/` for the web manifest — adjust it if the repository is renamed.

## Credits and license

This is a modified fork of **[telegram-tt](https://github.com/Ajaxy/telegram-tt)** (Telegram Web A) by Alexander Zinchuk and contributors, licensed under **GPL-3.0-or-later**. This fork's changes are the bot-token sign-in screen, runtime API credentials for `auth.importBotAuthorization`, bot-session tolerance for user-only MTProto methods, local chat creation from incoming updates, and the preview mode. The original `LICENSE` (GNU General Public License v3.0) is kept unchanged, and this project is distributed under the same license.
