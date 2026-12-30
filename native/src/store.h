// Local SQLite cache under tdata/: chat list snapshot, every message ever seen
// (with deleted markers for Save Deleted Messages), edit history and search.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "common.h"
#include "models.h"

struct sqlite3;

namespace tbc {

enum class StoreMsgKind : int {};  // (kind stored as int of MsgKind)

struct MessageRow {
  i64 chatId = 0;
  i64 messageId = 0;
  i64 senderId = 0;
  std::string senderName;
  bool outgoing = false;
  i64 date = 0;
  i64 editDate = 0;
  std::string text;
  std::string preview;
  int kind = 0;
  bool isDeleted = false;
  i64 deletedAt = 0;
  std::string raw;
};

struct EditEntry {
  i64 chatId = 0;
  i64 messageId = 0;
  std::string text;
  i64 editDate = 0;
  i64 savedAt = 0;
  std::string chatTitle;
};

struct SearchHit {
  MessageRow message;
  std::string chatTitle;
};

class Store {
 public:
  Store();
  ~Store();
  Store(const Store&) = delete;
  Store& operator=(const Store&) = delete;

  bool open(const std::string& pathUtf8);
  void close();
  bool isOpen() const { return db_ != nullptr; }

  // Chats
  void upsertChat(const ChatInfo& c);
  ChatInfo getChat(i64 chatId);
  std::vector<ChatInfo> listChats();
  void setChatUnread(i64 chatId, int unread);
  void setChatLast(i64 chatId, const std::string& lastText, i64 lastDate, i64 lastMessageId, bool outgoing);
  void deleteChat(i64 chatId);
  std::vector<ChatInfo> searchChats(const std::string& query, int limit);

  // Messages
  void upsertMessage(const Message& m);
  // Refreshes a message from TDLib without clearing a saved deleted marker.
  void upsertMessageKeepDeleted(const Message& m);
  void markDeleted(i64 chatId, const std::vector<i64>& ids, i64 deletedAt);
  void hardDeleteMessages(i64 chatId, const std::vector<i64>& ids);
  std::vector<MessageRow> getMessages(i64 chatId, int limit, bool olderThanGiven = false, i64 beforeDate = 0,
                                      i64 beforeId = 0);
  MessageRow getMessage(i64 chatId, i64 messageId);
  std::vector<SearchHit> searchMessages(const std::string& query, int limit);
  std::vector<SearchHit> listDeleted(int limit);
  int clearDeleted();
  std::vector<SearchHit> listEditedMessages(int limit);

  // Edit history
  void addEdit(i64 chatId, i64 messageId, const std::string& oldText, i64 oldEditDate, i64 savedAt);
  std::vector<EditEntry> getEdits(i64 chatId, i64 messageId);
  int countEdits(i64 chatId, i64 messageId);
  int clearEdits();

  // Export helper: calls fn for every message ordered by chat and date.
  void forEachMessage(const std::function<void(const MessageRow&)>& fn);

  // Maintenance
  int messageCount();
  void deleteAccountData();

 private:
  void exec(const char* sql);
  void upsertMessageCore(const Message& m, bool keepDeleted);
  sqlite3* db_ = nullptr;
};

}  // namespace tbc
