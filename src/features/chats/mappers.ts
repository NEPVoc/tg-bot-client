import type {
  BotInfo,
  CallbackQuery,
  InlineKeyboardMarkup,
  TelegramChat,
  TelegramMessage,
  TelegramUser,
} from '../api/types';
import { collapseWhitespace, truncate } from '../../shared/lib/format';
import type { ChatRecord, MessageKind, MessageRecord, ReplyPreview } from './types';

export function chatKeyOf(botId: number, chatId: number): string {
  return `${botId}:${chatId}`;
}

export function messageKeyOf(messageId: number): string {
  return `m:${messageId}`;
}

export function userDisplayName(user?: TelegramUser): string {
  if (!user) {
    return 'Unknown';
  }
  const fullName = [user.first_name, user.last_name].filter(Boolean).join(' ').trim();
  if (fullName) {
    return fullName;
  }
  return user.username ? `@${user.username}` : `User ${user.id}`;
}

export function chatDisplayTitle(chat: TelegramChat): string {
  const title = chat.title?.trim();
  if (title) {
    return title;
  }
  const fullName = [chat.first_name, chat.last_name].filter(Boolean).join(' ').trim();
  if (fullName) {
    return fullName;
  }
  if (chat.username) {
    return `@${chat.username}`;
  }
  return `Chat ${chat.id}`;
}

export function mapChat(botId: number, chat: TelegramChat): ChatRecord {
  return {
    key: chatKeyOf(botId, chat.id),
    botId,
    id: chat.id,
    type: chat.type,
    title: chatDisplayTitle(chat),
    username: chat.username,
    lastMessageAt: 0,
    lastPreview: '',
    unread: 0,
  };
}

export function getMessageKind(message: TelegramMessage): MessageKind {
  if (message.text !== undefined) {
    return 'text';
  }
  if (message.photo?.length) {
    return 'photo';
  }
  if (message.document) {
    return 'document';
  }
  if (message.sticker) {
    return 'sticker';
  }
  if (message.voice) {
    return 'voice';
  }
  if (message.audio) {
    return 'audio';
  }
  if (message.video) {
    return 'video';
  }
  if (message.animation) {
    return 'animation';
  }
  if (message.location) {
    return 'location';
  }
  if (message.contact) {
    return 'contact';
  }
  if (
    message.new_chat_members?.length ||
    message.left_chat_member ||
    message.new_chat_title !== undefined ||
    message.new_chat_photo ||
    message.delete_chat_photo ||
    message.pinned_message ||
    message.group_chat_created ||
    message.supergroup_chat_created ||
    message.channel_chat_created
  ) {
    return 'service';
  }
  return 'unknown';
}

export function buildServiceText(message: TelegramMessage): string {
  if (message.new_chat_members?.length) {
    const names = message.new_chat_members.map((member) => userDisplayName(member)).join(', ');
    return `${names} joined the group`;
  }
  if (message.left_chat_member) {
    return `${userDisplayName(message.left_chat_member)} left the group`;
  }
  if (message.new_chat_title) {
    return `Chat title changed to “${message.new_chat_title}”`;
  }
  if (message.new_chat_photo) {
    return 'Chat photo changed';
  }
  if (message.delete_chat_photo) {
    return 'Chat photo removed';
  }
  if (message.pinned_message) {
    return 'Pinned a message';
  }
  if (message.group_chat_created || message.supergroup_chat_created || message.channel_chat_created) {
    return 'Chat created';
  }
  return 'Chat updated';
}

export function getMessageBody(message: TelegramMessage): string {
  if (message.text !== undefined) {
    return message.text;
  }
  if (message.caption !== undefined) {
    return message.caption;
  }
  if (message.sticker) {
    return message.sticker.emoji ?? '';
  }
  return '';
}

export function findButtonLabel(markup: InlineKeyboardMarkup | undefined, data: string | undefined): string | undefined {
  if (!markup || data === undefined) {
    return undefined;
  }
  for (const row of markup.inline_keyboard ?? []) {
    for (const button of row) {
      if (button.callback_data === data) {
        return button.text;
      }
    }
  }
  return undefined;
}

export function kindLabel(kind: MessageKind): string {
  switch (kind) {
    case 'photo':
      return 'Photo';
    case 'document':
      return 'Document';
    case 'sticker':
      return 'Sticker';
    case 'voice':
      return 'Voice message';
    case 'audio':
      return 'Audio';
    case 'video':
      return 'Video';
    case 'animation':
      return 'GIF';
    case 'location':
      return 'Location';
    case 'contact':
      return 'Contact';
    case 'callback':
      return 'Button press';
    case 'service':
      return 'Service message';
    default:
      return 'Message';
  }
}

export function previewOfMessage(message: Pick<MessageRecord, 'kind' | 'text' | 'document' | 'serviceText' | 'callback' | 'failed'>): string {
  if (message.kind === 'callback' && message.callback) {
    const label = message.callback.buttonLabel ?? (message.callback.data || 'button');
    return truncate(collapseWhitespace(`Pressed: ${label}`), 90);
  }
  if (message.kind === 'service') {
    return truncate(collapseWhitespace(message.serviceText ?? 'Chat updated'), 90);
  }
  const body = collapseWhitespace(message.text);
  if (body) {
    return truncate(body, 90);
  }
  if (message.kind === 'document' && message.document?.file_name) {
    return truncate(`Document · ${message.document.file_name}`, 90);
  }
  if (message.failed) {
    return 'Not sent';
  }
  return kindLabel(message.kind);
}

export function buildReplyPreview(message: TelegramMessage | undefined, botId: number, botName: string): ReplyPreview | undefined {
  if (!message) {
    return undefined;
  }
  const kind = getMessageKind(message);
  let author: string;
  if (message.from) {
    author = message.from.id === botId ? botName : userDisplayName(message.from);
  } else if (message.sender_chat) {
    author = chatDisplayTitle(message.sender_chat);
  } else {
    author = chatDisplayTitle(message.chat);
  }
  const body = collapseWhitespace(getMessageBody(message));
  return {
    messageId: message.message_id,
    author,
    text: body ? truncate(body, 120) : kindLabel(kind),
  };
}

interface MapMessageOptions {
  edited?: boolean;
  channelPost?: boolean;
  nowSeconds?: number;
}

export function mapTelegramMessage(
  bot: BotInfo,
  message: TelegramMessage,
  options: MapMessageOptions = {},
): { chat: ChatRecord; message: MessageRecord } {
  const chat = mapChat(bot.id, message.chat);
  const kind = getMessageKind(message);
  const outgoing = options.channelPost === true || message.from?.id === bot.id;
  const nowSeconds = options.nowSeconds ?? Math.floor(Date.now() / 1000);

  let fromName: string;
  if (outgoing) {
    fromName = options.channelPost ? chatDisplayTitle(message.chat) : bot.first_name;
  } else if (message.from) {
    fromName = userDisplayName(message.from);
  } else if (message.sender_chat) {
    fromName = chatDisplayTitle(message.sender_chat);
  } else {
    fromName = chatDisplayTitle(message.chat);
  }

  const record: MessageRecord = {
    key: `${chat.key}:${messageKeyOf(message.message_id)}`,
    chatKey: chat.key,
    botId: bot.id,
    chatId: message.chat.id,
    messageId: message.message_id,
    fromId: outgoing ? bot.id : (message.from?.id ?? message.sender_chat?.id),
    fromName,
    outgoing,
    date: message.date,
    editDate: message.edit_date ?? (options.edited ? nowSeconds : undefined),
    kind,
    text: getMessageBody(message),
    entities: message.entities,
    captionEntities: message.caption_entities,
    photo: message.photo,
    document: message.document,
    sticker: message.sticker,
    voice: message.voice,
    audio: message.audio,
    video: message.video,
    animation: message.animation,
    location: message.location,
    contact: message.contact,
    replyTo: buildReplyPreview(message.reply_to_message, bot.id, bot.first_name),
    inlineKeyboard: message.reply_markup?.inline_keyboard?.length
      ? message.reply_markup.inline_keyboard
      : undefined,
    serviceText: kind === 'service' ? buildServiceText(message) : undefined,
  };

  chat.lastMessageAt = message.date;
  chat.lastMessageId = message.message_id;
  chat.lastPreview = previewOfMessage(record);

  return { chat, message: record };
}

export function mapCallbackQuery(
  bot: BotInfo,
  query: CallbackQuery,
  nowSeconds: number = Math.floor(Date.now() / 1000),
): { chat: ChatRecord; message: MessageRecord } {
  const chatSource: TelegramChat = query.message?.chat ?? {
    id: query.from.id,
    type: 'private',
    first_name: query.from.first_name,
    last_name: query.from.last_name,
    username: query.from.username,
  };
  const chat = mapChat(bot.id, chatSource);
  const label = query.message ? findButtonLabel(query.message.reply_markup, query.data) : undefined;
  const fromName = userDisplayName(query.from);
  const message: MessageRecord = {
    key: `${chat.key}:cb:${query.id}`,
    chatKey: chat.key,
    botId: bot.id,
    chatId: chatSource.id,
    messageId: query.message?.message_id ?? 0,
    fromId: query.from.id,
    fromName,
    outgoing: false,
    date: nowSeconds,
    kind: 'callback',
    text: query.data ?? '',
    callback: {
      id: query.id,
      fromId: query.from.id,
      fromName,
      data: query.data,
      buttonLabel: label,
    },
  };

  chat.lastMessageAt = nowSeconds;
  chat.lastPreview = previewOfMessage(message);
  return { chat, message };
}
