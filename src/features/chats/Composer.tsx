import { useEffect, useRef, useState, type ChangeEvent, type KeyboardEvent } from 'react';
import { CloseIcon, PaperclipIcon, SendIcon } from '../../shared/components/Icons';
import { formatBytes, truncate } from '../../shared/lib/format';
import type { ChatRecord, MessageRecord } from './types';

interface Attachment {
  file: File;
  kind: 'photo' | 'document';
  previewUrl: string | null;
}

interface ComposerProps {
  chat: ChatRecord;
  draft: string;
  onDraftChange: (text: string) => void;
  replyTarget: MessageRecord | null;
  onCancelReply: () => void;
  onSendText: (text: string, replyToMessageId?: number) => void;
  onSendMedia: (
    file: File,
    kind: 'photo' | 'document',
    caption: string,
    replyToMessageId?: number,
  ) => void;
}

const MAX_DOCUMENT_BYTES = 50 * 1024 * 1024;
const MAX_PHOTO_BYTES = 10 * 1024 * 1024;

export function Composer({
  chat,
  draft,
  onDraftChange,
  replyTarget,
  onCancelReply,
  onSendText,
  onSendMedia,
}: ComposerProps) {
  const [attachment, setAttachment] = useState<Attachment | null>(null);
  const [localError, setLocalError] = useState<string | null>(null);
  const textareaRef = useRef<HTMLTextAreaElement>(null);
  const fileInputRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    setAttachment(null);
    setLocalError(null);
  }, [chat.key]);

  useEffect(() => {
    return () => {
      if (attachment?.previewUrl) {
        URL.revokeObjectURL(attachment.previewUrl);
      }
    };
  }, [attachment]);

  useEffect(() => {
    const element = textareaRef.current;
    if (!element) {
      return;
    }
    element.style.height = 'auto';
    element.style.height = `${Math.min(element.scrollHeight, 144)}px`;
  }, [draft]);

  const handleFileChange = (event: ChangeEvent<HTMLInputElement>) => {
    const file = event.target.files?.[0];
    event.target.value = '';
    if (!file) {
      return;
    }
    setLocalError(null);
    if (file.size === 0) {
      setLocalError('That file is empty.');
      return;
    }
    if (file.size > MAX_DOCUMENT_BYTES) {
      setLocalError('Files over 50 MB cannot be uploaded through the Bot API.');
      return;
    }
    const isImage = file.type.startsWith('image/');
    const kind: 'photo' | 'document' = isImage && file.size <= MAX_PHOTO_BYTES ? 'photo' : 'document';
    setAttachment({
      file,
      kind,
      previewUrl: kind === 'photo' ? URL.createObjectURL(file) : null,
    });
  };

  const changeAttachmentKind = (nextKind: 'photo' | 'document') => {
    setAttachment((previous) => {
      if (!previous || previous.kind === nextKind) {
        return previous;
      }
      const isImage = previous.file.type.startsWith('image/');
      const canBePhoto = isImage && previous.file.size <= MAX_PHOTO_BYTES;
      if (nextKind === 'photo' && !canBePhoto) {
        return previous;
      }
      return {
        ...previous,
        kind: nextKind,
        previewUrl: nextKind === 'photo' ? URL.createObjectURL(previous.file) : null,
      };
    });
  };

  const submit = () => {
    const text = draft.trim();
    if (!text && !attachment) {
      return;
    }
    const replyToMessageId = replyTarget && replyTarget.messageId > 0 ? replyTarget.messageId : undefined;
    if (attachment) {
      onSendMedia(attachment.file, attachment.kind, text, replyToMessageId);
      setAttachment(null);
    } else {
      onSendText(text, replyToMessageId);
    }
    onDraftChange('');
    onCancelReply();
    setLocalError(null);
  };

  const handleKeyDown = (event: KeyboardEvent<HTMLTextAreaElement>) => {
    if (event.key === 'Enter' && !event.shiftKey && !event.nativeEvent.isComposing) {
      event.preventDefault();
      submit();
    }
  };

  const canSubmit = Boolean(draft.trim()) || Boolean(attachment);
  const canBePhoto = Boolean(
    attachment && attachment.file.type.startsWith('image/') && attachment.file.size <= MAX_PHOTO_BYTES,
  );

  return (
    <div className="composer-wrap">
      {replyTarget && (
        <div className="reply-bar">
          <div className="reply-bar-body">
            <span className="reply-bar-author">{replyTarget.fromName}</span>
            <span className="reply-bar-text">{truncate(replyTarget.text || 'Message', 90)}</span>
          </div>
          <button
            type="button"
            className="icon-button icon-button-compact"
            onClick={onCancelReply}
            aria-label="Cancel reply"
            title="Cancel reply"
          >
            <CloseIcon size={14} />
          </button>
        </div>
      )}

      {attachment && (
        <div className="attachment-bar">
          {attachment.previewUrl ? (
            <img className="attachment-thumb" src={attachment.previewUrl} alt="" />
          ) : (
            <span className="attachment-file-badge">{attachment.kind === 'photo' ? 'IMG' : 'FILE'}</span>
          )}
          <div className="attachment-info">
            <span className="attachment-name">{truncate(attachment.file.name, 42)}</span>
            <span className="attachment-size">{formatBytes(attachment.file.size)}</span>
          </div>
          {attachment.file.type.startsWith('image/') && (
            <div className="attachment-kind" role="group" aria-label="Send as">
              <button
                type="button"
                aria-pressed={attachment.kind === 'photo'}
                disabled={!canBePhoto}
                onClick={() => changeAttachmentKind('photo')}
              >
                Photo
              </button>
              <button
                type="button"
                aria-pressed={attachment.kind === 'document'}
                onClick={() => changeAttachmentKind('document')}
              >
                File
              </button>
            </div>
          )}
          <button
            type="button"
            className="icon-button icon-button-compact"
            onClick={() => setAttachment(null)}
            aria-label="Remove attachment"
            title="Remove attachment"
          >
            <CloseIcon size={14} />
          </button>
        </div>
      )}

      {localError && (
        <p className="composer-error" role="alert">
          {localError}
        </p>
      )}

      <div className="composer-row">
        <input
          ref={fileInputRef}
          type="file"
          className="sr-only"
          onChange={handleFileChange}
          tabIndex={-1}
          aria-hidden="true"
        />
        <button
          type="button"
          className="composer-icon-button"
          onClick={() => fileInputRef.current?.click()}
          aria-label="Attach photo or file"
          title="Attach photo or file"
        >
          <PaperclipIcon size={18} />
        </button>
        <textarea
          ref={textareaRef}
          className="composer-input"
          rows={1}
          value={draft}
          onChange={(event) => onDraftChange(event.target.value)}
          onKeyDown={handleKeyDown}
          placeholder={`Message ${chat.title}`}
          aria-label="Message text"
        />
        <button
          type="button"
          className="send-button"
          onClick={submit}
          disabled={!canSubmit}
          aria-label="Send message"
          title="Send message"
        >
          <SendIcon size={16} />
        </button>
      </div>
    </div>
  );
}
