import { useState, type FormEvent } from 'react';
import { Modal } from '../../shared/components/Modal';
import { describeApiError } from '../api/errors';

interface OpenChatDialogProps {
  onClose: () => void;
  onSubmit: (address: string) => Promise<void>;
}

export function OpenChatDialog({ onClose, onSubmit }: OpenChatDialogProps) {
  const [address, setAddress] = useState('');
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);

  const handleSubmit = async (event: FormEvent<HTMLFormElement>) => {
    event.preventDefault();
    if (busy) {
      return;
    }
    if (!address.trim()) {
      setError('Enter a chat ID or a public @username.');
      return;
    }
    setBusy(true);
    setError(null);
    try {
      await onSubmit(address.trim());
      onClose();
    } catch (caught) {
      setError(describeApiError(caught));
    } finally {
      setBusy(false);
    }
  };

  return (
    <Modal title="Open chat" onClose={onClose}>
      <form className="dialog-form" onSubmit={handleSubmit}>
        <div>
          <label className="field-label" htmlFor="chat-address">
            Chat ID or @username
          </label>
          <input
            id="chat-address"
            className="text-input mono"
            value={address}
            onChange={(event) => setAddress(event.target.value)}
            placeholder="-1001234567890 or @channelname"
            autoComplete="off"
            spellCheck={false}
            autoFocus
          />
        </div>
        <p className="form-hint">
          A bot can only open chats it has already interacted with. Public channels and groups can be opened by
          username.
        </p>
        {error && (
          <p className="form-error" role="alert">
            {error}
          </p>
        )}
        <div className="modal-actions">
          <button type="button" className="ghost-button" onClick={onClose} disabled={busy}>
            Cancel
          </button>
          <button type="submit" className="primary-button" disabled={busy}>
            {busy ? 'Opening…' : 'Open chat'}
          </button>
        </div>
      </form>
    </Modal>
  );
}
