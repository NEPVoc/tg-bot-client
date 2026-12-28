let isBotSession = false;
let currentUserId: string | undefined;

export function setBotMode(value: boolean) {
  isBotSession = value;
}

export function isBotMode() {
  return isBotSession;
}

export function setBotUserId(userId?: string) {
  currentUserId = userId;
}

export function getBotUserId() {
  return currentUserId;
}
