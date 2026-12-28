import { useEffect, useState } from 'react';
import type { InlineKeyboardButton } from '../api/types';
import type { TelegramBotApi } from '../api/telegram';
import { describeApiError } from '../api/errors';
import type { ConnectionDescriptor } from '../polling/status';
import { ChatHeader } from './ChatHeader';
import { Composer } from './Composer';
import { EditMessageDialog } from './EditMessageDialog';
import { MessageList } from './MessageList';
import type { ChatRecord, MessageRecord } from './types';

interface ChatPaneProps {
  api: TelegramBotApi;
  chat: ChatRecord;
  messages: MessageRecord[];
  draft: string;
  connection: ConnectionDescriptor;
  onDraftChange: (text: string) => void;
  onSendText: (text: string, replyToMessageId?: number) => void;
  onSendMedia: (
    file: File,
    kind: 'photo' | 'document',
    caption: string,
    replyToMessageId?: number,
  ) => void;
  onEditMessage: (message: MessageRecord, text: string) => Promise<void>;
  onDeleteMessage: (message: MessageRecord) => Promise<void>;
  onBack: () => void;
  onCopyChatId: () => void;
  onToast: (message: string) => void;
}

export function ChatPane({
  api,
  chat,
  messages,
  draft,
  connection,
  onDraftChange,
  onSendText,
  onSendMedia,
  onEditMessage,
  onDeleteMessage,
  onBack,
  onCopyChatId,
  onToast,
}: ChatPaneProps) {
  const [replyTarget, setReplyTarget] = useState<MessageRecord | null>(null);
  const [editingMessage, setEditingMessage] = useState<MessageRecord | null>(null);

  useEffect(() => {
    setReplyTarget(null);
    setEditingMessage(null);
  }, [chat.key]);

  const handleDelete = async (message: MessageRecord) => {
    try {
      await onDeleteMessage(message);
      if (replyTarget?.key === message.key) {
        setReplyTarget(null);
      }
      if (editingMessage?.key === message.key) {
        setEditingMessage(null);
      }
    } catch (error) {
      onToast(describeApiError(error));
    }
  };

  const handleCopy = async (message: MessageRecord) => {
    try {
      await navigator.clipboard.writeText(message.text);
      onToast('Copied to clipboard');
    } catch {
      onToast('Could not copy the message text.');
    }
  };

  const handleInlineButtonInfo = (button: InlineKeyboardButton) => {
    onToast(
      button.callback_data
        ? "Only the chat's user can press inline buttons in Telegram."
        : "Only the chat's user can press inline buttons in Telegram.",
    );
  };

  return (
    <section className="chat-pane" aria-label={`Chat with ${chat.title}`}>
      <ChatHeader chat={chat} connection={connection} onBack={onBack} onCopyId={onCopyChatId} />
      <MessageList
        api={api}
        chat={chat}
        messages={messages}
        onReply={setReplyTarget}
        onEdit={setEditingMessage}
        onDelete={handleDelete}
        onCopy={handleCopy}
        onInlineButtonInfo={handleInlineButtonInfo}
      />
      <Composer
        chat={chat}
        draft={draft}
        onDraftChange={onDraftChange}
        replyTarget={replyTarget}
        onCancelReply={() => setReplyTarget(null)}
        onSendText={onSendText}
        onSendMedia={onSendMedia}
      />
      {editingMessage && (
        <EditMessageDialog
          message={editingMessage}
          onClose={() => setEditingMessage(null)}
          onSave={(text) => onEditMessage(editingMessage, text)}
        />
      )}
    </section>
  );
}
