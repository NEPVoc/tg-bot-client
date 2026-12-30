#include "models.h"

#include <algorithm>

namespace tbc {

std::string UserInfo::fullName() const {
  std::string n = firstName;
  if (!lastName.empty()) {
    if (!n.empty()) n += " ";
    n += lastName;
  }
  if (n.empty()) n = username;
  if (n.empty()) n = "User";
  return n;
}

namespace {

int fileIdFromFileObj(const Json& file) {
  if (!file.isObject()) return 0;
  return static_cast<int>(file.i64("id", 0));
}

std::string fileLocalPath(const Json& file) {
  const Json& local = file.get("local");
  if (!local.isObject()) return "";
  if (local.boolean("is_downloading_completed", false)) return local.str("path");
  return "";
}

// Chooses a display thumbnail from TDLib photo sizes: smallest size >= 320px wide, else the largest.
int pickPhotoSize(const Json& sizes, int* outW, int* outH) {
  int bestSmall = 0, smallW = 0, smallH = 0;
  int bestLarge = 0, largeW = 0, largeH = 0;
  for (const auto& s : sizes.items()) {
    int w = s.i32("width", 0), h = s.i32("height", 0);
    int fid = fileIdFromFileObj(s.get("photo"));
    if (!fid) fid = static_cast<int>(s.i64("file_id", 0));
    if (!fid) continue;
    if (w >= 320 && (bestSmall == 0 || w < smallW)) {
      bestSmall = fid;
      smallW = w;
      smallH = h;
    }
    if (w >= largeW) {
      bestLarge = fid;
      largeW = w;
      largeH = h;
    }
  }
  int fid = bestSmall ? bestSmall : bestLarge;
  if (outW) *outW = bestSmall ? smallW : largeW;
  if (outH) *outH = bestSmall ? smallH : largeH;
  return fid;
}

std::string originText(const Json& origin, const std::map<i64, UserInfo>& users,
                       const std::map<i64, ChatInfo>& chats) {
  if (!origin.isObject()) return "";
  std::string t = origin.str("@type");
  if (t == "messageOriginUser") {
    auto it = users.find(origin.i64("sender_user_id"));
    return it != users.end() ? it->second.fullName() : "User";
  }
  if (t == "messageOriginHiddenUser") return origin.str("sender_name");
  if (t == "messageOriginChat") {
    std::string sig = origin.str("author_signature");
    if (!sig.empty()) return sig;
    auto it = chats.find(origin.i64("sender_chat_id"));
    return it != chats.end() ? it->second.title : "Chat";
  }
  if (t == "messageOriginChannel") {
    std::string sig = origin.str("author_signature");
    if (!sig.empty()) return sig;
    auto it = chats.find(origin.i64("chat_id"));
    return it != chats.end() ? it->second.title : "Channel";
  }
  return "";
}

}  // namespace

void applyUser(const Json& user, std::map<i64, UserInfo>& users) {
  UserInfo u;
  u.id = user.i64("id");
  if (u.id == 0) return;
  u.firstName = user.str("first_name");
  u.lastName = user.str("last_name");
  const Json& unames = user.get("usernames");
  if (unames.isObject()) {
    const Json& active = unames.get("active_usernames");
    if (active.isArray() && !active.items().empty()) u.username = active.items().front().asString();
  }
  const Json& type = user.get("type");
  u.isBot = type.str("@type") == "userTypeBot";
  const Json& photo = user.get("profile_photo");
  if (photo.isObject()) {
    const Json& smallFile = photo.get("small");
    u.photoFileId = fileIdFromFileObj(smallFile);
    u.photoPath = fileLocalPath(smallFile);
  }
  auto it = users.find(u.id);
  if (it != users.end()) {
    if (u.photoFileId == 0) {
      u.photoFileId = it->second.photoFileId;
      u.photoPath = it->second.photoPath;
    }
  }
  users[u.id] = u;
}

ChatInfo parseChat(const Json& chat, const std::map<i64, UserInfo>& users) {
  ChatInfo c;
  c.id = chat.i64("id");
  c.title = chat.str("title");
  const Json& type = chat.get("type");
  std::string tt = type.str("@type");
  if (tt == "chatTypePrivate") {
    c.type = "private";
    c.userId = type.i64("user_id");
  } else if (tt == "chatTypeBasicGroup") {
    c.type = "basicGroup";
  } else if (tt == "chatTypeSupergroup") {
    c.type = "supergroup";
  } else if (tt == "chatTypeSecret") {
    c.type = "secret";
  }
  if (c.type == "private") {
    auto it = users.find(c.userId);
    if (it != users.end()) {
      if (c.title.empty()) c.title = it->second.fullName();
      c.username = it->second.username;
    }
    if (c.title.empty()) c.title = "User " + std::to_string(c.userId);
  }
  const Json& photo = chat.get("photo");
  if (photo.isObject()) {
    const Json& smallFile = photo.get("small");
    c.photoFileId = fileIdFromFileObj(smallFile);
    c.photoPath = fileLocalPath(smallFile);
  }
  c.unread = chat.i32("unread_count", 0);
  const Json& last = chat.get("last_message");
  if (last.isObject() && last.has("id")) {
    c.lastMessageId = last.i64("id");
    c.lastDate = last.i64("date");
    c.lastOutgoing = last.boolean("is_outgoing", false);
  }
  return c;
}

MsgKind contentKind(const Json& content) {
  std::string t = content.str("@type");
  if (t == "messageText") return MsgKind::Text;
  if (t == "messagePhoto") return MsgKind::Photo;
  if (t == "messageDocument") return MsgKind::Document;
  if (t == "messageSticker") return MsgKind::Sticker;
  if (t == "messageVideo") return MsgKind::Video;
  if (t == "messageAnimation") return MsgKind::Animation;
  if (t == "messageVoiceNote") return MsgKind::Voice;
  if (t == "messageAudio") return MsgKind::Audio;
  if (t == "messageVideoNote") return MsgKind::VideoNote;
  if (t == "messagePoll") return MsgKind::Poll;
  if (t == "messageLocation") return MsgKind::Location;
  if (t == "messageContact") return MsgKind::Contact;
  return MsgKind::Unsupported;
}

std::string contentPlainText(const Json& content) {
  std::string t = content.str("@type");
  if (t == "messageText") return content.get("text").str("text");
  if (t == "messagePhoto") return content.get("caption").str("text");
  if (t == "messageDocument") return content.get("caption").str("text");
  if (t == "messageVideo") return content.get("caption").str("text");
  if (t == "messageAnimation") return content.get("caption").str("text");
  if (t == "messageVoiceNote") return content.get("caption").str("text");
  if (t == "messageAudio") return content.get("caption").str("text");
  if (t == "messagePoll") return content.get("question").str("text");
  if (t == "messageSticker") return content.get("sticker").str("emoji");
  return "";
}

std::string messagePreview(const Message& m) {
  auto clean = [](const std::string& s) { return singleLine(s, 120); };
  switch (m.kind) {
    case MsgKind::Text:
      return clean(m.text);
    case MsgKind::Photo:
      return m.text.empty() ? "Photo" : clean(m.text);
    case MsgKind::Document:
      return m.fileName.empty() ? "File" : clean(m.fileName);
    case MsgKind::Sticker:
      return m.stickerEmoji.empty() ? "Sticker" : m.stickerEmoji + " Sticker";
    case MsgKind::Video:
      return m.text.empty() ? "Video" : clean(m.text);
    case MsgKind::Animation:
      return m.text.empty() ? "GIF" : clean(m.text);
    case MsgKind::Voice:
      return "Voice message";
    case MsgKind::Audio:
      return m.fileName.empty() ? "Audio" : clean(m.fileName);
    case MsgKind::VideoNote:
      return "Video message";
    case MsgKind::Poll:
      return clean("Poll: " + m.text);
    case MsgKind::Location:
      return "Location";
    case MsgKind::Contact:
      return "Contact";
    default:
      return "Unsupported message";
  }
}

void parseMessage(const Json& m, Message& out, const std::map<i64, UserInfo>& users,
                  const std::map<i64, ChatInfo>& chats, i64 myId) {
  out = Message();
  out.id = m.i64("id");
  out.chatId = m.i64("chat_id");
  out.outgoing = m.boolean("is_outgoing", false);
  out.date = m.i64("date");
  out.editDate = m.i64("edit_date");
  out.hasRaw = true;
  out.raw = m.dump();

  const Json& sender = m.get("sender_id");
  std::string st = sender.str("@type");
  if (st == "messageSenderUser") {
    out.senderId = sender.i64("user_id");
    out.senderIsChat = false;
    auto it = users.find(out.senderId);
    if (it != users.end()) out.senderName = it->second.fullName();
  } else if (st == "messageSenderChat") {
    out.senderId = sender.i64("chat_id");
    out.senderIsChat = true;
    auto it = chats.find(out.senderId);
    if (it != chats.end()) out.senderName = it->second.title;
  }
  if (out.outgoing && out.senderName.empty()) out.senderName = "Bot";

  const Json& sending = m.get("sending_state");
  if (sending.isObject()) {
    std::string ss = sending.str("@type");
    if (ss == "messageSendingStatePending") {
      out.sendingState = 1;
    } else if (ss == "messageSendingStateFailed") {
      out.sendingState = 2;
      const Json& err = sending.get("error");
      out.sendError = err.isObject() ? err.str("message") : "";
    }
  }

  const Json& forward = m.get("forward_info");
  if (forward.isObject()) {
    out.forwardFrom = originText(forward.get("origin"), users, chats);
  }

  const Json& replyTo = m.get("reply_to");
  if (replyTo.isObject() && replyTo.str("@type") == "messageReplyToMessage") {
    out.reply.messageId = replyTo.i64("message_id");
    const Json& rc = replyTo.get("content");
    if (rc.isObject()) out.reply.text = singleLine(contentPlainText(rc), 100);
  }

  const Json& content = m.get("content");
  out.kind = contentKind(content);
  std::string ct = content.str("@type");

  if (ct == "messageText") {
    out.text = content.get("text").str("text");
  } else if (ct == "messagePhoto") {
    out.text = content.get("caption").str("text");
    const Json& photo = content.get("photo");
    const Json& sizes = photo.get("sizes");
    out.thumbFileId = pickPhotoSize(sizes, &out.mediaWidth, &out.mediaHeight);
    out.fullFileId = pickPhotoSize(sizes, nullptr, nullptr);
    for (const auto& s : sizes.items()) {
      int fid = fileIdFromFileObj(s.get("photo"));
      if (!fid) fid = static_cast<int>(s.i64("file_id", 0));
      if (fid == out.thumbFileId) out.thumbPath = fileLocalPath(s.get("photo"));
    }
    // full size = last (largest) entry
    int bestW = 0;
    for (const auto& s : sizes.items()) {
      int w = s.i32("width", 0);
      int fid = fileIdFromFileObj(s.get("photo"));
      if (!fid) fid = static_cast<int>(s.i64("file_id", 0));
      if (fid && w >= bestW) {
        bestW = w;
        out.fullFileId = fid;
      }
    }
    for (const auto& s : sizes.items()) {
      int fid = fileIdFromFileObj(s.get("photo"));
      if (!fid) fid = static_cast<int>(s.i64("file_id", 0));
      if (fid == out.fullFileId) {
        int fw = s.i32("width", 0), fh = s.i32("height", 0);
        if (out.mediaWidth == 0) {
          out.mediaWidth = fw;
          out.mediaHeight = fh;
        }
      }
    }
  } else if (ct == "messageDocument") {
    const Json& doc = content.get("document");
    out.text = content.get("caption").str("text");
    out.fileName = doc.str("file_name");
    out.mime = doc.str("mime_type");
    const Json& file = doc.get("document");
    out.fileId = fileIdFromFileObj(file);
    out.fileSize = file.i64("size", 0);
    out.filePath = fileLocalPath(file);
    const Json& thumb = doc.get("thumbnail");
    if (thumb.isObject()) {
      out.thumbFileId = fileIdFromFileObj(thumb.get("file"));
      out.thumbPath = fileLocalPath(thumb.get("file"));
      out.mediaWidth = thumb.i32("width", 0);
      out.mediaHeight = thumb.i32("height", 0);
    }
    if (out.fileName.empty()) {
      if (out.mime == "application/pdf") out.fileName = "Document.pdf";
      else out.fileName = "File";
    }
  } else if (ct == "messageSticker") {
    const Json& stk = content.get("sticker");
    out.stickerEmoji = stk.str("emoji");
    out.mediaWidth = stk.i32("width", 0);
    out.mediaHeight = stk.i32("height", 0);
    const Json& thumb = stk.get("thumbnail");
    if (thumb.isObject()) {
      out.thumbFileId = fileIdFromFileObj(thumb.get("file"));
    }
    if (!out.thumbFileId) out.thumbFileId = fileIdFromFileObj(stk.get("sticker"));
  } else if (ct == "messageVideo") {
    const Json& v = content.get("video");
    out.text = content.get("caption").str("text");
    out.fileName = v.str("file_name");
    out.mime = v.str("mime_type");
    out.duration = v.i32("duration", 0);
    out.mediaWidth = v.i32("width", 0);
    out.mediaHeight = v.i32("height", 0);
    const Json& file = v.get("video");
    out.fileId = fileIdFromFileObj(file);
    out.fileSize = file.i64("size", 0);
    out.filePath = fileLocalPath(file);
    const Json& thumb = v.get("thumbnail");
    if (thumb.isObject()) {
      out.thumbFileId = fileIdFromFileObj(thumb.get("file"));
      out.thumbPath = fileLocalPath(thumb.get("file"));
    }
    if (out.fileName.empty()) out.fileName = "Video.mp4";
  } else if (ct == "messageAnimation") {
    const Json& a = content.get("animation");
    out.text = content.get("caption").str("text");
    out.fileName = a.str("file_name");
    out.mime = a.str("mime_type");
    out.duration = a.i32("duration", 0);
    out.mediaWidth = a.i32("width", 0);
    out.mediaHeight = a.i32("height", 0);
    const Json& file = a.get("animation");
    out.fileId = fileIdFromFileObj(file);
    out.fileSize = file.i64("size", 0);
    out.filePath = fileLocalPath(file);
    const Json& thumb = a.get("thumbnail");
    if (thumb.isObject()) {
      out.thumbFileId = fileIdFromFileObj(thumb.get("file"));
      out.thumbPath = fileLocalPath(thumb.get("file"));
    }
    if (out.fileName.empty()) out.fileName = "Animation.mp4";
  } else if (ct == "messageVoiceNote") {
    const Json& vn = content.get("voice_note");
    out.text = content.get("caption").str("text");
    out.duration = vn.i32("duration", 0);
    out.fileName = "Voice message";
    out.mime = vn.str("mime_type");
    const Json& file = vn.get("voice");
    out.fileId = fileIdFromFileObj(file);
    out.fileSize = file.i64("size", 0);
    out.filePath = fileLocalPath(file);
  } else if (ct == "messageAudio") {
    const Json& au = content.get("audio");
    out.text = content.get("caption").str("text");
    out.duration = au.i32("duration", 0);
    out.fileName = au.str("file_name");
    if (out.fileName.empty()) out.fileName = au.str("title", "Audio");
    out.mime = au.str("mime_type");
    const Json& file = au.get("audio");
    out.fileId = fileIdFromFileObj(file);
    out.fileSize = file.i64("size", 0);
    out.filePath = fileLocalPath(file);
    const Json& thumb = au.get("album_cover_thumbnail");
    if (thumb.isObject()) {
      out.thumbFileId = fileIdFromFileObj(thumb.get("file"));
      out.thumbPath = fileLocalPath(thumb.get("file"));
    }
  } else if (ct == "messageVideoNote") {
    const Json& vn = content.get("video_note");
    out.duration = vn.i32("duration", 0);
    out.fileName = "Video message";
    const Json& file = vn.get("video");
    out.fileId = fileIdFromFileObj(file);
    out.fileSize = file.i64("size", 0);
    out.filePath = fileLocalPath(file);
    const Json& thumb = vn.get("thumbnail");
    if (thumb.isObject()) {
      out.thumbFileId = fileIdFromFileObj(thumb.get("file"));
      out.thumbPath = fileLocalPath(thumb.get("file"));
    }
  } else if (ct == "messagePoll") {
    out.text = content.get("question").str("text");
  } else if (ct == "messageLocation") {
    out.text = "Location";
  } else if (ct == "messageContact") {
    const Json& c = content.get("contact");
    out.text = c.str("first_name") + " " + c.str("last_name") + "\n" + c.str("phone_number");
  } else {
    out.kind = MsgKind::Unsupported;
  }

  const Json& markup = m.get("reply_markup");
  if (markup.isObject() && markup.str("@type") == "replyMarkupInlineKeyboard") {
    const Json& rows = markup.get("rows");
    for (const auto& row : rows.items()) {
      std::vector<InlineButton> r;
      for (const auto& btn : row.items()) {
        InlineButton b;
        b.text = btn.str("text");
        const Json& type = btn.get("type");
        std::string bt = type.str("@type");
        if (bt == "inlineKeyboardButtonTypeCallback") {
          b.type = "callback";
          b.data = type.str("data");
        } else if (bt == "inlineKeyboardButtonTypeUrl") {
          b.type = "url";
          b.url = type.str("url");
        } else if (bt == "inlineKeyboardButtonTypeWebApp") {
          b.type = "webapp";
          b.url = type.str("url");
        } else if (bt == "inlineKeyboardButtonTypeLoginUrl") {
          b.type = "url";
          b.url = type.str("url");
        } else if (bt == "inlineKeyboardButtonTypeCopyText") {
          b.type = "copy";
          b.data = type.str("text");
        } else if (bt == "inlineKeyboardButtonTypeSwitchInline") {
          b.type = "switch";
          b.data = type.str("query");
        } else if (bt == "inlineKeyboardButtonTypeCallbackGame") {
          b.type = "game";
        } else {
          b.type = "other";
        }
        r.push_back(std::move(b));
      }
      if (!r.empty()) out.buttons.push_back(std::move(r));
    }
  }
}

std::string inlineButtonDataDecoded(const InlineButton& b) {
  if (b.type == "callback") return base64Decode(b.data);
  return b.data;
}

}  // namespace tbc
