import { describe, expect, it } from 'vitest';
import type { BotInfo, TelegramUpdate } from '../api/types';
import { parseChatAddress } from './chatAddress';
import {
  appendMessage,
  hydrateWorkspace,
  markChatRead,
  patchMessage,
  removeMessage,
  replaceMessage,
  setDraftValue,
} from './stateOps';
import { EMPTY_WORKSPACE, type MessageRecord, type WorkspaceState } from './types';
import { applyUpdates } from './updates';

const bot: BotInfo = { id: 900, is_bot: true, first_name: 'Orbit', username: 'orbit_demo_bot' };
const NOW = 1_800_000_000;

function messageUpdate(
  updateId: number,
  messageId: number,
  text: string,
  overrides: { chatId?: number; date?: number; fromId?: number; fromName?: string; type?: 'private' | 'group' | 'channel'; title?: string } = {},
): TelegramUpdate {
  const chatId = overrides.chatId ?? 55;
  return {
    update_id: updateId,
    message: {
      message_id: messageId,
      date: overrides.date ?? NOW + updateId,
      chat:
        overrides.type && overrides.type !== 'private'
          ? { id: chatId, type: overrides.type, title: overrides.title ?? 'Sunday Hiking' }
          : { id: chatId, type: 'private', first_name: 'Hana', last_name: 'Lee', username: 'hana_lee' },
      from: {
        id: overrides.fromId ?? chatId,
        is_bot: overrides.fromId === bot.id,
        first_name: overrides.fromName ?? 'Hana',
      },
      text,
    },
  };
}

function freshState(): WorkspaceState {
  return { ...EMPTY_WORKSPACE, hydrated: true };
}

describe('applyUpdates', () => {
  it('adds a chat and message and counts unread for inactive chats', () => {
    const result = applyUpdates(freshState(), [messageUpdate(1, 100, 'Hey there')], bot, NOW + 1);
    expect(result.chats).toHaveLength(1);
    expect(result.messages).toHaveLength(1);
    expect(result.state.chats[0]).toMatchObject({
      key: '900:55',
      title: 'Hana Lee',
      type: 'private',
      unread: 1,
      lastPreview: 'Hey there',
      lastMessageId: 100,
    });
    expect(result.state.messagesByChat['900:55']).toHaveLength(1);
  });

  it('does not count unread for the active chat', () => {
    const state: WorkspaceState = { ...freshState(), activeChatKey: '900:55' };
    const result = applyUpdates(state, [messageUpdate(1, 100, 'Hey there')], bot, NOW + 1);
    expect(result.state.chats[0].unread).toBe(0);
  });

  it('treats bot messages as outgoing with no unread', () => {
    const update = messageUpdate(1, 101, 'All uploaded', { fromId: bot.id, fromName: 'Orbit' });
    const result = applyUpdates(freshState(), [update], bot, NOW + 1);
    const message = result.state.messagesByChat['900:55'][0];
    expect(message.outgoing).toBe(true);
    expect(result.state.chats[0].unread).toBe(0);
  });

  it('marks channel posts outgoing', () => {
    const update: TelegramUpdate = {
      update_id: 2,
      channel_post: {
        message_id: 4,
        date: NOW + 2,
        chat: { id: -100777, type: 'channel', title: 'Seoul Weather Notes', username: 'weather_notes' },
        sender_chat: { id: -100777, type: 'channel', title: 'Seoul Weather Notes' },
        text: 'Clear skies tomorrow',
      },
    };
    const result = applyUpdates(freshState(), [update], bot, NOW + 2);
    const message = result.state.messagesByChat['900:-100777'][0];
    expect(message.outgoing).toBe(true);
    expect(result.state.chats[0].type).toBe('channel');
    expect(result.state.chats[0].unread).toBe(0);
  });

  it('applies edits without bumping unread or duplicating messages', () => {
    const first = applyUpdates(freshState(), [messageUpdate(1, 100, 'Draft text')], bot, NOW + 1);
    const editedUpdate: TelegramUpdate = {
      update_id: 2,
      edited_message: {
        ...(messageUpdate(1, 100, 'Fixed text').message as NonNullable<TelegramUpdate['message']>),
        edit_date: NOW + 5,
      },
    };
    const second = applyUpdates(first.state, [editedUpdate], bot, NOW + 5);
    const messages = second.state.messagesByChat['900:55'];
    expect(messages).toHaveLength(1);
    expect(messages[0].text).toBe('Fixed text');
    expect(messages[0].editDate).toBe(NOW + 5);
    expect(second.state.chats[0].unread).toBe(1);
    expect(second.state.chats[0].lastPreview).toBe('Fixed text');
  });

  it('does not re-add or re-count a duplicate message update', () => {
    const first = applyUpdates(freshState(), [messageUpdate(1, 100, 'Hello')], bot, NOW + 1);
    const duplicate = applyUpdates(first.state, [messageUpdate(1, 100, 'Hello')], bot, NOW + 2);
    expect(duplicate.state.messagesByChat['900:55']).toHaveLength(1);
    expect(duplicate.state.chats[0].unread).toBe(1);
  });

  it('records callback queries as button press events', () => {
    const update: TelegramUpdate = {
      update_id: 1,
      callback_query: {
        id: 'cb-1',
        from: { id: 55, is_bot: false, first_name: 'Hana', last_name: 'Lee' },
        chat_instance: 'inst',
        data: 'preview',
        message: {
          message_id: 3,
          date: NOW,
          chat: { id: 55, type: 'private', first_name: 'Hana', last_name: 'Lee' },
          reply_markup: { inline_keyboard: [[{ text: 'Send a preview', callback_data: 'preview' }]] },
        },
      },
    };
    const result = applyUpdates(freshState(), [update], bot, NOW + 10);
    const message = result.state.messagesByChat['900:55'][0];
    expect(message.kind).toBe('callback');
    expect(message.callback?.data).toBe('preview');
    expect(result.state.chats[0].unread).toBe(1);
    expect(result.state.chats[0].lastPreview).toBe('Pressed: Send a preview');
  });

  it('ignores edits to unseen old messages for unread and preview ordering', () => {
    const first = applyUpdates(freshState(), [messageUpdate(1, 200, 'Newest message', { date: NOW + 500 })], bot, NOW + 500);
    const oldEdit: TelegramUpdate = {
      update_id: 2,
      edited_message: {
        message_id: 100,
        date: NOW - 100,
        edit_date: NOW + 600,
        chat: { id: 55, type: 'private', first_name: 'Hana', last_name: 'Lee' },
        from: { id: 55, is_bot: false, first_name: 'Hana' },
        text: 'Old edited text',
      },
    };
    const second = applyUpdates(first.state, [oldEdit], bot, NOW + 600);
    expect(second.state.messagesByChat['900:55']).toHaveLength(2);
    expect(second.state.chats[0].unread).toBe(1);
    expect(second.state.chats[0].lastPreview).toBe('Newest message');
  });

  it('sorts chats by latest activity', () => {
    const updates = [
      messageUpdate(1, 1, 'From Hana', { chatId: 55, date: NOW + 10 }),
      messageUpdate(2, 2, 'From group', { chatId: -200, type: 'group', title: 'Sunday Hiking', date: NOW + 20 }),
    ];
    const result = applyUpdates(freshState(), updates, bot, NOW + 20);
    expect(result.state.chats.map((chat) => chat.id)).toEqual([-200, 55]);
  });
});

describe('workspace state helpers', () => {
  function seeded(): WorkspaceState {
    const initial = applyUpdates(freshState(), [messageUpdate(1, 100, 'Hey there')], bot, NOW + 1).state;
    return initial;
  }

  it('hydrates stored records and drafts', () => {
    const state = seeded();
    const hydrated = hydrateWorkspace({
      chats: state.chats,
      messages: state.messagesByChat['900:55'],
      drafts: [{ key: '900:55', chatKey: '900:55', botId: 900, text: 'hello draft', updatedAt: 1 }],
      offset: 42,
    });
    expect(hydrated.hydrated).toBe(true);
    expect(hydrated.activeChatKey).toBeNull();
    expect(hydrated.offset).toBe(42);
    expect(hydrated.drafts['900:55']).toBe('hello draft');
    expect(hydrated.messagesByChat['900:55'][0].text).toBe('Hey there');
  });

  it('marks a chat read and updates drafts', () => {
    const state = seeded();
    const read = markChatRead(state, '900:55');
    expect(read.chat?.unread).toBe(0);
    expect(read.state.chats[0].unread).toBe(0);
    expect(markChatRead(read.state, '900:55').chat).toBeUndefined();

    const withDraft = setDraftValue(read.state, '900:55', 'typing');
    expect(withDraft.drafts['900:55']).toBe('typing');
    const cleared = setDraftValue(withDraft, '900:55', '');
    expect(cleared.drafts['900:55']).toBeUndefined();
  });

  it('supports optimistic send, failure, replacement and removal', () => {
    const state = seeded();
    const optimistic: MessageRecord = {
      key: '900:55:local:1',
      chatKey: '900:55',
      botId: 900,
      chatId: 55,
      messageId: 0,
      fromName: 'Orbit',
      outgoing: true,
      date: NOW + 2,
      kind: 'text',
      text: 'Sending this',
      pending: true,
    };
    const appended = appendMessage(state, optimistic);
    expect(appended.chat?.lastPreview).toBe('Sending this');

    const failed = patchMessage(appended.state, '900:55', optimistic.key, {
      pending: false,
      failed: true,
      errorText: 'Network error',
    });
    expect(failed.state.chats[0].lastPreview).toBe('Hey there');

    const delivered: MessageRecord = { ...optimistic, key: '900:55:m:101', messageId: 101, pending: false };
    const replaced = replaceMessage(appended.state, '900:55', optimistic.key, delivered);
    expect(replaced.state.messagesByChat['900:55'].map((item) => item.key)).toEqual(['900:55:m:100', '900:55:m:101']);
    expect(replaced.chat?.lastPreview).toBe('Sending this');

    const removed = removeMessage(replaced.state, '900:55', '900:55:m:101');
    expect(removed.state.messagesByChat['900:55']).toHaveLength(1);
    expect(removed.chat?.lastPreview).toBe('Hey there');
  });
});

describe('parseChatAddress', () => {
  it('parses numeric IDs, usernames and t.me links', () => {
    expect(parseChatAddress('123456789')).toBe(123456789);
    expect(parseChatAddress('-1001234567890')).toBe(-1001234567890);
    expect(parseChatAddress('@weather_notes')).toBe('@weather_notes');
    expect(parseChatAddress('weather_notes')).toBe('@weather_notes');
    expect(parseChatAddress('https://t.me/weather_notes')).toBe('@weather_notes');
    expect(parseChatAddress('t.me/weather_notes/')).toBe('@weather_notes');
  });

  it('rejects empty or invalid input', () => {
    expect(parseChatAddress('')).toBeNull();
    expect(parseChatAddress('   ')).toBeNull();
    expect(parseChatAddress('a')).toBeNull();
    expect(parseChatAddress('two words')).toBeNull();
    expect(parseChatAddress('@ab')).toBeNull();
  });
});
