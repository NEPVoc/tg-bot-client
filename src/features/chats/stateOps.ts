import { previewOfMessage } from './mappers';
import type { ChatRecord, DraftRecord, MessageRecord, WorkspaceState } from './types';

export function sortMessages(messages: MessageRecord[]): MessageRecord[] {
  return [...messages].sort(
    (a, b) => a.date - b.date || a.messageId - b.messageId || a.key.localeCompare(b.key),
  );
}

export function sortChats(chats: ChatRecord[]): ChatRecord[] {
  return [...chats].sort((a, b) => b.lastMessageAt - a.lastMessageAt || b.id - a.id);
}

export function recomputeChatFromMessages(chat: ChatRecord, messages: MessageRecord[]): ChatRecord {
  const visible = messages.filter((message) => !message.failed);
  if (visible.length === 0) {
    return { ...chat, lastMessageAt: 0, lastPreview: '', lastMessageId: undefined };
  }
  const last = visible[visible.length - 1];
  return {
    ...chat,
    lastMessageAt: last.date,
    lastPreview: previewOfMessage(last),
    lastMessageId: last.kind === 'callback' || last.messageId === 0 ? undefined : last.messageId,
  };
}

export interface HydrationInput {
  chats: ChatRecord[];
  messages: MessageRecord[];
  drafts: DraftRecord[];
  offset: number;
}

export function hydrateWorkspace(data: HydrationInput): WorkspaceState {
  const messagesByChat: Record<string, MessageRecord[]> = {};
  for (const message of data.messages) {
    (messagesByChat[message.chatKey] ??= []).push(message);
  }
  for (const key of Object.keys(messagesByChat)) {
    messagesByChat[key] = sortMessages(messagesByChat[key]);
  }
  const drafts: Record<string, string> = {};
  for (const draft of data.drafts) {
    if (draft.text) {
      drafts[draft.chatKey] = draft.text;
    }
  }
  return {
    hydrated: true,
    chats: sortChats(data.chats),
    messagesByChat,
    drafts,
    activeChatKey: null,
    offset: data.offset,
  };
}

export function replaceChat(state: WorkspaceState, chat: ChatRecord): WorkspaceState {
  const exists = state.chats.some((item) => item.key === chat.key);
  const chats = exists
    ? state.chats.map((item) => (item.key === chat.key ? chat : item))
    : [...state.chats, chat];
  return { ...state, chats: sortChats(chats) };
}

export function setActiveChat(state: WorkspaceState, chatKey: string | null): WorkspaceState {
  return { ...state, activeChatKey: chatKey };
}

export function setOffsetValue(state: WorkspaceState, offset: number): WorkspaceState {
  return { ...state, offset };
}

export function markChatRead(state: WorkspaceState, chatKey: string): { state: WorkspaceState; chat?: ChatRecord } {
  const chat = state.chats.find((item) => item.key === chatKey);
  if (!chat || chat.unread === 0) {
    return { state };
  }
  const updated = { ...chat, unread: 0 };
  return {
    state: { ...state, chats: state.chats.map((item) => (item.key === chatKey ? updated : item)) },
    chat: updated,
  };
}

export function setDraftValue(state: WorkspaceState, chatKey: string, text: string): WorkspaceState {
  const drafts = { ...state.drafts };
  if (text) {
    drafts[chatKey] = text;
  } else {
    delete drafts[chatKey];
  }
  return { ...state, drafts };
}

export function appendMessage(
  state: WorkspaceState,
  message: MessageRecord,
): { state: WorkspaceState; chat?: ChatRecord } {
  const existingMessages = state.messagesByChat[message.chatKey] ?? [];
  const nextMessages = sortMessages([
    ...existingMessages.filter((item) => item.key !== message.key),
    message,
  ]);
  const chat = state.chats.find((item) => item.key === message.chatKey);
  if (!chat) {
    return { state };
  }
  const updatedChat = recomputeChatFromMessages(chat, nextMessages);
  return {
    state: {
      ...state,
      chats: sortChats(state.chats.map((item) => (item.key === updatedChat.key ? updatedChat : item))),
      messagesByChat: { ...state.messagesByChat, [message.chatKey]: nextMessages },
    },
    chat: updatedChat,
  };
}

export function replaceMessage(
  state: WorkspaceState,
  chatKey: string,
  oldKey: string,
  nextMessage: MessageRecord,
): { state: WorkspaceState; chat?: ChatRecord } {
  const existingMessages = state.messagesByChat[chatKey] ?? [];
  const nextMessages = sortMessages([
    ...existingMessages.filter((item) => item.key !== oldKey && item.key !== nextMessage.key),
    nextMessage,
  ]);
  const chat = state.chats.find((item) => item.key === chatKey);
  if (!chat) {
    return { state };
  }
  const updatedChat = recomputeChatFromMessages(chat, nextMessages);
  return {
    state: {
      ...state,
      chats: sortChats(state.chats.map((item) => (item.key === updatedChat.key ? updatedChat : item))),
      messagesByChat: { ...state.messagesByChat, [chatKey]: nextMessages },
    },
    chat: updatedChat,
  };
}

export function patchMessage(
  state: WorkspaceState,
  chatKey: string,
  key: string,
  patch: Partial<MessageRecord>,
): { state: WorkspaceState; message?: MessageRecord; chat?: ChatRecord } {
  const existingMessages = state.messagesByChat[chatKey] ?? [];
  const target = existingMessages.find((item) => item.key === key);
  if (!target) {
    return { state };
  }
  const updated = { ...target, ...patch };
  const nextMessages = sortMessages(existingMessages.map((item) => (item.key === key ? updated : item)));
  const chat = state.chats.find((item) => item.key === chatKey);
  if (!chat) {
    return {
      state: { ...state, messagesByChat: { ...state.messagesByChat, [chatKey]: nextMessages } },
      message: updated,
    };
  }
  const updatedChat = recomputeChatFromMessages(chat, nextMessages);
  return {
    state: {
      ...state,
      chats: sortChats(state.chats.map((item) => (item.key === updatedChat.key ? updatedChat : item))),
      messagesByChat: { ...state.messagesByChat, [chatKey]: nextMessages },
    },
    message: updated,
    chat: updatedChat,
  };
}

export function removeMessage(
  state: WorkspaceState,
  chatKey: string,
  key: string,
): { state: WorkspaceState; chat?: ChatRecord } {
  const existingMessages = state.messagesByChat[chatKey] ?? [];
  const nextMessages = existingMessages.filter((item) => item.key !== key);
  const chat = state.chats.find((item) => item.key === chatKey);
  const messagesByChat = { ...state.messagesByChat, [chatKey]: nextMessages };
  if (!chat) {
    return { state: { ...state, messagesByChat } };
  }
  const updatedChat = recomputeChatFromMessages(chat, nextMessages);
  return {
    state: {
      ...state,
      chats: sortChats(state.chats.map((item) => (item.key === updatedChat.key ? updatedChat : item))),
      messagesByChat,
    },
    chat: updatedChat,
  };
}
