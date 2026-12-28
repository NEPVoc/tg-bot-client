import type { BotInfo } from '../api/types';
import type { SavedAccount } from './accounts';

export interface BotSession {
  bot: BotInfo;
  token: string;
  account: SavedAccount;
  remembered: boolean;
  identity: string;
}
