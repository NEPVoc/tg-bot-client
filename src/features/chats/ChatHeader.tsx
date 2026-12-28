import { Avatar } from '../../shared/components/Avatar';
import { BackIcon, CopyIcon } from '../../shared/components/Icons';
import type { ConnectionDescriptor } from '../polling/status';
import type { ChatRecord } from './types';

interface ChatHeaderProps {
  chat: ChatRecord;
  connection: ConnectionDescriptor;
  onBack: () => void;
  onCopyId: () => void;
}

function chatTypeLabel(type: ChatRecord['type']): string {
  switch (type) {
    case 'private':
      return 'DM';
    case 'channel':
      return 'Channel';
    default:
      return 'Group';
  }
}

export function ChatHeader({ chat, connection, onBack, onCopyId }: ChatHeaderProps) {
  return (
    <header className="chat-header">
      <button
        type="button"
        className="icon-button back-button"
        onClick={onBack}
        aria-label="Back to chat list"
        title="Back to chat list"
      >
        <BackIcon size={18} />
      </button>
      <Avatar name={chat.title} size="large" />
      <div className="chat-header-info">
        <div className="chat-header-title-row">
          <h1>{chat.title}</h1>
          {chat.username && <span className="chat-header-username">@{chat.username}</span>}
        </div>
        <div className="chat-header-meta">
          <span className="chat-header-type">{chatTypeLabel(chat.type)}</span>
          <button
            type="button"
            className="chat-id-button mono"
            onClick={onCopyId}
            title="Copy chat ID"
            aria-label={`Copy chat ID ${chat.id}`}
          >
            <span>{chat.id}</span>
            <CopyIcon size={12} />
          </button>
        </div>
      </div>
      <div className="chat-header-status" title={connection.detail}>
        <span className={`status-dot status-dot-${connection.tone}`} />
        <span>{connection.label}</span>
      </div>
    </header>
  );
}
