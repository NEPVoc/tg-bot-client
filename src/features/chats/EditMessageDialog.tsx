import { useState, type FormEvent } from 'react';
import { Modal } from '../../shared/components/Modal';
import { describeApiError } from '../api/errors';
import type { MessageRecord } from './types';

interface EditMessageDialogProps {
  message: MessageRecord;
  onClose: () => void;
  onSave: (text: string) => Promise<void>;
}

export function EditMessageDialog({ message, onClose, onSave }: EditMessageDialogProps) {
  const [text, setText] = useState(message.text);
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);

  const handleSubmit = async (event: FormEvent<HTMLFormElement>) => {
    event.preventDefault();
    const trimmed = text.trim();
    if (!trimmed || busy) {
      return;
    }
    setBusy(true);
    setError(null);
    try {
      await onSave(trimmed);
      onClose();
    } catch (caught) {
      setError(describeApiError(caught));
    } finally {
      setBusy(false);
    }
  };

  return (
    <Modal title="Edit message" onClose={onClose}>
      <form className="dialog-form" onSubmit={handleSubmit}>
        <div>
          <label className="field-label" htmlFor="edit-message-text">
            Message text
          </label>
          <textarea
            id="edit-message-text"
            className="text-area"
            value={text}
            onChange={(event) => setText(event.target.value)}
            rows={4}
            autoFocus
          />
        </div>
        {error && (
          <p className="form-error" role="alert">
            {error}
          </p>
        )}
        <div className="modal-actions">
          <button type="button" className="ghost-button" onClick={onClose} disabled={busy}>
            Cancel
          </button>
          <button type="submit" className="primary-button" disabled={busy || !text.trim()}>
            {busy ? 'Saving…' : 'Save changes'}
          </button>
        </div>
      </form>
    </Modal>
  );
}
