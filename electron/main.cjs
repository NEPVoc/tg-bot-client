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
  if (app && app.isPackaged) return path.join(process.resourcesPath, 'web');
  const stagedDist = path.join(__dirname, 'dist');
  if (fs.existsSync(path.join(stagedDist, 'index.html'))) return stagedDist;
  return path.join(__dirname, '..', 'dist');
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

function createMainWindow(electron, origin) {
  const { BrowserWindow, Menu, app, shell } = electron;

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
    },
  });

  Menu.setApplicationMenu(null);
  win.setMenuBarVisibility(false);
  win.once('ready-to-show', () => win.show());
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

  win.loadURL(`${origin}/`);
  return win;
}

function startApp() {
  const electron = require('electron');
  const { app, dialog, session } = electron;

  app.setName(APP_TITLE);
  app.setPath('userData', path.join(app.getPath('appData'), 'TG-Bot-Client'));
  app.setAppUserModelId(APP_ID);

  if (!app.requestSingleInstanceLock()) {
    app.quit();
    return;
  }

  let mainWindow = null;
  let server = null;
  let origin = null;
  let shuttingDown = false;

  const createWindow = () => {
    mainWindow = createMainWindow(electron, origin);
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

  app.whenReady().then(async () => {
    const userDataDir = app.getPath('userData');
    const webRoot = resolveWebRoot(app);
    if (!fs.existsSync(path.join(webRoot, 'index.html'))) {
      dialog.showErrorBox(APP_TITLE, `The web build is missing (${webRoot}).`);
      app.quit();
      return;
    }

    try {
      const started = await startStaticServer(webRoot, userDataDir);
      server = started.server;
      origin = started.origin;
    } catch (error) {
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
    dialog.showErrorBox(APP_TITLE, `Failed to start ${APP_TITLE}: ${error && error.message ? error.message : error}`);
    app.quit();
  });

  app.on('window-all-closed', () => {
    if (process.platform !== 'darwin') app.quit();
  });

  app.on('will-quit', () => {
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
};
