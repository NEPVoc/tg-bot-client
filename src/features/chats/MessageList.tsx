import { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import type { InlineKeyboardButton } from '../api/types';
import type { TelegramBotApi } from '../api/telegram';
import { ArrowDownIcon } from '../../shared/components/Icons';
import { formatDayKey, formatDayLabel } from '../../shared/lib/format';
import { MessageBubble } from './MessageBubble';
import type { ChatRecord, MessageRecord } from './types';

interface MessageListProps {
  api: TelegramBotApi;
  chat: ChatRecord;
  messages: MessageRecord[];
  onReply: (message: MessageRecord) => void;
  onEdit: (message: MessageRecord) => void;
  onDelete: (message: MessageRecord) => void;
  onCopy: (message: MessageRecord) => void;
  onInlineButtonInfo: (button: InlineKeyboardButton) => void;
}

export function MessageList({
  api,
  chat,
  messages,
  onReply,
  onEdit,
  onDelete,
  onCopy,
  onInlineButtonInfo,
}: MessageListProps) {
  const scrollRef = useRef<HTMLDivElement>(null);
  const [atBottom, setAtBottom] = useState(true);

  const scrollToBottom = useCallback((behavior: ScrollBehavior = 'auto') => {
    const element = scrollRef.current;
    if (!element) {
      return;
    }
    element.scrollTo({ top: element.scrollHeight, behavior });
  }, []);

  useEffect(() => {
    setAtBottom(true);
    scrollToBottom('auto');
  }, [chat.key, scrollToBottom]);

  useEffect(() => {
    if (atBottom) {
      scrollToBottom('smooth');
    }
  }, [messages.length, atBottom, scrollToBottom]);

  const handleScroll = () => {
    const element = scrollRef.current;
    if (!element) {
      return;
    }
    const distance = element.scrollHeight - element.scrollTop - element.clientHeight;
    const bottom = distance < 80;
    setAtBottom((previous) => (previous === bottom ? previous : bottom));
  };

  const handleJumpToReply = useCallback((messageId: number) => {
    const container = scrollRef.current;
    if (!container || messageId <= 0) {
      return;
    }
    const target = container.querySelector<HTMLElement>(`[data-message-id="${messageId}"]`);
    if (!target) {
      return;
    }
    target.scrollIntoView({ behavior: 'smooth', block: 'center' });
    target.classList.remove('is-highlighted');
    void target.offsetWidth;
    target.classList.add('is-highlighted');
    window.setTimeout(() => target.classList.remove('is-highlighted'), 1400);
  }, []);

  const rendered = useMemo(() => {
    const items: { message: MessageRecord; showSender: boolean; isTail: boolean; dayKey: string; dayLabel: string }[] = [];
    for (let index = 0; index < messages.length; index += 1) {
      const message = messages[index];
      const previous = index > 0 ? messages[index - 1] : undefined;
      const next = index < messages.length - 1 ? messages[index + 1] : undefined;
      const dayKey = formatDayKey(message.date);
      const previousDayKey = previous ? formatDayKey(previous.date) : null;

      const showSender =
        !message.outgoing &&
        message.kind !== 'service' &&
        message.kind !== 'callback' &&
        (chat.type !== 'private') &&
        (!previous ||
          previous.kind === 'service' ||
          previous.outgoing ||
          previous.fromId !== message.fromId ||
          dayKey !== previousDayKey);

      const isTail =
        message.kind !== 'service' &&
        (!next ||
          next.kind === 'service' ||
          formatDayKey(next.date) !== dayKey ||
          next.outgoing !== message.outgoing ||
          next.fromId !== message.fromId);

      items.push({ message, showSender, isTail, dayKey, dayLabel: formatDayLabel(message.date) });
    }
    return items;
  }, [chat.type, messages]);

  return (
    <div className="messages-area">
      <div className="messages-scroll" ref={scrollRef} onScroll={handleScroll} role="log" aria-label="Messages">
        {messages.length === 0 ? (
          <div className="messages-empty">
            <p>No messages here yet.</p>
            <span>New updates appear here while the client is open. Send a message below to get started.</span>
          </div>
        ) : (
          rendered.map((item, index) => {
            const showDay = index === 0 || rendered[index - 1].dayKey !== item.dayKey;
            return (
              <div key={item.message.key} className="message-item">
                {showDay && (
                  <div className="day-separator">
                    <span>{item.dayLabel}</span>
                  </div>
                )}
                <MessageBubble
                  api={api}
                  message={item.message}
                  chatType={chat.type}
                  showSender={item.showSender}
                  isTail={item.isTail}
                  onReply={onReply}
                  onEdit={onEdit}
                  onDelete={onDelete}
                  onCopy={onCopy}
                  onInlineButtonInfo={onInlineButtonInfo}
                  onJumpToReply={handleJumpToReply}
                />
              </div>
            );
          })
        )}
      </div>
      {!atBottom && messages.length > 0 && (
        <button
          type="button"
          className="scroll-bottom-button"
          onClick={() => {
            setAtBottom(true);
            scrollToBottom('smooth');
          }}
          aria-label="Scroll to latest messages"
          title="Scroll to latest messages"
        >
          <ArrowDownIcon size={16} />
        </button>
      )}
    </div>
  );
}
