import { useEffect, useState } from 'react';
import type { BotInfo } from '../api/types';
import type { SavedAccount } from '../auth/accounts';
import type { ResolvedTheme } from '../theme/useTheme';
import type { ConnectionDescriptor } from '../polling/status';
import { Avatar } from '../../shared/components/Avatar';
import { Brand } from '../../shared/components/Brand';
import {
  CheckIcon,
  ChevronDownIcon,
  MoonIcon,
  PlusIcon,
  SearchIcon,
  SettingsIcon,
  SunIcon,
} from '../../shared/components/Icons';
import { formatChatListTime, formatChatType } from '../../shared/lib/format';
import type { ChatRecord } from './types';

interface SidebarProps {
  bot: BotInfo;
  botPhotoUrl: string | null;
  chats: ChatRecord[];
  activeChatKey: string | null;
  connection: ConnectionDescriptor;
  accounts: SavedAccount[];
  resolvedTheme: ResolvedTheme;
  onSelectChat: (chatKey: string) => void;
  onOpenChatModal: () => void;
  onOpenSettings: () => void;
  onToggleTheme: () => void;
  onSwitchAccount: (account: SavedAccount) => Promise<void>;
  onAddBot: () => void;
  onSignOut: () => void;
}

export function Sidebar({
  bot,
  botPhotoUrl,
  chats,
  activeChatKey,
  connection,
  accounts,
  resolvedTheme,
  onSelectChat,
  onOpenChatModal,
  onOpenSettings,
  onToggleTheme,
  onSwitchAccount,
  onAddBot,
  onSignOut,
}: SidebarProps) {
  const [search, setSearch] = useState('');
  const [menuOpen, setMenuOpen] = useState(false);
  const [switchingId, setSwitchingId] = useState<number | null>(null);

  useEffect(() => {
    if (!menuOpen) {
      return;
    }
    const onKeyDown = (event: KeyboardEvent) => {
      if (event.key === 'Escape') {
        setMenuOpen(false);
      }
    };
    document.addEventListener('keydown', onKeyDown);
    return () => document.removeEventListener('keydown', onKeyDown);
  }, [menuOpen]);

  const query = search.trim().toLowerCase();
  const visibleChats = query
    ? chats.filter(
        (chat) =>
          chat.title.toLowerCase().includes(query) ||
          (chat.username ?? '').toLowerCase().includes(query) ||
          chat.lastPreview.toLowerCase().includes(query) ||
          String(chat.id).includes(query),
      )
    : chats;

  const handleSwitch = async (account: SavedAccount) => {
    if (switchingId !== null || account.botId === bot.id) {
      setMenuOpen(false);
      return;
    }
    setSwitchingId(account.botId);
    try {
      await onSwitchAccount(account);
    } finally {
      setSwitchingId(null);
      setMenuOpen(false);
    }
  };

  return (
    <aside className="sidebar">
      <div className="sidebar-top">
        <Brand />
        <div className="sidebar-top-actions">
          <button
            type="button"
            className="icon-button"
            onClick={onToggleTheme}
            aria-label={resolvedTheme === 'dark' ? 'Switch to light theme' : 'Switch to dark theme'}
            title={resolvedTheme === 'dark' ? 'Switch to light theme' : 'Switch to dark theme'}
          >
            {resolvedTheme === 'dark' ? <SunIcon /> : <MoonIcon />}
          </button>
          <button
            type="button"
            className="icon-button"
            onClick={onOpenSettings}
            aria-label="Open settings"
            title="Settings"
          >
            <SettingsIcon />
          </button>
        </div>
      </div>

      <div className="sidebar-search">
        <div className="search-field">
          <SearchIcon size={15} className="search-field-icon" />
          <input
            type="search"
            className="search-input"
            value={search}
            onChange={(event) => setSearch(event.target.value)}
            placeholder="Search chats"
            aria-label="Search chats"
          />
        </div>
        <button
          type="button"
          className="new-chat-button"
          onClick={onOpenChatModal}
          aria-label="Open chat by ID"
          title="Open chat by ID"
        >
          <PlusIcon size={17} />
        </button>
      </div>

      <nav className="chat-list" aria-label="Chats">
        {visibleChats.length === 0 ? (
          <div className="chat-list-empty">
            {chats.length === 0 ? (
              <>
                <p>No chats yet.</p>
                <span>Messages show up here as the bot receives them, or open a chat by ID.</span>
              </>
            ) : (
              <p>No chats match “{search.trim()}”.</p>
            )}
          </div>
        ) : (
          visibleChats.map((chat) => (
            <button
              type="button"
              key={chat.key}
              className={`chat-item${chat.key === activeChatKey ? ' is-active' : ''}`}
              onClick={() => onSelectChat(chat.key)}
              aria-current={chat.key === activeChatKey ? 'true' : undefined}
            >
              <Avatar name={chat.title} size="medium" />
              <span className="chat-item-body">
                <span className="chat-item-top">
                  <span className="chat-item-title">{chat.title}</span>
                  <span className="chat-item-type">{formatChatType(chat.type)}</span>
                  <span className="chat-item-time">
                    {chat.lastMessageAt ? formatChatListTime(chat.lastMessageAt) : ''}
                  </span>
                </span>
                <span className="chat-item-bottom">
                  <span className="chat-item-preview">{chat.lastPreview || 'No messages yet'}</span>
                  {chat.unread > 0 && (
                    <span className="unread-badge" aria-label={`${chat.unread} unread`}>
                      {chat.unread > 99 ? '99+' : chat.unread}
                    </span>
                  )}
                </span>
              </span>
            </button>
          ))
        )}
      </nav>

      <footer className="sidebar-footer">
        {menuOpen && (
          <div className="menu-backdrop" onClick={() => setMenuOpen(false)} aria-hidden="true" />
        )}
        <button
          type="button"
          className="bot-identity"
          onClick={() => setMenuOpen((open) => !open)}
          aria-haspopup="menu"
          aria-expanded={menuOpen}
        >
          <Avatar name={bot.first_name} photoUrl={botPhotoUrl} size="medium" />
          <span className="bot-identity-text">
            <strong>{bot.first_name}</strong>
            <span className="bot-identity-handle">@{bot.username}</span>
            <span className="bot-identity-status" title={connection.detail}>
              <span className={`status-dot status-dot-${connection.tone}`} />
              {connection.label}
            </span>
          </span>
          <ChevronDownIcon size={15} className="bot-identity-chevron" />
        </button>

        {menuOpen && (
          <div className="account-menu" role="menu">
            <div className="account-menu-heading">Bots</div>
            {accounts.map((account) => (
              <button
                type="button"
                key={account.botId}
                role="menuitem"
                className="account-menu-item"
                disabled={switchingId !== null}
                onClick={() => handleSwitch(account)}
              >
                <Avatar name={account.firstName} size="small" />
                <span className="account-menu-item-text">
                  <strong>{account.firstName}</strong>
                  <span>@{account.username}</span>
                </span>
                {account.botId === bot.id && <CheckIcon size={15} />}
                {switchingId === account.botId && <span className="menu-busy">…</span>}
              </button>
            ))}
            <div className="account-menu-divider" />
            <button
              type="button"
              role="menuitem"
              className="account-menu-action"
              onClick={() => {
                setMenuOpen(false);
                onAddBot();
              }}
            >
              <PlusIcon size={15} /> Add another bot
            </button>
            <button
              type="button"
              role="menuitem"
              className="account-menu-action"
              onClick={() => {
                setMenuOpen(false);
                onSignOut();
              }}
            >
              Sign out
            </button>
          </div>
        )}
      </footer>
    </aside>
  );
}
