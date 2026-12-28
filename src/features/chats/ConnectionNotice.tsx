import type { WebhookInfo } from '../api/types';

interface ConnectionNoticeProps {
  webhook: WebhookInfo | null;
  dismissed: boolean;
  conflict: boolean;
  busy: boolean;
  error: string | null;
  onDeleteWebhook: () => void;
  onDismiss: () => void;
  onReview: () => void;
  onRecheck: () => void;
}

export function ConnectionNotice({
  webhook,
  dismissed,
  conflict,
  busy,
  error,
  onDeleteWebhook,
  onDismiss,
  onReview,
  onRecheck,
}: ConnectionNoticeProps) {
  const webhookUrl = webhook?.url ?? '';

  if (webhook && webhookUrl) {
    if (dismissed) {
      return (
        <div className="webhook-strip" role="status">
          <span className="webhook-strip-text">
            <span className="status-dot status-dot-warn" /> Webhook active — long polling paused
          </span>
          <button type="button" className="ghost-button" onClick={onReview}>
            Review
          </button>
        </div>
      );
    }
    return (
      <div className="webhook-banner" role="status">
        <div className="webhook-banner-text">
          <strong>This bot has a webhook set</strong>
          <span>
            Telegram sends updates to <code className="mono">{webhookUrl}</code> instead of{' '}
            <code className="mono">getUpdates</code>. Long polling stays paused until the webhook is removed.
          </span>
          {webhook.pending_update_count > 0 && (
            <span>{webhook.pending_update_count} updates are waiting in the webhook queue.</span>
          )}
          {error && <span className="banner-error">{error}</span>}
        </div>
        <div className="webhook-banner-actions">
          <button type="button" className="danger-button" onClick={onDeleteWebhook} disabled={busy}>
            {busy ? 'Removing…' : 'Delete webhook & poll'}
          </button>
          <button type="button" className="ghost-button" onClick={onDismiss} disabled={busy}>
            Keep webhook
          </button>
        </div>
      </div>
    );
  }

  if (conflict) {
    return (
      <div className="webhook-banner" role="status">
        <div className="webhook-banner-text">
          <strong>Another client is polling this bot</strong>
          <span>
            Telegram returned a conflict for <code className="mono">getUpdates</code>. That usually means another
            tab, script, or bot client is receiving updates with the same token.
          </span>
        </div>
        <div className="webhook-banner-actions">
          <button type="button" className="ghost-button" onClick={onRecheck} disabled={busy}>
            {busy ? 'Checking…' : 'Recheck webhook'}
          </button>
        </div>
      </div>
    );
  }

  return null;
}
