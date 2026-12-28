'use strict';

const { contextBridge } = require('electron');

contextBridge.exposeInMainWorld('tgBotClient', Object.freeze({
  isDesktop: true,
  platform: process.platform,
}));
