// Data model shared by the TDLib event layer, the local SQLite cache and the UI.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "common.h"
#include "json.h"

namespace tbc {

struct UserInfo {
  i64 id = 0;
  std::string firstName;
  std::string lastName;
  std::string username;
  int photoFileId = 0;
  std::string photoPath;
  bool isBot = false;
  std::string fullName() const;
};

struct ChatInfo {
  i64 id = 0;
  std::string title;
  std::string username;
  std::string type;  // private / basicGroup / supergroup / channel / secret
  i64 userId = 0;    // peer user id for private chats
  int photoFileId = 0;
  std::string photoPath;
  i64 lastDate = 0;
  std::string lastText;
  i64 lastMessageId = 0;
  bool lastOutgoing = false;
  int unread = 0;
};

struct FileInfo {
  int id = 0;
  i64 size = 0;
  i64 expectedSize = 0;
  i64 downloaded = 0;
  std::string path;
  bool downloading = false;
  bool completed = false;
};

struct InlineButton {
  std::string text;
  std::string type;  // callback / url / webapp / copy / switch / game / other
  std::string data;  // callback data (base64 from TDLib) or copy text
  std::string url;
};

enum class MsgKind {
  Text,
  Photo,
  Document,
  Sticker,
  Video,
  Animation,
  Voice,
  Audio,
  VideoNote,
  Poll,
  Location,
  Contact,
  Unsupported
};

struct ReplyPreview {
  i64 messageId = 0;
  std::string text;
};

struct Message {
  i64 id = 0;
  i64 chatId = 0;
  i64 senderId = 0;
  bool senderIsChat = false;
  bool outgoing = false;
  i64 date = 0;
  i64 editDate = 0;
  MsgKind kind = MsgKind::Text;

  std::string text;  // message text or media caption
  std::string fileName;
  std::string mime;
  i64 fileSize = 0;
  int fileId = 0;
  int thumbFileId = 0;
  int fullFileId = 0;
  std::string thumbPath;  // local path known from the message JSON at parse time
  std::string filePath;
  int mediaWidth = 0;
  int mediaHeight = 0;
  int duration = 0;
  std::string stickerEmoji;

  std::vector<std::vector<InlineButton>> buttons;
  int sendingState = 0;  // 0 none, 1 pending, 2 failed
  std::string sendError;
  std::string senderName;
  std::string forwardFrom;
  ReplyPreview reply;

  bool isDeleted = false;
  i64 deletedAt = 0;
  bool hasRaw = false;
  std::string raw;

  bool isEdited() const { return editDate > 0; }
  bool isMediaKind() const {
    return kind == MsgKind::Photo || kind == MsgKind::Document || kind == MsgKind::Sticker || kind == MsgKind::Video ||
           kind == MsgKind::Animation || kind == MsgKind::Voice || kind == MsgKind::Audio || kind == MsgKind::VideoNote;
  }
};

// Parsing TDLib JSON objects into the model above.
ChatInfo parseChat(const Json& chat, const std::map<i64, UserInfo>& users);
void applyUser(const Json& userJson, std::map<i64, UserInfo>& users);
void parseMessage(const Json& msgJson, Message& out, const std::map<i64, UserInfo>& users,
                  const std::map<i64, ChatInfo>& chats, i64 myId);
std::string contentPlainText(const Json& content);
MsgKind contentKind(const Json& content);
std::string messagePreview(const Message& m);
std::string inlineButtonDataDecoded(const InlineButton& b);

}  // namespace tbc
