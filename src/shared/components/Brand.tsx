import { SendIcon } from './Icons';

export function Brand({ compact = false }: { compact?: boolean }) {
  return (
    <span className="brand">
      <span className="brand-mark">
        <SendIcon size={13} />
      </span>
      {!compact && <span>TG Bot Client</span>}
    </span>
  );
}
