import type {
  InlineKeyboardButton,
  TelegramAnimation,
  TelegramAudio,
  TelegramChatType,
  TelegramContact,
  TelegramDocument,
  TelegramLocation,
  TelegramMessageEntity,
  TelegramPhotoSize,
  TelegramSticker,
  TelegramVideo,
  TelegramVoice,
} from '../api/types';

export type ChatType = TelegramChatType;

export type MessageKind =
  | 'text'
  | 'photo'
  | 'document'
  | 'sticker'
  | 'voice'
  | 'audio'
  | 'video'
  | 'animation'
  | 'location'
  | 'contact'
  | 'service'
  | 'callback'
  | 'unknown';

export interface ChatRecord {
  key: string;
  botId: number;
  id: number;
  type: ChatType;
  title: string;
  username?: string;
  lastMessageAt: number;
  lastPreview: string;
  lastMessageId?: number;
  unread: number;
}

export interface ReplyPreview {
  messageId: number;
  author: string;
  text: string;
}

export interface CallbackInfo {
  id: string;
  fromId: number;
  fromName: string;
  data?: string;
  buttonLabel?: string;
}

export interface MessageRecord {
  key: string;
  chatKey: string;
  botId: number;
  chatId: number;
  messageId: number;
  fromId?: number;
  fromName: string;
  outgoing: boolean;
  date: number;
  editDate?: number;
  kind: MessageKind;
  text: string;
  entities?: TelegramMessageEntity[];
  captionEntities?: TelegramMessageEntity[];
  photo?: TelegramPhotoSize[];
  document?: TelegramDocument;
  sticker?: TelegramSticker;
  voice?: TelegramVoice;
  audio?: TelegramAudio;
  video?: TelegramVideo;
  animation?: TelegramAnimation;
  location?: TelegramLocation;
  contact?: TelegramContact;
  replyTo?: ReplyPreview;
  inlineKeyboard?: InlineKeyboardButton[][];
  callback?: CallbackInfo;
  serviceText?: string;
  pending?: boolean;
  failed?: boolean;
  errorText?: string;
  localPreviewUrl?: string;
  fileName?: string;
}

export interface DraftRecord {
  key: string;
  chatKey: string;
  botId: number;
  text: string;
  updatedAt: number;
}

export interface WorkspaceState {
  hydrated: boolean;
  chats: ChatRecord[];
  messagesByChat: Record<string, MessageRecord[]>;
  drafts: Record<string, string>;
  activeChatKey: string | null;
  offset: number;
}

export const EMPTY_WORKSPACE: WorkspaceState = {
  hydrated: false,
  chats: [],
  messagesByChat: {},
  drafts: {},
  activeChatKey: null,
  offset: 0,
};
