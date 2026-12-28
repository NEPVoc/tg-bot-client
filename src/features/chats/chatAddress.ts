export function parseChatAddress(raw: string): number | string | null {
  const trimmed = raw.trim();
  if (!trimmed) {
    return null;
  }
  if (/^-?\d+$/.test(trimmed)) {
    const value = Number(trimmed);
    return Number.isSafeInteger(value) ? value : null;
  }
  const linkMatch = trimmed.match(/^(?:https?:\/\/)?(?:t\.me|telegram\.me)\/([A-Za-z][A-Za-z0-9_]{3,})\/?$/i);
  if (linkMatch) {
    return `@${linkMatch[1]}`;
  }
  if (/^@[A-Za-z][A-Za-z0-9_]{3,}$/.test(trimmed)) {
    return trimmed;
  }
  if (/^[A-Za-z][A-Za-z0-9_]{3,}$/.test(trimmed)) {
    return `@${trimmed}`;
  }
  return null;
}
