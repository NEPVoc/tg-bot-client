import { useState, type FormEvent } from 'react';
import { Avatar } from '../../shared/components/Avatar';
import { Brand } from '../../shared/components/Brand';
import { CloseIcon, MoonIcon, SunIcon } from '../../shared/components/Icons';
import { describeApiError } from '../api/errors';
import type { ResolvedTheme } from '../theme/useTheme';
import type { SavedAccount } from './accounts';
import { looksLikeBotToken, normalizeToken } from './token';
import './login.css';

interface LoginScreenProps {
  accounts: SavedAccount[];
  notice: string | null;
  resolvedTheme: ResolvedTheme;
  onToggleTheme: () => void;
  onSignIn: (token: string, remember: boolean) => Promise<void>;
  onOpenAccount: (account: SavedAccount) => Promise<void>;
  onRemoveAccount: (botId: number) => void;
}

export function LoginScreen({
  accounts,
  notice,
  resolvedTheme,
  onToggleTheme,
  onSignIn,
  onOpenAccount,
  onRemoveAccount,
}: LoginScreenProps) {
  const [token, setToken] = useState('');
  const [showToken, setShowToken] = useState(false);
  const [remember, setRemember] = useState(true);
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [openingBotId, setOpeningBotId] = useState<number | null>(null);

  const handleSubmit = async (event: FormEvent<HTMLFormElement>) => {
    event.preventDefault();
    if (busy) {
      return;
    }
    const candidate = normalizeToken(token);
    if (!candidate) {
      setError('Paste your bot token first.');
      return;
    }
    if (!looksLikeBotToken(candidate)) {
      setError('That does not look like a bot token. Tokens look like 123456789:AA… and come from @BotFather.');
      return;
    }
    setBusy(true);
    setError(null);
    try {
      await onSignIn(candidate, remember);
    } catch (caught) {
      setError(describeApiError(caught));
    } finally {
      setBusy(false);
    }
  };

  const handleOpenAccount = async (account: SavedAccount) => {
    if (openingBotId !== null) {
      return;
    }
    setOpeningBotId(account.botId);
    setError(null);
    try {
      await onOpenAccount(account);
    } catch (caught) {
      setError(describeApiError(caught));
    } finally {
      setOpeningBotId(null);
    }
  };

  const message = error ?? notice;

  return (
    <div className="login-page">
      <header className="login-topbar">
        <Brand />
        <button
          type="button"
          className="icon-button"
          onClick={onToggleTheme}
          aria-label={resolvedTheme === 'dark' ? 'Switch to light theme' : 'Switch to dark theme'}
          title={resolvedTheme === 'dark' ? 'Switch to light theme' : 'Switch to dark theme'}
        >
          {resolvedTheme === 'dark' ? <SunIcon /> : <MoonIcon />}
        </button>
      </header>

      <main className="login-main">
        <section className="login-card" aria-labelledby="login-heading">
          <h1 id="login-heading">Sign in with a bot token</h1>
          <p className="login-lead">
            Use any Telegram bot token from{' '}
            <a href="https://t.me/BotFather" target="_blank" rel="noreferrer noopener">
              @BotFather
            </a>
            . Requests go straight from this browser to Telegram.
          </p>

          <form onSubmit={handleSubmit} noValidate>
            <label className="field-label" htmlFor="bot-token">
              Bot token
            </label>
            <div className="token-field">
              <input
                id="bot-token"
                name="token"
                className="token-input mono"
                type={showToken ? 'text' : 'password'}
                value={token}
                onChange={(event) => setToken(event.target.value)}
                placeholder="123456789:AA…"
                autoComplete="off"
                autoCapitalize="off"
                spellCheck={false}
                aria-invalid={message ? true : undefined}
              />
              <button
                type="button"
                className="token-reveal"
                onClick={() => setShowToken((value) => !value)}
                aria-label={showToken ? 'Hide token' : 'Show token'}
              >
                {showToken ? 'Hide' : 'Show'}
              </button>
            </div>

            <label className="checkbox-row">
              <input
                type="checkbox"
                checked={remember}
                onChange={(event) => setRemember(event.target.checked)}
              />
              <span>Remember this bot on this device</span>
            </label>

            {message && (
              <p className="form-error" role="alert">
                {message}
              </p>
            )}

            <button type="submit" className="primary-button login-submit" disabled={busy}>
              {busy ? 'Checking token…' : 'Continue'}
            </button>
          </form>

          {accounts.length > 0 && (
            <div className="saved-bots">
              <h2>Saved bots</h2>
              <ul>
                {accounts.map((account) => (
                  <li key={account.botId} className="saved-bot-row">
                    <Avatar name={account.firstName} size="small" />
                    <span className="saved-bot-info">
                      <strong>{account.firstName}</strong>
                      <span>@{account.username}</span>
                    </span>
                    <button
                      type="button"
                      className="ghost-button"
                      disabled={openingBotId !== null}
                      onClick={() => handleOpenAccount(account)}
                    >
                      {openingBotId === account.botId ? 'Checking…' : 'Open'}
                    </button>
                    <button
                      type="button"
                      className="icon-button icon-button-compact"
                      onClick={() => onRemoveAccount(account.botId)}
                      aria-label={`Remove ${account.firstName} from saved bots`}
                      title="Remove from saved bots"
                    >
                      <CloseIcon size={14} />
                    </button>
                  </li>
                ))}
              </ul>
            </div>
          )}
        </section>

        <p className="login-footnote">No backend. The token stays in this browser.</p>
      </main>
    </div>
  );
}
