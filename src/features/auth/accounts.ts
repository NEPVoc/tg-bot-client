export interface SavedAccount {
  botId: number;
  token: string;
  firstName: string;
  username: string;
  addedAt: number;
}

interface AccountStorage {
  getItem(key: string): string | null;
  setItem(key: string, value: string): void;
  removeItem(key: string): void;
}

const STORAGE_KEY = 'tgbc.accounts.v1';
const LAST_ACCOUNT_KEY = 'tgbc.lastAccount.v1';

function isSavedAccount(value: unknown): value is SavedAccount {
  if (typeof value !== 'object' || value === null) {
    return false;
  }
  const candidate = value as Record<string, unknown>;
  return (
    typeof candidate.botId === 'number' &&
    typeof candidate.token === 'string' &&
    typeof candidate.firstName === 'string' &&
    typeof candidate.username === 'string' &&
    typeof candidate.addedAt === 'number'
  );
}

export function loadSavedAccounts(storage: AccountStorage = localStorage): SavedAccount[] {
  try {
    const raw = storage.getItem(STORAGE_KEY);
    if (!raw) {
      return [];
    }
    const parsed: unknown = JSON.parse(raw);
    if (!Array.isArray(parsed)) {
      return [];
    }
    return parsed.filter(isSavedAccount).sort((a, b) => b.addedAt - a.addedAt);
  } catch {
    return [];
  }
}

function writeAccounts(accounts: SavedAccount[], storage: AccountStorage): SavedAccount[] {
  const sorted = [...accounts].sort((a, b) => b.addedAt - a.addedAt);
  storage.setItem(STORAGE_KEY, JSON.stringify(sorted));
  return sorted;
}

export function saveSavedAccount(account: SavedAccount, storage: AccountStorage = localStorage): SavedAccount[] {
  const existing = loadSavedAccounts(storage).filter((item) => item.botId !== account.botId);
  return writeAccounts([...existing, account], storage);
}

export function removeSavedAccount(botId: number, storage: AccountStorage = localStorage): SavedAccount[] {
  if (loadLastAccountId(storage) === botId) {
    clearLastAccountId(storage);
  }
  const remaining = loadSavedAccounts(storage).filter((item) => item.botId !== botId);
  return writeAccounts(remaining, storage);
}

export function loadLastAccountId(storage: AccountStorage = localStorage): number | null {
  try {
    const raw = storage.getItem(LAST_ACCOUNT_KEY);
    if (!raw) {
      return null;
    }
    const value = Number(raw);
    return Number.isInteger(value) ? value : null;
  } catch {
    return null;
  }
}

export function saveLastAccountId(botId: number, storage: AccountStorage = localStorage): void {
  try {
    storage.setItem(LAST_ACCOUNT_KEY, String(botId));
  } catch {
    // Storage may be blocked; the session still works until reload.
  }
}

export function clearLastAccountId(storage: AccountStorage = localStorage): void {
  try {
    storage.removeItem(LAST_ACCOUNT_KEY);
  } catch {
    // Ignore storage errors.
  }
}

export function clearSavedAccounts(storage: AccountStorage = localStorage): void {
  storage.removeItem(STORAGE_KEY);
  storage.removeItem(LAST_ACCOUNT_KEY);
}
