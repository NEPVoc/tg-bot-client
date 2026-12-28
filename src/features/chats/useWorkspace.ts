import { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { TelegramBotApi } from '../api/telegram';
import { describeApiError } from '../api/errors';
import type { TelegramUpdate, WebhookInfo } from '../api/types';
import type { BotSession } from '../auth/session';
import { useLongPolling, type LongPollingState } from '../polling/useLongPolling';
import type { BackupFile } from '../storage/backup';
import {
  deleteMessageRecord,
  exportDatabase,
  importDatabase,
  loadWorkspaceFromDb,
  saveChats,
  saveDraft,
  saveMessages,
  saveOffset,
  type ImportResult,
} from '../storage/db';
import { createLocalId } from '../../shared/lib/id';
import { parseChatAddress } from './chatAddress';
import { mapChat, mapTelegramMessage, previewOfMessage } from './mappers';
import {
  appendMessage,
  hydrateWorkspace,
  markChatRead,
  patchMessage,
  removeMessage,
  replaceChat,
  replaceMessage,
  setActiveChat,
  setDraftValue,
  setOffsetValue,
} from './stateOps';
import { EMPTY_WORKSPACE, type ChatRecord, type MessageRecord, type WorkspaceState } from './types';
import { applyUpdates } from './updates';

function describeStorageError(error: unknown): string {
  if (error instanceof Error) {
    return error.message;
  }
  return 'Local storage is unavailable.';
}

export interface WorkspaceController {
  api: TelegramBotApi;
  state: WorkspaceState;
  hydrated: boolean;
  webhook: WebhookInfo | null;
  webhookChecked: boolean;
  webhookDismissed: boolean;
  polling: LongPollingState;
  botPhotoUrl: string | null;
  storageError: string | null;
  activeChat: ChatRecord | null;
  activeMessages: MessageRecord[];
  messageCount: number;
  selectChat: (chatKey: string | null) => void;
  setDraft: (chatKey: string, text: string) => void;
  openChatByAddress: (address: string) => Promise<void>;
  sendText: (chatKey: string, text: string, replyToMessageId?: number) => Promise<void>;
  sendMedia: (
    chatKey: string,
    file: File,
    kind: 'photo' | 'document',
    caption: string,
    replyToMessageId?: number,
  ) => Promise<void>;
  editMessage: (message: MessageRecord, text: string) => Promise<void>;
  deleteMessage: (message: MessageRecord) => Promise<void>;
  deleteWebhook: () => Promise<void>;
  recheckWebhook: () => Promise<void>;
  dismissWebhook: () => void;
  reviewWebhook: () => void;
  exportBackup: () => Promise<BackupFile>;
  importBackup: (backup: BackupFile, mode: 'merge' | 'replace') => Promise<ImportResult>;
}

export function useWorkspace(session: BotSession): WorkspaceController {
  const api = useMemo(() => new TelegramBotApi(session.token), [session.token]);
  const [state, setState] = useState<WorkspaceState>(EMPTY_WORKSPACE);
  const stateRef = useRef<WorkspaceState>(EMPTY_WORKSPACE);
  const [hydrated, setHydrated] = useState(false);
  const [webhook, setWebhook] = useState<WebhookInfo | null>(null);
  const [webhookChecked, setWebhookChecked] = useState(false);
  const [webhookDismissed, setWebhookDismissed] = useState(false);
  const [botPhotoUrl, setBotPhotoUrl] = useState<string | null>(null);
  const [storageError, setStorageError] = useState<string | null>(null);

  const commit = useCallback((next: WorkspaceState) => {
    stateRef.current = next;
    setState(next);
    return next;
  }, []);

  const reportStorageError = useCallback((error: unknown) => {
    setStorageError(describeStorageError(error));
  }, []);

  // Load persisted workspace for this bot.
  useEffect(() => {
    let cancelled = false;
    (async () => {
      try {
        const stored = await loadWorkspaceFromDb(session.bot.id);
        if (cancelled) {
          return;
        }
        commit(hydrateWorkspace(stored));
      } catch (error) {
        if (cancelled) {
          return;
        }
        reportStorageError(error);
        commit({ ...EMPTY_WORKSPACE, hydrated: true });
      } finally {
        if (!cancelled) {
          setHydrated(true);
        }
      }
    })();
    return () => {
      cancelled = true;
    };
  }, [commit, reportStorageError, session.bot.id]);

  // Check whether a webhook is set before starting long polling.
  useEffect(() => {
    let cancelled = false;
    (async () => {
      try {
        const info = await api.getWebhookInfo();
        if (!cancelled) {
          setWebhook(info);
        }
      } catch {
        // Polling will surface connection or auth problems.
      } finally {
        if (!cancelled) {
          setWebhookChecked(true);
        }
      }
    })();
    return () => {
      cancelled = true;
    };
  }, [api]);

  // Bot avatar (best effort).
  useEffect(() => {
    let cancelled = false;
    api
      .resolveProfilePhoto(session.bot.id)
      .then((url) => {
        if (!cancelled) {
          setBotPhotoUrl(url);
        }
      })
      .catch(() => {});
    return () => {
      cancelled = true;
    };
  }, [api, session.bot.id]);

  const handleUpdates = useCallback(
    async (updates: TelegramUpdate[]) => {
      const result = applyUpdates(stateRef.current, updates, session.bot);
      commit(result.state);
      try {
        await saveChats(result.chats);
        await saveMessages(result.messages);
      } catch (error) {
        reportStorageError(error);
      }
    },
    [commit, reportStorageError, session.bot],
  );

  const handleOffset = useCallback(
    (offset: number) => {
      commit(setOffsetValue(stateRef.current, offset));
      saveOffset(session.bot.id, offset).catch(reportStorageError);
    },
    [commit, reportStorageError, session.bot.id],
  );

  const getOffset = useCallback(() => stateRef.current.offset, []);
  const webhookActive = Boolean(webhook?.url);
  const pollingEnabled = hydrated && webhookChecked && !webhookActive;
  const polling = useLongPolling({
    api,
    enabled: pollingEnabled,
    getOffset,
    onUpdates: handleUpdates,
    onOffset: handleOffset,
  });

  // Draft persistence (debounced).
  const draftTimers = useRef(new Map<string, ReturnType<typeof setTimeout>>());
  const pendingDraftText = useRef(new Map<string, string>());

  const writeDraftNow = useCallback(
    (chatKey: string, text: string) => {
      const timers = draftTimers.current;
      const existing = timers.get(chatKey);
      if (existing) {
        clearTimeout(existing);
        timers.delete(chatKey);
      }
      pendingDraftText.current.delete(chatKey);
      saveDraft(chatKey, session.bot.id, text).catch(reportStorageError);
    },
    [reportStorageError, session.bot.id],
  );

  useEffect(() => {
    const timers = draftTimers.current;
    const pending = pendingDraftText.current;
    const botId = session.bot.id;
    return () => {
      for (const timer of timers.values()) {
        clearTimeout(timer);
      }
      timers.clear();
      for (const [chatKey, text] of pending.entries()) {
        saveDraft(chatKey, botId, text).catch(() => {});
      }
      pending.clear();
    };
  }, [session.bot.id]);

  const setDraft = useCallback(
    (chatKey: string, text: string) => {
      commit(setDraftValue(stateRef.current, chatKey, text));
      const timers = draftTimers.current;
      const existing = timers.get(chatKey);
      if (existing) {
        clearTimeout(existing);
      }
      pendingDraftText.current.set(chatKey, text);
      timers.set(
        chatKey,
        setTimeout(() => {
          timers.delete(chatKey);
          pendingDraftText.current.delete(chatKey);
          saveDraft(chatKey, session.bot.id, text).catch(reportStorageError);
        }, 350),
      );
    },
    [commit, reportStorageError, session.bot.id],
  );

  const clearDraft = useCallback(
    (chatKey: string) => {
      commit(setDraftValue(stateRef.current, chatKey, ''));
      writeDraftNow(chatKey, '');
    },
    [commit, writeDraftNow],
  );

  const selectChat = useCallback(
    (chatKey: string | null) => {
      const current = stateRef.current;
      if (chatKey === null) {
        commit(setActiveChat(current, null));
        return;
      }
      const read = markChatRead(current, chatKey);
      commit(setActiveChat(read.state, chatKey));
      if (read.chat) {
        saveChats([read.chat]).catch(reportStorageError);
      }
    },
    [commit, reportStorageError],
  );

  const openChatByAddress = useCallback(
    async (address: string) => {
      const parsed = parseChatAddress(address);
      if (parsed === null) {
        throw new Error('Enter a numeric chat ID or a public @username.');
      }
      const telegramChat = await api.getChat(parsed);
      const mapped = mapChat(session.bot.id, telegramChat);
      const existing = stateRef.current.chats.find((chat) => chat.key === mapped.key);
      let chatRecord: ChatRecord;
      if (existing) {
        const refreshed: ChatRecord = {
          ...existing,
          title: mapped.title || existing.title,
          type: mapped.type,
          username: mapped.username ?? existing.username,
        };
        chatRecord = refreshed;
        const changed =
          refreshed.title !== existing.title ||
          refreshed.type !== existing.type ||
          refreshed.username !== existing.username;
        if (changed) {
          commit(replaceChat(stateRef.current, refreshed));
          saveChats([refreshed]).catch(reportStorageError);
        }
      } else {
        chatRecord = mapped;
        commit(replaceChat(stateRef.current, chatRecord));
        saveChats([chatRecord]).catch(reportStorageError);
      }
      selectChat(chatRecord.key);
    },
    [api, commit, reportStorageError, selectChat, session.bot.id],
  );

  const buildReplyPreview = useCallback((messages: MessageRecord[], replyToMessageId?: number) => {
    if (!replyToMessageId) {
      return undefined;
    }
    const source = messages.find((item) => item.messageId === replyToMessageId && item.messageId > 0);
    if (!source) {
      return undefined;
    }
    return {
      messageId: source.messageId,
      author: source.fromName,
      text: previewOfMessage(source),
    };
  }, []);

  const sendText = useCallback(
    async (chatKey: string, rawText: string, replyToMessageId?: number) => {
      const text = rawText.trim();
      if (!text) {
        return;
      }
      const current = stateRef.current;
      const chat = current.chats.find((item) => item.key === chatKey);
      if (!chat) {
        return;
      }
      const messages = current.messagesByChat[chatKey] ?? [];
      const localKey = `${chatKey}:local:${createLocalId()}`;
      const optimistic: MessageRecord = {
        key: localKey,
        chatKey,
        botId: session.bot.id,
        chatId: chat.id,
        messageId: 0,
        fromId: session.bot.id,
        fromName: session.bot.first_name,
        outgoing: true,
        date: Math.floor(Date.now() / 1000),
        kind: 'text',
        text,
        replyTo: buildReplyPreview(messages, replyToMessageId),
        pending: true,
      };
      commit(appendMessage(current, optimistic).state);
      clearDraft(chatKey);

      try {
        const sent = await api.sendMessage(
          chat.id,
          text,
          replyToMessageId ? { replyToMessageId } : {},
        );
        const mapped = mapTelegramMessage(session.bot, sent);
        const replaced = replaceMessage(stateRef.current, chatKey, localKey, mapped.message);
        commit(replaced.state);
        try {
          await saveMessages([mapped.message]);
          if (replaced.chat) {
            await saveChats([replaced.chat]);
          }
        } catch (error) {
          reportStorageError(error);
        }
      } catch (error) {
        const patched = patchMessage(stateRef.current, chatKey, localKey, {
          pending: false,
          failed: true,
          errorText: describeApiError(error),
        });
        commit(patched.state);
      }
    },
    [api, buildReplyPreview, clearDraft, commit, reportStorageError, session.bot],
  );

  const sendMedia = useCallback(
    async (
      chatKey: string,
      file: File,
      kind: 'photo' | 'document',
      rawCaption: string,
      replyToMessageId?: number,
    ) => {
      const caption = rawCaption.trim();
      const current = stateRef.current;
      const chat = current.chats.find((item) => item.key === chatKey);
      if (!chat) {
        return;
      }
      const messages = current.messagesByChat[chatKey] ?? [];
      const localKey = `${chatKey}:local:${createLocalId()}`;
      const localPreviewUrl = kind === 'photo' ? URL.createObjectURL(file) : undefined;
      const optimistic: MessageRecord = {
        key: localKey,
        chatKey,
        botId: session.bot.id,
        chatId: chat.id,
        messageId: 0,
        fromId: session.bot.id,
        fromName: session.bot.first_name,
        outgoing: true,
        date: Math.floor(Date.now() / 1000),
        kind,
        text: caption,
        fileName: file.name,
        localPreviewUrl,
        replyTo: buildReplyPreview(messages, replyToMessageId),
        pending: true,
      };
      commit(appendMessage(current, optimistic).state);
      clearDraft(chatKey);

      try {
        const options = {
          caption: caption || undefined,
          replyToMessageId,
        };
        const sent =
          kind === 'photo'
            ? await api.sendPhoto(chat.id, file, options)
            : await api.sendDocument(chat.id, file, options);
        const mapped = mapTelegramMessage(session.bot, sent);
        const replaced = replaceMessage(stateRef.current, chatKey, localKey, mapped.message);
        commit(replaced.state);
        try {
          await saveMessages([mapped.message]);
          if (replaced.chat) {
            await saveChats([replaced.chat]);
          }
        } catch (error) {
          reportStorageError(error);
        }
      } catch (error) {
        const patched = patchMessage(stateRef.current, chatKey, localKey, {
          pending: false,
          failed: true,
          errorText: describeApiError(error),
        });
        commit(patched.state);
      }
    },
    [api, buildReplyPreview, clearDraft, commit, reportStorageError, session.bot],
  );

  const editMessage = useCallback(
    async (message: MessageRecord, rawText: string) => {
      const text = rawText.trim();
      if (!text || text === message.text) {
        return;
      }
      await api.editMessageText(message.chatId, message.messageId, text);
      const patched = patchMessage(stateRef.current, message.chatKey, message.key, {
        text,
        editDate: Math.floor(Date.now() / 1000),
      });
      commit(patched.state);
      if (patched.message) {
        try {
          await saveMessages([patched.message]);
          if (patched.chat) {
            await saveChats([patched.chat]);
          }
        } catch (error) {
          reportStorageError(error);
        }
      }
    },
    [api, commit, reportStorageError],
  );

  const deleteMessage = useCallback(
    async (message: MessageRecord) => {
      const canDeleteRemotely =
        message.messageId > 0 && message.kind !== 'callback' && !message.failed && !message.pending;
      if (canDeleteRemotely) {
        await api.deleteMessage(message.chatId, message.messageId);
      }
      const removed = removeMessage(stateRef.current, message.chatKey, message.key);
      commit(removed.state);
      if (message.localPreviewUrl) {
        URL.revokeObjectURL(message.localPreviewUrl);
      }
      try {
        if (message.messageId > 0 || message.kind === 'callback') {
          await deleteMessageRecord(message.key);
        }
        if (removed.chat) {
          await saveChats([removed.chat]);
        }
      } catch (error) {
        reportStorageError(error);
      }
    },
    [api, commit, reportStorageError],
  );

  const deleteWebhook = useCallback(async () => {
    await api.deleteWebhook(false);
    setWebhook((previous) => ({
      url: '',
      has_custom_certificate: previous?.has_custom_certificate ?? false,
      pending_update_count: 0,
    }));
    setWebhookDismissed(false);
  }, [api]);

  const recheckWebhook = useCallback(async () => {
    const info = await api.getWebhookInfo();
    setWebhook(info);
    if (info.url) {
      setWebhookDismissed(false);
    }
  }, [api]);

  const dismissWebhook = useCallback(() => setWebhookDismissed(true), []);
  const reviewWebhook = useCallback(() => setWebhookDismissed(false), []);

  const exportBackup = useCallback(() => exportDatabase(), []);

  const reloadWorkspace = useCallback(
    async (keepActive: boolean) => {
      const stored = await loadWorkspaceFromDb(session.bot.id);
      const next = hydrateWorkspace(stored);
      if (keepActive) {
        const active = stateRef.current.activeChatKey;
        if (active && next.chats.some((chat) => chat.key === active)) {
          next.activeChatKey = active;
        }
      }
      commit(next);
    },
    [commit, session.bot.id],
  );

  const importBackup = useCallback(
    async (backup: BackupFile, mode: 'merge' | 'replace') => {
      const result = await importDatabase(backup, mode);
      await reloadWorkspace(mode === 'merge');
      return result;
    },
    [reloadWorkspace],
  );

  const activeChat = state.chats.find((chat) => chat.key === state.activeChatKey) ?? null;
  const activeMessages = state.activeChatKey ? (state.messagesByChat[state.activeChatKey] ?? []) : [];
  const messageCount = Object.values(state.messagesByChat).reduce((total, list) => total + list.length, 0);

  return {
    api,
    state,
    hydrated,
    webhook,
    webhookChecked,
    webhookDismissed,
    polling,
    botPhotoUrl,
    storageError,
    activeChat,
    activeMessages,
    messageCount,
    selectChat,
    setDraft,
    openChatByAddress,
    sendText,
    sendMedia,
    editMessage,
    deleteMessage,
    deleteWebhook,
    recheckWebhook,
    dismissWebhook,
    reviewWebhook,
    exportBackup,
    importBackup,
  };
}
