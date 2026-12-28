import 'fake-indexeddb/auto';
import { beforeEach, describe, expect, it } from 'vitest';
import type { ChatRecord, MessageRecord } from '../chats/types';
import { formatBackupFilename, parseBackup, summarizeBackup, type BackupFile } from './backup';
import {
  clearDatabase,
  deleteDatabase,
  exportDatabase,
  importDatabase,
  loadWorkspaceFromDb,
  saveChats,
  saveDraft,
  saveMessages,
  saveOffset,
} from './db';

function makeChat(botId: number, id: number, title: string): ChatRecord {
  return {
    key: `${botId}:${id}`,
    botId,
    id,
    type: 'private',
    title,
    lastMessageAt: 1_800_000_000,
    lastPreview: 'Hello',
    lastMessageId: 1,
    unread: 0,
  };
}

function makeMessage(botId: number, chatId: number, messageId: number, text: string): MessageRecord {
  const chatKey = `${botId}:${chatId}`;
  return {
    key: `${chatKey}:m:${messageId}`,
    chatKey,
    botId,
    chatId,
    messageId,
    fromId: chatId,
    fromName: 'Hana',
    outgoing: false,
    date: 1_800_000_000 + messageId,
    kind: 'text',
    text,
  };
}

beforeEach(async () => {
  await deleteDatabase();
});

describe('IndexedDB storage', () => {
  it('stores chats, messages, drafts and offsets per bot', async () => {
    await saveChats([makeChat(1, 55, 'Hana Lee'), makeChat(2, 66, 'Other Bot Chat')]);
    await saveMessages([makeMessage(1, 55, 1, 'Hi'), makeMessage(2, 66, 2, 'Elsewhere')]);
    await saveDraft('1:55', 1, 'unfinished draft');
    await saveDraft('2:66', 2, 'other draft');
    await saveOffset(1, 101);
    await saveOffset(2, 202);

    const botOne = await loadWorkspaceFromDb(1);
    expect(botOne.chats.map((chat) => chat.id)).toEqual([55]);
    expect(botOne.messages.map((message) => message.text)).toEqual(['Hi']);
    expect(botOne.drafts.map((draft) => draft.text)).toEqual(['unfinished draft']);
    expect(botOne.offset).toBe(101);

    const botTwo = await loadWorkspaceFromDb(2);
    expect(botTwo.chats.map((chat) => chat.id)).toEqual([66]);
    expect(botTwo.offset).toBe(202);
  });

  it('deletes a draft when saved empty', async () => {
    await saveDraft('1:55', 1, 'draft');
    await saveDraft('1:55', 1, '');
    const stored = await loadWorkspaceFromDb(1);
    expect(stored.drafts).toEqual([]);
  });

  it('exports and re-imports data in merge and replace modes', async () => {
    await saveChats([makeChat(1, 55, 'Hana Lee')]);
    await saveMessages([makeMessage(1, 55, 1, 'Hi')]);
    await saveDraft('1:55', 1, 'draft');
    await saveOffset(1, 77);

    const backup = await exportDatabase();
    expect(backup.app).toBe('tg-bot-client');
    expect(backup.chats).toHaveLength(1);
    expect(backup.offsets['1']).toBe(77);
    expect(JSON.stringify(backup)).not.toContain('token');

    await clearDatabase();
    expect((await loadWorkspaceFromDb(1)).chats).toEqual([]);

    const merged = await importDatabase(backup, 'merge');
    expect(merged).toEqual({ chats: 1, messages: 1 });
    expect((await loadWorkspaceFromDb(1)).messages).toHaveLength(1);

    const replacement: BackupFile = {
      ...backup,
      chats: [makeChat(1, 99, 'Replacement Chat')],
      messages: [makeMessage(1, 99, 5, 'Replaced')],
      drafts: [],
      offsets: { '1': 5 },
    };
    await importDatabase(replacement, 'replace');
    const stored = await loadWorkspaceFromDb(1);
    expect(stored.chats.map((chat) => chat.id)).toEqual([99]);
    expect(stored.messages.map((message) => message.text)).toEqual(['Replaced']);
    expect(stored.drafts).toEqual([]);
    expect(stored.offset).toBe(5);
  });
});

describe('backup helpers', () => {
  const validBackup: BackupFile = {
    app: 'tg-bot-client',
    version: 1,
    exportedAt: '2026-12-28T08:00:00.000Z',
    chats: [makeChat(1, 55, 'Hana Lee')],
    messages: [makeMessage(1, 55, 1, 'Hi')],
    drafts: [],
    offsets: { '1': 10 },
  };

  it('parses a valid backup and summarizes it', () => {
    const parsed = parseBackup(JSON.stringify(validBackup));
    expect(parsed.chats).toHaveLength(1);
    expect(summarizeBackup(parsed)).toEqual({
      chats: 1,
      messages: 1,
      exportedAt: '2026-12-28T08:00:00.000Z',
    });
  });

  it('rejects invalid JSON and foreign or malformed files', () => {
    expect(() => parseBackup('{nope')).toThrow('not valid JSON');
    expect(() => parseBackup(JSON.stringify({ app: 'other', version: 1 }))).toThrow(
      'not a TG Bot Client backup',
    );
    expect(() => parseBackup(JSON.stringify({ ...validBackup, chats: [{ key: 1 }] }))).toThrow(
      'unsupported format',
    );
    expect(() => parseBackup(JSON.stringify({ ...validBackup, messages: 'nope' }))).toThrow(
      'missing required data',
    );
  });

  it('formats dated backup filenames', () => {
    expect(formatBackupFilename(new Date(2026, 11, 28))).toBe('tg-bot-client-backup-2026-12-28.json');
  });
});
