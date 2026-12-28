import { useCallback, useEffect, useRef, useState } from 'react';
import { describeApiError } from '../api/errors';
import type { SavedAccount } from '../auth/accounts';
import type { BotSession } from '../auth/session';
import { describeConnection } from '../polling/status';
import { SettingsModal } from '../settings/SettingsModal';
import { downloadBackup } from '../storage/backup';
import type { ThemePreference, ResolvedTheme } from '../theme/useTheme';
import { ChatPane } from './ChatPane';
import { ConnectionNotice } from './ConnectionNotice';
import { EmptyChat } from './EmptyChat';
import { OpenChatDialog } from './OpenChatDialog';
import { Sidebar } from './Sidebar';
import { useWorkspace } from './useWorkspace';
import './chats.css';

interface WorkspaceProps {
  session: BotSession;
  accounts: SavedAccount[];
  resolvedTheme: ResolvedTheme;
  themePreference: ThemePreference;
  onThemeChange: (preference: ThemePreference) => void;
  onToggleTheme: () => void;
  onSwitchAccount: (account: SavedAccount) => Promise<void>;
  onSignOut: () => void;
  onForgetAccount: (botId: number) => void;
  onClearLocalData: () => Promise<void>;
}

export function Workspace({
  session,
  accounts,
  resolvedTheme,
  themePreference,
  onThemeChange,
  onToggleTheme,
  onSwitchAccount,
  onSignOut,
  onForgetAccount,
  onClearLocalData,
}: WorkspaceProps) {
  const workspace = useWorkspace(session);
  const [mobileView, setMobileView] = useState<'list' | 'chat'>('list');
  const [openChatDialog, setOpenChatDialog] = useState(false);
  const [settingsOpen, setSettingsOpen] = useState(false);
  const [toast, setToast] = useState<string | null>(null);
  const toastTimer = useRef<ReturnType<typeof setTimeout> | null>(null);
  const [webhookBusy, setWebhookBusy] = useState(false);
  const [webhookError, setWebhookError] = useState<string | null>(null);

  const showToast = useCallback((message: string) => {
    setToast(message);
    if (toastTimer.current) {
      clearTimeout(toastTimer.current);
    }
    toastTimer.current = setTimeout(() => setToast(null), 2800);
  }, []);

  useEffect(() => {
    return () => {
      if (toastTimer.current) {
        clearTimeout(toastTimer.current);
      }
    };
  }, []);

  const handleSelectChat = (chatKey: string) => {
    workspace.selectChat(chatKey);
    setMobileView('chat');
  };

  const handleOpenChatByAddress = async (address: string) => {
    await workspace.openChatByAddress(address);
    setMobileView('chat');
  };

  const handleCopyChatId = async () => {
    if (!workspace.activeChat) {
      return;
    }
    try {
      await navigator.clipboard.writeText(String(workspace.activeChat.id));
      showToast('Chat ID copied');
    } catch {
      showToast('Could not copy the chat ID.');
    }
  };

  const handleDeleteWebhook = async () => {
    setWebhookBusy(true);
    setWebhookError(null);
    try {
      await workspace.deleteWebhook();
      showToast('Webhook removed — long polling started');
    } catch (error) {
      setWebhookError(describeApiError(error));
    } finally {
      setWebhookBusy(false);
    }
  };

  const handleRecheckWebhook = async () => {
    setWebhookBusy(true);
    setWebhookError(null);
    try {
      await workspace.recheckWebhook();
    } catch (error) {
      showToast(describeApiError(error));
    } finally {
      setWebhookBusy(false);
    }
  };

  const handleSwitchAccount = async (account: SavedAccount) => {
    try {
      await onSwitchAccount(account);
    } catch (error) {
      showToast(describeApiError(error));
    }
  };

  const handleExport = async () => {
    const backup = await workspace.exportBackup();
    downloadBackup(backup);
    return { chats: backup.chats.length, messages: backup.messages.length };
  };

  const webhookActive = Boolean(workspace.webhook?.url);
  const connection = describeConnection(workspace.polling, {
    webhookActive,
    hydrated: workspace.hydrated,
  });
  const activeChat = workspace.activeChat;
  const activeChatKey = activeChat?.key ?? null;

  return (
    <div className="app-shell" data-mobile-view={mobileView}>
      <Sidebar
        bot={session.bot}
        botPhotoUrl={workspace.botPhotoUrl}
        chats={workspace.state.chats}
        activeChatKey={activeChatKey}
        connection={connection}
        accounts={accounts}
        resolvedTheme={resolvedTheme}
        onSelectChat={handleSelectChat}
        onOpenChatModal={() => setOpenChatDialog(true)}
        onOpenSettings={() => setSettingsOpen(true)}
        onToggleTheme={onToggleTheme}
        onSwitchAccount={handleSwitchAccount}
        onAddBot={onSignOut}
        onSignOut={onSignOut}
      />

      <main className="main-pane">
        <ConnectionNotice
          webhook={workspace.webhook}
          dismissed={workspace.webhookDismissed}
          conflict={workspace.polling.status === 'conflict' && !webhookActive}
          busy={webhookBusy}
          error={webhookError}
          onDeleteWebhook={handleDeleteWebhook}
          onDismiss={workspace.dismissWebhook}
          onReview={workspace.reviewWebhook}
          onRecheck={handleRecheckWebhook}
        />

        {activeChat ? (
          <ChatPane
            key={activeChat.key}
            api={workspace.api}
            chat={activeChat}
            messages={workspace.activeMessages}
            draft={workspace.state.drafts[activeChat.key] ?? ''}
            connection={connection}
            onDraftChange={(text) => workspace.setDraft(activeChat.key, text)}
            onSendText={(text, replyToMessageId) => {
              void workspace.sendText(activeChat.key, text, replyToMessageId);
            }}
            onSendMedia={(file, kind, caption, replyToMessageId) => {
              void workspace.sendMedia(activeChat.key, file, kind, caption, replyToMessageId);
            }}
            onEditMessage={workspace.editMessage}
            onDeleteMessage={workspace.deleteMessage}
            onBack={() => setMobileView('list')}
            onCopyChatId={handleCopyChatId}
            onToast={showToast}
          />
        ) : (
          <EmptyChat onOpenById={() => setOpenChatDialog(true)} />
        )}
      </main>

      {openChatDialog && (
        <OpenChatDialog onClose={() => setOpenChatDialog(false)} onSubmit={handleOpenChatByAddress} />
      )}

      {settingsOpen && (
        <SettingsModal
          bot={session.bot}
          accountsCount={accounts.length}
          themePreference={themePreference}
          onThemeChange={onThemeChange}
          webhook={workspace.webhook}
          onDeleteWebhook={workspace.deleteWebhook}
          onRecheckWebhook={workspace.recheckWebhook}
          chatCount={workspace.state.chats.length}
          messageCount={workspace.messageCount}
          storageError={workspace.storageError}
          onExport={handleExport}
          onImport={workspace.importBackup}
          onSignOut={onSignOut}
          onForgetBot={() => onForgetAccount(session.bot.id)}
          onClearAllData={onClearLocalData}
          onClose={() => setSettingsOpen(false)}
          onToast={showToast}
        />
      )}

      {toast && (
        <div className="toast" role="status">
          {toast}
        </div>
      )}
    </div>
  );
}
