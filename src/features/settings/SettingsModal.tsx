import { useRef, useState, type ChangeEvent } from 'react';
import type { BotInfo, WebhookInfo } from '../api/types';
import { describeApiError } from '../api/errors';
import { parseBackup, type BackupFile } from '../storage/backup';
import type { ThemePreference } from '../theme/useTheme';
import { Avatar } from '../../shared/components/Avatar';
import { DownloadIcon, UploadIcon } from '../../shared/components/Icons';
import { Modal } from '../../shared/components/Modal';
import './settings.css';

interface SettingsModalProps {
  bot: BotInfo;
  accountsCount: number;
  themePreference: ThemePreference;
  onThemeChange: (preference: ThemePreference) => void;
  webhook: WebhookInfo | null;
  onDeleteWebhook: () => Promise<void>;
  onRecheckWebhook: () => Promise<void>;
  chatCount: number;
  messageCount: number;
  storageError: string | null;
  onExport: () => Promise<{ chats: number; messages: number }>;
  onImport: (backup: BackupFile, mode: 'merge' | 'replace') => Promise<{ chats: number; messages: number }>;
  onSignOut: () => void;
  onForgetBot: () => void;
  onClearAllData: () => Promise<void>;
  onClose: () => void;
  onToast: (message: string) => void;
}

const THEME_OPTIONS: { value: ThemePreference; label: string }[] = [
  { value: 'system', label: 'System' },
  { value: 'light', label: 'Light' },
  { value: 'dark', label: 'Dark' },
];

export function SettingsModal({
  bot,
  accountsCount,
  themePreference,
  onThemeChange,
  webhook,
  onDeleteWebhook,
  onRecheckWebhook,
  chatCount,
  messageCount,
  storageError,
  onExport,
  onImport,
  onSignOut,
  onForgetBot,
  onClearAllData,
  onClose,
  onToast,
}: SettingsModalProps) {
  const fileInputRef = useRef<HTMLInputElement>(null);
  const [webhookBusy, setWebhookBusy] = useState(false);
  const [exportBusy, setExportBusy] = useState(false);
  const [pendingImport, setPendingImport] = useState<BackupFile | null>(null);
  const [importBusy, setImportBusy] = useState(false);
  const [importError, setImportError] = useState<string | null>(null);
  const [importResult, setImportResult] = useState<{ chats: number; messages: number } | null>(null);
  const [confirmClear, setConfirmClear] = useState(false);
  const [clearBusy, setClearBusy] = useState(false);

  const handleDeleteWebhook = async () => {
    setWebhookBusy(true);
    try {
      await onDeleteWebhook();
      onToast('Webhook removed — long polling started');
    } catch (error) {
      onToast(describeApiError(error));
    } finally {
      setWebhookBusy(false);
    }
  };

  const handleRecheckWebhook = async () => {
    setWebhookBusy(true);
    try {
      await onRecheckWebhook();
    } catch (error) {
      onToast(describeApiError(error));
    } finally {
      setWebhookBusy(false);
    }
  };

  const handleExport = async () => {
    setExportBusy(true);
    try {
      const result = await onExport();
      onToast(`Exported ${result.chats} chats and ${result.messages} messages`);
    } catch (error) {
      onToast(error instanceof Error ? error.message : 'Export failed.');
    } finally {
      setExportBusy(false);
    }
  };

  const handleImportFile = async (event: ChangeEvent<HTMLInputElement>) => {
    const file = event.target.files?.[0];
    event.target.value = '';
    if (!file) {
      return;
    }
    setImportError(null);
    setImportResult(null);
    try {
      const text = await file.text();
      setPendingImport(parseBackup(text));
    } catch (error) {
      setPendingImport(null);
      setImportError(error instanceof Error ? error.message : 'Could not read that backup file.');
    }
  };

  const runImport = async (mode: 'merge' | 'replace') => {
    if (!pendingImport) {
      return;
    }
    setImportBusy(true);
    setImportError(null);
    try {
      const result = await onImport(pendingImport, mode);
      setImportResult(result);
      setPendingImport(null);
      onToast(`Imported ${result.chats} chats and ${result.messages} messages`);
    } catch (error) {
      setImportError(error instanceof Error ? error.message : 'Import failed.');
    } finally {
      setImportBusy(false);
    }
  };

  const handleClear = async () => {
    setClearBusy(true);
    try {
      await onClearAllData();
    } catch (error) {
      onToast(error instanceof Error ? error.message : 'Could not clear local data.');
      setClearBusy(false);
    }
  };

  const webhookError = webhook?.last_error_message;

  return (
    <Modal title="Settings" onClose={onClose}>
      <div className="settings-body">
        <section className="settings-section">
          <h3 className="settings-label">Appearance</h3>
          <div className="segmented" role="group" aria-label="Theme">
            {THEME_OPTIONS.map((option) => (
              <button
                key={option.value}
                type="button"
                aria-pressed={themePreference === option.value}
                onClick={() => onThemeChange(option.value)}
              >
                {option.label}
              </button>
            ))}
          </div>
        </section>

        <section className="settings-section">
          <h3 className="settings-label">Connection</h3>
          {webhook?.url ? (
            <>
              <p className="settings-desc">
                Webhook: <code className="mono settings-code">{webhook.url}</code>
              </p>
              {webhook.pending_update_count > 0 && (
                <p className="settings-desc">{webhook.pending_update_count} updates waiting in the webhook queue.</p>
              )}
              {webhookError && <p className="settings-desc">Last webhook error: {webhookError}</p>}
              <div className="settings-actions">
                <button
                  type="button"
                  className="danger-button"
                  onClick={handleDeleteWebhook}
                  disabled={webhookBusy}
                >
                  {webhookBusy ? 'Removing…' : 'Delete webhook'}
                </button>
                <button
                  type="button"
                  className="ghost-button"
                  onClick={handleRecheckWebhook}
                  disabled={webhookBusy}
                >
                  Recheck
                </button>
              </div>
            </>
          ) : (
            <>
              <p className="settings-desc">
                No webhook set. Updates arrive through long polling (<code className="mono">getUpdates</code>).
              </p>
              <div className="settings-actions">
                <button
                  type="button"
                  className="ghost-button"
                  onClick={handleRecheckWebhook}
                  disabled={webhookBusy}
                >
                  Recheck webhook
                </button>
              </div>
            </>
          )}
        </section>

        <section className="settings-section">
          <h3 className="settings-label">Local data</h3>
          <p className="settings-desc">
            {chatCount} chats · {messageCount} messages stored in this browser's IndexedDB. Backups never include
            bot tokens.
          </p>
          {storageError && <p className="form-error">Local storage: {storageError}</p>}
          {importError && (
            <p className="form-error" role="alert">
              {importError}
            </p>
          )}
          {importResult && (
            <p className="settings-desc">
              Imported {importResult.chats} chats and {importResult.messages} messages.
            </p>
          )}

          <div className="settings-actions">
            <button type="button" className="ghost-button" onClick={handleExport} disabled={exportBusy}>
              <DownloadIcon size={14} /> {exportBusy ? 'Exporting…' : 'Export backup'}
            </button>
            <button
              type="button"
              className="ghost-button"
              onClick={() => fileInputRef.current?.click()}
              disabled={importBusy}
            >
              <UploadIcon size={14} /> Import backup
            </button>
            <input
              ref={fileInputRef}
              type="file"
              accept="application/json,.json"
              className="sr-only"
              onChange={handleImportFile}
              tabIndex={-1}
              aria-hidden="true"
            />
            <button
              type="button"
              className="ghost-button danger-text"
              onClick={() => {
                setConfirmClear(true);
                setPendingImport(null);
              }}
            >
              Clear local data
            </button>
          </div>

          {pendingImport && (
            <div className="panel-box">
              <p className="settings-desc">
                Backup from{' '}
                {new Date(pendingImport.exportedAt).toLocaleString('en-US', {
                  dateStyle: 'medium',
                  timeStyle: 'short',
                })}
                : {pendingImport.chats.length} chats, {pendingImport.messages.length} messages.
              </p>
              <div className="settings-actions">
                <button
                  type="button"
                  className="primary-button small"
                  onClick={() => runImport('merge')}
                  disabled={importBusy}
                >
                  {importBusy ? 'Importing…' : 'Merge'}
                </button>
                <button
                  type="button"
                  className="ghost-button"
                  onClick={() => runImport('replace')}
                  disabled={importBusy}
                >
                  Replace everything
                </button>
                <button
                  type="button"
                  className="ghost-button"
                  onClick={() => setPendingImport(null)}
                  disabled={importBusy}
                >
                  Cancel
                </button>
              </div>
            </div>
          )}

          {confirmClear && (
            <div className="panel-box panel-danger">
              <p className="settings-desc">
                This removes saved chats, messages, drafts, and saved bot tokens from this browser. It cannot be
                undone.
              </p>
              <div className="settings-actions">
                <button type="button" className="danger-button" onClick={handleClear} disabled={clearBusy}>
                  {clearBusy ? 'Clearing…' : 'Clear everything'}
                </button>
                <button
                  type="button"
                  className="ghost-button"
                  onClick={() => setConfirmClear(false)}
                  disabled={clearBusy}
                >
                  Cancel
                </button>
              </div>
            </div>
          )}
        </section>

        <section className="settings-section">
          <h3 className="settings-label">Bot</h3>
          <div className="settings-bot-row">
            <Avatar name={bot.first_name} size="medium" />
            <div className="settings-bot-text">
              <strong>{bot.first_name}</strong>
              <span className="settings-desc">@{bot.username}</span>
            </div>
          </div>
          <p className="settings-desc">
            The token stays in this browser only. {accountsCount} saved bot{accountsCount === 1 ? '' : 's'} on this
            device.
          </p>
          <div className="settings-actions">
            <button type="button" className="ghost-button" onClick={onSignOut}>
              Sign out
            </button>
            <button type="button" className="ghost-button danger-text" onClick={onForgetBot}>
              Forget this bot
            </button>
          </div>
        </section>

        <section className="settings-section">
          <h3 className="settings-label">About</h3>
          <p className="settings-desc">
            TG Bot Client 1.0.0 ·{' '}
            <a href="https://github.com/api-ground/tg-bot-client" target="_blank" rel="noreferrer noopener">
              Source on GitHub
            </a>
          </p>
          <p className="settings-desc">
            Requests go directly from your browser to api.telegram.org. There is no server in between.
          </p>
        </section>
      </div>
    </Modal>
  );
}
