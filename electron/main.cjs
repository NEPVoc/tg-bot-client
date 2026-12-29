'use strict';

const fs = require('node:fs');
const http = require('node:http');
const path = require('node:path');

const APP_TITLE = 'TG Bot Client';
const APP_ID = 'com.nepvoc.tgbotclient';
const LOOPBACK = '127.0.0.1';
// A fixed loopback port keeps the page origin (and with it localStorage / IndexedDB) stable
// across restarts. Falls back to a saved or ephemeral port only when it is taken.
const DEFAULT_PORT = 47820;
const WINDOW_BACKGROUND = '#181818';
const LOG_FILE_NAME = 'log.txt';
const LOG_MAX_BYTES = 2 * 1024 * 1024;
const LOG_MAX_FILES = 3;
const LEGACY_USER_DATA_NAME = 'TG-Bot-Client';

const MIME_TYPES = {
  '.html': 'text/html; charset=utf-8',
  '.htm': 'text/html; charset=utf-8',
  '.js': 'text/javascript; charset=utf-8',
  '.mjs': 'text/javascript; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.json': 'application/json; charset=utf-8',
  '.map': 'application/json; charset=utf-8',
  '.webmanifest': 'application/manifest+json; charset=utf-8',
  '.svg': 'image/svg+xml',
  '.png': 'image/png',
  '.jpg': 'image/jpeg',
  '.jpeg': 'image/jpeg',
  '.gif': 'image/gif',
  '.webp': 'image/webp',
  '.avif': 'image/avif',
  '.ico': 'image/x-icon',
  '.woff': 'font/woff',
  '.woff2': 'font/woff2',
  '.ttf': 'font/ttf',
  '.otf': 'font/otf',
  '.wasm': 'application/wasm',
  '.mp3': 'audio/mpeg',
  '.wav': 'audio/wav',
  '.ogg': 'audio/ogg',
  '.mp4': 'video/mp4',
  '.txt': 'text/plain; charset=utf-8',
  '.xml': 'application/xml; charset=utf-8',
};

function statFile(filePath) {
  try {
    return fs.statSync(filePath);
  } catch {
    return null;
  }
}

function resolveRequestFile(root, pathname) {
  let decoded;
  try {
    decoded = decodeURIComponent(pathname);
  } catch {
    return null;
  }
  if (decoded.includes('\0')) return null;

  const relative = path.posix.normalize(`/${decoded}`).replace(/^\/+/, '');
  const fullPath = path.resolve(root, relative);
  if (fullPath !== root && !fullPath.startsWith(root + path.sep)) return null;
  return fullPath;
}

function sendText(res, status, body, method, extraHeaders) {
  res.writeHead(status, {
    'Content-Type': 'text/plain; charset=utf-8',
    'Content-Length': Buffer.byteLength(body),
    ...extraHeaders,
  });
  if (method === 'HEAD') res.end();
  else res.end(body);
}

function createStaticServer(rootDir) {
  const root = path.resolve(rootDir);
  const indexPath = path.join(root, 'index.html');
  // The SPA shell is requested on every navigation; keep it in memory instead of re-reading app.asar.
  let indexBody = null;
  const readIndex = () => {
    if (!indexBody) indexBody = fs.readFileSync(indexPath);
    return indexBody;
  };

  return http.createServer((req, res) => {
    const method = req.method || 'GET';
    if (method !== 'GET' && method !== 'HEAD') {
      sendText(res, 405, 'Method Not Allowed', method, { Allow: 'GET, HEAD' });
      return;
    }

    let url;
    try {
      url = new URL(req.url || '/', `http://${LOOPBACK}`);
    } catch {
      sendText(res, 400, 'Bad Request', method);
      return;
    }

    let filePath = resolveRequestFile(root, url.pathname);
    if (!filePath) {
      sendText(res, 400, 'Bad Request', method);
      return;
    }

    let stat = statFile(filePath);
    if (stat && stat.isDirectory()) {
      filePath = path.join(filePath, 'index.html');
      stat = statFile(filePath);
    }

    if (!stat) {
      // Single-page app fallback: routes without a file extension (or HTML requests) get index.html.
      const wantsHtml = (req.headers.accept || '').includes('text/html') || path.extname(url.pathname) === '';
      if (wantsHtml) {
        filePath = indexPath;
        stat = statFile(filePath);
      }
    }

    if (!stat || !stat.isFile()) {
      sendText(res, 404, 'Not Found', method);
      return;
    }

    const ext = path.extname(filePath).toLowerCase();
    const isIndex = filePath === indexPath;
    const headers = {
      'Content-Type': MIME_TYPES[ext] || 'application/octet-stream',
      'Accept-Ranges': 'bytes',
      'X-Content-Type-Options': 'nosniff',
      'Service-Worker-Allowed': '/',
      'Cache-Control': isIndex
        ? 'no-cache'
        : (url.pathname.startsWith('/assets/') ? 'public, max-age=31536000, immutable' : 'no-cache'),
    };

    if (stat.size === 0) {
      res.writeHead(200, headers);
      res.end();
      return;
    }

    // Serve the cached SPA shell straight from memory (plain requests only, ranges stream below).
    if (isIndex && !req.headers.range) {
      let body;
      try {
        body = readIndex();
      } catch {
        sendText(res, 500, 'Internal Server Error', method);
        return;
      }
      headers['Content-Length'] = body.length;
      res.writeHead(200, headers);
      if (method === 'HEAD') res.end();
      else res.end(body);
      return;
    }

    let start = 0;
    let end = stat.size - 1;
    let status = 200;

    const rangeHeader = req.headers.range;
    if (rangeHeader) {
      const match = /^bytes=(\d*)-(\d*)$/.exec(rangeHeader.trim());
      if (!match || (match[1] === '' && match[2] === '')) {
        sendText(res, 416, 'Range Not Satisfiable', method, { 'Content-Range': `bytes */${stat.size}` });
        return;
      }
      if (match[1] === '') {
        const suffixLength = Number(match[2]);
        start = Math.max(stat.size - suffixLength, 0);
      } else {
        start = Number(match[1]);
        if (match[2] !== '') end = Math.min(Number(match[2]), stat.size - 1);
      }
      if (!Number.isFinite(start) || !Number.isFinite(end) || start > end || start >= stat.size) {
        sendText(res, 416, 'Range Not Satisfiable', method, { 'Content-Range': `bytes */${stat.size}` });
        return;
      }
      status = 206;
      headers['Content-Range'] = `bytes ${start}-${end}/${stat.size}`;
    }

    headers['Content-Length'] = end - start + 1;
    res.writeHead(status, headers);

    if (method === 'HEAD') {
      res.end();
      return;
    }

    const stream = fs.createReadStream(filePath, { start, end });
    stream.on('error', () => res.destroy());
    stream.pipe(res);
  });
}

function listen(server, port) {
  return new Promise((resolve, reject) => {
    const onError = (error) => {
      cleanup();
      reject(error);
    };
    const onListening = () => {
      cleanup();
      resolve(server.address().port);
    };
    const cleanup = () => {
      server.off('error', onError);
      server.off('listening', onListening);
    };
    server.once('error', onError);
    server.once('listening', onListening);
    server.listen({ host: LOOPBACK, port });
  });
}

async function startStaticServer(webRoot, userDataDir) {
  const server = createStaticServer(webRoot);
  const portFile = path.join(userDataDir, 'server-port.txt');

  let savedPort = 0;
  try {
    savedPort = Number.parseInt(fs.readFileSync(portFile, 'utf8').trim(), 10);
  } catch {
    // First run: no saved port yet.
  }

  const candidates = [];
  if (Number.isInteger(savedPort) && savedPort >= 1024 && savedPort <= 65535) candidates.push(savedPort);
  if (!candidates.includes(DEFAULT_PORT)) candidates.push(DEFAULT_PORT);

  let port = 0;
  for (const candidate of candidates) {
    try {
      port = await listen(server, candidate);
      break;
    } catch (error) {
      if (error && (error.code === 'EADDRINUSE' || error.code === 'EACCES')) continue;
      throw error;
    }
  }
  if (!port) port = await listen(server, 0);

  try {
    fs.mkdirSync(userDataDir, { recursive: true });
    fs.writeFileSync(portFile, `${port}\n`, 'utf8');
  } catch {
    // Port persistence is best-effort; the app still runs on the current port.
  }

  return { server, port, origin: `http://${LOOPBACK}:${port}` };
}

function resolveWebRoot(app) {
  // Packaged builds keep the web bundle inside resources/app.asar (app.asar/web). Electron's
  // patched fs treats the archive as a directory, so the static server reads straight from it
  // without unpacking ~11,000 loose files to disk first.
  if (app && app.isPackaged) {
    const appRoot = typeof app.getAppPath === 'function' ? app.getAppPath() : __dirname;
    return path.join(appRoot, 'web');
  }
  const stagedDist = path.join(__dirname, 'dist');
  if (fs.existsSync(path.join(stagedDist, 'index.html'))) return stagedDist;
  return path.join(__dirname, '..', 'dist');
}

// AyuGram-style portable layout:
//   <root>/TG-Bot-Client.exe   small native launcher (sets the env vars below)
//   <root>/modules/            Electron runtime; TG-Bot-Client-Core.exe runs from here
//   <root>/tdata/              userData (IndexedDB / localStorage sessions)
//   <root>/log.txt             token-redacted runtime log
function resolveLaunchPaths({ isPackaged, execPath, appDataDir, env = process.env, resourcesPath }) {
  const envDataDir = env.TG_BOT_DATA_DIR && env.TG_BOT_DATA_DIR.trim()
    ? path.resolve(env.TG_BOT_DATA_DIR)
    : undefined;
  const envLogFile = env.TG_BOT_LOG_FILE && env.TG_BOT_LOG_FILE.trim()
    ? path.resolve(env.TG_BOT_LOG_FILE)
    : undefined;

  if (!isPackaged || !execPath) {
    const root = path.join(__dirname, '..');
    return {
      isPortable: false,
      mode: 'development',
      exeDir: root,
      rootDir: root,
      dataDir: envDataDir,
      logFile: envLogFile,
    };
  }

  const exeDir = path.dirname(execPath);
  // Launched through the root launcher: exeDir is <root>/modules; launched directly: exeDir is <root>
  const isModulesDir = path.basename(exeDir).toLowerCase() === 'modules';
  const rootDir = isModulesDir ? path.dirname(exeDir) : exeDir;
  const dataDir = envDataDir || path.join(rootDir, 'tdata');
  const logFile = envLogFile || path.join(rootDir, LOG_FILE_NAME);

  return {
    isPortable: true,
    mode: env.TG_BOT_PORTABLE === '1' ? 'portable-launcher' : 'portable',
    exeDir,
    rootDir,
    dataDir,
    logFile,
    logDir: path.dirname(logFile),
  };
}

function migrateLegacyUserData(appDataDir, rootDir, dataDir, log) {
  if (!dataDir) return;
  const legacyDirs = [];
  if (rootDir) legacyDirs.push(path.join(rootDir, 'data'));
  if (appDataDir) {
    legacyDirs.push(path.join(appDataDir, APP_TITLE));
    legacyDirs.push(path.join(appDataDir, LEGACY_USER_DATA_NAME));
  }
  try {
    if (fs.existsSync(dataDir) && fs.readdirSync(dataDir).length > 0) return;
    for (const legacyDir of legacyDirs) {
      if (path.resolve(legacyDir) === path.resolve(dataDir)) continue;
      if (!fs.existsSync(legacyDir) || !fs.statSync(legacyDir).isDirectory()) continue;
      fs.mkdirSync(dataDir, { recursive: true });
      fs.cpSync(legacyDir, dataDir, { recursive: true, force: false, errorOnExist: false });
      log?.('info', 'Migrated user data from the legacy folder', { legacyDir, dataDir });
      return;
    }
  } catch (error) {
    log?.('warn', 'Could not migrate legacy user data', { message: error.message });
  }
}

function redactSecrets(input) {
  let text = String(input ?? '');
  // Bot tokens look like 123456789:AAH...
  text = text.replace(/\b\d{5,}:[A-Za-z0-9_-]{25,}\b/g, '[REDACTED_BOT_TOKEN]');
  // Secret-named fields in text or JSON
  text = text.replace(
    /((?:^|[\s,{(])["']?(?:token|api_?hash|api_?id|password|passcode|auth_?key|session)[^:=]{0,20}["']?\s*[:=]\s*)(?:"[^"]*"|'[^']*'|[^\s,;}\]]+)/gi,
    '$1[REDACTED]',
  );
  return text;
}

function createLogger(logFile) {
  const filePath = logFile;

  function ensureDir() {
    if (!filePath) return false;
    try {
      fs.mkdirSync(path.dirname(filePath), { recursive: true });
      return true;
    } catch {
      return false;
    }
  }

  function rotateIfNeeded() {
    try {
      const stat = fs.statSync(filePath);
      if (stat.size < LOG_MAX_BYTES) return;
      for (let i = LOG_MAX_FILES; i >= 1; i -= 1) {
        const from = i === 1 ? filePath : `${filePath}.${i - 1}`;
        const to = `${filePath}.${i}`;
        if (fs.existsSync(from)) {
          if (i === LOG_MAX_FILES) fs.rmSync(to, { force: true });
          fs.renameSync(from, to);
        }
      }
    } catch {
      // A missing file needs no rotation
    }
  }

  function format(level, message, meta) {
    const safeLevel = String(level || 'info').toLowerCase().slice(0, 16);
    const safeMessage = redactSecrets(message).slice(0, 4000);
    let suffix = '';
    if (meta !== undefined) {
      try {
        const serialized = typeof meta === 'string' ? meta : JSON.stringify(meta);
        suffix = ` ${redactSecrets(serialized).slice(0, 4000)}`;
      } catch {
        suffix = ' [unserializable]';
      }
    }
    return `${new Date().toISOString()} [${safeLevel}] ${safeMessage}${suffix}\n`;
  }

  function log(level, message, meta) {
    const line = format(level, message, meta);
    if (!ensureDir()) return;
    try {
      rotateIfNeeded();
      fs.appendFileSync(filePath, line, 'utf8');
    } catch {
      // Logging must never break the app
    }
  }

  return {
    log,
    info: (message, meta) => log('info', message, meta),
    warn: (message, meta) => log('warn', message, meta),
    error: (message, meta) => log('error', message, meta),
    getPath: () => filePath,
    close: () => {},
  };
}

function registerPermissions(ses) {
  const allowed = new Set([
    'notifications',
    'fullscreen',
    'clipboard-read',
    'clipboard-sanitized-write',
    'media',
  ]);
  ses.setPermissionRequestHandler((_webContents, permission, callback) => {
    callback(allowed.has(permission));
  });
  ses.setPermissionCheckHandler((_webContents, permission) => allowed.has(permission));
}

function createMainWindow(electron, origin, appInfo, logger) {
  const { BrowserWindow, Menu, app, shell, ipcMain } = electron;

  const win = new BrowserWindow({
    title: APP_TITLE,
    width: 1280,
    height: 820,
    minWidth: 720,
    minHeight: 520,
    show: false,
    backgroundColor: WINDOW_BACKGROUND,
    autoHideMenuBar: true,
    webPreferences: {
      preload: path.join(__dirname, 'preload.cjs'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
      backgroundThrottling: true,
    },
  });

  Menu.setApplicationMenu(null);
  win.setMenuBarVisibility(false);
  // Show immediately with the app background color instead of waiting for ready-to-show:
  // the React bundle takes a while to parse, and a dark empty frame feels much faster than nothing.
  win.show();
  win.once('ready-to-show', () => {
    logger.log('info', 'Renderer ready to show');
  });
  win.on('page-title-updated', (event) => event.preventDefault());

  const isLocalUrl = (url) => url === origin
    || url.startsWith(`${origin}/`)
    || url.startsWith(`${origin}?`)
    || url.startsWith(`${origin}#`);

  const openExternal = (url) => {
    if (/^(https?|mailto|tg):/i.test(url)) {
      shell.openExternal(url).catch(() => {});
    }
  };

  win.webContents.setWindowOpenHandler(({ url }) => {
    if (isLocalUrl(url)) {
      win.loadURL(url).catch(() => {});
    } else {
      openExternal(url);
    }
    return { action: 'deny' };
  });

  const guardNavigation = (event, url) => {
    if (isLocalUrl(url)) return;
    event.preventDefault();
    openExternal(url);
  };
  win.webContents.on('will-navigate', guardNavigation);
  win.webContents.on('will-redirect', guardNavigation);
  win.webContents.on('will-attach-webview', (event) => event.preventDefault());

  if (!app.isPackaged) {
    win.webContents.on('before-input-event', (event, input) => {
      if (input.type === 'keyDown' && input.key === 'F12') {
        win.webContents.toggleDevTools();
        event.preventDefault();
      }
    });
  }

  win.webContents.on('render-process-gone', (_event, details) => {
    logger.log('error', 'Renderer process gone', details);
  });
  win.webContents.on('unresponsive', () => {
    logger.log('warn', 'Window became unresponsive');
  });
  win.webContents.on('console-message', (...args) => {
    // Electron 35+ passes a details object, older versions pass positional arguments
    const details = args.length === 2 && args[1] && typeof args[1] === 'object' ? args[1] : undefined;
    const level = details ? details.level : args[1];
    const message = details ? details.message : args[2];
    const line = details ? details.lineNumber : args[3];
    const sourceId = details ? details.sourceId : args[4];
    const severity = typeof level === 'string' ? level : Number(level);
    const isError = severity === 'error' || severity === 'warning' || Number(severity) >= 2;
    if (!isError) return;
    logger.log('renderer', message, { level: severity, sourceId, line });
  });

  // Give the renderer a moment to flush IndexedDB before the window goes away
  let allowClose = false;
  let isFlushWaiting = false;
  win.on('close', (event) => {
    try {
      win.webContents.session.flushStorageData();
    } catch {
      // Ignore flush errors on teardown
    }
    if (allowClose || win.webContents.isDestroyed()) return;
    if (!isFlushWaiting) {
      event.preventDefault();
      isFlushWaiting = true;
      let finished = false;
      const finish = () => {
        if (finished) return;
        finished = true;
        clearTimeout(timeout);
        ipcMain.removeListener('app:flush-done', finish);
        allowClose = true;
        if (!win.isDestroyed()) win.close();
      };
      const timeout = setTimeout(finish, 600);
      ipcMain.once('app:flush-done', finish);
      try {
        win.webContents.send('app:flush-request');
      } catch {
        finish();
      }
    }
  });

  // Renderer -> main log bridge and app info
  ipcMain.removeAllListeners('app:log');
  ipcMain.on('app:log', (_event, payload) => {
    if (!payload || typeof payload !== 'object') return;
    logger.log(payload.level || 'info', payload.message, payload.meta);
  });
  ipcMain.removeHandler('app:info');
  ipcMain.handle('app:info', () => appInfo);

  win.loadURL(`${origin}/`);
  return win;
}

function startApp() {
  const electron = require('electron');
  const { app, dialog, session, ipcMain } = electron;

  app.setName(APP_TITLE);
  app.setAppUserModelId(APP_ID);

  const launch = resolveLaunchPaths({
    isPackaged: app.isPackaged,
    execPath: process.execPath,
    appDataDir: app.getPath('appData'),
  });

  // Portable folder layout: <root>/tdata for sessions and <root>/log.txt for the log
  const dataDir = launch.dataDir || path.join(app.getPath('appData'), APP_TITLE);
  const logFile = launch.logFile || path.join(dataDir, LOG_FILE_NAME);
  const logger = createLogger(logFile);
  process.on('uncaughtException', (error) => {
    logger.log('error', 'Uncaught exception', { message: error?.message, stack: error?.stack });
  });
  process.on('unhandledRejection', (reason) => {
    logger.log('error', 'Unhandled rejection', {
      message: reason instanceof Error ? reason.message : String(reason),
      stack: reason instanceof Error ? reason.stack : undefined,
    });
  });

  migrateLegacyUserData(app.getPath('appData'), launch.rootDir, dataDir, logger);

  app.setPath('userData', dataDir);
  try {
    fs.mkdirSync(dataDir, { recursive: true });
  } catch {
    // The directory is created on demand by Chromium as well
  }
  try {
    if (!fs.existsSync(logFile)) fs.writeFileSync(logFile, '', 'utf8');
  } catch {
    // Logging still creates the file on the first write when this fails
  }

  logger.log('info', 'Starting app', {
    mode: launch.mode,
    version: app.getVersion(),
    electron: process.versions.electron,
    exeDir: launch.exeDir,
    rootDir: launch.rootDir,
    dataDir,
    logFile,
  });

  if (!app.requestSingleInstanceLock()) {
    logger.log('info', 'Another instance is already running; exiting');
    app.quit();
    return;
  }

  let mainWindow = null;
  let server = null;
  let origin = null;
  let shuttingDown = false;
  let isQuitting = false;

  app.on('before-quit', () => {
    isQuitting = true;
    try {
      session.defaultSession.flushStorageData();
    } catch {
      // Ignore flush errors
    }
  });

  const createWindow = () => {
    mainWindow = createMainWindow(electron, origin, {
      isPortable: launch.isPortable,
      mode: launch.mode,
      dataDir,
      logDir: path.dirname(logFile),
      logFile,
      exeDir: launch.exeDir,
      rootDir: launch.rootDir,
      version: app.getVersion(),
    }, logger);
    mainWindow.on('closed', () => {
      mainWindow = null;
    });
  };

  app.on('second-instance', () => {
    if (!mainWindow) return;
    if (mainWindow.isMinimized()) mainWindow.restore();
    mainWindow.show();
    mainWindow.focus();
  });

  app.on('child-process-gone', (_event, details) => {
    logger.log('warn', 'Child process gone', details);
  });

  app.whenReady().then(async () => {
    const webRoot = resolveWebRoot(app);
    if (!fs.existsSync(path.join(webRoot, 'index.html'))) {
      logger.log('error', 'Web build is missing', { webRoot });
      dialog.showErrorBox(APP_TITLE, `The web build is missing (${webRoot}).`);
      app.quit();
      return;
    }

    try {
      const started = await startStaticServer(webRoot, dataDir);
      server = started.server;
      origin = started.origin;
      logger.log('info', 'Local server started', { origin, webRoot });
    } catch (error) {
      logger.log('error', 'Failed to start local server', { message: error && error.message ? error.message : String(error) });
      dialog.showErrorBox(APP_TITLE, `Failed to start the local server: ${error && error.message ? error.message : error}`);
      app.quit();
      return;
    }

    registerPermissions(session.defaultSession);
    createWindow();

    app.on('activate', () => {
      if (app.isReady() && origin && !mainWindow) {
        const { BrowserWindow } = electron;
        if (BrowserWindow.getAllWindows().length === 0) createWindow();
      }
    });
  }).catch((error) => {
    logger.log('error', 'Failed to start app', { message: error && error.message ? error.message : String(error) });
    dialog.showErrorBox(APP_TITLE, `Failed to start ${APP_TITLE}: ${error && error.message ? error.message : error}`);
    app.quit();
  });

  app.on('window-all-closed', () => {
    if (process.platform !== 'darwin') app.quit();
  });

  app.on('will-quit', () => {
    try {
      session.defaultSession.flushStorageData();
    } catch {
      // Ignore flush errors
    }
    if (shuttingDown || !server) return;
    shuttingDown = true;
    const activeServer = server;
    server = null;
    try {
      activeServer.close();
      if (typeof activeServer.closeAllConnections === 'function') activeServer.closeAllConnections();
    } catch {
      // Already closed.
    }
    logger.log('info', 'App shutdown complete', { isQuitting });
  });
}

if (process.versions.electron) {
  startApp();
}

module.exports = {
  APP_TITLE,
  DEFAULT_PORT,
  MIME_TYPES,
  createStaticServer,
  resolveWebRoot,
  startStaticServer,
  resolveLaunchPaths,
  createLogger,
  redactSecrets,
  migrateLegacyUserData,
};
