const TOKEN_PATTERN = /^\d{5,}:[A-Za-z0-9_-]{20,}$/;

export function normalizeToken(raw: string): string {
  return raw.replace(/\s+/g, '');
}

export function looksLikeBotToken(token: string): boolean {
  return TOKEN_PATTERN.test(token);
}

export function maskToken(token: string): string {
  const [botId, secret] = token.split(':');
  if (!secret) {
    return '••••';
  }
  return `${botId}:${'•'.repeat(Math.min(secret.length, 12))}`;
}
