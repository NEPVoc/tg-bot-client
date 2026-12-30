// Application controller: TDLib session lifecycle, accounts, settings, model state,
// anti-delete / edit history handling and the active chat view.
#pragma once

#include <windows.h>

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "common.h"
#include "json.h"
#include "models.h"
#include "store.h"
#include "td.h"
#include "theme.h"

namespace tbc {

struct Account {
  std::string id;
  int apiId = 0;
  std::string apiHash;
  std::string title;
  std::string username;
  i64 addedAt = 0;
};

enum class AppEvent {
  Repaint,
  ChatsChanged,
  MessagesChanged,  // a = chat id
  FileChanged,      // a = file id
  AuthChanged,
  Ready,
  Closed,
  OpenChat  // a = chat id
};

class App {
 public:
  static App& get();

  bool init(HINSTANCE hInstance);
  void shutdown();

  HINSTANCE hInst = nullptr;
  std::string exeDir;
  std::wstring exeDirW;
  std::string tdataDir;
  std::string logPath;
  std::wstring tdDllPathW;

  std::string settingsPath() const { return tdataDir + "/settings.json"; }
  std::string accountsPath() const { return tdataDir + "/accounts.json"; }
  std::string accountTdDir(const std::string& id) const { return tdataDir + "/td/" + id; }
  std::string accountStorePath(const std::string& id) const { return tdataDir + "/td/" + id + "/search.sqlite"; }
  std::string filesDir() const { return tdataDir + "/files"; }

  // Settings (TG Bot Preferences)
  Settings settings;
  Palette palette() const { return paletteFor(settings.dark); }
  void saveSettings();
  void notifySettingsChanged();

  // Accounts
  std::vector<Account> accounts;
  std::string activeAccountId;
  void loadAccounts();
  bool saveAccounts();
  Account* findAccount(const std::string& id);

  // Session / auth state
  TdClient td;
  Store store;
  std::map<i64, UserInfo> users;
  std::map<i64, ChatInfo> chats;
  std::map<int, FileInfo> files;
  UserInfo me;
  bool hasMe = false;
  i64 myId = 0;
  bool authReady = false;
  bool sessionActive = false;
  bool interactiveLogin = false;
  bool tokenSubmitted = false;
  std::string authStateName;
  std::string authError;
  std::string connectionState = "connecting";
  std::string currentAccountId;
  std::string pendingAccountId;  // new account id being verified (not yet in accounts)
  int pendingApiId = 0;
  std::string pendingApiHash;
  std::string pendingToken;
  std::string pendingTitle;
  std::string pendingUsername;

  bool isAwaitingToken() const {
    return sessionActive && !authReady && authStateName == "authorizationStateWaitPhoneNumber" && !tokenSubmitted;
  }
  bool isSignedIn() const { return authReady && hasMe; }

  // Active chat view (owned here so events and windows share one source)
  i64 activeChatId = 0;
  std::vector<Message> activeMessages;
  bool hasMoreHistory = true;
  bool historyLoading = false;
  i64 scrollToMessageId = 0;  // UI: scroll to this message once rendered
  i64 pendingViewerMessageId = 0;  // UI: open photo viewer when its full file finishes downloading
  i64 pendingOpenDocMessageId = 0; // UI: open document when download completes
  i64 pendingSaveAsMessageId = 0;  // UI: prompt Save As when download completes

  // UI event hook
  std::function<void(AppEvent, i64, i64)> onEvent;
  std::function<void(const std::string&)> onToast;
  void emit(AppEvent ev, i64 a = 0, i64 b = 0) {
    if (onEvent) onEvent(ev, a, b);
  }
  void toast(const std::string& text) {
    if (onToast) onToast(text);
  }

  // Session control
  void startLogin(int apiId, const std::string& apiHash, const std::string& token, const std::string& existingAccountId);
  void submitToken(const std::string& token);
  void openAccount(const std::string& accountId);
  void closeSession(bool emitClosed);
  void logOutActiveAccount();
  void removeAccount(const std::string& id);

  // Chats & messages
  void openChat(i64 chatId);
  void jumpToMessage(i64 chatId, i64 messageId);
  void closeActiveChat();
  void loadOlderHistory();
  void refreshChatsFromServer();
  void sendText(const std::string& text);
  void sendFilePath(const std::string& pathUtf8);
  void clickInlineButton(i64 chatId, i64 messageId, const InlineButton& b);
  void downloadFile(int fileId, int priority);
  std::string fileLocalPath(int fileId);
  void ensureAvatar(int fileId);
  void ensureThumb(int fileId);
  int editCount(i64 chatId, i64 messageId) { return store.countEdits(chatId, messageId); }
  std::vector<SearchHit> searchLocalMessages(const std::string& q, int limit) { return store.searchMessages(q, limit); }

  // Export (TG Bot Preferences → Export History)
  bool exportHistoryJson(const std::string& pathUtf8);
  bool exportHistoryTxt(const std::string& pathUtf8);

  // Merge a TDLib chat JSON into the chat model (also used by remote @username search).
  void applyChatJson(const Json& chatJson);
  std::string friendlyAuthError(int code, const std::string& message);
  std::string friendlyTdError(int code, const std::string& message);

  bool isShuttingDown() const { return shuttingDown_; }

 private:
  static LRESULT CALLBACK dispatchProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  void onTdPump();
  void processUpdate(const Json& u);
  void onAuthorizationState(const Json& state);
  void onSessionReady();
  void resetSessionState();
  void openStoreFor(const std::string& accountId);
  void loadChatsFromStore();
  void handleNewMessage(const Json& msgJson);
  void handleDeleteMessages(i64 chatId, const std::vector<i64>& ids);
  void handleContentChanged(i64 chatId, i64 messageId);
  void handleMessageEdited(i64 chatId, i64 messageId);
  void handleSendSucceeded(const Json& msgJson, i64 oldId);
  void handleSendFailed(const Json& msgJson, i64 oldId);
  void handleFileUpdate(const Json& fileJson);
  void mergeMessageIntoActive(const Message& m);
  void removeFromActive(i64 chatId, i64 messageId);
  void requestHistory(i64 chatId, i64 fromId, int offset, int limit, bool onlyLocal,
                      std::function<void(std::vector<Message>)> cb);
  void ensureChat(i64 chatId);
  void ensureUser(i64 userId);
  void updateChatFromMessage(const Message& m);
  void requestThumbForMessages();
  Message messageFromRow(const MessageRow& row);

  HWND dispatchHwnd_ = nullptr;
  int sessionGen = 0;
  bool shuttingDown_ = false;
  bool closedSeen_ = false;
  bool meRequested_ = false;
  std::set<i64> requestedChats_;
  std::set<i64> requestedUsers_;
  std::set<int> requestedFiles_;
};

// Global application instance used across the UI modules.
inline App& app = App::get();

}  // namespace tbc
