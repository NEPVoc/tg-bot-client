import type { GlobalState } from '../global/types';

import { ALL_FOLDER_ID } from '../config';
import { ACCOUNT_SLOT } from '../util/multiaccount';
import { isBotPreview } from './preview';

const BOT_SESSION_KEY_PREFIX = 'tg-bot-client:bot-session';
const BOT_SESSION_LEGACY_KEY = 'tg-bot-client:bot-session';

function getBotSessionKey(slot?: number) {
  return `${BOT_SESSION_KEY_PREFIX}:${slot || 1}`;
}

// The marker lets the UI render the bot layout before the API worker answers after a restart
export function markBotSession(isBot: boolean) {
  try {
    if (isBot) {
      localStorage.setItem(getBotSessionKey(ACCOUNT_SLOT), '1');
    } else {
      localStorage.removeItem(getBotSessionKey(ACCOUNT_SLOT));
      if (!ACCOUNT_SLOT || ACCOUNT_SLOT === 1) localStorage.removeItem(BOT_SESSION_LEGACY_KEY);
    }
  } catch {
    // Storage can be unavailable; the current user still identifies a bot session
  }
}

export function isBotSessionMarked() {
  if (isBotPreview()) return true;
  try {
    if (localStorage.getItem(getBotSessionKey(ACCOUNT_SLOT)) === '1') return true;
    return (!ACCOUNT_SLOT || ACCOUNT_SLOT === 1)
      && localStorage.getItem(BOT_SESSION_LEGACY_KEY) === '1';
  } catch {
    return false;
  }
}

export function isBotUi(global?: GlobalState): boolean {
  if (isBotPreview()) return true;

  const userId = global?.currentUserId;
  if (global && userId) {
    const user = global.users.byId[userId];
    if (user) return user.type === 'userTypeBot' && Boolean(user.isSelf);
  }

  return isBotSessionMarked();
}

// Bots have no server-side dialog list; the chat list is whatever updates have collected locally
// and is ready as soon as a bot session connects.
export function applyBotSyncState<T extends GlobalState>(global: T): T {
  const active = global.chats.listIds.active || [];
  const archived = global.chats.listIds.archived || [];

  return {
    ...global,
    isSyncing: false,
    isSynced: true,
    isFetchingDifference: false,
    chats: {
      ...global.chats,
      listIds: { ...global.chats.listIds, active, archived },
      isFullyLoaded: { ...global.chats.isFullyLoaded, active: true, archived: true, saved: true },
    },
    chatFolders: {
      ...global.chatFolders,
      byId: global.chatFolders.byId || {},
      orderedIds: global.chatFolders.orderedIds?.length ? global.chatFolders.orderedIds : [ALL_FOLDER_ID],
      areTagsEnabled: false,
    },
  };
}
