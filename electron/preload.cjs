'use strict';

const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('tgBotClient', Object.freeze({
  isDesktop: true,
  platform: process.platform,
  log: (level, message, meta) => {
    try {
      ipcRenderer.send('app:log', { level, message, meta });
    } catch {
      // Logging is best-effort
    }
  },
  getInfo: () => ipcRenderer.invoke('app:info'),
  onFlushRequest: (handler) => {
    if (typeof handler !== 'function') return;
    ipcRenderer.on('app:flush-request', () => {
      try {
        handler();
      } catch {
        ipcRenderer.send('app:flush-done');
      }
    });
  },
  flushDone: () => ipcRenderer.send('app:flush-done'),
}));
