Built with **Claude Opus 5.6**.

# TG Bot Client

A browser client for Telegram bots. Paste a token from [@BotFather](https://t.me/BotFather) and use the bot like a normal Telegram app: a chat list on the left, conversations on the right, replies, media, inline keyboards, edits, deletes, and multiple saved bots.

![Login screen](docs/login.png)
![Chat view](docs/chat.png)

## Features

- **Token login** — validates the token with `getMe`, shows the bot name and `@username`, and can remember the bot on this device. Saved bots can be switched from the sidebar or removed from the login screen.
- **Webhook safety check** — calls `getWebhookInfo` after login. If a webhook is set, long polling is paused and a banner explains the conflict. The webhook is only removed when you click **Delete webhook & poll**.
- **Long polling** — an abortable `getUpdates` loop with exponential backoff, `retry_after` support, and a stored update offset.
- **Updates** — `message`, `edited_message`, `channel_post`, `edited_channel_post`, and `callback_query`.
- **Local history** — chats, messages, drafts, and offsets are kept per bot in IndexedDB. Settings includes JSON export, import (merge or replace), and clear local data.
- **Two-pane layout** — light and dark themes, a single pane with back navigation on small screens, chat search, and **Open by chat ID** (numeric ID, public `@username`, or `t.me` link) via `getChat`.
- **Composer** — Enter to send, Shift+Enter for a new line, reply quotes, photo and document uploads, and drafts preserved per chat.
- **Messages** — photos, documents, stickers, voice, audio, video, locations, contacts, reply quotes, inline keyboards, edited markers, and copy / edit / delete actions on the bot's own messages. Callback queries appear as "Button pressed" events.

## Getting started

Requires Node.js 20 or newer.

```bash
npm install
npm run dev      # local dev server
npm run build    # typecheck and build into dist/
npm test         # unit tests (Vitest)
npm run preview  # serve the production build
```

## Deploying

`.github/workflows/deploy.yml` runs the tests, builds the app, and publishes `dist/` to GitHub Pages on every push to `main`. Enable Pages with **GitHub Actions** as the source in the repository settings. The build uses relative asset paths, so it also works on any static host or subdirectory.

## Bot API limitations

A bot token is not a user account. This client is honest about what the Bot API cannot do:

- **No server-side history.** There is no Bot API method to fetch old messages. Only updates received while this client is running, plus what is stored in this browser, are shown.
- **Bots cannot start private chats.** A bot only sees users who have pressed Start or messaged it first, and it can only open chats it has already interacted with.
- **Webhooks and `getUpdates` conflict.** If the token has a webhook set, long polling cannot run. The client waits for you to delete the webhook — it never does that on its own.
- **One poller per token.** If another tab, script, or bot client is calling `getUpdates` with the same token, Telegram returns a 409 conflict and the client shows a notice.
- **Upload limits.** The Bot API accepts photos up to 10 MB and documents up to 50 MB. Larger files and albums are not supported.
- **Inline keyboards are read-only here.** Callback buttons can only be pressed by the chat's user inside Telegram. The client renders them for reference and logs callback queries as events.
- **Focused scope.** No in-chat message search, folders, pinned chats, or voice recording.

## Privacy

There is no backend. Every request goes directly from your browser to `https://api.telegram.org`.

- The bot token is stored in this browser's `localStorage` only when **Remember this bot on this device** is checked.
- Chats, messages, drafts, and the update offset live in this browser's IndexedDB.
- Exported backups contain chats, messages, drafts, and offsets — never tokens.
- Media URLs include the bot token because Telegram's file endpoint requires it in the URL.
- Clearing site data or using **Clear local data** in Settings removes everything stored locally.

## Tech

Vite, React, TypeScript, IndexedDB, and Vitest, with self-hosted IBM Plex Sans and JetBrains Mono. No UI framework.

## License

MIT — see [LICENSE](LICENSE).
