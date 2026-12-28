import { useCallback, useEffect, useRef, useState } from 'react';
import { describeApiError } from './features/api/errors';
import { TelegramBotApi } from './features/api/telegram';
import { LoginScreen } from './features/auth/LoginScreen';
import {
  clearLastAccountId,
  clearSavedAccounts,
  loadLastAccountId,
  loadSavedAccounts,
  removeSavedAccount,
  saveLastAccountId,
  saveSavedAccount,
  type SavedAccount,
} from './features/auth/accounts';
import type { BotSession } from './features/auth/session';
import { looksLikeBotToken, normalizeToken } from './features/auth/token';
import { Workspace } from './features/chats/Workspace';
import { clearDatabase } from './features/storage/db';
import { useTheme } from './features/theme/useTheme';
import { Brand } from './shared/components/Brand';

function sessionIdentity(botId: number, token: string): string {
  return `${botId}:${token.slice(-10)}`;
}

export default function App() {
  const theme = useTheme();
  const [accounts, setAccounts] = useState<SavedAccount[]>(() => loadSavedAccounts());
  const [session, setSession] = useState<BotSession | null>(null);
  const [notice, setNotice] = useState<string | null>(null);
  const [bootChecking, setBootChecking] = useState<boolean>(() => {
    const lastId = loadLastAccountId();
    if (lastId === null) {
      return false;
    }
    return loadSavedAccounts().some((account) => account.botId === lastId);
  });
  const bootStarted = useRef(false);

  // Resume the last remembered bot after a reload.
  useEffect(() => {
    if (bootStarted.current) {
      return;
    }
    bootStarted.current = true;
    if (!bootChecking) {
      return;
    }
    const lastId = loadLastAccountId();
    const account = accounts.find((item) => item.botId === lastId);
    if (!account) {
      setBootChecking(false);
      return;
    }
    (async () => {
      try {
        const api = new TelegramBotApi(account.token);
        const bot = await api.getMe();
        const refreshed: SavedAccount = { ...account, firstName: bot.first_name, username: bot.username };
        setAccounts(saveSavedAccount(refreshed));
        setSession({
          bot,
          token: account.token,
          account: refreshed,
          remembered: true,
          identity: sessionIdentity(bot.id, account.token),
        });
      } catch (error) {
        setNotice(`Could not sign in to @${account.username}: ${describeApiError(error)}`);
      } finally {
        setBootChecking(false);
      }
    })();
  }, [accounts, bootChecking]);

  const signIn = useCallback(async (rawToken: string, remember: boolean) => {
    const token = normalizeToken(rawToken);
    if (!looksLikeBotToken(token)) {
      throw new Error('That does not look like a bot token.');
    }
    const api = new TelegramBotApi(token);
    const bot = await api.getMe();
    const account: SavedAccount = {
      botId: bot.id,
      token,
      firstName: bot.first_name,
      username: bot.username,
      addedAt: Date.now(),
    };
    if (remember) {
      setAccounts(saveSavedAccount(account));
      saveLastAccountId(bot.id);
    } else if (loadLastAccountId() === bot.id) {
      clearLastAccountId();
    }
    setNotice(null);
    setSession({
      bot,
      token,
      account,
      remembered: remember,
      identity: sessionIdentity(bot.id, token),
    });
  }, []);

  const openAccount = useCallback(async (account: SavedAccount) => {
    const api = new TelegramBotApi(account.token);
    const bot = await api.getMe();
    const refreshed: SavedAccount = { ...account, firstName: bot.first_name, username: bot.username };
    setAccounts(saveSavedAccount(refreshed));
    saveLastAccountId(bot.id);
    setNotice(null);
    setSession({
      bot,
      token: account.token,
      account: refreshed,
      remembered: true,
      identity: sessionIdentity(bot.id, account.token),
    });
  }, []);

  const removeAccount = useCallback((botId: number) => {
    setAccounts(removeSavedAccount(botId));
  }, []);

  const signOut = useCallback(() => {
    clearLastAccountId();
    setSession(null);
  }, []);

  const forgetAccount = useCallback((botId: number) => {
    setAccounts(removeSavedAccount(botId));
    setSession((current) => (current?.bot.id === botId ? null : current));
  }, []);

  const clearAllLocalData = useCallback(async () => {
    await clearDatabase();
    clearSavedAccounts();
    setAccounts([]);
    setSession(null);
  }, []);

  if (!session && bootChecking) {
    return (
      <div className="boot-screen" role="status">
        <Brand />
        <p>Signing in…</p>
      </div>
    );
  }

  if (!session) {
    return (
      <LoginScreen
        accounts={accounts}
        notice={notice}
        resolvedTheme={theme.resolved}
        onToggleTheme={theme.toggleTheme}
        onSignIn={signIn}
        onOpenAccount={openAccount}
        onRemoveAccount={removeAccount}
      />
    );
  }

  return (
    <Workspace
      key={session.identity}
      session={session}
      accounts={accounts}
      resolvedTheme={theme.resolved}
      themePreference={theme.preference}
      onThemeChange={theme.setPreference}
      onToggleTheme={theme.toggleTheme}
      onSwitchAccount={openAccount}
      onSignOut={signOut}
      onForgetAccount={forgetAccount}
      onClearLocalData={clearAllLocalData}
    />
  );
}
