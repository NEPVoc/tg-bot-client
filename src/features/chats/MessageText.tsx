import type { ReactNode } from 'react';
import type { TelegramMessageEntity } from '../api/types';

function linkHref(type: string, segment: string): string {
  if (type === 'email') {
    return `mailto:${segment}`;
  }
  if (type === 'phone_number') {
    return `tel:${segment}`;
  }
  return /^https?:\/\//i.test(segment) ? segment : `https://${segment}`;
}

function renderEntity(entity: TelegramMessageEntity, segment: string, key: number): ReactNode {
  switch (entity.type) {
    case 'bold':
      return <strong key={key}>{segment}</strong>;
    case 'italic':
      return <em key={key}>{segment}</em>;
    case 'underline':
      return <u key={key}>{segment}</u>;
    case 'strikethrough':
      return <s key={key}>{segment}</s>;
    case 'spoiler':
      return (
        <span key={key} className="text-spoiler">
          {segment}
        </span>
      );
    case 'code':
      return (
        <code key={key} className="inline-code">
          {segment}
        </code>
      );
    case 'pre':
      return (
        <pre key={key} className="pre-block">
          {segment}
        </pre>
      );
    case 'blockquote':
      return (
        <blockquote key={key} className="quote-block">
          {segment}
        </blockquote>
      );
    case 'text_link':
      return entity.url ? (
        <a key={key} href={entity.url} target="_blank" rel="noreferrer noopener">
          {segment}
        </a>
      ) : (
        <span key={key}>{segment}</span>
      );
    case 'url':
    case 'email':
    case 'phone_number':
      return (
        <a key={key} href={linkHref(entity.type, segment)} target="_blank" rel="noreferrer noopener">
          {segment}
        </a>
      );
    default:
      return <span key={key}>{segment}</span>;
  }
}

export function MessageText({ text, entities }: { text: string; entities?: TelegramMessageEntity[] }) {
  if (!entities || entities.length === 0) {
    return <>{text}</>;
  }
  const sorted = entities
    .filter((entity) => entity.offset >= 0 && entity.length > 0 && entity.offset + entity.length <= text.length)
    .sort((a, b) => a.offset - b.offset || b.length - a.length);

  const nodes: ReactNode[] = [];
  let cursor = 0;
  let key = 0;
  for (const entity of sorted) {
    if (entity.offset < cursor) {
      continue;
    }
    if (entity.offset > cursor) {
      nodes.push(text.slice(cursor, entity.offset));
    }
    const segment = text.slice(entity.offset, entity.offset + entity.length);
    nodes.push(renderEntity(entity, segment, key));
    key += 1;
    cursor = entity.offset + entity.length;
  }
  if (cursor < text.length) {
    nodes.push(text.slice(cursor));
  }
  return <>{nodes}</>;
}
