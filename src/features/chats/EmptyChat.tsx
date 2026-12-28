import { ChatIcon, PlusIcon } from '../../shared/components/Icons';

export function EmptyChat({ onOpenById }: { onOpenById: () => void }) {
  return (
    <div className="empty-chat">
      <ChatIcon size={40} className="empty-chat-icon" />
      <h2>Select a chat</h2>
      <p>Pick a conversation on the left, or open one directly with its chat ID or public username.</p>
      <button type="button" className="ghost-button" onClick={onOpenById}>
        <PlusIcon size={14} /> Open by chat ID
      </button>
    </div>
  );
}
