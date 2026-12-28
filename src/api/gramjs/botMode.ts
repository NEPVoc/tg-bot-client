let isBotSession = false;

export function setBotMode(value: boolean) {
  isBotSession = value;
}

export function isBotMode() {
  return isBotSession;
}
