import { useEffect, useRef, useState } from 'react';
import { ALLOWED_UPDATES, TelegramApiError, isAbortError, type TelegramBotApi } from '../api/telegram';
import type { TelegramUpdate } from '../api/types';

export type PollingStatus = 'idle' | 'polling' | 'backoff' | 'conflict' | 'error';

export interface LongPollingState {
  status: PollingStatus;
  lastError: string | null;
  lastUpdateAt: number | null;
}

interface UseLongPollingOptions {
  api: TelegramBotApi;
  enabled: boolean;
  getOffset: () => number;
  onUpdates: (updates: TelegramUpdate[]) => Promise<void> | void;
  onOffset: (offset: number) => void;
  pollTimeoutSeconds?: number;
}

function wait(ms: number, signal: AbortSignal): Promise<void> {
  return new Promise((resolve) => {
    if (signal.aborted) {
      resolve();
      return;
    }
    const timer = setTimeout(() => {
      signal.removeEventListener('abort', onAbort);
      resolve();
    }, ms);
    const onAbort = () => {
      clearTimeout(timer);
      resolve();
    };
    signal.addEventListener('abort', onAbort, { once: true });
  });
}

export function useLongPolling({
  api,
  enabled,
  getOffset,
  onUpdates,
  onOffset,
  pollTimeoutSeconds = 30,
}: UseLongPollingOptions): LongPollingState {
  const [state, setState] = useState<LongPollingState>({
    status: 'idle',
    lastError: null,
    lastUpdateAt: null,
  });
  const callbacksRef = useRef({ getOffset, onUpdates, onOffset });
  callbacksRef.current = { getOffset, onUpdates, onOffset };

  useEffect(() => {
    if (!enabled) {
      setState((previous) => ({ ...previous, status: 'idle' }));
      return;
    }

    const lifetime = new AbortController();
    let requestController: AbortController | null = null;
    let stopped = false;
    let backoffMs = 1000;

    const run = async () => {
      while (!stopped) {
        setState((previous) =>
          previous.status === 'polling' && previous.lastError === null
            ? previous
            : { ...previous, status: 'polling', lastError: null },
        );

        requestController = new AbortController();
        const abortRequest = () => requestController?.abort();
        lifetime.signal.addEventListener('abort', abortRequest, { once: true });

        try {
          const offset = callbacksRef.current.getOffset();
          const updates = await api.getUpdates(
            {
              offset: offset > 0 ? offset : undefined,
              timeout: pollTimeoutSeconds,
              allowedUpdates: ALLOWED_UPDATES,
            },
            requestController.signal,
          );
          lifetime.signal.removeEventListener('abort', abortRequest);
          if (stopped) {
            break;
          }
          backoffMs = 1000;
          if (updates.length > 0) {
            const nextOffset = updates[updates.length - 1].update_id + 1;
            await callbacksRef.current.onUpdates(updates);
            callbacksRef.current.onOffset(nextOffset);
            setState({ status: 'polling', lastError: null, lastUpdateAt: Date.now() });
          } else {
            setState((previous) =>
              previous.lastError === null && previous.status === 'polling'
                ? previous
                : { ...previous, status: 'polling', lastError: null },
            );
          }
        } catch (error) {
          lifetime.signal.removeEventListener('abort', abortRequest);
          if (stopped || isAbortError(error)) {
            break;
          }
          if (error instanceof TelegramApiError && error.code === 409) {
            setState((previous) => ({
              ...previous,
              status: 'conflict',
              lastError: error.description,
            }));
            await wait(Math.max(backoffMs, 5000), lifetime.signal);
            backoffMs = Math.min(backoffMs * 2, 30_000);
            continue;
          }
          const message = error instanceof Error ? error.message : 'Polling failed.';
          setState((previous) => ({ ...previous, status: 'backoff', lastError: message }));
          const delay =
            error instanceof TelegramApiError && error.retryAfter
              ? error.retryAfter * 1000
              : backoffMs;
          await wait(delay, lifetime.signal);
          backoffMs = Math.min(backoffMs * 2, 30_000);
        }
      }
    };

    void run();

    return () => {
      stopped = true;
      lifetime.abort();
      requestController?.abort();
    };
  }, [api, enabled, pollTimeoutSeconds]);

  return state;
}
