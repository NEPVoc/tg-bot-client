import type { LongPollingState } from './useLongPolling';

export type StatusTone = 'ok' | 'warn' | 'error' | 'idle';

export interface ConnectionDescriptor {
  label: string;
  tone: StatusTone;
  detail: string;
}

export function describeConnection(
  polling: LongPollingState,
  options: { webhookActive: boolean; hydrated: boolean },
): ConnectionDescriptor {
  if (options.webhookActive) {
    return {
      label: 'Webhook active',
      tone: 'warn',
      detail: 'Long polling is paused because a webhook is set for this bot.',
    };
  }
  if (!options.hydrated) {
    return { label: 'Loading', tone: 'idle', detail: 'Loading local data.' };
  }
  switch (polling.status) {
    case 'polling':
      return { label: 'Polling', tone: 'ok', detail: 'Receiving updates with getUpdates long polling.' };
    case 'backoff':
      return {
        label: 'Retrying',
        tone: 'warn',
        detail: polling.lastError ?? 'Connection issue — retrying shortly.',
      };
    case 'conflict':
      return {
        label: 'Conflict',
        tone: 'error',
        detail: polling.lastError ?? 'Another client is receiving updates for this bot.',
      };
    case 'error':
      return { label: 'Offline', tone: 'error', detail: polling.lastError ?? 'Polling stopped.' };
    default:
      return { label: 'Idle', tone: 'idle', detail: 'Not polling.' };
  }
}
