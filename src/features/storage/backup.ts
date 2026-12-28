import type { ChatRecord, DraftRecord, MessageRecord } from '../chats/types';

export interface BackupFile {
  app: 'tg-bot-client';
  version: 1;
  exportedAt: string;
  chats: ChatRecord[];
  messages: MessageRecord[];
  drafts: DraftRecord[];
  offsets: Record<string, number>;
}

function isObject(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function isChatRecord(value: unknown): value is ChatRecord {
  if (!isObject(value)) {
    return false;
  }
  return (
    typeof value.key === 'string' &&
    typeof value.botId === 'number' &&
    typeof value.id === 'number' &&
    typeof value.type === 'string' &&
    typeof value.title === 'string' &&
    typeof value.lastMessageAt === 'number' &&
    typeof value.lastPreview === 'string' &&
    typeof value.unread === 'number'
  );
}

function isMessageRecord(value: unknown): value is MessageRecord {
  if (!isObject(value)) {
    return false;
  }
  return (
    typeof value.key === 'string' &&
    typeof value.chatKey === 'string' &&
    typeof value.botId === 'number' &&
    typeof value.chatId === 'number' &&
    typeof value.messageId === 'number' &&
    typeof value.fromName === 'string' &&
    typeof value.outgoing === 'boolean' &&
    typeof value.date === 'number' &&
    typeof value.kind === 'string' &&
    typeof value.text === 'string'
  );
}

function isDraftRecord(value: unknown): value is DraftRecord {
  if (!isObject(value)) {
    return false;
  }
  return (
    typeof value.key === 'string' &&
    typeof value.chatKey === 'string' &&
    typeof value.text === 'string'
  );
}

export function parseBackup(text: string): BackupFile {
  let parsed: unknown;
  try {
    parsed = JSON.parse(text);
  } catch {
    throw new Error('That file is not valid JSON.');
  }
  if (!isObject(parsed) || parsed.app !== 'tg-bot-client' || parsed.version !== 1) {
    throw new Error('That file is not a TG Bot Client backup.');
  }
  if (!Array.isArray(parsed.chats) || !Array.isArray(parsed.messages) || !Array.isArray(parsed.drafts)) {
    throw new Error('This backup file is missing required data.');
  }
  if (!parsed.chats.every(isChatRecord) || !parsed.messages.every(isMessageRecord) || !parsed.drafts.every(isDraftRecord)) {
    throw new Error('This backup file contains records in an unsupported format.');
  }
  const offsets: Record<string, number> = {};
  if (isObject(parsed.offsets)) {
    for (const [key, value] of Object.entries(parsed.offsets)) {
      if (typeof value === 'number' && Number.isFinite(value)) {
        offsets[key] = value;
      }
    }
  }
  return {
    app: 'tg-bot-client',
    version: 1,
    exportedAt: typeof parsed.exportedAt === 'string' ? parsed.exportedAt : new Date().toISOString(),
    chats: parsed.chats,
    messages: parsed.messages,
    drafts: parsed.drafts,
    offsets,
  };
}

export function formatBackupFilename(date: Date = new Date()): string {
  const year = date.getFullYear();
  const month = String(date.getMonth() + 1).padStart(2, '0');
  const day = String(date.getDate()).padStart(2, '0');
  return `tg-bot-client-backup-${year}-${month}-${day}.json`;
}

export function summarizeBackup(backup: BackupFile): { chats: number; messages: number; exportedAt: string } {
  return {
    chats: backup.chats.length,
    messages: backup.messages.length,
    exportedAt: backup.exportedAt,
  };
}

export function downloadBackup(backup: BackupFile): void {
  const blob = new Blob([JSON.stringify(backup, null, 2)], { type: 'application/json' });
  const url = URL.createObjectURL(blob);
  const anchor = document.createElement('a');
  anchor.href = url;
  anchor.download = formatBackupFilename();
  document.body.appendChild(anchor);
  anchor.click();
  anchor.remove();
  URL.revokeObjectURL(url);
}
