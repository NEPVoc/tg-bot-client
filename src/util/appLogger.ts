export type DesktopBridge = {
  isDesktop: boolean;
  platform: string;
  log?: (level: string, message: string, meta?: unknown) => void;
  getInfo?: () => Promise<{
    isPortable: boolean;
    mode: string;
    dataDir: string;
    logDir: string;
    exeDir: string;
    version: string;
  }>;
  onFlushRequest?: (handler: () => void) => void;
  flushDone?: () => void;
};

export function getDesktopBridge(): DesktopBridge | undefined {
  if (typeof window === 'undefined') return undefined;
  return (window as unknown as { tgBotClient?: DesktopBridge }).tgBotClient;
}

export function logAppEvent(level: 'info' | 'warn' | 'error', message: string, meta?: unknown) {
  const bridge = getDesktopBridge();
  if (!bridge?.log) return;
  try {
    bridge.log(level, message, meta);
  } catch {
    // Logging must not affect app behavior
  }
}

let isErrorLoggingInitialized = false;

export function initAppLogging() {
  if (isErrorLoggingInitialized || typeof window === 'undefined') return;
  isErrorLoggingInitialized = true;

  window.addEventListener('error', (event) => {
    logAppEvent('error', `Window error: ${event.message || 'unknown'}`, {
      source: event.filename,
      line: event.lineno,
      column: event.colno,
    });
  });
  window.addEventListener('unhandledrejection', (event) => {
    const reason = event.reason;
    logAppEvent('error', 'Unhandled rejection in renderer', {
      message: reason instanceof Error ? reason.message : String(reason),
      stack: reason instanceof Error ? reason.stack : undefined,
    });
  });

  const bridge = getDesktopBridge();
  if (bridge?.getInfo) {
    void bridge.getInfo().then((info) => {
      logAppEvent('info', 'Renderer started', {
        mode: info.mode,
        isPortable: info.isPortable,
        version: info.version,
        dataDir: info.dataDir,
      });
    }).catch(() => undefined);
  }
}
