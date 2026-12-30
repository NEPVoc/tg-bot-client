#include "store.h"

#include <sqlite3.h>

#include <cstring>

namespace tbc {

namespace {

std::string colText(sqlite3_stmt* st, int idx) {
  const unsigned char* p = sqlite3_column_text(st, idx);
  if (!p) return "";
  return std::string(reinterpret_cast<const char*>(p), static_cast<size_t>(sqlite3_column_bytes(st, idx)));
}

std::string likePattern(const std::string& q) {
  std::string out = "%";
  for (char c : q) {
    if (c == '%' || c == '_' || c == '\\') out.push_back('\\');
    out.push_back(c);
  }
  out.push_back('%');
  return out;
}

class Stmt {
 public:
  Stmt(sqlite3* db, const char* sql) {
    if (sqlite3_prepare_v2(db, sql, -1, &st_, nullptr) != SQLITE_OK) st_ = nullptr;
  }
  ~Stmt() {
    if (st_) sqlite3_finalize(st_);
  }
  bool ok() const { return st_ != nullptr; }
  sqlite3_stmt* get() const { return st_; }
  void text(int idx, const std::string& s) {
    sqlite3_bind_text(st_, idx, s.data(), static_cast<int>(s.size()), SQLITE_TRANSIENT);
  }
  void i64(int idx, int64_t v) { sqlite3_bind_int64(st_, idx, v); }
  void i32(int idx, int v) { sqlite3_bind_int(st_, idx, v); }
  bool step() { return sqlite3_step(st_) == SQLITE_ROW; }
  void run() { sqlite3_step(st_); }

 private:
  sqlite3_stmt* st_ = nullptr;
};

MessageRow readMessageRow(sqlite3_stmt* st, int offset = 0) {
  MessageRow r;
  r.chatId = sqlite3_column_int64(st, offset + 0);
  r.messageId = sqlite3_column_int64(st, offset + 1);
  r.senderId = sqlite3_column_int64(st, offset + 2);
  r.senderName = colText(st, offset + 3);
  r.outgoing = sqlite3_column_int(st, offset + 4) != 0;
  r.date = sqlite3_column_int64(st, offset + 5);
  r.editDate = sqlite3_column_int64(st, offset + 6);
  r.text = colText(st, offset + 7);
  r.preview = colText(st, offset + 8);
  r.kind = sqlite3_column_int(st, offset + 9);
  r.isDeleted = sqlite3_column_int(st, offset + 10) != 0;
  r.deletedAt = sqlite3_column_int64(st, offset + 11);
  r.raw = colText(st, offset + 12);
  return r;
}

const char* kMsgCols =
    "chat_id, message_id, sender_id, sender_name, outgoing, date, edit_date, text, preview, kind, is_deleted, "
    "deleted_at, raw";

ChatInfo readChatRow(sqlite3_stmt* st) {
  ChatInfo c;
  c.id = sqlite3_column_int64(st, 0);
  c.title = colText(st, 1);
  c.username = colText(st, 2);
  c.type = colText(st, 3);
  c.userId = sqlite3_column_int64(st, 4);
  c.photoFileId = sqlite3_column_int(st, 5);
  c.photoPath = colText(st, 6);
  c.lastDate = sqlite3_column_int64(st, 7);
  c.lastText = colText(st, 8);
  c.lastMessageId = sqlite3_column_int64(st, 9);
  c.lastOutgoing = sqlite3_column_int(st, 10) != 0;
  c.unread = sqlite3_column_int(st, 11);
  return c;
}

const char* kChatCols =
    "chat_id, title, username, type, user_id, photo_file_id, photo_path, last_date, last_text, last_message_id, "
    "last_outgoing, unread";

}  // namespace

Store::Store() = default;
Store::~Store() { close(); }

void Store::exec(const char* sql) {
  if (db_) sqlite3_exec(db_, sql, nullptr, nullptr, nullptr);
}

bool Store::open(const std::string& pathUtf8) {
  close();
  if (sqlite3_open_v2(pathUtf8.c_str(), &db_, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK) {
    if (db_) sqlite3_close(db_);
    db_ = nullptr;
    return false;
  }
  sqlite3_busy_timeout(db_, 3000);
  exec("PRAGMA journal_mode=WAL;");
  exec("PRAGMA synchronous=NORMAL;");
  exec(
      "CREATE TABLE IF NOT EXISTS chats("
      "chat_id INTEGER PRIMARY KEY, title TEXT NOT NULL DEFAULT '', username TEXT NOT NULL DEFAULT '', "
      "type TEXT NOT NULL DEFAULT '', user_id INTEGER NOT NULL DEFAULT 0, photo_file_id INTEGER NOT NULL DEFAULT 0, "
      "photo_path TEXT NOT NULL DEFAULT '', last_date INTEGER NOT NULL DEFAULT 0, last_text TEXT NOT NULL DEFAULT '', "
      "last_message_id INTEGER NOT NULL DEFAULT 0, last_outgoing INTEGER NOT NULL DEFAULT 0, "
      "unread INTEGER NOT NULL DEFAULT 0);");
  exec(
      "CREATE TABLE IF NOT EXISTS messages("
      "chat_id INTEGER NOT NULL, message_id INTEGER NOT NULL, sender_id INTEGER NOT NULL DEFAULT 0, "
      "sender_name TEXT NOT NULL DEFAULT '', outgoing INTEGER NOT NULL DEFAULT 0, date INTEGER NOT NULL DEFAULT 0, "
      "edit_date INTEGER NOT NULL DEFAULT 0, text TEXT NOT NULL DEFAULT '', preview TEXT NOT NULL DEFAULT '', "
      "kind INTEGER NOT NULL DEFAULT 0, is_deleted INTEGER NOT NULL DEFAULT 0, deleted_at INTEGER NOT NULL DEFAULT 0, "
      "raw TEXT NOT NULL DEFAULT '', PRIMARY KEY(chat_id, message_id));");
  exec("CREATE INDEX IF NOT EXISTS idx_messages_chat_date ON messages(chat_id, date, message_id);");
  exec(
      "CREATE TABLE IF NOT EXISTS message_edits("
      "id INTEGER PRIMARY KEY AUTOINCREMENT, chat_id INTEGER NOT NULL, message_id INTEGER NOT NULL, "
      "text TEXT NOT NULL, edit_date INTEGER NOT NULL DEFAULT 0, saved_at INTEGER NOT NULL DEFAULT 0);");
  exec("CREATE INDEX IF NOT EXISTS idx_edits_msg ON message_edits(chat_id, message_id);");
  return true;
}

void Store::close() {
  if (db_) {
    sqlite3_close(db_);
    db_ = nullptr;
  }
}

void Store::upsertChat(const ChatInfo& c) {
  if (!db_) return;
  Stmt s(db_,
         "INSERT INTO chats(chat_id, title, username, type, user_id, photo_file_id, photo_path, last_date, last_text, "
         "last_message_id, last_outgoing, unread) VALUES(?,?,?,?,?,?,?,?,?,?,?,?) "
         "ON CONFLICT(chat_id) DO UPDATE SET title=CASE WHEN excluded.title<>'' THEN excluded.title ELSE chats.title END, "
         "username=CASE WHEN excluded.username<>'' THEN excluded.username ELSE chats.username END, "
         "type=CASE WHEN excluded.type<>'' THEN excluded.type ELSE chats.type END, "
         "user_id=CASE WHEN excluded.user_id<>0 THEN excluded.user_id ELSE chats.user_id END, "
         "photo_file_id=CASE WHEN excluded.photo_file_id<>0 THEN excluded.photo_file_id ELSE chats.photo_file_id END, "
         "photo_path=CASE WHEN excluded.photo_path<>'' THEN excluded.photo_path ELSE chats.photo_path END, "
         "last_date=MAX(chats.last_date, excluded.last_date), "
         "last_text=CASE WHEN excluded.last_date>=chats.last_date AND excluded.last_text<>'' THEN excluded.last_text ELSE chats.last_text END, "
         "last_message_id=CASE WHEN excluded.last_date>=chats.last_date AND excluded.last_message_id<>0 THEN excluded.last_message_id ELSE chats.last_message_id END, "
         "last_outgoing=CASE WHEN excluded.last_date>=chats.last_date THEN excluded.last_outgoing ELSE chats.last_outgoing END;");
  if (!s.ok()) return;
  s.i64(1, c.id);
  s.text(2, c.title);
  s.text(3, c.username);
  s.text(4, c.type);
  s.i64(5, c.userId);
  s.i32(6, c.photoFileId);
  s.text(7, c.photoPath);
  s.i64(8, c.lastDate);
  s.text(9, c.lastText);
  s.i64(10, c.lastMessageId);
  s.i32(11, c.lastOutgoing ? 1 : 0);
  s.i32(12, c.unread);
  s.run();
}

ChatInfo Store::getChat(i64 chatId) {
  ChatInfo c;
  if (!db_) return c;
  Stmt s(db_, (std::string("SELECT ") + kChatCols + " FROM chats WHERE chat_id=?").c_str());
  if (!s.ok()) return c;
  s.i64(1, chatId);
  if (s.step()) return readChatRow(s.get());
  return c;
}

std::vector<ChatInfo> Store::listChats() {
  std::vector<ChatInfo> out;
  if (!db_) return out;
  Stmt s(db_, (std::string("SELECT ") + kChatCols + " FROM chats ORDER BY last_date DESC, chat_id DESC").c_str());
  if (!s.ok()) return out;
  while (s.step()) out.push_back(readChatRow(s.get()));
  return out;
}

void Store::setChatUnread(i64 chatId, int unread) {
  if (!db_) return;
  Stmt s(db_, "UPDATE chats SET unread=? WHERE chat_id=?");
  if (!s.ok()) return;
  s.i32(1, unread);
  s.i64(2, chatId);
  s.run();
}

void Store::setChatLast(i64 chatId, const std::string& lastText, i64 lastDate, i64 lastMessageId, bool outgoing) {
  if (!db_) return;
  Stmt s(db_,
         "UPDATE chats SET last_text=?, last_date=?, last_message_id=?, last_outgoing=? WHERE chat_id=?");
  if (!s.ok()) return;
  s.text(1, lastText);
  s.i64(2, lastDate);
  s.i64(3, lastMessageId);
  s.i32(4, outgoing ? 1 : 0);
  s.i64(5, chatId);
  s.run();
}

void Store::deleteChat(i64 chatId) {
  if (!db_) return;
  Stmt s(db_, "DELETE FROM chats WHERE chat_id=?");
  if (s.ok()) {
    s.i64(1, chatId);
    s.run();
  }
}

std::vector<ChatInfo> Store::searchChats(const std::string& query, int limit) {
  std::vector<ChatInfo> out;
  if (!db_) return out;
  Stmt s(db_, (std::string("SELECT ") + kChatCols +
               " FROM chats WHERE title LIKE ? ESCAPE '\\' OR username LIKE ? ESCAPE '\\' "
               "ORDER BY last_date DESC LIMIT ?")
                  .c_str());
  if (!s.ok()) return out;
  std::string pat = likePattern(query);
  s.text(1, pat);
  s.text(2, pat);
  s.i32(3, limit);
  while (s.step()) out.push_back(readChatRow(s.get()));
  return out;
}

void Store::upsertMessage(const Message& m) { upsertMessageCore(m, false); }

void Store::upsertMessageKeepDeleted(const Message& m) { upsertMessageCore(m, true); }

void Store::upsertMessageCore(const Message& m, bool keepDeleted) {
  if (!db_) return;
  Stmt s(db_,
         "INSERT INTO messages(chat_id, message_id, sender_id, sender_name, outgoing, date, edit_date, text, preview, kind, "
         "is_deleted, deleted_at, raw) VALUES(?,?,?,?,?,?,?,?,?,?,0,0,?) "
         "ON CONFLICT(chat_id, message_id) DO UPDATE SET sender_id=excluded.sender_id, "
         "sender_name=CASE WHEN excluded.sender_name<>'' THEN excluded.sender_name ELSE messages.sender_name END, "
         "outgoing=excluded.outgoing, date=excluded.date, edit_date=excluded.edit_date, text=excluded.text, "
         "preview=excluded.preview, kind=excluded.kind, "
         "is_deleted=CASE WHEN ?=1 THEN messages.is_deleted ELSE 0 END, "
         "deleted_at=CASE WHEN ?=1 THEN messages.deleted_at ELSE 0 END, "
         "raw=CASE WHEN excluded.raw<>'' THEN excluded.raw ELSE messages.raw END;");
  if (!s.ok()) return;
  s.i64(1, m.chatId);
  s.i64(2, m.id);
  s.i64(3, m.senderId);
  s.text(4, m.senderName);
  s.i32(5, m.outgoing ? 1 : 0);
  s.i64(6, m.date);
  s.i64(7, m.editDate);
  s.text(8, m.text);
  s.text(9, messagePreview(m));
  s.i32(10, static_cast<int>(m.kind));
  s.text(11, m.hasRaw ? m.raw : "");
  // The two CASE WHEN placeholders follow the VALUES list in SQL text order.
  s.i32(12, keepDeleted ? 1 : 0);
  s.i32(13, keepDeleted ? 1 : 0);
  s.run();
}

void Store::markDeleted(i64 chatId, const std::vector<i64>& ids, i64 deletedAt) {
  if (!db_) return;
  for (i64 id : ids) {
    Stmt s(db_, "UPDATE messages SET is_deleted=1, deleted_at=? WHERE chat_id=? AND message_id=?");
    if (!s.ok()) continue;
    s.i64(1, deletedAt);
    s.i64(2, chatId);
    s.i64(3, id);
    s.run();
  }
}

void Store::hardDeleteMessages(i64 chatId, const std::vector<i64>& ids) {
  if (!db_) return;
  for (i64 id : ids) {
    Stmt s(db_, "DELETE FROM messages WHERE chat_id=? AND message_id=?");
    if (!s.ok()) continue;
    s.i64(1, chatId);
    s.i64(2, id);
    s.run();
  }
}

std::vector<MessageRow> Store::getMessages(i64 chatId, int limit, bool olderThanGiven, i64 beforeDate, i64 beforeId) {
  std::vector<MessageRow> out;
  if (!db_) return out;
  sqlite3_stmt* st = nullptr;
  std::string sql;
  if (olderThanGiven) {
    sql = std::string("SELECT ") + kMsgCols +
          " FROM messages WHERE chat_id=? AND (date<? OR (date=? AND message_id<?)) "
          "ORDER BY date DESC, message_id DESC LIMIT ?";
  } else {
    sql = std::string("SELECT ") + kMsgCols + " FROM messages WHERE chat_id=? ORDER BY date DESC, message_id DESC LIMIT ?";
  }
  if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) return out;
  sqlite3_bind_int64(st, 1, chatId);
  if (olderThanGiven) {
    sqlite3_bind_int64(st, 2, beforeDate);
    sqlite3_bind_int64(st, 3, beforeDate);
    sqlite3_bind_int64(st, 4, beforeId);
    sqlite3_bind_int(st, 5, limit);
  } else {
    sqlite3_bind_int(st, 2, limit);
  }
  while (sqlite3_step(st) == SQLITE_ROW) out.push_back(readMessageRow(st));
  sqlite3_finalize(st);
  std::reverse(out.begin(), out.end());
  return out;
}

MessageRow Store::getMessage(i64 chatId, i64 messageId) {
  MessageRow r;
  if (!db_) return r;
  Stmt s(db_, (std::string("SELECT ") + kMsgCols + " FROM messages WHERE chat_id=? AND message_id=?").c_str());
  if (!s.ok()) return r;
  s.i64(1, chatId);
  s.i64(2, messageId);
  if (s.step()) return readMessageRow(s.get());
  return r;
}

std::vector<SearchHit> Store::searchMessages(const std::string& query, int limit) {
  std::vector<SearchHit> out;
  if (!db_ || query.empty()) return out;
  std::string sql = std::string("SELECT m.") + "chat_id, m.message_id, m.sender_id, m.sender_name, m.outgoing, m.date, "
                    "m.edit_date, m.text, m.preview, m.kind, m.is_deleted, m.deleted_at, m.raw, "
                    "IFNULL(c.title,'') FROM messages m LEFT JOIN chats c ON c.chat_id=m.chat_id "
                    "WHERE m.text LIKE ? ESCAPE '\\' OR m.preview LIKE ? ESCAPE '\\' OR m.sender_name LIKE ? ESCAPE '\\' "
                    "ORDER BY m.date DESC LIMIT ?";
  Stmt s(db_, sql.c_str());
  if (!s.ok()) return out;
  std::string pat = likePattern(query);
  s.text(1, pat);
  s.text(2, pat);
  s.text(3, pat);
  s.i32(4, limit);
  while (s.step()) {
    SearchHit h;
    h.message = readMessageRow(s.get(), 0);
    h.chatTitle = colText(s.get(), 13);
    out.push_back(std::move(h));
  }
  return out;
}

std::vector<SearchHit> Store::listDeleted(int limit) {
  std::vector<SearchHit> out;
  if (!db_) return out;
  std::string sql = std::string("SELECT ") + kMsgCols +
                    ", IFNULL(c.title,'') FROM messages m LEFT JOIN chats c ON c.chat_id=m.chat_id "
                    "WHERE m.is_deleted=1 ORDER BY m.deleted_at DESC LIMIT ?";
  // Note: kMsgCols columns are unqualified; build explicit qualified list instead.
  sql = "SELECT m.chat_id, m.message_id, m.sender_id, m.sender_name, m.outgoing, m.date, m.edit_date, m.text, "
        "m.preview, m.kind, m.is_deleted, m.deleted_at, m.raw, IFNULL(c.title,'') "
        "FROM messages m LEFT JOIN chats c ON c.chat_id=m.chat_id "
        "WHERE m.is_deleted=1 ORDER BY m.deleted_at DESC LIMIT ?";
  Stmt s(db_, sql.c_str());
  if (!s.ok()) return out;
  s.i32(1, limit);
  while (s.step()) {
    SearchHit h;
    h.message = readMessageRow(s.get(), 0);
    h.chatTitle = colText(s.get(), 13);
    out.push_back(std::move(h));
  }
  return out;
}

int Store::clearDeleted() {
  if (!db_) return 0;
  Stmt s(db_, "DELETE FROM messages WHERE is_deleted=1");
  if (!s.ok()) return 0;
  s.run();
  return sqlite3_changes(db_);
}

std::vector<SearchHit> Store::listEditedMessages(int limit) {
  std::vector<SearchHit> out;
  if (!db_) return out;
  const char* sql =
      "SELECT m.chat_id, m.message_id, m.sender_id, m.sender_name, m.outgoing, m.date, m.edit_date, m.text, m.preview, "
      "m.kind, m.is_deleted, m.deleted_at, m.raw, IFNULL(c.title,'') "
      "FROM messages m LEFT JOIN chats c ON c.chat_id=m.chat_id "
      "WHERE EXISTS(SELECT 1 FROM message_edits e WHERE e.chat_id=m.chat_id AND e.message_id=m.message_id) "
      "ORDER BY m.date DESC LIMIT ?";
  Stmt s(db_, sql);
  if (!s.ok()) return out;
  s.i32(1, limit);
  while (s.step()) {
    SearchHit h;
    h.message = readMessageRow(s.get(), 0);
    h.chatTitle = colText(s.get(), 13);
    out.push_back(std::move(h));
  }
  return out;
}

void Store::addEdit(i64 chatId, i64 messageId, const std::string& oldText, i64 oldEditDate, i64 savedAt) {
  if (!db_) return;
  Stmt s(db_,
         "INSERT INTO message_edits(chat_id, message_id, text, edit_date, saved_at) VALUES(?,?,?,?,?)");
  if (!s.ok()) return;
  s.i64(1, chatId);
  s.i64(2, messageId);
  s.text(3, oldText);
  s.i64(4, oldEditDate);
  s.i64(5, savedAt);
  s.run();
}

std::vector<EditEntry> Store::getEdits(i64 chatId, i64 messageId) {
  std::vector<EditEntry> out;
  if (!db_) return out;
  const char* sql =
      "SELECT e.chat_id, e.message_id, e.text, e.edit_date, e.saved_at, IFNULL(c.title,'') FROM message_edits e "
      "LEFT JOIN chats c ON c.chat_id=e.chat_id WHERE e.chat_id=? AND e.message_id=? ORDER BY e.saved_at ASC, e.id ASC";
  Stmt s(db_, sql);
  if (!s.ok()) return out;
  s.i64(1, chatId);
  s.i64(2, messageId);
  while (s.step()) {
    EditEntry e;
    e.chatId = sqlite3_column_int64(s.get(), 0);
    e.messageId = sqlite3_column_int64(s.get(), 1);
    e.text = colText(s.get(), 2);
    e.editDate = sqlite3_column_int64(s.get(), 3);
    e.savedAt = sqlite3_column_int64(s.get(), 4);
    e.chatTitle = colText(s.get(), 5);
    out.push_back(std::move(e));
  }
  return out;
}

int Store::countEdits(i64 chatId, i64 messageId) {
  if (!db_) return 0;
  Stmt s(db_, "SELECT COUNT(*) FROM message_edits WHERE chat_id=? AND message_id=?");
  if (!s.ok()) return 0;
  s.i64(1, chatId);
  s.i64(2, messageId);
  if (s.step()) return sqlite3_column_int(s.get(), 0);
  return 0;
}

int Store::clearEdits() {
  if (!db_) return 0;
  Stmt s(db_, "DELETE FROM message_edits");
  if (!s.ok()) return 0;
  s.run();
  return sqlite3_changes(db_);
}

void Store::forEachMessage(const std::function<void(const MessageRow&)>& fn) {
  if (!db_) return;
  Stmt s(db_, "SELECT chat_id, message_id, sender_id, sender_name, outgoing, date, edit_date, text, preview, kind, "
              "is_deleted, deleted_at, raw FROM messages ORDER BY chat_id ASC, date ASC, message_id ASC");
  if (!s.ok()) return;
  while (s.step()) fn(readMessageRow(s.get()));
}

int Store::messageCount() {
  if (!db_) return 0;
  Stmt s(db_, "SELECT COUNT(*) FROM messages");
  if (!s.ok()) return 0;
  if (s.step()) return sqlite3_column_int(s.get(), 0);
  return 0;
}

void Store::deleteAccountData() {
  if (!db_) return;
  exec("DELETE FROM message_edits;");
  exec("DELETE FROM messages;");
  exec("DELETE FROM chats;");
}

}  // namespace tbc
