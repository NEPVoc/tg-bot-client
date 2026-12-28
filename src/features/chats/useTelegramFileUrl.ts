import { useEffect, useState } from 'react';
import type { TelegramBotApi } from '../api/telegram';

export interface TelegramFileUrlState {
  url: string | null;
  failed: boolean;
}

export function useTelegramFileUrl(api: TelegramBotApi, fileId: string | undefined): TelegramFileUrlState {
  const [state, setState] = useState<TelegramFileUrlState>({ url: null, failed: false });

  useEffect(() => {
    if (!fileId) {
      setState({ url: null, failed: false });
      return;
    }
    let active = true;
    setState({ url: null, failed: false });
    api
      .resolveFileUrl(fileId)
      .then((url) => {
        if (active) {
          setState({ url, failed: false });
        }
      })
      .catch(() => {
        if (active) {
          setState({ url: null, failed: true });
        }
      });
    return () => {
      active = false;
    };
  }, [api, fileId]);

  return state;
}
