import type {
  BotInfo,
  FileInfo,
  InlineKeyboardMarkup,
  ProfilePhotos,
  TelegramChat,
  TelegramMessage,
  TelegramUpdate,
  WebhookInfo,
} from './types';

export const TELEGRAM_API_BASE = 'https://api.telegram.org';

export const ALLOWED_UPDATES = [
  'message',
  'edited_message',
  'channel_post',
  'edited_channel_post',
  'callback_query',
] as const;

export class TelegramApiError extends Error {
  readonly code: number;
  readonly description: string;
  readonly retryAfter?: number;

  constructor(code: number, description: string, retryAfter?: number) {
    super(description);
    this.name = 'TelegramApiError';
    this.code = code;
    this.description = description;
    this.retryAfter = retryAfter;
  }
}

export function isAbortError(error: unknown): boolean {
  return (
    typeof error === 'object' &&
    error !== null &&
    'name' in error &&
    (error as { name?: string }).name === 'AbortError'
  );
}

export function buildApiUrl(token: string, method: string, baseUrl: string = TELEGRAM_API_BASE): string {
  return `${baseUrl.replace(/\/+$/, '')}/bot${token}/${method}`;
}

export function buildFileUrl(token: string, filePath: string, baseUrl: string = TELEGRAM_API_BASE): string {
  return `${baseUrl.replace(/\/+$/, '')}/file/bot${token}/${filePath.replace(/^\/+/, '')}`;
}

export function encodeParams(params: Record<string, unknown>): URLSearchParams {
  const search = new URLSearchParams();
  for (const [key, value] of Object.entries(params)) {
    if (value === undefined || value === null) {
      continue;
    }
    if (typeof value === 'string' || typeof value === 'number' || typeof value === 'boolean') {
      search.set(key, String(value));
    } else {
      search.set(key, JSON.stringify(value));
    }
  }
  return search;
}

interface SendOptions {
  replyToMessageId?: number;
  replyMarkup?: InlineKeyboardMarkup;
  signal?: AbortSignal;
}

interface MediaOptions extends SendOptions {
  caption?: string;
}

interface GetUpdatesParams {
  offset?: number;
  timeout?: number;
  limit?: number;
  allowedUpdates?: readonly string[];
}

interface ApiEnvelope<T> {
  ok?: boolean;
  result?: T;
  error_code?: number;
  description?: string;
  parameters?: { retry_after?: number };
}

export class TelegramBotApi {
  readonly token: string;
  readonly baseUrl: string;
  private readonly filePaths = new Map<string, string>();

  constructor(token: string, baseUrl: string = TELEGRAM_API_BASE) {
    this.token = token;
    this.baseUrl = baseUrl;
  }

  private async call<T>(
    method: string,
    params?: Record<string, unknown> | FormData,
    signal?: AbortSignal,
  ): Promise<T> {
    const url = buildApiUrl(this.token, method, this.baseUrl);
    const init: RequestInit = { method: 'POST', signal };

    if (params instanceof FormData) {
      init.body = params;
    } else if (params && Object.keys(params).length > 0) {
      // Form-encoded bodies are CORS "simple" requests, so the browser skips a preflight.
      init.body = encodeParams(params);
    }

    let response: Response;
    try {
      response = await fetch(url, init);
    } catch (error) {
      if (isAbortError(error)) {
        throw error;
      }
      throw new TelegramApiError(0, 'Could not reach api.telegram.org. Check your connection.');
    }

    let payload: ApiEnvelope<T>;
    try {
      payload = (await response.json()) as ApiEnvelope<T>;
    } catch (error) {
      if (isAbortError(error)) {
        throw error;
      }
      throw new TelegramApiError(response.status, `Unexpected response from Telegram (${response.status}).`);
    }

    if (!response.ok || payload.ok !== true) {
      throw new TelegramApiError(
        payload.error_code ?? response.status,
        payload.description ?? `Request failed with status ${response.status}.`,
        payload.parameters?.retry_after,
      );
    }

    return payload.result as T;
  }

  getMe(signal?: AbortSignal): Promise<BotInfo> {
    return this.call<BotInfo>('getMe', undefined, signal);
  }

  getWebhookInfo(signal?: AbortSignal): Promise<WebhookInfo> {
    return this.call<WebhookInfo>('getWebhookInfo', undefined, signal);
  }

  deleteWebhook(dropPendingUpdates = false, signal?: AbortSignal): Promise<boolean> {
    return this.call<boolean>('deleteWebhook', { drop_pending_updates: dropPendingUpdates }, signal);
  }

  getUpdates(params: GetUpdatesParams = {}, signal?: AbortSignal): Promise<TelegramUpdate[]> {
    const body: Record<string, unknown> = {
      timeout: params.timeout ?? 30,
      allowed_updates: params.allowedUpdates ?? ALLOWED_UPDATES,
    };
    if (params.offset !== undefined) {
      body.offset = params.offset;
    }
    if (params.limit !== undefined) {
      body.limit = params.limit;
    }
    return this.call<TelegramUpdate[]>('getUpdates', body, signal);
  }

  getChat(chatId: number | string, signal?: AbortSignal): Promise<TelegramChat> {
    return this.call<TelegramChat>('getChat', { chat_id: chatId }, signal);
  }

  sendMessage(chatId: number, text: string, options: SendOptions = {}): Promise<TelegramMessage> {
    const body: Record<string, unknown> = { chat_id: chatId, text };
    if (options.replyToMessageId) {
      body.reply_to_message_id = options.replyToMessageId;
    }
    if (options.replyMarkup) {
      body.reply_markup = options.replyMarkup;
    }
    return this.call<TelegramMessage>('sendMessage', body, options.signal);
  }

  sendPhoto(chatId: number, photo: File | Blob, options: MediaOptions = {}): Promise<TelegramMessage> {
    const form = new FormData();
    form.append('chat_id', String(chatId));
    form.append('photo', photo, photo instanceof File ? photo.name : 'photo.jpg');
    this.appendMediaOptions(form, options);
    return this.call<TelegramMessage>('sendPhoto', form, options.signal);
  }

  sendDocument(chatId: number, document: File | Blob, options: MediaOptions = {}): Promise<TelegramMessage> {
    const form = new FormData();
    form.append('chat_id', String(chatId));
    form.append('document', document, document instanceof File ? document.name : 'file');
    this.appendMediaOptions(form, options);
    return this.call<TelegramMessage>('sendDocument', form, options.signal);
  }

  private appendMediaOptions(form: FormData, options: MediaOptions): void {
    if (options.caption) {
      form.append('caption', options.caption);
    }
    if (options.replyToMessageId) {
      form.append('reply_to_message_id', String(options.replyToMessageId));
    }
    if (options.replyMarkup) {
      form.append('reply_markup', JSON.stringify(options.replyMarkup));
    }
  }

  editMessageText(
    chatId: number,
    messageId: number,
    text: string,
    signal?: AbortSignal,
  ): Promise<TelegramMessage | boolean> {
    return this.call<TelegramMessage | boolean>(
      'editMessageText',
      { chat_id: chatId, message_id: messageId, text },
      signal,
    );
  }

  deleteMessage(chatId: number, messageId: number, signal?: AbortSignal): Promise<boolean> {
    return this.call<boolean>('deleteMessage', { chat_id: chatId, message_id: messageId }, signal);
  }

  answerCallbackQuery(callbackQueryId: string, text?: string, signal?: AbortSignal): Promise<boolean> {
    const body: Record<string, unknown> = { callback_query_id: callbackQueryId };
    if (text) {
      body.text = text;
    }
    return this.call<boolean>('answerCallbackQuery', body, signal);
  }

  getUserProfilePhotos(userId: number, limit = 1, signal?: AbortSignal): Promise<ProfilePhotos> {
    return this.call<ProfilePhotos>('getUserProfilePhotos', { user_id: userId, limit }, signal);
  }

  getFile(fileId: string, signal?: AbortSignal): Promise<FileInfo> {
    return this.call<FileInfo>('getFile', { file_id: fileId }, signal);
  }

  async resolveFileUrl(fileId: string, signal?: AbortSignal): Promise<string> {
    const cached = this.filePaths.get(fileId);
    if (cached) {
      return buildFileUrl(this.token, cached, this.baseUrl);
    }
    const file = await this.getFile(fileId, signal);
    if (!file.file_path) {
      throw new TelegramApiError(404, 'Telegram did not return a file path for this file.');
    }
    this.filePaths.set(fileId, file.file_path);
    return buildFileUrl(this.token, file.file_path, this.baseUrl);
  }

  async resolveProfilePhoto(userId: number, signal?: AbortSignal): Promise<string | null> {
    try {
      const photos = await this.getUserProfilePhotos(userId, 1, signal);
      const sizes = photos.photos[0];
      if (!sizes || sizes.length === 0) {
        return null;
      }
      const preferred = sizes[Math.min(sizes.length - 1, Math.floor(sizes.length / 2))] ?? sizes[sizes.length - 1];
      return await this.resolveFileUrl(preferred.file_id, signal);
    } catch (error) {
      if (isAbortError(error)) {
        throw error;
      }
      return null;
    }
  }
}
