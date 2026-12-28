import type { BotInfo, TelegramUpdate } from '../api/types';
import { mapCallbackQuery, mapTelegramMessage } from './mappers';
import { recomputeChatFromMessages, sortChats, sortMessages } from './stateOps';
import type { ChatRecord, MessageRecord, WorkspaceState } from './types';

export interface UpdateBatchResult {
  state: WorkspaceState;
  chats: ChatRecord[];
  messages: MessageRecord[];
}

export function applyUpdates(
  state: WorkspaceState,
  updates: TelegramUpdate[],
  bot: BotInfo,
  nowSeconds: number = Math.floor(Date.now() / 1000),
): UpdateBatchResult {
  if (updates.length === 0) {
    return { state, chats: [], messages: [] };
  }

  const chats = new Map(state.chats.map((chat) => [chat.key, chat]));
  const messagesByChat: Record<string, MessageRecord[]> = { ...state.messagesByChat };
  const dirtyChatKeys = new Set<string>();
  const dirtyMessages = new Map<string, MessageRecord>();
  const activeChatKey = state.activeChatKey;

  const ingest = (incomingChat: ChatRecord, incomingMessage: MessageRecord, isEdit: boolean) => {
    const existingMessages = messagesByChat[incomingChat.key] ?? [];
    const existingMessage = existingMessages.find((item) => item.key === incomingMessage.key);
    const isNew = !existingMessage;

    let nextMessages: MessageRecord[];
    if (existingMessage) {
      const merged: MessageRecord = {
        ...existingMessage,
        ...incomingMessage,
        pending: false,
        failed: false,
        errorText: undefined,
      };
      nextMessages = sortMessages(
        existingMessages.map((item) => (item.key === merged.key ? merged : item)),
      );
      dirtyMessages.set(merged.key, merged);
    } else {
      nextMessages = sortMessages([...existingMessages, incomingMessage]);
      dirtyMessages.set(incomingMessage.key, incomingMessage);
    }
    messagesByChat[incomingChat.key] = nextMessages;

    const existingChat = chats.get(incomingChat.key);
    const baseChat: ChatRecord = existingChat
      ? {
          ...existingChat,
          title: incomingChat.title || existingChat.title,
          type: incomingChat.type,
          username: incomingChat.username ?? existingChat.username,
        }
      : { ...incomingChat, unread: 0 };

    if (isNew && !isEdit && !incomingMessage.outgoing && incomingChat.key !== activeChatKey) {
      baseChat.unread = (existingChat?.unread ?? 0) + 1;
    }

    chats.set(incomingChat.key, recomputeChatFromMessages(baseChat, nextMessages));
    dirtyChatKeys.add(incomingChat.key);
  };

  for (const update of updates) {
    if (update.message) {
      const mapped = mapTelegramMessage(bot, update.message, { nowSeconds });
      ingest(mapped.chat, mapped.message, false);
    } else if (update.channel_post) {
      const mapped = mapTelegramMessage(bot, update.channel_post, { channelPost: true, nowSeconds });
      ingest(mapped.chat, mapped.message, false);
    } else if (update.edited_message) {
      const mapped = mapTelegramMessage(bot, update.edited_message, { edited: true, nowSeconds });
      ingest(mapped.chat, mapped.message, true);
    } else if (update.edited_channel_post) {
      const mapped = mapTelegramMessage(bot, update.edited_channel_post, {
        edited: true,
        channelPost: true,
        nowSeconds,
      });
      ingest(mapped.chat, mapped.message, true);
    } else if (update.callback_query) {
      const mapped = mapCallbackQuery(bot, update.callback_query, nowSeconds);
      ingest(mapped.chat, mapped.message, false);
    }
  }

  const dirtyChats = [...dirtyChatKeys]
    .map((key) => chats.get(key))
    .filter((chat): chat is ChatRecord => chat !== undefined);

  return {
    state: {
      ...state,
      chats: sortChats([...chats.values()]),
      messagesByChat,
    },
    chats: dirtyChats,
    messages: [...dirtyMessages.values()],
  };
}
