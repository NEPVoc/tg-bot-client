import { getGlobal, setGlobal } from '../global';

import type { ApiChat, ApiMessage, ApiUser } from '../api/types';
import { MAIN_THREAD_ID } from '../api/types';

import { ALL_FOLDER_ID, CHANNEL_ID_BASE } from '../config';
import { INITIAL_TAB_STATE } from '../global/initialState';
import { addChats, addMessages, addUsers, updateListedIds } from '../global/reducers';
import { updateChatsLastMessageId } from '../global/reducers/chats';
import {
  replaceTabThreadParam, updateThreadInfo, updateThreadReadState,
} from '../global/reducers/threads';
import { getCurrentTabId } from '../util/establishMultitabRole';
import { cloneDeep } from '../util/iteratees';

// `?preview=bot` renders the signed-in chat UI with sample data, without connecting to Telegram
const PREVIEW_PARAM = 'preview';
const PREVIEW_VALUE = 'bot';

const BOT_USER_ID = '900000001';
const HANA_ID = '771001';
const DEV_ID = '771002';
const MINJI_ID = '4401';
const HIKING_CHAT_ID = ((2001n + CHANNEL_ID_BASE) * -1n).toString();
const WEATHER_CHAT_ID = ((3001n + CHANNEL_ID_BASE) * -1n).toString();
const PEER_COLORS = ['#D45246', '#F68136', '#6C61DF', '#46BA43', '#5CAFFA', '#408ACF', '#D95574'];

export function isBotPreview() {
  if (typeof window === 'undefined') return false;
  const params = new URLSearchParams(window.location.search);
  return params.get(PREVIEW_PARAM) === PREVIEW_VALUE;
}

export function applyBotPreviewState() {
  const now = Math.floor(Date.now() / 1000);
  const tabId = getCurrentTabId();
  const params = new URLSearchParams(window.location.search);
  const isEmptyPreview = params.get('empty') === '1';

  const botUser: ApiUser = {
    id: BOT_USER_ID,
    isMin: false,
    isSelf: true,
    type: 'userTypeBot',
    firstName: 'Orbit',
    usernames: [{ username: 'orbit_demo_bot', isActive: true }],
    hasUsername: true,
    phoneNumber: '',
  };
  const hanaUser: ApiUser = {
    id: HANA_ID,
    isMin: false,
    type: 'userTypeRegular',
    firstName: 'Hana',
    lastName: 'Lee',
    usernames: [{ username: 'hana_lee', isActive: true }],
    hasUsername: true,
    phoneNumber: '',
  };
  const devUser: ApiUser = {
    id: DEV_ID,
    isMin: false,
    type: 'userTypeRegular',
    firstName: 'Dev',
    lastName: 'Ops',
    usernames: [{ username: 'devops_demo', isActive: true }],
    hasUsername: true,
    phoneNumber: '',
  };
  const minjiUser: ApiUser = {
    id: MINJI_ID,
    isMin: false,
    type: 'userTypeRegular',
    firstName: 'Minji',
    usernames: [{ username: 'minji_k', isActive: true }],
    hasUsername: true,
    phoneNumber: '',
  };

  const hanaChat: ApiChat = {
    id: HANA_ID,
    type: 'chatTypePrivate',
    title: 'Hana Lee',
    usernames: hanaUser.usernames,
    hasUsername: true,
    isListed: true,
  };
  const devChat: ApiChat = {
    id: DEV_ID,
    type: 'chatTypePrivate',
    title: 'Dev Ops',
    usernames: devUser.usernames,
    hasUsername: true,
    isListed: true,
  };
  const hikingChat: ApiChat = {
    id: HIKING_CHAT_ID,
    type: 'chatTypeSuperGroup',
    title: 'Sunday Hiking',
    usernames: [{ username: 'sunday_hiking', isActive: true }],
    hasUsername: true,
    membersCount: 128,
    isListed: true,
  };
  const weatherChat: ApiChat = {
    id: WEATHER_CHAT_ID,
    type: 'chatTypeChannel',
    title: 'Seoul Weather Notes',
    usernames: [{ username: 'weather_notes', isActive: true }],
    hasUsername: true,
    membersCount: 2048,
    isListed: true,
  };

  const message = (
    id: number, chatId: string, senderId: string, text: string, date: number,
    extra: Partial<ApiMessage> = {},
  ): ApiMessage => ({
    id,
    chatId,
    senderId,
    date,
    isOutgoing: senderId === BOT_USER_ID,
    content: { text: { text } },
    ...extra,
  });

  const hanaMessages: ApiMessage[] = [
    message(30, HANA_ID, HANA_ID, 'Hi! Did the 1.4.2 release finish?', now - 1500),
    message(31, HANA_ID, BOT_USER_ID, 'Yes — build 1.4.2 is live on staging.', now - 1440),
    message(32, HANA_ID, HANA_ID, 'Nice. Could you send me the release notes?', now - 1380),
    message(33, HANA_ID, BOT_USER_ID, 'Here you go. Everything from this week is in the notes.', now - 1320, {
      inlineButtons: [[
        { text: 'Open release notes', action: { type: 'url', url: 'https://example.com/releases/1.4.2' } },
      ], [
        { text: 'Got it', action: { type: 'callback', data: 'ack:1.4.2' } },
      ]],
    }),
  ];

  const devMessages: ApiMessage[] = [
    message(41, DEV_ID, DEV_ID, 'Deploy finished — build 1.4.2 is live.', now - 2700),
    message(42, DEV_ID, DEV_ID, 'Can you check the error rate on the new endpoint?', now - 2520),
  ];

  const hikingMessages: ApiMessage[] = [
    message(51, HIKING_CHAT_ID, MINJI_ID, 'Meet at the station at 8?', now - 86400),
  ];

  const weatherMessages: ApiMessage[] = [
    message(61, WEATHER_CHAT_ID, WEATHER_CHAT_ID, 'Fog in the morning, clearing by noon. High of 4°C.', now - 90000),
  ];

  let global = getGlobal();

  const tabState = global.byTabId[tabId] || {
    ...cloneDeep(INITIAL_TAB_STATE),
    id: tabId,
    isMasterTab: true,
  };
  global = {
    ...global,
    byTabId: {
      ...global.byTabId,
      [tabId]: tabState,
    },
  };
  setGlobal(global);

  global = addUsers(global, {
    [BOT_USER_ID]: botUser,
    [HANA_ID]: hanaUser,
    [DEV_ID]: devUser,
    [MINJI_ID]: minjiUser,
  });
  global = addChats(global, {
    [HANA_ID]: hanaChat,
    [DEV_ID]: devChat,
    [HIKING_CHAT_ID]: hikingChat,
    [WEATHER_CHAT_ID]: weatherChat,
  });
  global = addMessages(global, [...hanaMessages, ...devMessages, ...hikingMessages, ...weatherMessages]);

  global = updateChatsLastMessageId(global, {
    [HANA_ID]: 33,
    [DEV_ID]: 42,
    [HIKING_CHAT_ID]: 51,
    [WEATHER_CHAT_ID]: 61,
  });

  const chatList: [string, ApiMessage[]][] = [
    [HANA_ID, hanaMessages],
    [DEV_ID, devMessages],
    [HIKING_CHAT_ID, hikingMessages],
    [WEATHER_CHAT_ID, weatherMessages],
  ];

  chatList.forEach(([chatId, messages]) => {
    const ids = messages.map(({ id }) => id);
    global = updateThreadInfo(global, {
      chatId,
      threadId: MAIN_THREAD_ID,
      messagesCount: messages.length,
      lastMessageId: ids[ids.length - 1],
    });
    global = updateListedIds(global, chatId, MAIN_THREAD_ID, ids);
    global = replaceTabThreadParam(global, chatId, MAIN_THREAD_ID, 'viewportIds', ids, tabId);
  });

  global = updateThreadReadState(global, HANA_ID, MAIN_THREAD_ID, {
    lastReadInboxMessageId: 32,
    lastReadOutboxMessageId: 33,
    unreadCount: 0,
  });
  global = updateThreadReadState(global, DEV_ID, MAIN_THREAD_ID, {
    lastReadInboxMessageId: 41,
    unreadCount: 1,
  });
  global = updateThreadReadState(global, HIKING_CHAT_ID, MAIN_THREAD_ID, {
    lastReadInboxMessageId: 51,
    unreadCount: 0,
  });
  global = updateThreadReadState(global, WEATHER_CHAT_ID, MAIN_THREAD_ID, {
    lastReadInboxMessageId: 61,
    unreadCount: 0,
  });

  global = {
    ...global,
    connectionState: 'connectionStateReady',
    isSynced: true,
    isSyncing: false,
    currentUserId: BOT_USER_ID,
    auth: {
      ...global.auth,
      state: 'authorizationStateReady',
      isLoading: false,
      errorKey: undefined,
    },
    chats: {
      ...global.chats,
      listIds: {
        ...global.chats.listIds,
        active: isEmptyPreview ? [] : [HANA_ID, DEV_ID, HIKING_CHAT_ID, WEATHER_CHAT_ID],
        archived: [],
      },
      isFullyLoaded: {
        ...global.chats.isFullyLoaded,
        active: true,
        archived: true,
      },
      orderedPinnedIds: {
        ...global.chats.orderedPinnedIds,
        active: undefined,
        archived: undefined,
      },
    },
    chatFolders: {
      ...global.chatFolders,
      orderedIds: [ALL_FOLDER_ID],
    },
    peerColors: {
      general: PEER_COLORS.reduce<Record<number, { colors: string[] }>>((acc, color, index) => {
        acc[index] = { colors: [color] };
        return acc;
      }, {}),
      profile: {},
    },
    byTabId: {
      ...global.byTabId,
      [tabId]: {
        ...global.byTabId[tabId] || tabState,
        isMasterTab: true,
        activeChatFolder: ALL_FOLDER_ID,
      },
    },
  };

  setGlobal(global);
}
