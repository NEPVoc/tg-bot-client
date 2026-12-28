import { getAvatarTone, getInitials } from '../lib/avatar';

interface AvatarProps {
  name: string;
  photoUrl?: string | null;
  size?: 'small' | 'medium' | 'large';
}

export function Avatar({ name, photoUrl, size = 'medium' }: AvatarProps) {
  if (photoUrl) {
    return <img className={`avatar avatar-${size}`} src={photoUrl} alt="" />;
  }
  const tone = getAvatarTone(name);
  return (
    <span className={`avatar avatar-${size} avatar-tone-${tone}`} aria-hidden="true">
      {getInitials(name)}
    </span>
  );
}
