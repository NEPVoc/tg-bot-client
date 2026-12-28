import { describe, expect, it } from 'vitest';
import type { BotInfo, CallbackQuery, TelegramMessage } from '../api/types';
import {
  buildReplyPreview,
  buildServiceText,
  chatDisplayTitle,
  chatKeyOf,
  findButtonLabel,
  getMessageKind,
  mapCallbackQuery,
  mapTelegramMessage,
  previewOfMessage,
  userDisplayName,
} from './mappers';

const bot: BotInfo = { id: 900, is_bot: true, first_name: 'Orbit', username: 'orbit_demo_bot' };

function makeMessage(overrides: Partial<TelegramMessage> = {}): TelegramMessage {
  return {
    message_id: 1,
    date: 1_800_000_000,
    chat: { id: 55, type: 'private', first_name: 'Hana', last_name: 'Lee', username: 'hana_lee' },
    from: { id: 55, is_bot: false, first_name: 'Hana', last_name: 'Lee', username: 'hana_lee' },
    text: 'Hello there',
    ...overrides,
  };
}

describe('display helpers', () => {
  it('builds user and chat display names', () => {
    expect(userDisplayName({ id: 1, is_bot: false, first_name: 'Hana', last_name: 'Lee' })).toBe('Hana Lee');
    expect(userDisplayName({ id: 2, is_bot: false, first_name: '', username: 'solo' })).toBe('@solo');
    expect(chatDisplayTitle({ id: -100, type: 'supergroup', title: 'Sunday Hiking' })).toBe('Sunday Hiking');
    expect(chatDisplayTitle({ id: 55, type: 'private', first_name: 'Hana', last_name: 'Lee' })).toBe('Hana Lee');
    expect(chatDisplayTitle({ id: -101, type: 'channel', username: 'weather_notes' })).toBe('@weather_notes');
    expect(chatDisplayTitle({ id: 777, type: 'private' })).toBe('Chat 777');
    expect(chatKeyOf(900, -100123)).toBe('900:-100123');
  });

  it('detects message kinds', () => {
    expect(getMessageKind(makeMessage())).toBe('text');
    expect(
      getMessageKind(
        makeMessage({
          text: undefined,
          photo: [{ file_id: 'p', file_unique_id: 'u', width: 10, height: 10 }],
        }),
      ),
    ).toBe('photo');
    expect(
      getMessageKind(
        makeMessage({
          text: undefined,
          document: { file_id: 'd', file_unique_id: 'u', file_name: 'set.zip' },
        }),
      ),
    ).toBe('document');
    expect(getMessageKind(makeMessage({ text: undefined, new_chat_members: [{ id: 1, is_bot: false, first_name: 'Minji' }] }))).toBe(
      'service',
    );
  });

  it('describes service messages', () => {
    expect(
      buildServiceText(makeMessage({ text: undefined, new_chat_members: [{ id: 1, is_bot: false, first_name: 'Minji' }] })),
    ).toBe('Minji joined the group');
    expect(
      buildServiceText(makeMessage({ text: undefined, left_chat_member: { id: 2, is_bot: false, first_name: 'Jae' } })),
    ).toBe('Jae left the group');
    expect(buildServiceText(makeMessage({ text: undefined, new_chat_title: 'Sunday Hiking' }))).toBe(
      'Chat title changed to “Sunday Hiking”',
    );
    expect(buildServiceText(makeMessage({ text: undefined, pinned_message: makeMessage() }))).toBe('Pinned a message');
  });

  it('finds inline button labels by callback data', () => {
    const markup = {
      inline_keyboard: [
        [{ text: 'Open folder', url: 'https://example.com' }],
        [{ text: 'Send a preview', callback_data: 'preview' }],
      ],
    };
    expect(findButtonLabel(markup, 'preview')).toBe('Send a preview');
    expect(findButtonLabel(markup, 'missing')).toBeUndefined();
    expect(findButtonLabel(undefined, 'preview')).toBeUndefined();
  });

  it('summarizes previews and truncates long text', () => {
    expect(previewOfMessage({ kind: 'text', text: '  Hello\n   world  ' })).toBe('Hello world');
    expect(previewOfMessage({ kind: 'document', text: '', document: { file_id: 'd', file_unique_id: 'u', file_name: 'rooftop-set.zip' } })).toBe(
      'Document · rooftop-set.zip',
    );
    expect(previewOfMessage({ kind: 'photo', text: '' })).toBe('Photo');
    const long = previewOfMessage({ kind: 'text', text: 'a'.repeat(200) });
    expect(long.length).toBe(90);
    expect(long.endsWith('…')).toBe(true);
  });
});

describe('mapTelegramMessage', () => {
  it('maps an incoming private message', () => {
    const { chat, message } = mapTelegramMessage(bot, makeMessage({ message_id: 12 }), { nowSeconds: 1_800_000_100 });
    expect(chat.key).toBe('900:55');
    expect(chat.title).toBe('Hana Lee');
    expect(chat.username).toBe('hana_lee');
    expect(message.key).toBe('900:55:m:12');
    expect(message.outgoing).toBe(false);
    expect(message.fromName).toBe('Hana Lee');
    expect(message.kind).toBe('text');
    expect(message.date).toBe(1_800_000_000);
  });

  it('marks messages sent by the bot as outgoing', () => {
    const { message } = mapTelegramMessage(
      bot,
      makeMessage({
        from: { id: 900, is_bot: true, first_name: 'Orbit', username: 'orbit_demo_bot' },
        text: 'All uploaded',
      }),
    );
    expect(message.outgoing).toBe(true);
    expect(message.fromName).toBe('Orbit');
  });

  it('treats channel posts as outgoing', () => {
    const { chat, message } = mapTelegramMessage(
      bot,
      makeMessage({
        chat: { id: -100777, type: 'channel', title: 'Seoul Weather Notes', username: 'weather_notes' },
        from: undefined,
        sender_chat: { id: -100777, type: 'channel', title: 'Seoul Weather Notes' },
        text: 'Clear skies tomorrow',
      }),
      { channelPost: true },
    );
    expect(chat.type).toBe('channel');
    expect(chat.title).toBe('Seoul Weather Notes');
    expect(message.outgoing).toBe(true);
    expect(message.fromName).toBe('Seoul Weather Notes');
  });

  it('builds reply previews for bot and user authors', () => {
    const original = makeMessage({
      from: { id: 900, is_bot: true, first_name: 'Orbit' },
      text: 'All 42 photos are in the folder.',
    });
    expect(buildReplyPreview(original, 900, 'Orbit')).toEqual({
      messageId: 1,
      author: 'Orbit',
      text: 'All 42 photos are in the folder.',
    });
    const media = makeMessage({
      text: undefined,
      photo: [{ file_id: 'p', file_unique_id: 'u', width: 4, height: 4 }],
    });
    expect(buildReplyPreview(media, 900, 'Orbit')?.text).toBe('Photo');
    expect(buildReplyPreview(undefined, 900, 'Orbit')).toBeUndefined();
  });

  it('marks ride-along edits with an edit date', () => {
    const { message } = mapTelegramMessage(bot, makeMessage({ edit_date: 1_800_000_050, text: 'Edited' }), {
      edited: true,
      nowSeconds: 1_800_000_099,
    });
    expect(message.editDate).toBe(1_800_000_050);
  });
});

describe('mapCallbackQuery', () => {
  it('maps a button press into a synthetic chat message', () => {
    const query: CallbackQuery = {
      id: 'cb-1',
      from: { id: 55, is_bot: false, first_name: 'Hana', last_name: 'Lee' },
      chat_instance: 'inst',
      data: 'preview',
      message: makeMessage({
        message_id: 3,
        reply_markup: {
          inline_keyboard: [[{ text: 'Send a preview', callback_data: 'preview' }]],
        },
      }),
    };
    const { chat, message } = mapCallbackQuery(bot, query, 1_800_000_200);
    expect(chat.key).toBe('900:55');
    expect(message.key).toBe('900:55:cb:cb-1');
    expect(message.kind).toBe('callback');
    expect(message.outgoing).toBe(false);
    expect(message.date).toBe(1_800_000_200);
    expect(message.callback?.buttonLabel).toBe('Send a preview');
    expect(chat.lastPreview).toBe('Pressed: Send a preview');
  });

  it('falls back to the user chat when the inline message is gone', () => {
    const query: CallbackQuery = {
      id: 'cb-2',
      from: { id: 88, is_bot: false, first_name: 'Jae' },
      chat_instance: 'inst',
      data: 'ping',
    };
    const { chat, message } = mapCallbackQuery(bot, query, 1_800_000_300);
    expect(chat.id).toBe(88);
    expect(message.chatKey).toBe('900:88');
    expect(message.callback?.buttonLabel).toBeUndefined();
    expect(chat.lastPreview).toBe('Pressed: ping');
  });
});
