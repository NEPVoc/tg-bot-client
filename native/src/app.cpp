#include "app.h"

#include <shellapi.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "log.h"

namespace tbc {

namespace {

std::filesystem::path fsPath(const std::string& utf8) { return std::filesystem::path(toWide(utf8)); }

std::string upperAscii(std::string s) {
  for (char& c : s) {
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  }
  return s;
}

bool isImageExt(const std::string& path) {
  std::string lower = lowerAscii(path);
  return endsWith(lower, ".jpg") || endsWith(lower, ".jpeg") || endsWith(lower, ".png") || endsWith(lower, ".webp") ||
         endsWith(lower, ".bmp");
}
bool isGifExt(const std::string& path) { return endsWith(lowerAscii(path), ".gif"); }

void appendFile(std::ofstream& f, const std::string& text) {
  f.write(text.data(), static_cast<std::streamsize>(text.size()));
}

}  // namespace

App& App::get() {
  static App instance;
  return instance;
}

LRESULT CALLBACK App::dispatchProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_APP + 20) {
    App::get().onTdPump();
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

bool App::init(HINSTANCE hInstance) {
  hInst = hInstance;
  wchar_t buf[4096];
  DWORD n = GetModuleFileNameW(nullptr, buf, 4096);
  std::wstring exePath(buf, n);
  size_t slash = exePath.find_last_of(L"\\/");
  exeDirW = slash == std::wstring::npos ? L"." : exePath.substr(0, slash);
  exeDir = toUtf8(exeDirW);
  tdataDir = exeDir + "/tdata";
  logPath = exeDir + "/log.txt";
  tdDllPathW = exeDirW + L"\\modules\\tdjson.dll";

  // Optional overrides from a launcher environment.
  wchar_t envBuf[4096];
  DWORD el = GetEnvironmentVariableW(L"TG_BOT_DATA_DIR", envBuf, 4096);
  if (el > 0 && el < 4096) tdataDir = toUtf8(std::wstring(envBuf, el));
  el = GetEnvironmentVariableW(L"TG_BOT_LOG_FILE", envBuf, 4096);
  if (el > 0 && el < 4096) logPath = toUtf8(std::wstring(envBuf, el));

  std::error_code ec;
  std::filesystem::create_directories(fsPath(tdataDir), ec);
  std::filesystem::create_directories(fsPath(tdataDir + "/td"), ec);
  std::filesystem::create_directories(fsPath(tdataDir + "/files"), ec);

  logInit(logPath);
  logInfo("TG Bot Client 2.0.0 (native, TDLib JSON) starting");
  logInfo("data dir: " + tdataDir);

  bool settingsOk = false;
  settings = Settings::load(settingsPath(), &settingsOk);
  if (!settingsOk) settings.save(settingsPath());

  loadAccounts();

  WNDCLASSW wc{};
  wc.lpfnWndProc = App::dispatchProc;
  wc.hInstance = hInst;
  wc.lpszClassName = L"TbcDispatchWnd";
  RegisterClassW(&wc);
  dispatchHwnd_ = CreateWindowExW(0, L"TbcDispatchWnd", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, hInst, nullptr);

  td.attach(dispatchHwnd_, WM_APP + 20);
  td.setUpdateHandler([this](const Json& j) { processUpdate(j); });
  if (!td.loadDll(tdDllPathW)) {
    logError("tdjson.dll not found in modules/ — cannot start Telegram engine");
  } else {
    td.setLogVerbosity(0);
  }
  return true;
}

void App::shutdown() {
  if (shuttingDown_) return;
  shuttingDown_ = true;
  closeSession(false);
  td.setUpdateHandler(nullptr);
  if (dispatchHwnd_) {
    DestroyWindow(dispatchHwnd_);
    dispatchHwnd_ = nullptr;
  }
  logInfo("shutdown");
  logShutdown();
}

void App::saveSettings() {
  settings.save(settingsPath());
}

void App::notifySettingsChanged() {
  emit(AppEvent::Repaint);
}

// ---------------------------------------------------------------- accounts

void App::loadAccounts() {
  accounts.clear();
  activeAccountId.clear();
  std::ifstream f(fsPath(accountsPath()), std::ios::binary);
  if (!f) return;
  std::stringstream ss;
  ss << f.rdbuf();
  bool ok = false;
  Json j = Json::parse(ss.str(), &ok);
  if (!ok || !j.isObject()) return;
  activeAccountId = j.str("active");
  for (const auto& a : j.get("accounts").items()) {
    Account acc;
    acc.id = a.str("id");
    acc.apiId = a.i32("api_id");
    acc.apiHash = a.str("api_hash");
    acc.title = a.str("title");
    acc.username = a.str("username");
    acc.addedAt = a.i64("added_at");
    if (!acc.id.empty()) accounts.push_back(acc);
  }
  if (findAccount(activeAccountId) == nullptr) {
    activeAccountId = accounts.empty() ? "" : accounts.front().id;
  }
}

bool App::saveAccounts() {
  Json j = Json::object();
  j.set("active", activeAccountId);
  Json arr = Json::array();
  for (const auto& a : accounts) {
    Json o = Json::object();
    o.set("id", a.id);
    o.set("api_id", a.apiId);
    o.set("api_hash", a.apiHash);
    o.set("title", a.title);
    o.set("username", a.username);
    o.set("added_at", a.addedAt);
    arr.push(Json(o));
  }
  j.set("accounts", Json(arr));
  std::ofstream f(fsPath(accountsPath()), std::ios::binary | std::ios::trunc);
  if (!f) return false;
  std::string text = j.dump();
  f.write(text.data(), static_cast<std::streamsize>(text.size()));
  return f.good();
}

Account* App::findAccount(const std::string& id) {
  for (auto& a : accounts) {
    if (a.id == id) return &a;
  }
  return nullptr;
}

void App::removeAccount(const std::string& id) {
  if (id.empty()) return;
  accounts.erase(std::remove_if(accounts.begin(), accounts.end(), [&](const Account& a) { return a.id == id; }),
                 accounts.end());
  if (activeAccountId == id) activeAccountId = accounts.empty() ? "" : accounts.front().id;
  saveAccounts();
  std::error_code ec;
  std::filesystem::remove_all(fsPath(tdataDir + "/td/" + id), ec);
  logInfo("Account removed: " + id);
}

// ---------------------------------------------------------------- session

void App::resetSessionState() {
  users.clear();
  chats.clear();
  files.clear();
  activeMessages.clear();
  activeChatId = 0;
  hasMoreHistory = true;
  historyLoading = false;
  hasMe = false;
  me = UserInfo();
  myId = 0;
  requestedChats_.clear();
  requestedUsers_.clear();
  requestedFiles_.clear();
  closedSeen_ = false;
}

void App::openStoreFor(const std::string& accountId) {
  std::error_code ec;
  std::filesystem::create_directories(fsPath(accountTdDir(accountId)), ec);
  if (!store.open(accountStorePath(accountId))) {
    logError("Failed to open local cache database for account " + accountId);
  }
}

void App::loadChatsFromStore() {
  chats.clear();
  for (const auto& c : store.listChats()) chats[c.id] = c;
}

void App::startLogin(int apiId, const std::string& apiHash, const std::string& token,
                     const std::string& existingAccountId) {
  std::string hash = trim(apiHash);
  std::string tok = trim(token);
  logAddSecret(hash);
  logAddSecret(tok);

  closeSession(false);

  ++sessionGen;
  interactiveLogin = true;
  tokenSubmitted = false;
  pendingApiId = apiId;
  pendingApiHash = hash;
  pendingToken = tok;
  authError.clear();
  authStateName.clear();
  authReady = false;
  connectionState = "connecting";
  resetSessionState();

  if (existingAccountId.empty()) {
    pendingAccountId = randomHex(8);
    currentAccountId = pendingAccountId;
  } else {
    pendingAccountId.clear();
    currentAccountId = existingAccountId;
  }

  openStoreFor(currentAccountId);
  loadChatsFromStore();
  sessionActive = true;
  td.start();
  logInfo("Starting bot sign-in (api_id=" + std::to_string(apiId) + ")");
  emit(AppEvent::AuthChanged);
}

void App::submitToken(const std::string& token) {
  std::string tok = trim(token);
  if (tok.empty() || !sessionActive) return;
  logAddSecret(tok);
  tokenSubmitted = true;
  authError.clear();
  Json q = Json::object();
  q.set("@type", "checkAuthenticationBotToken");
  q.set("token", tok);
  td.sendRequest(q, [this](const Json& r) {
    if (r.str("@type") == "error") {
      authError = friendlyAuthError(r.i32("code"), r.str("message"));
      tokenSubmitted = false;
      logError("Bot token sign-in failed: " + authError);
      emit(AppEvent::AuthChanged);
    }
  });
  emit(AppEvent::AuthChanged);
}

void App::openAccount(const std::string& accountId) {
  Account* acc = findAccount(accountId);
  if (!acc) return;
  closeSession(false);

  ++sessionGen;
  interactiveLogin = false;
  tokenSubmitted = false;
  pendingToken.clear();
  pendingAccountId.clear();
  pendingApiId = acc->apiId;
  pendingApiHash = acc->apiHash;
  currentAccountId = accountId;
  activeAccountId = accountId;
  saveAccounts();

  authError.clear();
  authStateName.clear();
  authReady = false;
  connectionState = "connecting";
  resetSessionState();

  openStoreFor(accountId);
  loadChatsFromStore();
  sessionActive = true;
  td.start();
  logInfo("Opening account " + accountId + " (" + acc->username + ")");
  emit(AppEvent::AuthChanged);
  emit(AppEvent::ChatsChanged);
  emit(AppEvent::Repaint);
}

void App::closeSession(bool emitClosed) {
  ++sessionGen;
  closedSeen_ = false;
  if (sessionActive) {
    Json q = Json::object();
    q.set("@type", "close");
    td.sendRequest(q, nullptr);
    DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < 1200 && !closedSeen_) {
      td.pump();
      Sleep(10);
    }
    td.stop();
    sessionActive = false;
  }
  authReady = false;
  hasMe = false;
  tokenSubmitted = false;
  authStateName.clear();
  meRequested_ = false;
  if (store.isOpen()) store.close();
  chats.clear();
  users.clear();
  files.clear();
  activeChatId = 0;
  activeMessages.clear();
  requestedChats_.clear();
  requestedUsers_.clear();
  requestedFiles_.clear();
  if (emitClosed) emit(AppEvent::Closed);
}

void App::logOutActiveAccount() {
  if (!sessionActive) return;
  std::string accId = currentAccountId;
  closedSeen_ = false;
  Json q = Json::object();
  q.set("@type", "logOut");
  td.sendRequest(q, nullptr);
  DWORD t0 = GetTickCount();
  while (GetTickCount() - t0 < 1500 && !closedSeen_) {
    td.pump();
    Sleep(10);
  }
  closeSession(true);
  if (!accId.empty()) removeAccount(accId);
  logInfo("Logged out of account " + accId);
  emit(AppEvent::AuthChanged);
}

void App::onTdPump() { td.pump(); }

// ---------------------------------------------------------------- TDLib updates

void App::processUpdate(const Json& u) {
  std::string type = u.str("@type");
  if (type == "updateAuthorizationState") {
    onAuthorizationState(u.get("authorization_state"));
  } else if (type == "updateConnectionState") {
    std::string s = u.get("state").str("@type");
    if (s == "connectionStateReady") connectionState = "connected";
    else if (s == "connectionStateConnecting") connectionState = "connecting";
    else if (s == "connectionStateConnectingToProxy") connectionState = "connecting";
    else if (s == "connectionStateUpdating") connectionState = "updating";
    else if (s == "connectionStateWaitingForNetwork") connectionState = "waiting";
    emit(AppEvent::Repaint);
  } else if (type == "updateNewChat") {
    applyChatJson(u.get("chat"));
  } else if (type == "updateChatTitle") {
    i64 id = u.i64("chat_id");
    auto it = chats.find(id);
    if (it != chats.end()) {
      it->second.title = u.str("title");
      store.upsertChat(it->second);
      emit(AppEvent::ChatsChanged);
    }
  } else if (type == "updateChatPhoto") {
    i64 id = u.i64("chat_id");
    auto it = chats.find(id);
    if (it != chats.end()) {
      const Json& photo = u.get("photo");
      int fid = static_cast<int>(photo.get("small").i64("id", 0));
      if (fid) {
        it->second.photoFileId = fid;
        const Json& local = photo.get("small").get("local");
        if (local.isObject() && local.boolean("is_downloading_completed", false)) it->second.photoPath = local.str("path");
        store.upsertChat(it->second);
        ensureAvatar(fid);
      }
      emit(AppEvent::ChatsChanged);
    }
  } else if (type == "updateChatLastMessage") {
    i64 chatId = u.i64("chat_id");
    const Json& last = u.get("last_message");
    auto it = chats.find(chatId);
    if (it == chats.end()) {
      ChatInfo c;
      c.id = chatId;
      c.title = "Chat " + std::to_string(chatId);
      chats[chatId] = c;
      store.upsertChat(c);
      ensureChat(chatId);
    }
    if (last.isObject() && last.i64("id", 0) != 0) {
      Message m;
      parseMessage(last, m, users, chats, myId);
      if (m.chatId == 0) m.chatId = chatId;
      store.upsertMessageKeepDeleted(m);
      updateChatFromMessage(m);
      if (!m.senderIsChat && !m.outgoing && m.senderId) ensureUser(m.senderId);
    }
    emit(AppEvent::ChatsChanged);
  } else if (type == "updateChatReadInbox") {
    i64 chatId = u.i64("chat_id");
    int unread = u.i32("unread_count", 0);
    auto it = chats.find(chatId);
    if (it != chats.end() && (unread == 0 || chatId == activeChatId)) {
      if (it->second.unread != 0) {
        it->second.unread = 0;
        store.setChatUnread(chatId, 0);
        emit(AppEvent::ChatsChanged);
      }
    }
  } else if (type == "updateNewMessage") {
    handleNewMessage(u.get("message"));
  } else if (type == "updateMessageSendSucceeded") {
    handleSendSucceeded(u.get("message"), u.i64("old_message_id"));
  } else if (type == "updateMessageSendFailed") {
    handleSendFailed(u.get("message"), u.i64("old_message_id"));
  } else if (type == "updateMessageContent") {
    handleContentChanged(u.i64("chat_id"), u.i64("message_id"));
  } else if (type == "updateMessageEdited") {
    handleMessageEdited(u.i64("chat_id"), u.i64("message_id"));
  } else if (type == "updateDeleteMessages") {
    std::vector<i64> ids;
    for (const auto& v : u.get("message_ids").items()) ids.push_back(v.asI64());
    handleDeleteMessages(u.i64("chat_id"), ids);
  } else if (type == "updateUser") {
    const Json& uj = u.get("user");
    i64 uid = uj.i64("id");
    bool had = users.count(uid) != 0;
    applyUser(uj, users);
    for (auto& kv : chats) {
      if (kv.second.type == "private" && kv.second.userId == uid) {
        if (!had || kv.second.title.empty()) kv.second.title = users[uid].fullName();
        if (users[uid].username.size()) kv.second.username = users[uid].username;
        if (users[uid].photoFileId && kv.second.photoFileId == 0) {
          kv.second.photoFileId = users[uid].photoFileId;
          if (!users[uid].photoPath.empty()) kv.second.photoPath = users[uid].photoPath;
        }
        store.upsertChat(kv.second);
      }
    }
    if (uid != 0 && uid == (hasMe ? me.id : -1)) {
      me = users[uid];
      if (me.photoFileId) ensureAvatar(me.photoFileId);
    }
    for (auto& m : activeMessages) {
      if (!m.senderIsChat && m.senderId == uid) m.senderName = users[uid].fullName();
    }
    emit(AppEvent::ChatsChanged);
    emit(AppEvent::MessagesChanged, activeChatId);
  } else if (type == "updateFile") {
    handleFileUpdate(u.get("file"));
  } else if (type == "updateOption") {
    if (u.str("name") == "my_id") {
      i64 id = u.get("value").i64("value", 0);
      if (id) myId = id;
    }
  }
}

void App::onAuthorizationState(const Json& state) {
  std::string t = state.str("@type");
  authStateName = t;

  if (t == "authorizationStateWaitTdlibParameters") {
    Json q = Json::object();
    q.set("@type", "setTdlibParameters");
    q.set("use_test_dc", false);
    q.set("database_directory", accountTdDir(currentAccountId));
    q.set("files_directory", filesDir());
    q.set("database_encryption_key", "");
    q.set("use_file_database", true);
    q.set("use_chat_info_database", true);
    q.set("use_message_database", true);
    q.set("use_secret_chats", false);
    q.set("api_id", pendingApiId);
    q.set("api_hash", pendingApiHash);
    q.set("system_language_code", "en");
    q.set("device_model", "TG Bot Client Desktop");
    q.set("system_version", "Windows");
    q.set("application_version", "2.0.0");
    td.sendRequest(q, [this](const Json& r) {
      if (r.str("@type") == "error") {
        authError = friendlyAuthError(r.i32("code"), r.str("message"));
        logError("setTdlibParameters failed: " + authError + " (" + r.str("message") + ")");
        emit(AppEvent::AuthChanged);
      }
    });
  } else if (t == "authorizationStateWaitPhoneNumber") {
    if (interactiveLogin && !pendingToken.empty()) {
      std::string tok = pendingToken;
      pendingToken.clear();
      submitToken(tok);
    } else {
      tokenSubmitted = false;
      if (authError.empty()) authError = "Session expired — enter the bot token again";
      emit(AppEvent::AuthChanged);
    }
  } else if (t == "authorizationStateReady") {
    onSessionReady();
  } else if (t == "authorizationStateClosed") {
    closedSeen_ = true;
  }
  emit(AppEvent::AuthChanged);
}

void App::onSessionReady() {
  authReady = true;
  interactiveLogin = false;
  tokenSubmitted = false;
  pendingToken.clear();
  authError.clear();
  connectionState = "connected";
  int gen = sessionGen;
  meRequested_ = true;
  Json q = Json::object();
  q.set("@type", "getMe");
  td.sendRequest(q, [this, gen](const Json& r) {
    if (gen != sessionGen) return;
    if (r.str("@type") == "error") {
      logError("getMe failed: " + r.str("message"));
      emit(AppEvent::Ready);
      return;
    }
    applyUser(r, users);
    me = users[r.i64("id")];
    hasMe = true;
    myId = me.id;
    if (me.photoFileId) ensureAvatar(me.photoFileId);
    logInfo("Signed in as @" + me.username + " (" + me.fullName() + ", id " + std::to_string(me.id) + ")");

    Account* acc = findAccount(currentAccountId);
    if (!acc) {
      Account a;
      a.id = currentAccountId.empty() ? randomHex(8) : currentAccountId;
      if (currentAccountId.empty()) currentAccountId = a.id;
      a.apiId = pendingApiId;
      a.apiHash = pendingApiHash;
      a.title = me.fullName();
      a.username = me.username;
      a.addedAt = nowSeconds();
      accounts.push_back(a);
    } else {
      acc->title = me.fullName();
      acc->username = me.username;
      if (acc->apiId == 0) acc->apiId = pendingApiId;
      if (acc->apiHash.empty()) acc->apiHash = pendingApiHash;
    }
    activeAccountId = currentAccountId;
    saveAccounts();
    logAddSecret(pendingApiHash);
    emit(AppEvent::Ready);
    refreshChatsFromServer();
  });
}

void App::refreshChatsFromServer() {
  if (!authReady) return;
  int gen = sessionGen;
  // Any chats restored from the local cache get a fresh getChat.
  for (const auto& kv : chats) ensureChat(kv.first);

  Json load = Json::object();
  load.set("@type", "loadChats");
  Json list = Json::object();
  list.set("@type", "chatListMain");
  load.set("chat_list", list);
  load.set("limit", 100);
  td.sendRequest(load, [this, gen](const Json& r) {
    if (gen != sessionGen) return;
    if (r.str("@type") == "error") logInfo("loadChats not available: " + r.str("message"));
  });

  Json get = Json::object();
  get.set("@type", "getChats");
  get.set("chat_list", list);
  get.set("limit", 200);
  td.sendRequest(get, [this, gen](const Json& r) {
    if (gen != sessionGen) return;
    if (r.str("@type") == "chats") {
      for (const auto& idv : r.get("chat_ids").items()) ensureChat(idv.asI64());
    } else {
      logInfo("getChats: " + r.str("message"));
    }
  });
}

void App::applyChatJson(const Json& chatJson) {
  i64 id = chatJson.i64("id");
  if (!id) return;
  ChatInfo c = parseChat(chatJson, users);
  auto it = chats.find(id);
  if (it != chats.end()) {
    ChatInfo old = it->second;
    if (c.lastDate < old.lastDate) {
      c.lastDate = old.lastDate;
      c.lastText = old.lastText;
      c.lastMessageId = old.lastMessageId;
      c.lastOutgoing = old.lastOutgoing;
    } else if (c.lastText.empty() && c.lastMessageId == 0) {
      c.lastText = old.lastText;
      c.lastMessageId = old.lastMessageId;
    }
    if (old.unread > 0 && c.unread == 0 && id != activeChatId) c.unread = old.unread;
    if (c.title.empty()) c.title = old.title;
    if (c.username.empty()) c.username = old.username;
    if (c.photoPath.empty()) c.photoPath = old.photoPath;
    if (c.photoFileId == 0) c.photoFileId = old.photoFileId;
    if (c.type.empty()) c.type = old.type;
    if (c.userId == 0) c.userId = old.userId;
  }
  chats[id] = c;
  store.upsertChat(chats[id]);
  if (c.photoFileId) ensureAvatar(c.photoFileId);

  const Json& last = chatJson.get("last_message");
  if (last.isObject() && last.has("id") && last.i64("id") != 0) {
    Message m;
    parseMessage(last, m, users, chats, myId);
    if (m.chatId == 0) m.chatId = id;
    store.upsertMessageKeepDeleted(m);
    updateChatFromMessage(m);
    if (!m.senderIsChat && !m.outgoing && m.senderId) ensureUser(m.senderId);
  } else if (chats[id].lastMessageId && chats[id].lastText.empty()) {
    MessageRow row = store.getMessage(id, chats[id].lastMessageId);
    if (row.messageId) chats[id].lastText = row.preview;
  }

  if (c.type == "private" && c.userId) {
    auto uit = users.find(c.userId);
    if (uit == users.end()) {
      ensureUser(c.userId);
    } else {
      if (chats[id].username.empty()) chats[id].username = uit->second.username;
      if (chats[id].title.empty() || chats[id].title.rfind("User ", 0) == 0) chats[id].title = uit->second.fullName();
      store.upsertChat(chats[id]);
    }
  }
  emit(AppEvent::ChatsChanged);
}

void App::ensureChat(i64 chatId) {
  if (chatId == 0 || !sessionActive || !authReady) return;
  if (requestedChats_.count(chatId)) return;
  requestedChats_.insert(chatId);
  int gen = sessionGen;
  Json q = Json::object();
  q.set("@type", "getChat");
  q.set("chat_id", chatId);
  td.sendRequest(q, [this, gen, chatId](const Json& r) {
    if (gen != sessionGen) return;
    if (r.str("@type") == "error") {
      requestedChats_.erase(chatId);
      return;
    }
    applyChatJson(r);
  });
}

void App::ensureUser(i64 userId) {
  if (userId == 0 || !sessionActive || !authReady) return;
  if (requestedUsers_.count(userId)) return;
  requestedUsers_.insert(userId);
  int gen = sessionGen;
  Json q = Json::object();
  q.set("@type", "getUser");
  q.set("user_id", userId);
  td.sendRequest(q, [this, gen, userId](const Json& r) {
    if (gen != sessionGen) return;
    if (r.str("@type") == "error") {
      requestedUsers_.erase(userId);
      return;
    }
    applyUser(r, users);
    for (auto& kv : chats) {
      if (kv.second.type == "private" && kv.second.userId == userId) {
        if (kv.second.title.empty() || kv.second.title.rfind("User ", 0) == 0) kv.second.title = users[userId].fullName();
        if (kv.second.username.empty()) kv.second.username = users[userId].username;
        if (kv.second.photoFileId == 0 && users[userId].photoFileId) {
          kv.second.photoFileId = users[userId].photoFileId;
          kv.second.photoPath = users[userId].photoPath;
          ensureAvatar(users[userId].photoFileId);
        }
        store.upsertChat(kv.second);
      }
    }
    for (auto& m : activeMessages) {
      if (!m.senderIsChat && m.senderId == userId) m.senderName = users[userId].fullName();
    }
    emit(AppEvent::ChatsChanged);
    emit(AppEvent::MessagesChanged, activeChatId);
  });
}

void App::updateChatFromMessage(const Message& m) {
  if (m.chatId == 0) return;
  auto it = chats.find(m.chatId);
  if (it == chats.end()) {
    ChatInfo c;
    c.id = m.chatId;
    c.title = "Chat " + std::to_string(m.chatId);
    chats[m.chatId] = c;
    store.upsertChat(c);
    it = chats.find(m.chatId);
    if (authReady) ensureChat(m.chatId);
  }
  ChatInfo& c = it->second;
  if (m.date >= c.lastDate) {
    c.lastDate = m.date;
    c.lastText = messagePreview(m);
    c.lastMessageId = m.id;
    c.lastOutgoing = m.outgoing;
    store.setChatLast(c.id, c.lastText, c.lastDate, c.lastMessageId, c.lastOutgoing);
  }
}

void App::handleNewMessage(const Json& msgJson) {
  Message m;
  parseMessage(msgJson, m, users, chats, myId);
  if (!m.id) return;
  if (!m.senderIsChat && m.senderId && !users.count(m.senderId) && !m.outgoing) ensureUser(m.senderId);

  store.upsertMessage(m);
  if (m.chatId == activeChatId) {
    mergeMessageIntoActive(m);
    emit(AppEvent::MessagesChanged, m.chatId);
  }
  updateChatFromMessage(m);
  if (!m.outgoing && m.chatId != activeChatId && m.sendingState == 0) {
    auto it = chats.find(m.chatId);
    if (it != chats.end()) {
      it->second.unread = std::min(it->second.unread + 1, 999);
      store.setChatUnread(m.chatId, it->second.unread);
    }
  }
  emit(AppEvent::ChatsChanged);
}

void App::handleSendSucceeded(const Json& msgJson, i64 oldId) {
  Message m;
  parseMessage(msgJson, m, users, chats, myId);
  if (!m.id) return;
  if (oldId && oldId != m.id) {
    store.hardDeleteMessages(m.chatId, {oldId});
    removeFromActive(m.chatId, oldId);
  }
  store.upsertMessage(m);
  if (m.chatId == activeChatId) mergeMessageIntoActive(m);
  updateChatFromMessage(m);
  emit(AppEvent::ChatsChanged);
  emit(AppEvent::MessagesChanged, m.chatId);
}

void App::handleSendFailed(const Json& msgJson, i64 oldId) {
  Message m;
  parseMessage(msgJson, m, users, chats, myId);
  if (!m.id) return;
  m.sendingState = 2;
  if (oldId && oldId != m.id) removeFromActive(m.chatId, oldId);
  store.upsertMessage(m);
  if (m.chatId == activeChatId) mergeMessageIntoActive(m);
  emit(AppEvent::MessagesChanged, m.chatId);
}

void App::handleContentChanged(i64 chatId, i64 messageId) {
  MessageRow old = store.getMessage(chatId, messageId);
  if (settings.saveEdits && old.messageId != 0) {
    // Fetch the fresh message; compare text and keep the previous version.
    int gen = sessionGen;
    Json q = Json::object();
    q.set("@type", "getMessage");
    q.set("chat_id", chatId);
    q.set("message_id", messageId);
    td.sendRequest(q, [this, gen, chatId, messageId](const Json& r) {
      if (gen != sessionGen) return;
      if (r.str("@type") == "error") return;
      Message m;
      parseMessage(r, m, users, chats, myId);
      MessageRow prev = store.getMessage(chatId, messageId);
      if (prev.messageId != 0 && prev.text != m.text) {
        store.addEdit(chatId, messageId, prev.text, prev.editDate ? prev.editDate : prev.date, nowSeconds());
        logInfo("Saved edit history: chat=" + std::to_string(chatId) + " msg=" + std::to_string(messageId));
      }
      store.upsertMessageKeepDeleted(m);
      if (m.chatId == activeChatId) {
        mergeMessageIntoActive(m);
        emit(AppEvent::MessagesChanged, m.chatId);
      }
      updateChatFromMessage(m);
      emit(AppEvent::ChatsChanged);
    });
  } else {
    handleMessageEdited(chatId, messageId);
  }
}

void App::handleMessageEdited(i64 chatId, i64 messageId) {
  int gen = sessionGen;
  Json q = Json::object();
  q.set("@type", "getMessage");
  q.set("chat_id", chatId);
  q.set("message_id", messageId);
  td.sendRequest(q, [this, gen, chatId, messageId](const Json& r) {
    if (gen != sessionGen) return;
    if (r.str("@type") == "error") return;
    Message m;
    parseMessage(r, m, users, chats, myId);
    store.upsertMessageKeepDeleted(m);
    if (m.chatId == activeChatId) {
      mergeMessageIntoActive(m);
      emit(AppEvent::MessagesChanged, m.chatId);
    }
    updateChatFromMessage(m);
    emit(AppEvent::ChatsChanged);
  });
}

void App::handleDeleteMessages(i64 chatId, const std::vector<i64>& ids) {
  if (ids.empty()) return;
  i64 now = nowSeconds();
  if (settings.saveDeleted) {
    store.markDeleted(chatId, ids, now);
    if (chatId == activeChatId) {
      for (auto& m : activeMessages) {
        for (i64 id : ids) {
          if (m.id == id) {
            m.isDeleted = true;
            m.deletedAt = now;
            if (!settings.keepDeletedMedia) {
              if (m.fileId) {
                Json q = Json::object();
                q.set("@type", "deleteFile");
                q.set("file_id", m.fileId);
                td.sendRequest(q, nullptr);
              }
              if (m.thumbFileId) {
                Json q = Json::object();
                q.set("@type", "deleteFile");
                q.set("file_id", m.thumbFileId);
                td.sendRequest(q, nullptr);
              }
            }
          }
        }
      }
      emit(AppEvent::MessagesChanged, chatId);
    } else if (!settings.keepDeletedMedia) {
      for (i64 id : ids) {
        MessageRow row = store.getMessage(chatId, id);
        if (row.messageId == 0 || row.raw.empty()) continue;
        Message m;
        parseMessage(Json::parse(row.raw), m, users, chats, myId);
        for (int fid : {m.fileId, m.thumbFileId}) {
          if (!fid) continue;
          Json q = Json::object();
          q.set("@type", "deleteFile");
          q.set("file_id", fid);
          td.sendRequest(q, nullptr);
        }
      }
    }
    logInfo("Deleted messages saved locally: chat=" + std::to_string(chatId) + " count=" + std::to_string(ids.size()));
  } else {
    store.hardDeleteMessages(chatId, ids);
    if (chatId == activeChatId) {
      activeMessages.erase(std::remove_if(activeMessages.begin(), activeMessages.end(),
                                          [&](const Message& m) {
                                            return std::find(ids.begin(), ids.end(), m.id) != ids.end();
                                          }),
                           activeMessages.end());
      emit(AppEvent::MessagesChanged, chatId);
    }
    logInfo("Deleted messages removed: chat=" + std::to_string(chatId) + " count=" + std::to_string(ids.size()));
  }
}

void App::handleFileUpdate(const Json& f) {
  int id = f.i32("id");
  if (!id) return;
  FileInfo& fi = files[id];
  fi.id = id;
  fi.size = f.i64("size", fi.size);
  fi.expectedSize = f.i64("expected_size", fi.expectedSize);
  const Json& local = f.get("local");
  if (local.isObject()) {
    std::string path = local.str("path");
    if (!path.empty()) fi.path = path;
    fi.completed = local.boolean("is_downloading_completed", false);
    fi.downloading = local.boolean("is_downloading_active", false);
    fi.downloaded = local.i64("downloaded_size", 0);
  }
  if (fi.completed) requestedFiles_.erase(id);
  if (fi.completed && !fi.path.empty()) {
    bool chatsChanged = false;
    for (auto& kv : chats) {
      if (kv.second.photoFileId == id && kv.second.photoPath != fi.path) {
        kv.second.photoPath = fi.path;
        store.upsertChat(kv.second);
        chatsChanged = true;
      }
    }
    if (hasMe && me.photoFileId == id) me.photoPath = fi.path;
    if (chatsChanged) emit(AppEvent::ChatsChanged);
  }
  emit(AppEvent::FileChanged, id);
}

// ---------------------------------------------------------------- chats & messages (UI API)

Message App::messageFromRow(const MessageRow& row) {
  Message m;
  if (!row.raw.empty()) {
    bool ok = false;
    Json j = Json::parse(row.raw, &ok);
    if (ok && j.isObject()) {
      parseMessage(j, m, users, chats, myId);
      if (m.id == 0) m.id = row.messageId;
      if (m.chatId == 0) m.chatId = row.chatId;
    }
  }
  if (m.id == 0) {
    m.id = row.messageId;
    m.chatId = row.chatId;
    m.senderId = row.senderId;
    m.senderName = row.senderName;
    m.outgoing = row.outgoing;
    m.date = row.date;
    m.editDate = row.editDate;
    m.text = row.text;
    m.kind = static_cast<MsgKind>(row.kind);
  }
  if (m.senderName.empty()) m.senderName = row.senderName;
  m.isDeleted = row.isDeleted;
  m.deletedAt = row.deletedAt;
  if (!row.raw.empty()) m.raw = row.raw;
  return m;
}

void App::mergeMessageIntoActive(const Message& m) {
  for (auto& x : activeMessages) {
    if (x.id == m.id) {
      bool wasDeleted = x.isDeleted;
      i64 delAt = x.deletedAt;
      x = m;
      if (wasDeleted && !m.isDeleted) {
        x.isDeleted = true;
        x.deletedAt = delAt;
      }
      return;
    }
  }
  activeMessages.push_back(m);
  std::sort(activeMessages.begin(), activeMessages.end(), [](const Message& a, const Message& b) {
    if (a.date != b.date) return a.date < b.date;
    return a.id < b.id;
  });
}

void App::removeFromActive(i64 chatId, i64 messageId) {
  if (chatId != activeChatId) return;
  activeMessages.erase(std::remove_if(activeMessages.begin(), activeMessages.end(),
                                      [&](const Message& m) { return m.id == messageId; }),
                       activeMessages.end());
}

void App::requestHistory(i64 chatId, i64 fromId, int offset, int limit, bool onlyLocal,
                         std::function<void(std::vector<Message>)> cb) {
  if (!sessionActive || !authReady) {
    if (cb) cb({});
    return;
  }
  int gen = sessionGen;
  Json q = Json::object();
  q.set("@type", "getChatHistory");
  q.set("chat_id", chatId);
  q.set("from_message_id", fromId);
  q.set("offset", offset);
  q.set("limit", limit);
  q.set("only_local", onlyLocal);
  td.sendRequest(q, [this, gen, chatId, cb](const Json& r) {
    if (gen != sessionGen) return;
    std::vector<Message> out;
    if (r.str("@type") == "messages") {
      for (const auto& mj : r.get("messages").items()) {
        Message m;
        parseMessage(mj, m, users, chats, myId);
        if (m.id != 0) out.push_back(std::move(m));
      }
    } else if (r.str("@type") == "error") {
      logInfo("getChatHistory: " + r.str("message"));
    }
    if (cb) cb(std::move(out));
  });
}

void App::openChat(i64 chatId) {
  if (chatId == 0) return;
  activeChatId = chatId;
  auto it = chats.find(chatId);
  if (it != chats.end()) {
    if (it->second.unread != 0) {
      it->second.unread = 0;
      store.setChatUnread(chatId, 0);
      emit(AppEvent::ChatsChanged);
    }
    if (it->second.title.empty() || it->second.title.rfind("Chat ", 0) == 0) ensureChat(chatId);
    if (it->second.type == "private" && it->second.userId) ensureUser(it->second.userId);
    if (it->second.photoFileId) ensureAvatar(it->second.photoFileId);
  }
  activeMessages.clear();
  hasMoreHistory = true;
  historyLoading = false;

  // Instant: show what is already cached locally (including saved deleted messages).
  std::vector<Message> fromStore;
  for (const auto& row : store.getMessages(chatId, 80)) fromStore.push_back(messageFromRow(row));
  activeMessages = fromStore;
  requestThumbForMessages();
  emit(AppEvent::MessagesChanged, chatId);

  if (!authReady) return;
  int gen = sessionGen;

  // Mark read on the server side (ignored by Telegram for bots).
  if (!activeMessages.empty()) {
    Json vm = Json::object();
    vm.set("@type", "viewMessages");
    vm.set("chat_id", chatId);
    Json ids = Json::array();
    for (const auto& m : activeMessages) ids.push(Json(m.id));
    vm.set("message_ids", Json(ids));
    Json src = Json::object();
    src.set("@type", "messageSourceChatHistory");
    vm.set("source", Json(src));
    vm.set("force_read", true);
    td.sendRequest(vm, nullptr);
  }
  {
    Json oq = Json::object();
    oq.set("@type", "openChat");
    oq.set("chat_id", chatId);
    td.sendRequest(oq, nullptr);
  }

  // Then merge TDLib's local database copy (fresh file paths, reply markup, etc.).
  const bool hadStoreMessages = !fromStore.empty();
  requestHistory(chatId, 0, 0, 80, true, [this, gen, chatId, hadStoreMessages](std::vector<Message> msgs) {
    if (gen != sessionGen || activeChatId != chatId) return;
    if (msgs.empty()) {
      if (!hadStoreMessages) hasMoreHistory = false;
      return;
    }
    for (auto& m : msgs) {
      store.upsertMessage(m);
      if (!m.senderIsChat && !m.outgoing && m.senderId && !users.count(m.senderId)) ensureUser(m.senderId);
      mergeMessageIntoActive(m);
    }
    requestThumbForMessages();
    emit(AppEvent::MessagesChanged, chatId);
  });
}

void App::jumpToMessage(i64 chatId, i64 messageId) {
  if (chatId == 0 || messageId == 0) return;
  openChat(chatId);
  scrollToMessageId = messageId;
  if (!authReady) return;
  int gen = sessionGen;
  requestHistory(chatId, messageId, -25, 50, true, [this, gen, chatId](std::vector<Message> msgs) {
    if (gen != sessionGen || activeChatId != chatId) return;
    if (msgs.empty()) return;
    for (auto& m : msgs) {
      store.upsertMessage(m);
      mergeMessageIntoActive(m);
    }
    emit(AppEvent::MessagesChanged, chatId);
  });
}

void App::closeActiveChat() {
  if (activeChatId == 0) return;
  i64 old = activeChatId;
  activeChatId = 0;
  activeMessages.clear();
  Json q = Json::object();
  q.set("@type", "closeChat");
  q.set("chat_id", old);
  if (sessionActive) td.sendRequest(q, nullptr);
  emit(AppEvent::MessagesChanged, 0);
}

void App::loadOlderHistory() {
  if (activeChatId == 0 || historyLoading || activeMessages.empty() || !hasMoreHistory) return;
  historyLoading = true;
  i64 chatId = activeChatId;
  const Message& oldest = activeMessages.front();
  std::vector<MessageRow> older = store.getMessages(chatId, 60, true, oldest.date, oldest.id);
  if (!older.empty()) {
    std::vector<Message> prepend;
    for (const auto& row : older) prepend.push_back(messageFromRow(row));
    activeMessages.insert(activeMessages.begin(), prepend.begin(), prepend.end());
    historyLoading = false;
    emit(AppEvent::MessagesChanged, chatId);
    return;
  }
  if (!authReady) {
    hasMoreHistory = false;
    historyLoading = false;
    return;
  }
  int gen = sessionGen;
  requestHistory(chatId, oldest.id, 0, 60, true, [this, gen, chatId](std::vector<Message> msgs) {
    if (gen != sessionGen) return;
    historyLoading = false;
    if (activeChatId != chatId) return;
    if (msgs.size() < 60) hasMoreHistory = false;
    if (msgs.empty()) {
      emit(AppEvent::MessagesChanged, chatId);
      return;
    }
    std::vector<Message> fresh;
    for (auto& m : msgs) {
      if (m.id == 0) continue;
      store.upsertMessage(m);
      fresh.push_back(m);
    }
    // Merge with store rows older than the previous oldest to keep saved deleted messages.
    i64 boundaryDate = activeMessages.empty() ? 0 : activeMessages.front().date;
    i64 boundaryId = activeMessages.empty() ? 0 : activeMessages.front().id;
    for (auto& row : store.getMessages(chatId, 60, true, boundaryDate, boundaryId)) {
      bool dup = false;
      for (const auto& m : fresh) {
        if (m.id == row.messageId) {
          dup = true;
          break;
        }
      }
      if (!dup) fresh.push_back(messageFromRow(row));
    }
    std::sort(fresh.begin(), fresh.end(), [](const Message& a, const Message& b) {
      if (a.date != b.date) return a.date < b.date;
      return a.id < b.id;
    });
    activeMessages.insert(activeMessages.begin(), fresh.begin(), fresh.end());
    emit(AppEvent::MessagesChanged, chatId);
  });
}

void App::requestThumbForMessages() {
  int count = 0;
  for (auto it = activeMessages.rbegin(); it != activeMessages.rend() && count < 40; ++it, ++count) {
    if (it->thumbFileId && (it->kind == MsgKind::Photo || it->kind == MsgKind::Sticker || it->kind == MsgKind::Video ||
                            it->kind == MsgKind::Animation || it->kind == MsgKind::Document))
      ensureThumb(it->thumbFileId);
  }
}

void App::sendText(const std::string& text) {
  if (activeChatId == 0 || !authReady) return;
  std::string t = text;
  if (trim(t).empty()) return;
  Json ft = Json::object();
  ft.set("text", t);
  ft.set("entities", Json::array());
  Json imt = Json::object();
  imt.set("@type", "inputMessageText");
  imt.set("text", ft);
  Json q = Json::object();
  q.set("@type", "sendMessage");
  q.set("chat_id", activeChatId);
  q.set("input_message_content", imt);
  td.sendRequest(q, [this](const Json& r) {
    if (r.str("@type") == "error") {
      toast("Could not send: " + friendlyTdError(r.i32("code"), r.str("message")));
      logError("sendMessage failed: " + r.str("message"));
    }
  });
}

void App::sendFilePath(const std::string& pathUtf8) {
  if (activeChatId == 0 || !authReady) return;
  Json inputFile = Json::object();
  inputFile.set("@type", "inputFileLocal");
  inputFile.set("path", pathUtf8);

  Json content = Json::object();
  std::string base = pathUtf8;
  size_t sl = base.find_last_of("\\/");
  if (sl != std::string::npos) base = base.substr(sl + 1);

  if (isImageExt(pathUtf8)) {
    Json photo = Json::object();
    photo.set("@type", "inputPhoto");
    photo.set("photo", inputFile);
    content.set("@type", "inputMessagePhoto");
    content.set("photo", photo);
    Json cap = Json::object();
    cap.set("text", "");
    cap.set("entities", Json::array());
    content.set("caption", cap);
  } else if (isGifExt(pathUtf8)) {
    Json anim = Json::object();
    anim.set("@type", "inputAnimation");
    anim.set("animation", inputFile);
    content.set("@type", "inputMessageAnimation");
    content.set("animation", anim);
    content.set("caption", Json(Json::object()));
  } else {
    Json doc = Json::object();
    doc.set("@type", "inputDocument");
    doc.set("document", inputFile);
    content.set("@type", "inputMessageDocument");
    content.set("document", doc);
    Json cap = Json::object();
    cap.set("text", "");
    cap.set("entities", Json::array());
    content.set("caption", cap);
  }
  Json q = Json::object();
  q.set("@type", "sendMessage");
  q.set("chat_id", activeChatId);
  q.set("input_message_content", content);
  td.sendRequest(q, [this](const Json& r) {
    if (r.str("@type") == "error") {
      toast("Could not send file: " + friendlyTdError(r.i32("code"), r.str("message")));
      logError("send file failed: " + r.str("message"));
    }
  });
}

void App::clickInlineButton(i64 chatId, i64 messageId, const InlineButton& b) {
  if (b.type == "url" || b.type == "webapp") {
    if (!b.url.empty()) ShellExecuteW(nullptr, L"open", toWide(b.url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return;
  }
  if (b.type == "copy") {
    if (OpenClipboard(nullptr)) {
      EmptyClipboard();
      std::wstring w = toWide(b.data);
      size_t bytes = (w.size() + 1) * sizeof(wchar_t);
      HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
      if (h) {
        void* p = GlobalLock(h);
        if (p) {
          memcpy(p, w.c_str(), bytes);
          GlobalUnlock(h);
          SetClipboardData(CF_UNICODETEXT, h);
        } else {
          GlobalFree(h);
        }
      }
      CloseClipboard();
      toast("Copied");
    }
    return;
  }
  if (b.type == "callback") {
    Json payload = Json::object();
    payload.set("@type", "callbackQueryPayloadData");
    payload.set("data", b.data);  // already base64 (TDLib bytes in JSON)
    Json q = Json::object();
    q.set("@type", "getCallbackQueryAnswer");
    q.set("chat_id", chatId);
    q.set("message_id", messageId);
    q.set("payload", payload);
    int gen = sessionGen;
    td.sendRequest(q, [this, gen](const Json& r) {
      if (gen != sessionGen) return;
      if (r.str("@type") == "error") {
        toast(friendlyTdError(r.i32("code"), r.str("message")));
        return;
      }
      std::string url = r.str("url");
      std::string text = r.str("text");
      if (!url.empty()) ShellExecuteW(nullptr, L"open", toWide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      if (!text.empty()) toast(text);
    });
    return;
  }
  if (b.type == "switch") {
    toast("Inline mode is not available for bot accounts");
    return;
  }
  if (b.type == "game") {
    toast("Game buttons are not available in bot chats");
    return;
  }
  toast("This button type is not supported");
}

void App::ensureAvatar(int fileId) { downloadFile(fileId, 1); }
void App::ensureThumb(int fileId) { downloadFile(fileId, 1); }

void App::downloadFile(int fileId, int priority) {
  if (fileId <= 0 || !sessionActive || !authReady) return;
  auto it = files.find(fileId);
  if (it != files.end() && it->second.completed) return;
  if (requestedFiles_.count(fileId)) return;
  requestedFiles_.insert(fileId);
  int gen = sessionGen;
  Json q = Json::object();
  q.set("@type", "downloadFile");
  q.set("file_id", fileId);
  q.set("priority", priority);
  q.set("offset", 0);
  q.set("limit", 0);
  q.set("synchronous", false);
  td.sendRequest(q, [this, gen, fileId](const Json& r) {
    if (gen != sessionGen) return;
    if (r.str("@type") == "error") {
      requestedFiles_.erase(fileId);
      logInfo("downloadFile failed: " + r.str("message"));
      return;
    }
    handleFileUpdate(r);
  });
}

std::string App::fileLocalPath(int fileId) {
  if (fileId <= 0) return "";
  auto it = files.find(fileId);
  if (it == files.end()) return "";
  if (it->second.completed && !it->second.path.empty()) return it->second.path;
  return "";
}

// ---------------------------------------------------------------- export

bool App::exportHistoryJson(const std::string& pathUtf8) {
  std::ofstream f(fsPath(pathUtf8), std::ios::binary | std::ios::trunc);
  if (!f) return false;
  Json root = Json::object();
  root.set("exported_at", formatFullDate(nowSeconds()));
  root.set("app", "TG Bot Client 2.0.0");
  if (hasMe) {
    root.set("bot_id", me.id);
    root.set("bot_username", me.username);
    root.set("bot_name", me.fullName());
  }
  Json chatsArr = Json::array();
  for (const auto& c : store.listChats()) {
    Json cj = Json::object();
    cj.set("id", c.id);
    cj.set("title", c.title);
    cj.set("username", c.username);
    cj.set("type", c.type);
    Json msgsArr = Json::array();
    for (const auto& row : store.getMessages(c.id, 1000000)) {
      Json mj = Json::object();
      mj.set("id", row.messageId);
      mj.set("date", row.date);
      mj.set("date_text", formatFullDate(row.date));
      mj.set("sender_id", row.senderId);
      mj.set("sender_name", row.senderName);
      mj.set("outgoing", row.outgoing);
      mj.set("text", row.text);
      mj.set("preview", row.preview);
      mj.set("edited", row.editDate != 0);
      mj.set("edit_date", row.editDate);
      mj.set("deleted", row.isDeleted);
      mj.set("deleted_at", row.deletedAt);
      auto edits = store.getEdits(c.id, row.messageId);
      if (!edits.empty()) {
        Json ej = Json::array();
        for (const auto& e : edits) {
          Json eo = Json::object();
          eo.set("text", e.text);
          eo.set("saved_at", e.savedAt);
          eo.set("saved_at_text", formatFullDate(e.savedAt));
          ej.push(Json(eo));
        }
        mj.set("edit_history", Json(ej));
      }
      msgsArr.push(Json(mj));
    }
    cj.set("messages", Json(msgsArr));
    chatsArr.push(Json(cj));
  }
  root.set("chats", Json(chatsArr));
  std::string text = root.dump();
  f.write(text.data(), static_cast<std::streamsize>(text.size()));
  logInfo("Exported chat history (JSON) to " + pathUtf8);
  return f.good();
}

bool App::exportHistoryTxt(const std::string& pathUtf8) {
  std::ofstream f(fsPath(pathUtf8), std::ios::binary | std::ios::trunc);
  if (!f) return false;
  appendFile(f, "TG Bot Client 2.0.0 — local chat history export\n");
  appendFile(f, "Exported: " + formatFullDate(nowSeconds()) + "\n");
  if (hasMe) appendFile(f, "Bot: " + me.fullName() + " (@" + me.username + ")\n");
  appendFile(f, "\n");
  for (const auto& c : store.listChats()) {
    appendFile(f, "================================================================\n");
    appendFile(f, c.title + (c.username.empty() ? "" : " (@" + c.username + ")") + "  [chat " + std::to_string(c.id) +
                      "]\n");
    appendFile(f, "================================================================\n");
    for (const auto& row : store.getMessages(c.id, 1000000)) {
      std::string who = row.outgoing ? (hasMe ? me.fullName() : std::string("Bot")) : row.senderName;
      if (who.empty()) who = "Unknown";
      std::string line = "[" + formatFullDate(row.date) + "] " + who + ": " + row.preview;
      if (row.editDate) line += " (edited)";
      if (row.isDeleted) line += " (deleted " + formatFullDate(row.deletedAt) + ")";
      appendFile(f, line + "\n");
      for (const auto& e : store.getEdits(c.id, row.messageId)) {
        appendFile(f, "      previously [" + formatFullDate(e.savedAt) + "]: " + e.text + "\n");
      }
    }
    appendFile(f, "\n");
  }
  logInfo("Exported chat history (TXT) to " + pathUtf8);
  return f.good();
}

// ---------------------------------------------------------------- errors

std::string App::friendlyAuthError(int code, const std::string& message) {
  std::string up = upperAscii(message);
  if (contains(up, "API_ID") || contains(up, "API_HASH") || contains(up, "API ID")) return "Invalid API ID or API Hash";
  if (contains(up, "ACCESS_TOKEN") || contains(up, "BOT_TOKEN") || contains(up, "TOKEN_INVALID") || contains(up, "AUTH_KEY"))
    return "Invalid Bot Token";
  if (contains(up, "FLOOD") || contains(up, "TOO_MANY") || contains(up, "RETRY")) return "Too many attempts — try again in a minute";
  if (contains(up, "NETWORK") || contains(up, "TIMEOUT") || contains(up, "CONNECTION")) return "Network error — check your connection";
  if (message.empty()) return "Sign-in failed (code " + std::to_string(code) + ")";
  return message + " (" + std::to_string(code) + ")";
}

std::string App::friendlyTdError(int code, const std::string& message) {
  (void)code;
  std::string up = upperAscii(message);
  if (contains(up, "BOT_METHOD_INVALID")) return "Not available for bot accounts";
  if (contains(up, "USERNAME_NOT_OCCUPIED") || contains(up, "USERNAME_INVALID")) return "No Telegram user found with that username";
  if (contains(up, "CHAT_NOT_FOUND")) return "Chat not found";
  if (contains(up, "CHAT_WRITE_FORBIDDEN")) return "You can't write to this chat";
  if (contains(up, "MESSAGE_TOO_LONG")) return "Message is too long";
  if (contains(up, "USER_BANNED")) return "Bot was blocked by the user";
  return message.empty() ? "Telegram request failed" : message;
}

}  // namespace tbc
