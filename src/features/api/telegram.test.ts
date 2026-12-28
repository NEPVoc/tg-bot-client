import { afterEach, describe, expect, it, vi } from 'vitest';
import {
  ALLOWED_UPDATES,
  TelegramApiError,
  TelegramBotApi,
  buildApiUrl,
  buildFileUrl,
  encodeParams,
  isAbortError,
} from './telegram';

const TOKEN = '123456789:AAExampleTokenForPreviewOnly_NotReal';

function jsonResponse(body: unknown, status = 200): Response {
  return new Response(JSON.stringify(body), {
    status,
    headers: { 'Content-Type': 'application/json' },
  });
}

afterEach(() => {
  vi.unstubAllGlobals();
  vi.restoreAllMocks();
});

describe('URL and parameter helpers', () => {
  it('builds API and file URLs without duplicate slashes', () => {
    expect(buildApiUrl(TOKEN, 'getMe')).toBe(`https://api.telegram.org/bot${TOKEN}/getMe`);
    expect(buildApiUrl(TOKEN, 'getMe', 'https://example.test/')).toBe(
      `https://example.test/bot${TOKEN}/getMe`,
    );
    expect(buildFileUrl(TOKEN, '/photos/file_1.jpg')).toBe(
      `https://api.telegram.org/file/bot${TOKEN}/photos/file_1.jpg`,
    );
  });

  it('encodes primitives and JSON-serializes nested values', () => {
    const params = encodeParams({
      chat_id: 42,
      text: 'hello',
      reply_to_message_id: 7,
      disable_notification: true,
      reply_markup: { inline_keyboard: [[{ text: 'Open', url: 'https://example.com' }]] },
      skipped: undefined,
    });
    expect(params.get('chat_id')).toBe('42');
    expect(params.get('text')).toBe('hello');
    expect(params.get('reply_to_message_id')).toBe('7');
    expect(params.get('disable_notification')).toBe('true');
    expect(JSON.parse(params.get('reply_markup') ?? '{}')).toEqual({
      inline_keyboard: [[{ text: 'Open', url: 'https://example.com' }]],
    });
    expect(params.has('skipped')).toBe(false);
  });

  it('detects abort errors', () => {
    expect(isAbortError(new DOMException('aborted', 'AbortError'))).toBe(true);
    expect(isAbortError(new Error('nope'))).toBe(false);
  });
});

describe('TelegramBotApi', () => {
  it('calls getMe as a POST without a body', async () => {
    const fetchMock = vi.fn().mockResolvedValue(
      jsonResponse({ ok: true, result: { id: 1, is_bot: true, first_name: 'Orbit', username: 'orbit_bot' } }),
    );
    vi.stubGlobal('fetch', fetchMock);
    const api = new TelegramBotApi(TOKEN);
    const me = await api.getMe();
    expect(me.username).toBe('orbit_bot');
    expect(fetchMock).toHaveBeenCalledTimes(1);
    const [url, init] = fetchMock.mock.calls[0] as [string, RequestInit];
    expect(url).toBe(`https://api.telegram.org/bot${TOKEN}/getMe`);
    expect(init.method).toBe('POST');
    expect(init.body).toBeUndefined();
  });

  it('sends getUpdates with offset, timeout and allowed updates', async () => {
    const fetchMock = vi.fn().mockResolvedValue(jsonResponse({ ok: true, result: [] }));
    vi.stubGlobal('fetch', fetchMock);
    const api = new TelegramBotApi(TOKEN);
    await api.getUpdates({ offset: 100, timeout: 15 });
    const [url, init] = fetchMock.mock.calls[0] as [string, RequestInit];
    expect(url.endsWith('/getUpdates')).toBe(true);
    const body = init.body as URLSearchParams;
    expect(body.get('offset')).toBe('100');
    expect(body.get('timeout')).toBe('15');
    expect(JSON.parse(body.get('allowed_updates') ?? '[]')).toEqual([...ALLOWED_UPDATES]);
  });

  it('serializes reply options for sendMessage', async () => {
    const fetchMock = vi.fn().mockResolvedValue(
      jsonResponse({ ok: true, result: { message_id: 9, date: 1, chat: { id: 42, type: 'private' } } }),
    );
    vi.stubGlobal('fetch', fetchMock);
    const api = new TelegramBotApi(TOKEN);
    await api.sendMessage(42, 'Hello', {
      replyToMessageId: 8,
      replyMarkup: { inline_keyboard: [[{ text: 'Hi', callback_data: 'hi' }]] },
    });
    const [, init] = fetchMock.mock.calls[0] as [string, RequestInit];
    const body = init.body as URLSearchParams;
    expect(body.get('chat_id')).toBe('42');
    expect(body.get('text')).toBe('Hello');
    expect(body.get('reply_to_message_id')).toBe('8');
    expect(JSON.parse(body.get('reply_markup') ?? '{}').inline_keyboard[0][0].callback_data).toBe('hi');
  });

  it('uploads photos as multipart form data', async () => {
    const fetchMock = vi.fn().mockResolvedValue(
      jsonResponse({ ok: true, result: { message_id: 10, date: 1, chat: { id: 42, type: 'private' } } }),
    );
    vi.stubGlobal('fetch', fetchMock);
    const api = new TelegramBotApi(TOKEN);
    const file = new File([new Uint8Array([1, 2, 3])], 'roof.jpg', { type: 'image/jpeg' });
    await api.sendPhoto(42, file, { caption: 'Rooftop', replyToMessageId: 8 });
    const [url, init] = fetchMock.mock.calls[0] as [string, RequestInit];
    expect(url.endsWith('/sendPhoto')).toBe(true);
    expect(init.body).toBeInstanceOf(FormData);
    const form = init.body as FormData;
    expect(form.get('chat_id')).toBe('42');
    expect(form.get('caption')).toBe('Rooftop');
    expect(form.get('reply_to_message_id')).toBe('8');
    expect((form.get('photo') as File).name).toBe('roof.jpg');
  });

  it('throws TelegramApiError with code and retry_after on failures', async () => {
    vi.stubGlobal(
      'fetch',
      vi.fn().mockResolvedValue(
        jsonResponse(
          {
            ok: false,
            error_code: 429,
            description: 'Too Many Requests: retry after 3',
            parameters: { retry_after: 3 },
          },
          429,
        ),
      ),
    );
    const api = new TelegramBotApi(TOKEN);
    const error = await api.getMe().catch((caught: unknown) => caught);
    expect(error).toBeInstanceOf(TelegramApiError);
    expect((error as TelegramApiError).code).toBe(429);
    expect((error as TelegramApiError).retryAfter).toBe(3);
  });

  it('maps network failures to code 0', async () => {
    vi.stubGlobal('fetch', vi.fn().mockRejectedValue(new TypeError('Failed to fetch')));
    const api = new TelegramBotApi(TOKEN);
    const error = await api.getMe().catch((caught: unknown) => caught);
    expect(error).toBeInstanceOf(TelegramApiError);
    expect((error as TelegramApiError).code).toBe(0);
  });

  it('rethrows abort errors untouched', async () => {
    vi.stubGlobal('fetch', vi.fn().mockRejectedValue(new DOMException('aborted', 'AbortError')));
    const api = new TelegramBotApi(TOKEN);
    const error = await api.getMe().catch((caught: unknown) => caught);
    expect(isAbortError(error)).toBe(true);
  });

  it('caches file paths when resolving file URLs', async () => {
    const fetchMock = vi.fn().mockResolvedValue(
      jsonResponse({
        ok: true,
        result: { file_id: 'abc', file_unique_id: 'u1', file_path: 'photos/demo.jpg' },
      }),
    );
    vi.stubGlobal('fetch', fetchMock);
    const api = new TelegramBotApi(TOKEN);
    const first = await api.resolveFileUrl('abc');
    const second = await api.resolveFileUrl('abc');
    expect(first).toBe(`https://api.telegram.org/file/bot${TOKEN}/photos/demo.jpg`);
    expect(second).toBe(first);
    expect(fetchMock).toHaveBeenCalledTimes(1);
  });
});
