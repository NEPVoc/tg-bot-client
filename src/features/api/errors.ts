import { TelegramApiError } from './telegram';

export function describeApiError(error: unknown): string {
  if (error instanceof TelegramApiError) {
    if (/chat not found/i.test(error.description)) {
      return 'Telegram could not find that chat. A bot can only open chats it has already interacted with.';
    }
    switch (error.code) {
      case 0:
        return error.description;
      case 401:
        return 'Telegram rejected this token. Check that it was copied completely from @BotFather.';
      case 403:
        return `Telegram refused the request: ${error.description}`;
      case 404:
        return 'Telegram could not find that chat. A bot can only open chats it has already interacted with.';
      case 409:
        return 'Conflict: another client or a webhook is already receiving updates for this bot.';
      case 429:
        return error.retryAfter
          ? `Rate limited by Telegram. Try again in ${error.retryAfter}s.`
          : 'Rate limited by Telegram. Try again shortly.';
      default:
        return error.description || `Telegram returned error ${error.code}.`;
    }
  }
  if (error instanceof Error) {
    return error.message;
  }
  return 'Something went wrong.';
}
