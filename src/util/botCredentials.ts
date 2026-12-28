import type { ApiCredentials } from '../api/types';

const BOT_API_CREDENTIALS_KEY = 'tg-bot-client:api-credentials';

export function loadBotApiCredentials(): ApiCredentials | undefined {
  try {
    const raw = localStorage.getItem(BOT_API_CREDENTIALS_KEY);
    if (!raw) return undefined;

    const parsed = JSON.parse(raw);
    if (typeof parsed?.apiId !== 'number' || !Number.isFinite(parsed.apiId) || parsed.apiId <= 0) {
      return undefined;
    }
    if (typeof parsed?.apiHash !== 'string' || !parsed.apiHash) {
      return undefined;
    }

    return { apiId: parsed.apiId, apiHash: parsed.apiHash };
  } catch (err) {
    return undefined;
  }
}

export function storeBotApiCredentials(credentials: ApiCredentials) {
  try {
    localStorage.setItem(BOT_API_CREDENTIALS_KEY, JSON.stringify(credentials));
  } catch (err) {
    // The credentials have to be entered again after reload when storage is unavailable
  }
}

export function clearBotApiCredentials() {
  try {
    localStorage.removeItem(BOT_API_CREDENTIALS_KEY);
  } catch (err) {
    // Nothing to clear when storage is unavailable
  }
}
