import type {
  TelegramAnimation,
  TelegramAudio,
  TelegramContact,
  TelegramDocument,
  TelegramLocation,
  TelegramPhotoSize,
  TelegramSticker,
  TelegramVideo,
  TelegramVoice,
} from '../api/types';
import type { TelegramBotApi } from '../api/telegram';
import { FileIcon, MapPinIcon, PhoneIcon } from '../../shared/components/Icons';
import { formatBytes, formatDuration } from '../../shared/lib/format';
import { useTelegramFileUrl } from './useTelegramFileUrl';

export function PhotoMessage({ api, photo }: { api: TelegramBotApi; photo: TelegramPhotoSize[] }) {
  const largest = photo[photo.length - 1];
  const { url, failed } = useTelegramFileUrl(api, largest?.file_id);
  if (url) {
    return (
      <div className="media-block">
        <a className="photo-attachment" href={url} target="_blank" rel="noreferrer noopener" title="Open photo">
          <img src={url} alt="Photo" loading="lazy" />
        </a>
      </div>
    );
  }
  return (
    <div className="media-block">
      <div className="photo-placeholder" aria-label={failed ? 'Photo unavailable' : 'Loading photo'}>
        {failed ? 'Photo unavailable' : 'Loading photo…'}
      </div>
    </div>
  );
}

export function LocalPhotoPreview({ src, alt }: { src: string; alt: string }) {
  return (
    <div className="media-block">
      <div className="photo-attachment">
        <img src={src} alt={alt} />
      </div>
    </div>
  );
}

export function StickerMessage({ api, sticker }: { api: TelegramBotApi; sticker: TelegramSticker }) {
  const playableAsImage = !sticker.is_animated && !sticker.is_video;
  const { url, failed } = useTelegramFileUrl(api, playableAsImage ? sticker.file_id : undefined);

  if (!playableAsImage) {
    return (
      <div className="sticker-fallback">
        <span className="sticker-emoji">{sticker.emoji ?? '✦'}</span>
        <span className="sticker-note">{sticker.is_video ? 'Video sticker' : 'Animated sticker'}</span>
      </div>
    );
  }
  if (url) {
    return <img className="sticker-image" src={url} alt={sticker.emoji ?? 'Sticker'} loading="lazy" />;
  }
  return (
    <div className="sticker-fallback">
      <span className="sticker-emoji">{sticker.emoji ?? '✦'}</span>
      <span className="sticker-note">{failed ? 'Sticker unavailable' : 'Loading sticker…'}</span>
    </div>
  );
}

export function DocumentMessage({ api, document }: { api: TelegramBotApi; document: TelegramDocument }) {
  const { url, failed } = useTelegramFileUrl(api, document.file_id);
  const name = document.file_name || document.mime_type || 'File';
  const meta = formatBytes(document.file_size) || (failed ? 'Unavailable' : 'Loading…');
  const content = (
    <>
      <span className="doc-icon">
        <FileIcon size={16} />
      </span>
      <span className="doc-info">
        <span className="doc-name">{name}</span>
        <span className="doc-size">{meta}</span>
      </span>
    </>
  );
  if (url) {
    return (
      <a className="document-card" href={url} target="_blank" rel="noreferrer noopener" title="Open file">
        {content}
      </a>
    );
  }
  return (
    <div className="document-card is-static" title={failed ? 'File unavailable' : 'Loading file'}>
      {content}
    </div>
  );
}

export function LocalDocumentPreview({ fileName, note }: { fileName: string; note: string }) {
  return (
    <div className="document-card is-static">
      <span className="doc-icon">
        <FileIcon size={16} />
      </span>
      <span className="doc-info">
        <span className="doc-name">{fileName}</span>
        <span className="doc-size">{note}</span>
      </span>
    </div>
  );
}

export function VoiceMessage({ api, voice }: { api: TelegramBotApi; voice: TelegramVoice }) {
  const { url, failed } = useTelegramFileUrl(api, voice.file_id);
  return (
    <div className="voice-attachment">
      {url ? (
        <audio controls preload="none" src={url} />
      ) : (
        <span className="media-note">{failed ? 'Voice message unavailable' : 'Loading voice message…'}</span>
      )}
      <span className="voice-duration">{formatDuration(voice.duration)}</span>
    </div>
  );
}

export function AudioMessage({ api, audio }: { api: TelegramBotApi; audio: TelegramAudio }) {
  const { url, failed } = useTelegramFileUrl(api, audio.file_id);
  const title = [audio.performer, audio.title].filter(Boolean).join(' — ') || audio.file_name || 'Audio';
  return (
    <div className="audio-attachment">
      <span className="audio-title">{title}</span>
      {url ? (
        <audio controls preload="none" src={url} />
      ) : (
        <span className="media-note">{failed ? 'Audio unavailable' : 'Loading audio…'}</span>
      )}
    </div>
  );
}

export function VideoMessage({
  api,
  video,
  label,
}: {
  api: TelegramBotApi;
  video: TelegramVideo | TelegramAnimation;
  label: string;
}) {
  const { url, failed } = useTelegramFileUrl(api, video.file_id);
  if (url) {
    return (
      <div className="media-block">
        <video className="video-attachment" controls playsInline preload="metadata" src={url} aria-label={label} />
      </div>
    );
  }
  return (
    <div className="media-block">
      <div className="photo-placeholder">{failed ? `${label} unavailable` : `Loading ${label.toLowerCase()}…`}</div>
    </div>
  );
}

export function LocationMessage({ location }: { location: TelegramLocation }) {
  const coordinates = `${location.latitude.toFixed(5)}, ${location.longitude.toFixed(5)}`;
  const href = `https://www.openstreetmap.org/?mlat=${location.latitude}&mlon=${location.longitude}#map=16/${location.latitude}/${location.longitude}`;
  return (
    <a className="location-card" href={href} target="_blank" rel="noreferrer noopener">
      <span className="doc-icon">
        <MapPinIcon size={16} />
      </span>
      <span className="doc-info">
        <span className="doc-name">{location.title || coordinates}</span>
        <span className="doc-size">{location.address || coordinates}</span>
      </span>
    </a>
  );
}

export function ContactMessage({ contact }: { contact: TelegramContact }) {
  const name = [contact.first_name, contact.last_name].filter(Boolean).join(' ');
  return (
    <a className="location-card" href={`tel:${contact.phone_number}`}>
      <span className="doc-icon">
        <PhoneIcon size={16} />
      </span>
      <span className="doc-info">
        <span className="doc-name">{name || contact.phone_number}</span>
        <span className="doc-size">{contact.phone_number}</span>
      </span>
    </a>
  );
}
