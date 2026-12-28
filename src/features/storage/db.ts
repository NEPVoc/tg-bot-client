import type { ChatRecord, DraftRecord, MessageRecord } from '../chats/types';
import type { BackupFile } from './backup';

const DB_NAME = 'tg-bot-client';
const DB_VERSION = 1;

const STORES = ['chats', 'messages', 'drafts', 'meta'] as const;
type StoreName = (typeof STORES)[number];

interface MetaRecord {
  key: string;
  value: number;
}

let dbPromise: Promise<IDBDatabase> | null = null;

function openDatabase(): Promise<IDBDatabase> {
  if (!dbPromise) {
    dbPromise = new Promise<IDBDatabase>((resolve, reject) => {
      if (typeof indexedDB === 'undefined') {
        reject(new Error('IndexedDB is not available in this browser.'));
        return;
      }
      const request = indexedDB.open(DB_NAME, DB_VERSION);
      request.onupgradeneeded = () => {
        const db = request.result;
        if (!db.objectStoreNames.contains('chats')) {
          const chats = db.createObjectStore('chats', { keyPath: 'key' });
          chats.createIndex('botId', 'botId');
        }
        if (!db.objectStoreNames.contains('messages')) {
          const messages = db.createObjectStore('messages', { keyPath: 'key' });
          messages.createIndex('chatKey', 'chatKey');
          messages.createIndex('botId', 'botId');
        }
        if (!db.objectStoreNames.contains('drafts')) {
          db.createObjectStore('drafts', { keyPath: 'key' });
        }
        if (!db.objectStoreNames.contains('meta')) {
          db.createObjectStore('meta', { keyPath: 'key' });
        }
      };
      request.onsuccess = () => {
        const db = request.result;
        db.onversionchange = () => {
          db.close();
          dbPromise = null;
        };
        resolve(db);
      };
      request.onerror = () => reject(request.error ?? new Error('Failed to open the local database.'));
      request.onblocked = () => reject(new Error('The local database is blocked by another tab.'));
    }).catch((error: unknown) => {
      dbPromise = null;
      throw error;
    });
  }
  return dbPromise;
}

function requestToPromise<T>(request: IDBRequest<T>): Promise<T> {
  return new Promise<T>((resolve, reject) => {
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error ?? new Error('IndexedDB request failed.'));
  });
}

function transactionDone(transaction: IDBTransaction): Promise<void> {
  return new Promise<void>((resolve, reject) => {
    transaction.oncomplete = () => resolve();
    transaction.onerror = () => reject(transaction.error ?? new Error('IndexedDB transaction failed.'));
    transaction.onabort = () => reject(transaction.error ?? new Error('IndexedDB transaction aborted.'));
  });
}

export interface StoredWorkspace {
  chats: ChatRecord[];
  messages: MessageRecord[];
  drafts: DraftRecord[];
  offset: number;
}

export async function loadWorkspaceFromDb(botId: number): Promise<StoredWorkspace> {
  const db = await openDatabase();
  const transaction = db.transaction([...STORES], 'readonly');
  const done = transactionDone(transaction);
  const chatIndex = transaction.objectStore('chats').index('botId');
  const messageIndex = transaction.objectStore('messages').index('botId');
  const chats = (await requestToPromise(chatIndex.getAll(botId))) as ChatRecord[];
  const messages = (await requestToPromise(messageIndex.getAll(botId))) as MessageRecord[];
  const allDrafts = (await requestToPromise(transaction.objectStore('drafts').getAll())) as DraftRecord[];
  const offsetRecord = (await requestToPromise(
    transaction.objectStore('meta').get(`offset:${botId}`),
  )) as MetaRecord | undefined;
  await done;

  const prefix = `${botId}:`;
  return {
    chats,
    messages,
    drafts: allDrafts.filter((draft) => draft.chatKey.startsWith(prefix)),
    offset: offsetRecord?.value ?? 0,
  };
}

export async function saveChats(chats: ChatRecord[]): Promise<void> {
  if (chats.length === 0) {
    return;
  }
  const db = await openDatabase();
  const transaction = db.transaction('chats', 'readwrite');
  const done = transactionDone(transaction);
  const store = transaction.objectStore('chats');
  for (const chat of chats) {
    store.put(chat);
  }
  await done;
}

export async function saveMessages(messages: MessageRecord[]): Promise<void> {
  if (messages.length === 0) {
    return;
  }
  const db = await openDatabase();
  const transaction = db.transaction('messages', 'readwrite');
  const done = transactionDone(transaction);
  const store = transaction.objectStore('messages');
  for (const message of messages) {
    store.put(message);
  }
  await done;
}

export async function deleteMessageRecord(key: string): Promise<void> {
  const db = await openDatabase();
  const transaction = db.transaction('messages', 'readwrite');
  const done = transactionDone(transaction);
  transaction.objectStore('messages').delete(key);
  await done;
}

export async function saveDraft(chatKey: string, botId: number, text: string): Promise<void> {
  const db = await openDatabase();
  const transaction = db.transaction('drafts', 'readwrite');
  const done = transactionDone(transaction);
  const store = transaction.objectStore('drafts');
  if (text) {
    const draft: DraftRecord = { key: chatKey, chatKey, botId, text, updatedAt: Date.now() };
    store.put(draft);
  } else {
    store.delete(chatKey);
  }
  await done;
}

export async function saveOffset(botId: number, offset: number): Promise<void> {
  const db = await openDatabase();
  const transaction = db.transaction('meta', 'readwrite');
  const done = transactionDone(transaction);
  const record: MetaRecord = { key: `offset:${botId}`, value: offset };
  transaction.objectStore('meta').put(record);
  await done;
}

export async function exportDatabase(): Promise<BackupFile> {
  const db = await openDatabase();
  const transaction = db.transaction([...STORES], 'readonly');
  const done = transactionDone(transaction);
  const chats = (await requestToPromise(transaction.objectStore('chats').getAll())) as ChatRecord[];
  const messages = (await requestToPromise(transaction.objectStore('messages').getAll())) as MessageRecord[];
  const drafts = (await requestToPromise(transaction.objectStore('drafts').getAll())) as DraftRecord[];
  const meta = (await requestToPromise(transaction.objectStore('meta').getAll())) as MetaRecord[];
  await done;

  const offsets: Record<string, number> = {};
  for (const record of meta) {
    if (record.key.startsWith('offset:')) {
      offsets[record.key.slice('offset:'.length)] = record.value;
    }
  }

  return {
    app: 'tg-bot-client',
    version: 1,
    exportedAt: new Date().toISOString(),
    chats,
    messages,
    drafts,
    offsets,
  };
}

export interface ImportResult {
  chats: number;
  messages: number;
}

export async function importDatabase(backup: BackupFile, mode: 'merge' | 'replace'): Promise<ImportResult> {
  const db = await openDatabase();
  const transaction = db.transaction([...STORES], 'readwrite');
  const done = transactionDone(transaction);
  const chatStore = transaction.objectStore('chats');
  const messageStore = transaction.objectStore('messages');
  const draftStore = transaction.objectStore('drafts');
  const metaStore = transaction.objectStore('meta');

  if (mode === 'replace') {
    chatStore.clear();
    messageStore.clear();
    draftStore.clear();
    metaStore.clear();
  }
  for (const chat of backup.chats) {
    chatStore.put(chat);
  }
  for (const message of backup.messages) {
    messageStore.put(message);
  }
  for (const draft of backup.drafts) {
    draftStore.put(draft);
  }
  for (const [botId, offset] of Object.entries(backup.offsets)) {
    metaStore.put({ key: `offset:${botId}`, value: offset } satisfies MetaRecord);
  }
  await done;

  return { chats: backup.chats.length, messages: backup.messages.length };
}

export async function clearDatabase(): Promise<void> {
  const db = await openDatabase();
  const transaction = db.transaction([...STORES], 'readwrite');
  const done = transactionDone(transaction);
  for (const storeName of STORES) {
    transaction.objectStore(storeName as StoreName).clear();
  }
  await done;
}

export async function closeDatabase(): Promise<void> {
  if (!dbPromise) {
    return;
  }
  const promise = dbPromise;
  dbPromise = null;
  try {
    const db = await promise;
    db.close();
  } catch {
    // Connection never opened.
  }
}

export async function deleteDatabase(): Promise<void> {
  await closeDatabase();
  await new Promise<void>((resolve, reject) => {
    const request = indexedDB.deleteDatabase(DB_NAME);
    request.onsuccess = () => resolve();
    request.onerror = () => reject(request.error ?? new Error('Failed to delete the local database.'));
    request.onblocked = () => resolve();
  });
}
