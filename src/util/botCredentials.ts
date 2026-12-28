import type { ApiCredentials } from '../api/types';

import { ACCOUNT_SLOT } from './multiaccount';

const BOT_API_CREDENTIALS_KEY = 'tg-bot-client:api-credentials';

function getCredentialsKey() {
  return !ACCOUNT_SLOT || ACCOUNT_SLOT === 1
    ? BOT_API_CREDENTIALS_KEY
    : `${BOT_API_CREDENTIALS_KEY}:${ACCOUNT_SLOT}`;
}

function parseCredentials(raw: string | null): ApiCredentials | undefined {
  if (!raw) return undefined;
  try {
    const parsed = JSON.parse(raw);
    if (typeof parsed?.apiId !== 'number' || !Number.isFinite(parsed.apiId) || parsed.apiId <= 0) {
      return undefined;
    }
    if (typeof parsed?.apiHash !== 'string' || !parsed.apiHash) {
      return undefined;
    }

    return { apiId: parsed.apiId, apiHash: parsed.apiHash };
  } catch {
    return undefined;
  }
}

export function loadBotApiCredentials(): ApiCredentials | undefined {
  try {
    const key = getCredentialsKey();
    // A second account starts from the credentials last used on this machine
    return parseCredentials(localStorage.getItem(key))
      || (key !== BOT_API_CREDENTIALS_KEY ? parseCredentials(localStorage.getItem(BOT_API_CREDENTIALS_KEY)) : undefined);
  } catch {
    return undefined;
  }
}

export function storeBotApiCredentials(credentials: ApiCredentials) {
  try {
    localStorage.setItem(getCredentialsKey(), JSON.stringify(credentials));
  } catch {
    // The credentials have to be entered again after reload when storage is unavailable
  }
}

export function clearBotApiCredentials() {
  try {
    localStorage.removeItem(getCredentialsKey());
  } catch {
    // Nothing to clear when storage is unavailable
  }
}
