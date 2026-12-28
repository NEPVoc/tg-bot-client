import type { InlineKeyboardButton } from '../api/types';
import type { TelegramBotApi } from '../api/telegram';
import { CopyIcon, EditIcon, ReplyIcon, TrashIcon } from '../../shared/components/Icons';
import { getAvatarTone } from '../../shared/lib/avatar';
import { formatClockTime } from '../../shared/lib/format';
import {
  AudioMessage,
  ContactMessage,
  DocumentMessage,
  LocalDocumentPreview,
  LocalPhotoPreview,
  LocationMessage,
  PhotoMessage,
  StickerMessage,
  VideoMessage,
  VoiceMessage,
} from './MediaAttachments';
import { MessageText } from './MessageText';
import type { ChatType, MessageRecord } from './types';

interface MessageBubbleProps {
  api: TelegramBotApi;
  message: MessageRecord;
  chatType: ChatType;
  showSender: boolean;
  isTail: boolean;
  onReply: (message: MessageRecord) => void;
  onEdit: (message: MessageRecord) => void;
  onDelete: (message: MessageRecord) => void;
  onCopy: (message: MessageRecord) => void;
  onInlineButtonInfo: (button: InlineKeyboardButton) => void;
  onJumpToReply: (messageId: number) => void;
}

export function MessageBubble({
  api,
  message,
  chatType,
  showSender,
  isTail,
  onReply,
  onEdit,
  onDelete,
  onCopy,
  onInlineButtonInfo,
  onJumpToReply,
}: MessageBubbleProps) {
  if (message.kind === 'service') {
    return (
      <div
        className="message-service"
        data-message-id={message.messageId > 0 ? message.messageId : undefined}
        data-message-key={message.key}
      >
        <span>{message.serviceText}</span>
      </div>
    );
  }

  const canReply = message.messageId > 0 && message.kind !== 'callback' && !message.pending && !message.failed;
  const canCopy = Boolean(message.text) && message.kind !== 'callback';
  const canEdit =
    message.outgoing && message.kind === 'text' && message.messageId > 0 && !message.pending && !message.failed;
  const canDelete = message.failed || (!message.pending && (message.messageId > 0 || message.kind === 'callback'));
  const hasActions = canReply || canCopy || canEdit || canDelete;

  const actions = hasActions ? (
    <div className="bubble-actions">
      {canReply && (
        <button
          type="button"
          className="icon-button icon-button-compact"
          onClick={() => onReply(message)}
          aria-label="Reply"
          title="Reply"
        >
          <ReplyIcon size={14} />
        </button>
      )}
      {canCopy && (
        <button
          type="button"
          className="icon-button icon-button-compact"
          onClick={() => onCopy(message)}
          aria-label="Copy text"
          title="Copy text"
        >
          <CopyIcon size={14} />
        </button>
      )}
      {canEdit && (
        <button
          type="button"
          className="icon-button icon-button-compact"
          onClick={() => onEdit(message)}
          aria-label="Edit message"
          title="Edit message"
        >
          <EditIcon size={14} />
        </button>
      )}
      {canDelete && (
        <button
          type="button"
          className="icon-button icon-button-compact"
          onClick={() => onDelete(message)}
          aria-label="Delete message"
          title="Delete message"
        >
          <TrashIcon size={14} />
        </button>
      )}
    </div>
  ) : null;

  const hasText = Boolean(message.text) && message.kind !== 'sticker' && message.kind !== 'callback';
  const isMediaCaption = hasText && message.kind !== 'text' && message.kind !== 'unknown';
  const entities = message.kind === 'text' ? message.entities : message.captionEntities;

  const senderName =
    showSender && chatType !== 'private' && !message.outgoing ? (
      <div className="sender-name" style={{ color: `var(--tone-${getAvatarTone(message.fromName)}-fg)` }}>
        {message.fromName}
      </div>
    ) : null;

  const mediaContent = (() => {
    switch (message.kind) {
      case 'photo':
        if (message.photo?.length) {
          return <PhotoMessage api={api} photo={message.photo} />;
        }
        if (message.localPreviewUrl) {
          return <LocalPhotoPreview src={message.localPreviewUrl} alt={message.fileName ?? 'Photo'} />;
        }
        return null;
      case 'sticker':
        return message.sticker ? <StickerMessage api={api} sticker={message.sticker} /> : null;
      case 'document':
        if (message.document) {
          return <DocumentMessage api={api} document={message.document} />;
        }
        if (message.fileName) {
          return (
            <LocalDocumentPreview
              fileName={message.fileName}
              note={message.pending ? 'Uploading…' : message.failed ? 'Not sent' : ''}
            />
          );
        }
        return null;
      case 'voice':
        return message.voice ? <VoiceMessage api={api} voice={message.voice} /> : null;
      case 'audio':
        return message.audio ? <AudioMessage api={api} audio={message.audio} /> : null;
      case 'video':
        return message.video ? <VideoMessage api={api} video={message.video} label="Video" /> : null;
      case 'animation':
        return message.animation ? <VideoMessage api={api} video={message.animation} label="GIF" /> : null;
      case 'location':
        return message.location ? <LocationMessage location={message.location} /> : null;
      case 'contact':
        return message.contact ? <ContactMessage contact={message.contact} /> : null;
      default:
        return null;
    }
  })();

  const rowClass = [
    'bubble-row',
    message.outgoing ? 'is-outgoing' : 'is-incoming',
    isTail ? 'is-tail' : '',
    message.failed ? 'is-failed' : '',
    message.pending ? 'is-pending' : '',
  ]
    .filter(Boolean)
    .join(' ');

  return (
    <div
      className={`message-block ${message.outgoing ? 'is-outgoing' : 'is-incoming'}`}
      data-message-id={message.messageId > 0 ? message.messageId : undefined}
      data-message-key={message.key}
    >
      {senderName}
      <div className={rowClass}>
        {message.outgoing && actions}
        <div className={`bubble bubble-kind-${message.kind}`}>
          {message.kind === 'callback' ? (
            <div className="callback-card">
              <span className="callback-title">Button pressed</span>
              <span className="callback-label">{message.callback?.buttonLabel ?? 'Button'}</span>
              {message.callback?.data && <code className="callback-data">{message.callback.data}</code>}
            </div>
          ) : (
            <>
              {message.replyTo && (
                <button
                  type="button"
                  className="reply-quote"
                  onClick={() => onJumpToReply(message.replyTo!.messageId)}
                  title="Jump to message"
                >
                  <span className="reply-quote-author">{message.replyTo.author}</span>
                  <span className="reply-quote-text">{message.replyTo.text}</span>
                </button>
              )}
              {mediaContent}
              {hasText && (
                <div className={`bubble-text${isMediaCaption ? ' media-caption' : ''}`}>
                  <MessageText text={message.text} entities={entities} />
                </div>
              )}
              {message.kind === 'unknown' && !hasText && (
                <div className="bubble-text media-note">Unsupported message type</div>
              )}
              {message.inlineKeyboard && (
                <div className="inline-keyboard">
                  {message.inlineKeyboard.map((row, rowIndex) => (
                    <div className="inline-keyboard-row" key={rowIndex}>
                      {row.map((button, buttonIndex) => {
                        const link = button.url ?? button.web_app?.url;
                        if (link) {
                          return (
                            <a
                              key={buttonIndex}
                              className="inline-button"
                              href={link}
                              target="_blank"
                              rel="noreferrer noopener"
                            >
                              {button.text}
                            </a>
                          );
                        }
                        return (
                          <button
                            key={buttonIndex}
                            type="button"
                            className="inline-button"
                            title={button.callback_data ? `callback_data: ${button.callback_data}` : undefined}
                            onClick={() => onInlineButtonInfo(button)}
                          >
                            {button.text}
                          </button>
                        );
                      })}
                    </div>
                  ))}
                </div>
              )}
            </>
          )}
          <div className="bubble-meta">
            {message.editDate ? <span>edited</span> : null}
            {message.pending ? <span>sending…</span> : null}
            {message.failed ? <span className="meta-failed">not sent</span> : null}
            <span>{formatClockTime(message.date)}</span>
          </div>
          {message.failed && message.errorText && <div className="bubble-error">{message.errorText}</div>}
        </div>
        {!message.outgoing && actions}
      </div>
    </div>
  );
}
