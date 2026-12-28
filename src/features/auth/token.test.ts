import { describe, expect, it } from 'vitest';
import {
  clearLastAccountId,
  clearSavedAccounts,
  loadLastAccountId,
  loadSavedAccounts,
  removeSavedAccount,
  saveLastAccountId,
  saveSavedAccount,
  type SavedAccount,
} from './accounts';
import { looksLikeBotToken, maskToken, normalizeToken } from './token';

function createStorage() {
  const data = new Map<string, string>();
  return {
    getItem: (key: string) => data.get(key) ?? null,
    setItem: (key: string, value: string) => {
      data.set(key, value);
    },
    removeItem: (key: string) => {
      data.delete(key);
    },
  };
}

describe('bot token helpers', () => {
  it('strips whitespace and accepts a standard token shape', () => {
    const raw = ' 123456789:AAExampleTokenForPreviewOnly_NotReal\n';
    expect(normalizeToken(raw)).toBe('123456789:AAExampleTokenForPreviewOnly_NotReal');
    expect(looksLikeBotToken(normalizeToken(raw))).toBe(true);
  });

  it('rejects malformed tokens', () => {
    expect(looksLikeBotToken('not-a-token')).toBe(false);
    expect(looksLikeBotToken('123456789')).toBe(false);
    expect(looksLikeBotToken('123456789:short')).toBe(false);
    expect(looksLikeBotToken('@orbit_demo_bot')).toBe(false);
  });

  it('masks the secret part', () => {
    expect(maskToken('123456789:AAExampleTokenForPreviewOnly_NotReal')).toBe('123456789:••••••••••••');
  });
});

describe('saved accounts', () => {
  const accountA: SavedAccount = {
    botId: 1,
    token: '111111111:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA',
    firstName: 'Orbit',
    username: 'orbit_demo_bot',
    addedAt: 100,
  };
  const accountB: SavedAccount = {
    botId: 2,
    token: '222222222:BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB',
    firstName: 'Harbor',
    username: 'harbor_demo_bot',
    addedAt: 200,
  };

  it('saves, updates and sorts accounts newest first', () => {
    const storage = createStorage();
    saveSavedAccount(accountA, storage);
    saveSavedAccount(accountB, storage);
    expect(loadSavedAccounts(storage).map((item) => item.botId)).toEqual([2, 1]);

    saveSavedAccount({ ...accountA, firstName: 'Orbit Two', addedAt: 300 }, storage);
    const accounts = loadSavedAccounts(storage);
    expect(accounts).toHaveLength(2);
    expect(accounts[0].firstName).toBe('Orbit Two');
  });

  it('removes accounts and clears storage safely', () => {
    const storage = createStorage();
    saveSavedAccount(accountA, storage);
    saveSavedAccount(accountB, storage);
    expect(removeSavedAccount(1, storage).map((item) => item.botId)).toEqual([2]);
    clearSavedAccounts(storage);
    expect(loadSavedAccounts(storage)).toEqual([]);
  });

  it('tracks the last remembered account and clears it with removal', () => {
    const storage = createStorage();
    saveSavedAccount(accountA, storage);
    saveSavedAccount(accountB, storage);
    expect(loadLastAccountId(storage)).toBeNull();
    saveLastAccountId(1, storage);
    expect(loadLastAccountId(storage)).toBe(1);
    removeSavedAccount(2, storage);
    expect(loadLastAccountId(storage)).toBe(1);
    removeSavedAccount(1, storage);
    expect(loadLastAccountId(storage)).toBeNull();
    saveSavedAccount(accountA, storage);
    saveLastAccountId(1, storage);
    clearLastAccountId(storage);
    expect(loadLastAccountId(storage)).toBeNull();
  });

  it('ignores corrupt stored data', () => {
    const storage = createStorage();
    storage.setItem('tgbc.accounts.v1', '{not json');
    expect(loadSavedAccounts(storage)).toEqual([]);
    storage.setItem('tgbc.accounts.v1', JSON.stringify([{ botId: 'nope' }, accountA]));
    expect(loadSavedAccounts(storage)).toEqual([accountA]);
  });
});
