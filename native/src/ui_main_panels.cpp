// Overlay panels, menus, context menu, dialogs and user actions for MainWindow.
#include "ui_main.h"

#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <filesystem>

#include "common.h"
#include "gfx.h"
#include "log.h"

namespace tbc {

namespace {
std::wstring editText(HWND h) {
  if (!h) return L"";
  int len = GetWindowTextLengthW(h);
  std::wstring s(len + 1, L'\0');
  GetWindowTextW(h, &s[0], len + 1);
  s.resize(len);
  return s;
}

const char* kindName(MsgKind k) {
  switch (k) {
    case MsgKind::Text: return "Text";
    case MsgKind::Photo: return "Photo";
    case MsgKind::Document: return "Document";
    case MsgKind::Sticker: return "Sticker";
    case MsgKind::Video: return "Video";
    case MsgKind::Animation: return "Animation";
    case MsgKind::Voice: return "Voice message";
    case MsgKind::Audio: return "Audio";
    case MsgKind::VideoNote: return "Video message";
    case MsgKind::Poll: return "Poll";
    case MsgKind::Location: return "Location";
    case MsgKind::Contact: return "Contact";
    default: return "Unsupported";
  }
}

std::string kindPrefix(MsgKind k) {
  switch (k) {
    case MsgKind::Poll: return "Poll: ";
    case MsgKind::Location: return "Location: ";
    case MsgKind::Contact: return "Contact: ";
    default: return "";
  }
}
}  // namespace

// ---------------------------------------------------------------- actions

void MainWindow::copyToClipboard(const std::string& utf8, const std::string& toastMsg) {
  if (OpenClipboard(hwnd_)) {
    EmptyClipboard();
    std::wstring w = toWide(utf8);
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
    if (!toastMsg.empty()) toast(toastMsg);
  }
}

void MainWindow::doSendCurrent() {
  if (app.activeChatId == 0 || !app.authReady) return;
  std::wstring text = editText(msgEdit_);
  if (trim(toUtf8(text)).empty()) return;
  app.sendText(toUtf8(text));
  SetWindowTextW(msgEdit_, L"");
  updateComposerLayout();
  msgScrollBottom_ = 0;
  invalidate();
}

void MainWindow::doAttachFile() {
  if (app.activeChatId == 0 || !app.authReady) return;
  std::vector<wchar_t> file(32768, L'\0');
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = hwnd_;
  ofn.lpstrFilter = L"All files\0*.*\0Images\0*.jpg;*.jpeg;*.png;*.webp;*.gif;*.bmp\0";
  ofn.lpstrFile = file.data();
  ofn.nMaxFile = static_cast<DWORD>(file.size());
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
  ofn.lpstrTitle = L"Send a photo or file";
  if (GetOpenFileNameW(&ofn)) {
    app.sendFilePath(toUtf8(std::wstring(file.data())));
    msgScrollBottom_ = 0;
    invalidate();
  }
}

void MainWindow::doOpenDoc(const Message& m) {
  if (m.fileId == 0) return;
  std::string path = app.fileLocalPath(m.fileId);
  if (path.empty()) {
    auto it = app.files.find(m.fileId);
    if (it != app.files.end() && it->second.completed) path = it->second.path;
  }
  if (path.empty() && !m.filePath.empty()) {
    std::error_code ec;
    if (std::filesystem::exists(std::filesystem::path(toWide(m.filePath)), ec)) path = m.filePath;
  }
  if (!path.empty()) {
    ShellExecuteW(nullptr, L"open", toWide(path).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return;
  }
  app.pendingOpenDocMessageId = m.id;
  app.downloadFile(m.fileId, 16);
  toast("Downloading\u2026");
}

void MainWindow::doOpenPhoto(const Message& m) {
  int fid = m.fullFileId ? m.fullFileId : m.thumbFileId;
  if (fid == 0) {
    std::string p = app.fileLocalPath(m.thumbFileId);
    if (p.empty()) p = m.thumbPath.empty() ? m.filePath : m.thumbPath;
    if (!p.empty()) {
      viewerPath_ = p;
      overlay_ = Overlay::PhotoViewer;
      invalidate();
    }
    return;
  }
  std::string path = app.fileLocalPath(fid);
  if (path.empty() && fid == m.thumbFileId) path = m.thumbPath;
  if (!path.empty()) {
    viewerPath_ = path;
    overlay_ = Overlay::PhotoViewer;
    invalidate();
    return;
  }
  app.pendingViewerMessageId = m.id;
  app.downloadFile(fid, 16);
  toast("Downloading photo\u2026");
}

void MainWindow::doSaveAs(const Message& m) {
  int fid = m.fileId ? m.fileId : (m.fullFileId ? m.fullFileId : m.thumbFileId);
  if (fid == 0) {
    toast("Nothing to save for this message");
    return;
  }
  std::string src = app.fileLocalPath(fid);
  if (src.empty()) {
    auto it = app.files.find(fid);
    if (it != app.files.end() && it->second.completed) src = it->second.path;
  }
  if (src.empty() && m.fileId == fid) src = m.filePath;
  if (src.empty() && m.thumbFileId == fid) src = m.thumbPath;
  if (src.empty()) {
    app.pendingSaveAsMessageId = m.id;
    app.downloadFile(fid, 16);
    toast("Downloading\u2026");
    return;
  }
  std::string defName = m.fileName;
  if (defName.empty()) defName = (m.kind == MsgKind::Photo ? "photo.jpg" : "file.bin");
  std::vector<wchar_t> file(1024, L'\0');
  std::wstring wdef = toWide(defName);
  wcsncpy_s(file.data(), file.size(), wdef.c_str(), _TRUNCATE);
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = hwnd_;
  ofn.lpstrFile = file.data();
  ofn.nMaxFile = static_cast<DWORD>(file.size());
  ofn.lpstrFilter = L"All files\0*.*\0";
  ofn.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_EXPLORER;
  ofn.lpstrTitle = L"Save file as";
  if (GetSaveFileNameW(&ofn)) {
    std::wstring dest(file.data());
    if (CopyFileW(toWide(src).c_str(), dest.c_str(), FALSE)) {
      std::wstring name = dest;
      size_t sl = name.find_last_of(L"\\/");
      if (sl != std::wstring::npos) name = name.substr(sl + 1);
      toast("Saved " + toUtf8(name));
    } else {
      toast("Could not save the file");
    }
  }
}

void MainWindow::doExport(bool json) {
  std::string stamp = formatFullDate(nowSeconds()).substr(0, 10);
  std::string defName = "tg-bot-client-history-" + stamp + (json ? ".json" : ".txt");
  std::vector<wchar_t> file(1024, L'\0');
  std::wstring wdef = toWide(defName);
  wcsncpy_s(file.data(), file.size(), wdef.c_str(), _TRUNCATE);
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = hwnd_;
  ofn.lpstrFile = file.data();
  ofn.nMaxFile = static_cast<DWORD>(file.size());
  ofn.lpstrFilter = json ? L"JSON\0*.json\0All files\0*.*\0" : L"Text\0*.txt\0All files\0*.*\0";
  ofn.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_EXPLORER;
  ofn.lpstrTitle = L"Export local chat history";
  if (!GetSaveFileNameW(&ofn)) return;
  bool ok = json ? app.exportHistoryJson(toUtf8(std::wstring(file.data())))
                 : app.exportHistoryTxt(toUtf8(std::wstring(file.data())));
  toast(ok ? "Chat history exported" : "Export failed");
}

void MainWindow::onSearchChanged() {
  searchQuery_ = trim(toUtf8(editText(searchEdit_)));
  remoteStatus_.clear();
  remoteChatId_ = 0;
  remoteUser_.clear();
  rebuildSearch();
  updateSearchLayout();
  if (hwnd_) KillTimer(hwnd_, 2);
  if (!searchQuery_.empty() && searchQuery_[0] == '@' && searchQuery_.size() >= 4 && hwnd_) {
    SetTimer(hwnd_, 2, 380, nullptr);
  }
  invalidate();
}

void MainWindow::rebuildSearch() {
  searchItems_.clear();
  if (searchQuery_.empty()) return;
  const std::string& q = searchQuery_;
  bool isAt = q[0] == '@';
  if (isAt) {
    std::string uname = q.substr(1);
    size_t sp = uname.find(' ');
    if (sp != std::string::npos) uname = uname.substr(0, sp);
    if (!uname.empty()) {
      if (remoteChatId_ != 0 && remoteUser_ == uname) {
        auto it = app.chats.find(remoteChatId_);
        SideItem si;
        si.type = 0;
        si.chatId = remoteChatId_;
        si.title = it != app.chats.end() ? it->second.title : uname;
        si.username = it != app.chats.end() ? it->second.username : uname;
        si.snippet = it != app.chats.end() ? it->second.lastText : "";
        searchItems_.push_back(si);
      } else {
        SideItem si;
        si.type = 2;
        si.title = "@" + uname;
        si.snippet = remoteStatus_.empty() ? "Search on Telegram" : remoteStatus_;
        searchItems_.push_back(si);
      }
    }
  }
  // Local chats
  std::vector<ChatInfo> chatHits = app.store.searchChats(q, 12);
  bool stripAt = isAt && q.size() > 1;
  if (stripAt) {
    for (const auto& c : app.store.searchChats(q.substr(1), 12)) {
      bool dup = false;
      for (const auto& existing : chatHits) {
        if (existing.id == c.id) dup = true;
      }
      if (!dup) chatHits.push_back(c);
    }
  }
  for (const auto& c : chatHits) {
    if (isAt && c.id == remoteChatId_) continue;
    SideItem si;
    si.type = 0;
    si.chatId = c.id;
    si.title = c.title;
    si.username = c.username;
    si.snippet = c.lastText;
    si.date = c.lastDate;
    searchItems_.push_back(si);
  }
  // Local messages
  for (const auto& hit : app.store.searchMessages(q, 40)) {
    SideItem si;
    si.type = 1;
    si.chatId = hit.message.chatId;
    si.messageId = hit.message.messageId;
    si.title = hit.chatTitle.empty() ? ("Chat " + std::to_string(hit.message.chatId)) : hit.chatTitle;
    si.snippet = singleLine(hit.message.preview.empty() ? hit.message.text : hit.message.preview, 90);
    si.date = hit.message.date;
    si.deleted = hit.message.isDeleted;
    searchItems_.push_back(si);
  }
}

void MainWindow::resolveRemote(const std::string& query) {
  if (query.empty() || query[0] != '@' || !app.authReady) return;
  std::string uname = query.substr(1);
  size_t sp = uname.find(' ');
  if (sp != std::string::npos) uname = uname.substr(0, sp);
  if (uname.empty()) return;
  remoteUser_ = uname;
  remoteStatus_ = "Searching\u2026";
  rebuildSearch();
  invalidate();
  Json q = Json::object();
  q.set("@type", "searchPublicChat");
  q.set("username", uname);
  app.td.sendRequest(q, [this, uname](const Json& r) {
    if (remoteUser_ != uname) return;
    if (r.str("@type") == "error") {
      remoteStatus_ = app.friendlyTdError(r.i32("code"), r.str("message"));
      remoteChatId_ = 0;
      rebuildSearch();
      invalidate();
      return;
    }
    app.applyChatJson(r);
    remoteChatId_ = r.i64("id");
    remoteStatus_.clear();
    rebuildSearch();
    invalidate();
  });
}

void MainWindow::doSearchEnter() {
  if (searchQuery_.empty()) return;
  if (searchQuery_[0] == '@') {
    if (remoteChatId_ != 0 && remoteUser_ == searchQuery_.substr(1)) {
      i64 id = remoteChatId_;
      SetWindowTextW(searchEdit_, L"");
      jumpTo(id, 0);
      return;
    }
    resolveRemote(searchQuery_);
    return;
  }
  for (const auto& it : searchItems_) {
    if (it.type == 0) {
      SetWindowTextW(searchEdit_, L"");
      jumpTo(it.chatId, 0);
      return;
    }
    if (it.type == 1) {
      SetWindowTextW(searchEdit_, L"");
      jumpTo(it.chatId, it.messageId);
      return;
    }
  }
}

void MainWindow::jumpTo(i64 chatId, i64 messageId) {
  closeOverlay();
  msgScrollBottom_ = 0;
  if (messageId != 0) {
    app.jumpToMessage(chatId, messageId);
  } else {
    app.openChat(chatId);
  }
  if (msgEdit_) SetFocus(msgEdit_);
  layoutEdits();
  invalidate();
}

void MainWindow::openOverlay(Overlay o) {
  overlay_ = o;
  panelScroll_ = 0;
  if (o == Overlay::DeletedViewer) refreshDeletedViewer();
  invalidate();
}

void MainWindow::closeOverlay() {
  overlay_ = Overlay::None;
  ctxMessageId_ = 0;
  draggingScroll_ = false;
  invalidate();
}

void MainWindow::refreshDeletedViewer() {
  deletedItems_ = app.store.listDeleted(300);
  editedItems_ = app.store.listEditedMessages(300);
}

void MainWindow::handlePrefToggle(int idx) {
  switch (idx) {
    case 0:
      app.settings.saveDeleted = !app.settings.saveDeleted;
      toast(std::string("Save Deleted Messages: ") + (app.settings.saveDeleted ? "On" : "Off"));
      break;
    case 1:
      app.settings.saveEdits = !app.settings.saveEdits;
      toast(std::string("Save Edit History: ") + (app.settings.saveEdits ? "On" : "Off"));
      break;
    case 2:
      app.settings.keepDeletedMedia = !app.settings.keepDeletedMedia;
      toast(std::string("Keep Deleted Media: ") + (app.settings.keepDeletedMedia ? "On" : "Off"));
      break;
    case 3:
      app.settings.compactChatList = !app.settings.compactChatList;
      break;
    case 4:
      app.settings.showSeconds = !app.settings.showSeconds;
      break;
    case 5:
      app.settings.showIds = !app.settings.showIds;
      break;
    default:
      break;
  }
  app.saveSettings();
  invalidate();
}

void MainWindow::switchAccount(int index) {
  if (index < 0 || index >= static_cast<int>(app.accounts.size())) return;
  const std::string id = app.accounts[index].id;
  closeOverlay();
  if (id == app.currentAccountId && app.authReady) return;
  msgScrollBottom_ = 0;
  app.openAccount(id);
  invalidate();
}

void MainWindow::handleCtxItem(const std::string& id) {
  const Message* m = findMessage(ctxMessageId_);
  if (!m && id != "info" && id != "edits") {
    closeOverlay();
    return;
  }
  if (id == "copy_text") {
    std::string text = m->text;
    if (text.empty()) text = messagePreview(*m);
    copyToClipboard(text, "Text copied");
  } else if (id == "copy_json") {
    std::string raw = m && m->hasRaw ? m->raw : app.store.getMessage(app.activeChatId, ctxMessageId_).raw;
    copyToClipboard(raw, "Message JSON copied");
  } else if (id == "copy_id") {
    copyToClipboard(std::to_string(ctxMessageId_), "Message ID copied");
  } else if (id == "copy_chat_id") {
    copyToClipboard(std::to_string(app.activeChatId), "Chat ID copied");
  } else if (id == "copy_username") {
    std::string uname;
    auto it = app.chats.find(app.activeChatId);
    if (it != app.chats.end()) uname = it->second.username;
    if (uname.empty() && m) uname = m->senderName;
    copyToClipboard(uname, uname.empty() ? "No username to copy" : "Copied @" + uname);
  } else if (id == "info") {
    overlay_ = Overlay::MessageInfo;
  } else if (id == "edits") {
    overlay_ = Overlay::EditHistory;
  } else if (id == "save_as" && m) {
    closeOverlay();
    doSaveAs(*m);
    return;
  }
  if (id != "info" && id != "edits") closeOverlay();
  else invalidate();
}

void MainWindow::handleClick(const Hit& h) {
  switch (h.type) {
    case HitType::Hamburger:
      overlay_ = overlay_ == Overlay::Menu ? Overlay::None : Overlay::Menu;
      invalidate();
      break;
    case HitType::SearchClear:
      SetWindowTextW(searchEdit_, L"");
      break;
    case HitType::SearchField:
      if (searchEdit_) SetFocus(searchEdit_);
      break;
    case HitType::ChatRow:
      overlay_ = Overlay::None;
      msgScrollBottom_ = 0;
      app.openChat(h.a);
      if (msgEdit_) SetFocus(msgEdit_);
      layoutEdits();
      invalidate();
      break;
    case HitType::SearchResult:
      if (h.idx < 0) {
        SetWindowTextW(searchEdit_, L"");
      } else if (h.b != 0) {
        jumpTo(h.a, h.b);
      } else {
        SetWindowTextW(searchEdit_, L"");
        jumpTo(h.a, 0);
      }
      break;
    case HitType::SearchOpenRemote:
      resolveRemote(searchQuery_);
      break;
    case HitType::MenuNewAccount:
      closeOverlay();
      if (requestAccountManager) requestAccountManager();
      break;
    case HitType::MenuAccount:
      if (h.s == app.currentAccountId && app.authReady) {
        closeOverlay();
      } else {
        closeOverlay();
        msgScrollBottom_ = 0;
        app.openAccount(h.s);
        invalidate();
      }
      break;
    case HitType::MenuPrefs:
      openOverlay(Overlay::Prefs);
      break;
    case HitType::MenuExport:
      closeOverlay();
      doExport(true);
      break;
    case HitType::MenuDataFolder:
      closeOverlay();
      ShellExecuteW(nullptr, L"open", toWide(app.tdataDir).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      break;
    case HitType::MenuLogout:
      closeOverlay();
      app.logOutActiveAccount();
      break;
    case HitType::MenuAbout:
      openOverlay(Overlay::About);
      break;
    case HitType::CtxItem:
      handleCtxItem(h.s);
      break;
    case HitType::SendBtn:
      doSendCurrent();
      break;
    case HitType::AttachBtn:
      doAttachFile();
      break;
    case HitType::FieldClick:
      if (msgEdit_) SetFocus(msgEdit_);
      break;
    case HitType::MsgButton: {
      const Message* m = findMessage(h.a);
      if (m) {
        int r = h.idx / 10;
        int c = h.idx % 10;
        if (r >= 0 && r < static_cast<int>(m->buttons.size()) && c >= 0 && c < static_cast<int>(m->buttons[r].size())) {
          app.clickInlineButton(m->chatId, m->id, m->buttons[r][c]);
        }
      }
      break;
    }
    case HitType::MsgPhoto: {
      const Message* m = findMessage(h.a);
      if (m) doOpenPhoto(*m);
      break;
    }
    case HitType::MsgDoc: {
      const Message* m = findMessage(h.a);
      if (m) doOpenDoc(*m);
      break;
    }
    case HitType::MsgSaveAs: {
      const Message* m = findMessage(h.a);
      if (m) doSaveAs(*m);
      break;
    }
    case HitType::OverlayClose:
      closeOverlay();
      break;
    case HitType::PrefToggle:
      handlePrefToggle(h.idx);
      break;
    case HitType::PrefTheme:
      app.settings.dark = h.idx == 0;
      app.saveSettings();
      recreateEditResources();
      applyThemeToTitleBar();
      invalidate();
      break;
    case HitType::PrefFontMinus:
    case HitType::PrefFontPlus: {
      double fs = app.settings.fontScale + (h.type == HitType::PrefFontPlus ? 0.05 : -0.05);
      fs = std::clamp(fs, 0.85, 1.30);
      app.settings.fontScale = std::round(fs * 100.0) / 100.0;
      app.saveSettings();
      updateComposerLayout();
      layoutEdits();
      invalidate();
      break;
    }
    case HitType::PrefOpenDeleted:
      openOverlay(Overlay::DeletedViewer);
      break;
    case HitType::PrefExportJson:
      doExport(true);
      break;
    case HitType::PrefExportTxt:
      doExport(false);
      break;
    case HitType::PrefOpenData:
      ShellExecuteW(nullptr, L"open", toWide(app.tdataDir).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      break;
    case HitType::DeletedTab:
      deletedTab_ = h.idx;
      panelScroll_ = 0;
      invalidate();
      break;
    case HitType::DeletedClear: {
      int n = app.store.clearDeleted();
      refreshDeletedViewer();
      panelScroll_ = 0;
      toast("Deleted history cleared (" + std::to_string(n) + ")");
      invalidate();
      break;
    }
    case HitType::DeletedItem:
      jumpTo(h.a, h.b);
      break;
    case HitType::InfoCopyJson: {
      std::string raw;
      if (const Message* m = findMessage(ctxMessageId_)) raw = m->hasRaw ? m->raw : "";
      if (raw.empty()) raw = app.store.getMessage(app.activeChatId, ctxMessageId_).raw;
      copyToClipboard(raw, "Message JSON copied");
      break;
    }
    case HitType::InfoCopyIds: {
      copyToClipboard(std::to_string(app.activeChatId) + " " + std::to_string(ctxMessageId_), "Chat ID & Message ID copied");
      break;
    }
    case HitType::ViewerArea:
      closeOverlay();
      break;
    default:
      break;
  }
}

void MainWindow::demoOpenOverlay(const std::string& name, i64 messageId) {
  if (name == "menu") overlay_ = Overlay::Menu;
  else if (name == "prefs") overlay_ = Overlay::Prefs;
  else if (name == "deleted") { refreshDeletedViewer(); overlay_ = Overlay::DeletedViewer; }
  else if (name == "info") { ctxMessageId_ = messageId; overlay_ = Overlay::MessageInfo; }
  else if (name == "edits") { ctxMessageId_ = messageId; overlay_ = Overlay::EditHistory; }
  else if (name == "about") overlay_ = Overlay::About;
  else if (name == "ctx") { ctxMessageId_ = messageId; ctxX_ = 640; ctxY_ = 300; overlay_ = Overlay::CtxMenu; }
  else overlay_ = Overlay::None;
  invalidate();
}

// ---------------------------------------------------------------- shared drawing helpers

void MainWindow::drawPanelBase(float x, float y, float w, float h, const Palette& pal) {
  gfx.fillRect(x - 1, y - 1, w + 2, h + 2, pal.panelBorder, 15);
  gfx.fillRect(x, y, w, h, pal.panelBg, 14);
}

void MainWindow::drawSwitch(float x, float y, bool on, const Palette& pal) {
  gfx.fillRect(x, y, 42, 24, on ? pal.switchOn : pal.switchOff, 12);
  float cx = on ? x + 42 - 12 : x + 12;
  gfx.fillCircle(cx, y + 12, 9, rgb(0xFF, 0xFF, 0xFF));
}

void MainWindow::paintToast(const Palette& pal, float W, float H) {
  if (toastText_.empty()) return;
  if (toastUntil_ && GetTickCount() > toastUntil_) {
    toastText_.clear();
    toastUntil_ = 0;
    return;
  }
  const float fs = static_cast<float>(app.settings.fontScale);
  float tw = 0;
  gfx.measure(toastText_, 13.5f * fs, 500, 100000, false, nullptr, &tw);
  float w = std::min(tw + 36, W - 80);
  float h = 36;
  float x = (W - w) / 2;
  float y = H - composerH_ - 58;
  gfx.fillRect(x, y, w, h, pal.toastBg, 10);
  gfx.text(toastText_, x + 8, y, w - 16, h, 13.5f * fs, pal.toastText, 500, 1, false, true, 1);
}

// ---------------------------------------------------------------- hamburger menu

void MainWindow::paintMenu(const Palette& pal, float W, float H) {
  const float fs = static_cast<float>(app.settings.fontScale);
  hits_.push_back(Hit{HitType::OverlayClose, 0, 0, W, H});

  struct Row {
    int kind;  // 0 normal item, 1 separator, 2 label, 3 account
    std::string label;
    std::string sub;
    std::string id;
    HitType hit;
    bool danger = false;
    bool checked = false;
  };
  std::vector<Row> rows;
  rows.push_back(Row{0, "New Bot Account\u2026", "", "", HitType::MenuNewAccount});
  rows.push_back(Row{1, "", "", "", HitType::None});
  if (!app.accounts.empty()) rows.push_back(Row{2, "ACCOUNTS", "", "", HitType::None});
  for (const auto& acc : app.accounts) {
    Row r{3, acc.title.empty() ? acc.username : acc.title, acc.username.empty() ? "" : "@" + acc.username, acc.id,
          HitType::MenuAccount};
    r.checked = acc.id == app.currentAccountId;
    rows.push_back(r);
  }
  rows.push_back(Row{1, "", "", "", HitType::None});
  rows.push_back(Row{0, "TG Bot Preferences", "", "", HitType::MenuPrefs});
  rows.push_back(Row{0, "Export Chat History", "", "", HitType::MenuExport});
  rows.push_back(Row{0, "Open Data Folder", "", "", HitType::MenuDataFolder});
  rows.push_back(Row{1, "", "", "", HitType::None});
  rows.push_back(Row{0, "About TG Bot Client", "", "", HitType::MenuAbout});
  rows.push_back(Row{0, "Log Out", "", "", HitType::MenuLogout, true});

  float px0 = 8, py0 = 48, pw = 308;
  float headerH = 74;
  float h = headerH + 8;
  for (const auto& r : rows) h += r.kind == 1 ? 9 : (r.kind == 2 ? 22 : (r.kind == 3 ? 42 : 36));
  h += 8;
  drawPanelBase(px0, py0, pw, h, pal);

  // Bot profile header
  {
    std::string path = app.fileLocalPath(app.me.photoFileId);
    if (path.empty()) path = app.me.photoPath;
    std::string name = app.hasMe ? app.me.fullName() : "Not signed in";
    std::string uname = app.hasMe && !app.me.username.empty() ? "@" + app.me.username : "";
    gfx.drawAvatar(path, avatarInitials(name), px0 + 16 + 22, py0 + 37, 22, avatarColorFor(app.hasMe ? app.me.id : 1), pal.avatarText);
    gfx.text(toWide(name), px0 + 72, py0 + 14, pw - 84, 22, 15 * fs, pal.text, 600, 0, false, true);
    gfx.text(toWide(uname), px0 + 72, py0 + 37, pw - 84, 18, 12.5f * fs, pal.textSecondary, 400, 0, false, true);
    gfx.fillRect(px0 + 12, py0 + headerH - 1, pw - 24, 1, pal.divider);
  }

  float y = py0 + headerH + 4;
  for (const auto& r : rows) {
    if (r.kind == 1) {
      gfx.fillRect(px0 + 12, y + 4, pw - 24, 1, pal.divider);
      y += 9;
      continue;
    }
    if (r.kind == 2) {
      gfx.text(toWide(r.label), px0 + 16, y + 2, pw - 32, 18, 10.5f * fs, pal.textSecondary, 600, 0, false, false);
      y += 22;
      continue;
    }
    float rh = r.kind == 3 ? 42 : 36;
    Hit hit{r.hit, px0 + 6, y, pw - 12, rh, 0, 0, 0, r.id};
    hits_.push_back(hit);
    bool hovered = hover_ == static_cast<int>(hits_.size()) - 1;
    if (hovered) gfx.fillRect(px0 + 6, y, pw - 12, rh, pal.menuHover, 8);
    if (r.kind == 3) {
      gfx.drawAvatar("", avatarInitials(r.label), px0 + 16 + 14, y + 21, 14, avatarColorFor(std::hash<std::string>{}(r.id)), pal.avatarText);
      gfx.text(toWide(r.label), px0 + 52, y + 4, pw - 100, 18, 14 * fs, pal.text, 500, 0, false, true);
      gfx.text(toWide(r.sub), px0 + 52, y + 21, pw - 100, 16, 11.5f * fs, pal.textSecondary, 400, 0, false, true);
      if (r.checked) {
        float cx = px0 + pw - 28, cy = y + 21;
        gfx.line(cx - 6, cy, cx - 1, cy + 5, pal.accent, 2.0f);
        gfx.line(cx - 1, cy + 5, cx + 7, cy - 5, pal.accent, 2.0f);
      }
    } else {
      gfx.text(toWide(r.label), px0 + 16, y, pw - 32, rh, 14 * fs, r.danger ? pal.danger : pal.text, 400, 0, false, true, 1);
    }
    y += rh;
  }
}

// ---------------------------------------------------------------- message context menu

void MainWindow::paintCtxMenu(const Palette& pal, float W, float H) {
  const float fs = static_cast<float>(app.settings.fontScale);
  hits_.push_back(Hit{HitType::OverlayClose, 0, 0, W, H});
  const Message* m = findMessage(ctxMessageId_);
  int edits = app.store.countEdits(app.activeChatId, ctxMessageId_);

  struct Row {
    std::string id;
    std::string label;
    bool sep = false;
    bool danger = false;
  };
  std::vector<Row> rows;
  rows.push_back(Row{"info", "Message Info"});
  if (edits > 0) rows.push_back(Row{"edits", "Edit History (" + std::to_string(edits) + ")"});
  rows.push_back(Row{"", "", true});
  rows.push_back(Row{"copy_text", "Copy Text"});
  rows.push_back(Row{"copy_json", "Copy Message JSON"});
  rows.push_back(Row{"copy_id", "Copy Message ID"});
  rows.push_back(Row{"copy_chat_id", "Copy Chat ID"});
  rows.push_back(Row{"copy_username", "Copy Username"});
  if (m && (m->fileId || m->fullFileId || m->thumbFileId)) {
    rows.push_back(Row{"", "", true});
    rows.push_back(Row{"save_as", "Save File As\u2026"});
  }

  float pw = 236;
  float h = 8;
  for (const auto& r : rows) h += r.sep ? 9 : 34;
  float px0 = std::clamp(ctxX_, 8.0f, W - pw - 8);
  float py0 = std::clamp(ctxY_, 8.0f, H - h - 8);
  drawPanelBase(px0, py0, pw, h, pal);
  float y = py0 + 4;
  for (const auto& r : rows) {
    if (r.sep) {
      gfx.fillRect(px0 + 12, y + 4, pw - 24, 1, pal.divider);
      y += 9;
      continue;
    }
    Hit hit{HitType::CtxItem, px0 + 4, y, pw - 8, 34, 0, 0, 0, r.id};
    hits_.push_back(hit);
    bool hovered = hover_ == static_cast<int>(hits_.size()) - 1;
    if (hovered) gfx.fillRect(px0 + 4, y, pw - 8, 34, pal.menuHover, 8);
    gfx.text(toWide(r.label), px0 + 16, y, pw - 28, 34, 13.5f * fs, pal.text, 400, 0, false, true, 1);
    y += 34;
  }
}

// ---------------------------------------------------------------- TG Bot Preferences

void MainWindow::paintPrefs(const Palette& pal, float W, float H) {
  const float fs = static_cast<float>(app.settings.fontScale);
  hits_.push_back(Hit{HitType::OverlayClose, 0, 0, W, H});
  gfx.fillRect(0, 0, W, H, pal.overlay);
  float pw = std::min(760.0f, W - 32);
  float ph = std::min(716.0f, H - 32);
  float px0 = (W - pw) / 2, py0 = (H - ph) / 2;
  drawPanelBase(px0, py0, pw, ph, pal);

  gfx.text(L"TG Bot Preferences", px0 + 26, py0 + 18, pw - 100, 30, 19 * fs, pal.text, 600, 0, false, true);
  {
    Hit hc{HitType::OverlayClose, px0 + pw - 48, py0 + 14, 34, 34};
    hits_.push_back(hc);
    bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
    float cx = px0 + pw - 31, cy = py0 + 31;
    gfx.fillCircle(cx, cy, 15, hov ? pal.hover : pal.panelBg);
    gfx.line(cx - 5, cy - 5, cx + 5, cy + 5, pal.textSecondary, 1.8f);
    gfx.line(cx + 5, cy - 5, cx - 5, cy + 5, pal.textSecondary, 1.8f);
  }

  float cx = px0 + 26;
  float cw = pw - 52;
  float y = py0 + 62;

  auto section = [&](const char* label) {
    y += 10;
    gfx.text(toWide(label), cx, y, cw, 16, 10.5f * fs, pal.textSecondary, 600, 0, false, false);
    y += 20;
  };
  auto rowTitle = [&](const char* title, const char* sub) {
    gfx.text(toWide(title), cx, y + 2, cw - 230, 20, 14 * fs, pal.text, 500, 0, false, true);
    gfx.text(toWide(sub), cx, y + 21, cw - 230, 16, 11.5f * fs, pal.textSecondary, 400, 0, false, true);
  };
  auto toggleRow = [&](const char* title, const char* sub, bool on, int idx) {
    rowTitle(title, sub);
    float sx = cx + cw - 44, sy = y + 9;
    drawSwitch(sx, sy, on, pal);
    hits_.push_back(Hit{HitType::PrefToggle, sx, sy, 44, 26, 0, 0, idx});
    y += 44;
  };

  section("MESSAGES");
  toggleRow("Save Deleted Messages", "Keep messages even after they are deleted in Telegram", app.settings.saveDeleted, 0);
  toggleRow("Save Edit History", "Store previous versions whenever a message is edited", app.settings.saveEdits, 1);
  toggleRow("Keep Deleted Media", "Keep downloaded photos and files of deleted messages on disk", app.settings.keepDeletedMedia, 2);

  section("APPEARANCE");
  {
    rowTitle("Theme", "Dark or light Telegram Desktop look");
    float bw = 70, bh = 28, gap = 4;
    float sx = cx + cw - (bw * 2 + gap);
    float sy = y + 8;
    for (int i = 0; i < 2; ++i) {
      bool active = (i == 0) == app.settings.dark;
      float bx = sx + i * (bw + gap);
      Hit h{HitType::PrefTheme, bx, sy, bw, bh, 0, 0, i};
      hits_.push_back(h);
      gfx.fillRect(bx, sy, bw, bh, active ? pal.switchOn : pal.fieldBg, 8);
      gfx.text(i == 0 ? L"Dark" : L"Light", bx, sy, bw, bh, 12.5f * fs, active ? pal.onAccent : pal.textSecondary, 500, 1,
               false, false, 1);
    }
    y += 44;
  }
  toggleRow("Compact Chat List", "Tighter rows in the chat list", app.settings.compactChatList, 3);
  {
    rowTitle("Font Scale", "Message and chat list text size");
    float bx = cx + cw - 140, by = y + 8, bh = 28;
    Hit hm{HitType::PrefFontMinus, bx, by, 28, bh};
    Hit hp{HitType::PrefFontPlus, bx + 112, by, 28, bh};
    hits_.push_back(hm);
    hits_.push_back(hp);
    bool hvMinus = hover_ == static_cast<int>(hits_.size()) - 2;
    bool hvPlus = hover_ == static_cast<int>(hits_.size()) - 1;
    gfx.fillRect(bx, by, 28, bh, hvMinus ? pal.hover : pal.fieldBg, 7);
    gfx.fillRect(bx + 112, by, 28, bh, hvPlus ? pal.hover : pal.fieldBg, 7);
    gfx.text(L"\u2212", bx, by, 28, bh, 16 * fs, pal.text, 500, 1, false, false, 1);
    gfx.text(L"+", bx + 112, by, 28, bh, 16 * fs, pal.text, 500, 1, false, false, 1);
    std::wstring pct = toWide(std::to_string(static_cast<int>(std::lround(app.settings.fontScale * 100)))) + L"%";
    gfx.text(pct, bx + 28, by, 84, bh, 13 * fs, pal.text, 500, 1, false, false, 1);
    y += 44;
  }

  section("TIMESTAMPS & IDS");
  toggleRow("Show Seconds in Timestamps", "Display HH:MM:SS in chats and message footers", app.settings.showSeconds, 4);
  toggleRow("Show Message / Chat IDs", "Handy for bot admins working with raw Telegram IDs", app.settings.showIds, 5);

  section("DATA");
  {
    rowTitle("Deleted & Edited Messages", "Inspect saved deleted messages and edit history across chats");
    float bw = 86, bh = 30, bx = cx + cw - bw, by = y + 7;
    Hit h{HitType::PrefOpenDeleted, bx, by, bw, bh};
    hits_.push_back(h);
    bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
    gfx.fillRect(bx, by, bw, bh, hov ? pal.btnHover : pal.fieldBg, 8);
    gfx.text(L"Open", bx, by, bw, bh, 12.5f * fs, pal.accent, 600, 1, false, false, 1);
    y += 44;
  }
  {
    rowTitle("Export Local Chat History", "Save everything in tdata/ to a JSON or TXT file");
    float bw = 64, bh = 30, gap = 6;
    float bx = cx + cw - (bw * 2 + gap), by = y + 7;
    Hit hj{HitType::PrefExportJson, bx, by, bw, bh};
    Hit ht{HitType::PrefExportTxt, bx + bw + gap, by, bw, bh};
    hits_.push_back(hj);
    hits_.push_back(ht);
    bool hvJ = hover_ == static_cast<int>(hits_.size()) - 2;
    bool hvT = hover_ == static_cast<int>(hits_.size()) - 1;
    gfx.fillRect(bx, by, bw, bh, hvJ ? pal.btnHover : pal.fieldBg, 8);
    gfx.fillRect(bx + bw + gap, by, bw, bh, hvT ? pal.btnHover : pal.fieldBg, 8);
    gfx.text(L"JSON", bx, by, bw, bh, 12.5f * fs, pal.accent, 600, 1, false, false, 1);
    gfx.text(L"TXT", bx + bw + gap, by, bw, bh, 12.5f * fs, pal.accent, 600, 1, false, false, 1);
    y += 44;
  }
  {
    rowTitle("Data Folder", "Location: tdata/ next to the executable");
    float bw = 108, bh = 30, bx = cx + cw - bw, by = y + 7;
    Hit h{HitType::PrefOpenData, bx, by, bw, bh};
    hits_.push_back(h);
    bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
    gfx.fillRect(bx, by, bw, bh, hov ? pal.btnHover : pal.fieldBg, 8);
    gfx.text(L"Open Folder", bx, by, bw, bh, 12.5f * fs, pal.accent, 600, 1, false, false, 1);
    y += 44;
  }

  // Footer
  gfx.text(L"Changes apply instantly and are saved to tdata/settings.json", cx, py0 + ph - 42, cw - 120, 32, 11.5f * fs,
           pal.textMuted, 400, 0, false, true, 1);
  {
    float bw = 92, bh = 32, bx = px0 + pw - 26 - bw, by = py0 + ph - 42;
    Hit h{HitType::OverlayClose, bx, by, bw, bh};
    hits_.push_back(h);
    bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
    gfx.fillRect(bx, by, bw, bh, hov ? pal.btnHover : pal.switchOn, 9);
    gfx.text(L"Close", bx, by, bw, bh, 13.5f * fs, pal.onAccent, 600, 1, false, false, 1);
  }
}

// ---------------------------------------------------------------- Deleted & Edited viewer

void MainWindow::paintDeletedViewer(const Palette& pal, float W, float H) {
  const float fs = static_cast<float>(app.settings.fontScale);
  hits_.push_back(Hit{HitType::OverlayClose, 0, 0, W, H});
  gfx.fillRect(0, 0, W, H, pal.overlay);
  float pw = std::min(780.0f, W - 32);
  float ph = std::min(620.0f, H - 32);
  float px0 = (W - pw) / 2, py0 = (H - ph) / 2;
  drawPanelBase(px0, py0, pw, ph, pal);

  gfx.text(L"Deleted & Edited Messages", px0 + 26, py0 + 18, pw - 100, 30, 19 * fs, pal.text, 600, 0, false, true);
  {
    Hit hc{HitType::OverlayClose, px0 + pw - 48, py0 + 14, 34, 34};
    hits_.push_back(hc);
    bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
    float cx = px0 + pw - 31, cy = py0 + 31;
    gfx.fillCircle(cx, cy, 15, hov ? pal.hover : pal.panelBg);
    gfx.line(cx - 5, cy - 5, cx + 5, cy + 5, pal.textSecondary, 1.8f);
    gfx.line(cx + 5, cy - 5, cx - 5, cy + 5, pal.textSecondary, 1.8f);
  }

  // Tabs
  float tx = px0 + 26, ty = py0 + 60, tw = 170, th = 32, tgap = 6;
  for (int i = 0; i < 2; ++i) {
    int count = i == 0 ? static_cast<int>(deletedItems_.size()) : static_cast<int>(editedItems_.size());
    std::wstring label = (i == 0 ? L"Deleted (" : L"Edited (") + toWide(std::to_string(count)) + L")";
    float bx = tx + i * (tw + tgap);
    hits_.push_back(Hit{HitType::DeletedTab, bx, ty, tw, th, 0, 0, i});
    bool active = deletedTab_ == i;
    gfx.fillRect(bx, ty, tw, th, active ? pal.switchOn : pal.fieldBg, 8);
    gfx.text(label, bx, ty, tw, th, 12.5f * fs, active ? pal.onAccent : pal.textSecondary, 600, 1, false, false, 1);
  }

  float listX = px0 + 20, listY = py0 + 104, listW = pw - 40, listH = ph - 104 - 62;
  const auto& items = deletedTab_ == 0 ? deletedItems_ : editedItems_;
  float rowH = 58;
  float maxScroll = std::max(0.0f, items.size() * rowH - listH);
  panelScroll_ = std::clamp(panelScroll_, 0.0f, maxScroll);
  gfx.pushClip(listX, listY, listW, listH);
  if (items.empty()) {
    gfx.text(deletedTab_ == 0 ? L"No deleted messages saved yet." : L"No edited messages saved yet.", listX, listY + 30,
             listW, 20, 13 * fs, pal.textMuted, 400, 1, false, false);
  }
  for (size_t i = 0; i < items.size(); ++i) {
    float ry = listY + static_cast<float>(i) * rowH - panelScroll_;
    if (ry + rowH < listY || ry > listY + listH) continue;
    const SearchHit& hit = items[i];
    Hit h{HitType::DeletedItem, listX, ry, listW, rowH, hit.message.chatId, hit.message.messageId};
    hits_.push_back(h);
    bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
    if (hov) gfx.fillRect(listX, ry, listW, rowH - 2, pal.hover, 8);
    std::string title = hit.chatTitle.empty() ? ("Chat " + std::to_string(hit.message.chatId)) : hit.chatTitle;
    std::string meta;
    if (deletedTab_ == 0) {
      meta = formatFullDate(hit.message.deletedAt);
    } else {
      meta = "edited " + formatFullDate(hit.message.editDate) + " · " + std::to_string(app.store.countEdits(hit.message.chatId, hit.message.messageId)) + " previous";
    }
    gfx.text(toWide(title), listX + 12, ry + 6, listW * 0.45f, 18, 12.5f * fs, pal.accent, 600, 0, false, true);
    gfx.text(toWide(meta), listX + listW * 0.45f, ry + 6, listW - listW * 0.45f - 12, 18, 11 * fs, pal.textSecondary, 400, 2,
             false, true);
    std::string snip = singleLine(hit.message.text.empty() ? hit.message.preview : hit.message.text, 110);
    if (snip.empty()) snip = hit.message.preview;
    gfx.text(toWide(snip), listX + 12, ry + 27, listW - 24, 20, 13.5f * fs, pal.text, 400, 0, false, true);
  }
  gfx.popClip();

  // Footer buttons
  {
    float bh = 32, by = py0 + ph - 46;
    float bx = px0 + 26, bw = 190;
    Hit h{HitType::DeletedClear, bx, by, bw, bh};
    hits_.push_back(h);
    bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
    gfx.fillRect(bx, by, bw, bh, hov ? pal.hover : pal.fieldBg, 8);
    gfx.text(L"Clear Deleted History", bx, by, bw, bh, 12.5f * fs, pal.danger, 600, 1, false, false, 1);
  }
  {
    float bw = 92, bh = 32, bx = px0 + pw - 26 - bw, by = py0 + ph - 46;
    Hit h{HitType::OverlayClose, bx, by, bw, bh};
    hits_.push_back(h);
    bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
    gfx.fillRect(bx, by, bw, bh, hov ? pal.btnHover : pal.switchOn, 9);
    gfx.text(L"Close", bx, by, bw, bh, 13.5f * fs, pal.onAccent, 600, 1, false, false, 1);
  }
}

// ---------------------------------------------------------------- Message Info

void MainWindow::paintMessageInfo(const Palette& pal, float W, float H) {
  const float fs = static_cast<float>(app.settings.fontScale);
  hits_.push_back(Hit{HitType::OverlayClose, 0, 0, W, H});
  gfx.fillRect(0, 0, W, H, pal.overlay);
  float pw = std::min(620.0f, W - 32);
  float ph = std::min(560.0f, H - 32);
  float px0 = (W - pw) / 2, py0 = (H - ph) / 2;
  drawPanelBase(px0, py0, pw, ph, pal);

  gfx.text(L"Message Info", px0 + 26, py0 + 18, pw - 100, 30, 19 * fs, pal.text, 600, 0, false, true);
  {
    Hit hc{HitType::OverlayClose, px0 + pw - 48, py0 + 14, 34, 34};
    hits_.push_back(hc);
    bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
    float cx = px0 + pw - 31, cy = py0 + 31;
    gfx.fillCircle(cx, cy, 15, hov ? pal.hover : pal.panelBg);
    gfx.line(cx - 5, cy - 5, cx + 5, cy + 5, pal.textSecondary, 1.8f);
    gfx.line(cx + 5, cy - 5, cx - 5, cy + 5, pal.textSecondary, 1.8f);
  }

  const Message* m = findMessage(ctxMessageId_);
  MessageRow row;
  if (!m) {
    row = app.store.getMessage(app.activeChatId, ctxMessageId_);
  }
  if (!m && row.messageId == 0) {
    gfx.text(L"Message is no longer available.", px0 + 26, py0 + 80, pw - 52, 20, 13 * fs, pal.textMuted, 400, 0, false, true);
    return;
  }
  std::vector<std::pair<std::string, std::string>> fields;
  fields.emplace_back("Message ID", std::to_string(ctxMessageId_));
  fields.emplace_back("Chat ID", std::to_string(app.activeChatId));
  if (m) {
    fields.emplace_back("Sender ID", std::to_string(m->senderId) + (m->senderIsChat ? " (chat)" : " (user)"));
    fields.emplace_back("Sender", m->senderName.empty() ? "-" : m->senderName);
    fields.emplace_back("Date", formatFullDate(m->date));
    if (m->editDate) fields.emplace_back("Edited", formatFullDate(m->editDate));
    if (m->isDeleted) fields.emplace_back("Deleted", formatFullDate(m->deletedAt));
    fields.emplace_back("Type", kindName(m->kind));
    if (!m->fileName.empty()) fields.emplace_back("File name", m->fileName);
    if (m->fileSize) fields.emplace_back("File size", formatBytes(m->fileSize) + " (" + std::to_string(m->fileSize) + " bytes)");
    fields.emplace_back("Text length", std::to_string(toWide(m->text).size()) + " chars");
  } else {
    fields.emplace_back("Sender", row.senderName);
    fields.emplace_back("Date", formatFullDate(row.date));
    if (row.isDeleted) fields.emplace_back("Deleted", formatFullDate(row.deletedAt));
    fields.emplace_back("Type", kindName(static_cast<MsgKind>(row.kind)));
  }

  gfx.pushClip(px0 + 10, py0 + 56, pw - 20, ph - 56 - 56);
  float y = py0 + 62;
  for (const auto& f : fields) {
    gfx.text(toWide(f.first), px0 + 26, y, 130, 18, 12 * fs, pal.textSecondary, 400, 0, false, true);
    gfx.text(toWide(f.second), px0 + 162, y, pw - 188, 18, 13.5f * fs, pal.text, 500, 0, false, true);
    y += 24;
  }
  if (m && !m->buttons.empty()) {
    y += 8;
    gfx.fillRect(px0 + 26, y, pw - 52, 1, pal.divider);
    y += 10;
    gfx.text(L"INLINE BUTTONS", px0 + 26, y, pw - 52, 16, 10.5f * fs, pal.textSecondary, 600, 0, false, false);
    y += 22;
    int n = 0;
    for (size_t r = 0; r < m->buttons.size(); ++r) {
      for (size_t c = 0; c < m->buttons[r].size(); ++c, ++n) {
        const InlineButton& b = m->buttons[r][c];
        std::string detail;
        if (b.type == "callback") detail = "callback_data: " + inlineButtonDataDecoded(b) + "   [base64: " + b.data + "]";
        else if (b.type == "url" || b.type == "webapp") detail = b.type + ": " + b.url;
        else if (b.type == "copy") detail = "copy: " + b.data;
        else detail = b.type;
        gfx.text(toWide("\u2022 " + b.text + "  \u2014  " + detail), px0 + 30, y, pw - 60, 18, 12.5f * fs, pal.text, 400, 0,
                 true, true);
        y += 22;
        if (y > py0 + ph - 80) break;
      }
      if (y > py0 + ph - 80) break;
    }
  }
  gfx.popClip();

  // Footer buttons
  float bh = 32, by = py0 + ph - 46;
  {
    Hit h{HitType::InfoCopyJson, px0 + 26, by, 110, bh};
    hits_.push_back(h);
    bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
    gfx.fillRect(h.x, by, 110, bh, hov ? pal.btnHover : pal.fieldBg, 8);
    gfx.text(L"Copy JSON", h.x, by, 110, bh, 12.5f * fs, pal.accent, 600, 1, false, false, 1);
  }
  {
    Hit h{HitType::InfoCopyIds, px0 + 144, by, 110, bh};
    hits_.push_back(h);
    bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
    gfx.fillRect(h.x, by, 110, bh, hov ? pal.btnHover : pal.fieldBg, 8);
    gfx.text(L"Copy IDs", h.x, by, 110, bh, 12.5f * fs, pal.accent, 600, 1, false, false, 1);
  }
  {
    float bw = 92;
    Hit h{HitType::OverlayClose, px0 + pw - 26 - bw, by, bw, bh};
    hits_.push_back(h);
    bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
    gfx.fillRect(h.x, by, bw, bh, hov ? pal.btnHover : pal.switchOn, 9);
    gfx.text(L"Close", h.x, by, bw, bh, 13.5f * fs, pal.onAccent, 600, 1, false, false, 1);
  }
}

// ---------------------------------------------------------------- Edit History

void MainWindow::paintEditHistory(const Palette& pal, float W, float H) {
  const float fs = static_cast<float>(app.settings.fontScale);
  hits_.push_back(Hit{HitType::OverlayClose, 0, 0, W, H});
  gfx.fillRect(0, 0, W, H, pal.overlay);
  float pw = std::min(660.0f, W - 32);
  float ph = std::min(560.0f, H - 32);
  float px0 = (W - pw) / 2, py0 = (H - ph) / 2;
  drawPanelBase(px0, py0, pw, ph, pal);

  gfx.text(L"Edit History", px0 + 26, py0 + 18, pw - 100, 30, 19 * fs, pal.text, 600, 0, false, true);
  {
    Hit hc{HitType::OverlayClose, px0 + pw - 48, py0 + 14, 34, 34};
    hits_.push_back(hc);
    bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
    float cx = px0 + pw - 31, cy = py0 + 31;
    gfx.fillCircle(cx, cy, 15, hov ? pal.hover : pal.panelBg);
    gfx.line(cx - 5, cy - 5, cx + 5, cy + 5, pal.textSecondary, 1.8f);
    gfx.line(cx + 5, cy - 5, cx - 5, cy + 5, pal.textSecondary, 1.8f);
  }

  const Message* m = findMessage(ctxMessageId_);
  MessageRow row;
  if (!m) row = app.store.getMessage(app.activeChatId, ctxMessageId_);
  auto edits = app.store.getEdits(app.activeChatId, ctxMessageId_);

  gfx.text(toWide("Message #" + std::to_string(ctxMessageId_) + "  ·  " + std::to_string(edits.size()) + " previous version" +
                  (edits.size() == 1 ? "" : "s")),
           px0 + 26, py0 + 56, pw - 52, 18, 12 * fs, pal.textSecondary, 400, 0, false, true);

  struct Entry {
    std::string label;
    std::string text;
    int priorEditDate;
  };
  std::vector<Entry> entries;
  std::string currentText = m ? m->text : row.text;
  i64 curEdit = m ? m->editDate : row.editDate;
  entries.push_back(Entry{std::string("Current version  ·  ") + (curEdit ? formatFullDate(curEdit) : "original"), currentText, 0});
  for (auto it = edits.rbegin(); it != edits.rend(); ++it) {
    entries.push_back(Entry{std::string("Saved ") + formatFullDate(it->savedAt), it->text, 0});
  }

  gfx.pushClip(px0 + 10, py0 + 84, pw - 20, ph - 84 - 60);
  float y = py0 + 90;
  float tw = pw - 56;
  for (size_t i = 0; i < entries.size(); ++i) {
    float h = 0;
    std::wstring wt = toWide(entries[i].text.empty() ? "(empty)" : entries[i].text);
    gfx.measure(wt, 13.5f * fs, 400, tw, true, &h, nullptr);
    h = std::min(h, 120.0f);
    if (y + 18 + h > py0 + ph - 56) break;
    gfx.text(toWide(entries[i].label), px0 + 28, y, tw, 16, 11.5f * fs, pal.textSecondary, 600, 0, false, true);
    y += 19;
    gfx.fillRect(px0 + 28, y, tw, h + 12, pal.fieldBg, 8);
    IDWriteTextLayout* l = gfx.layout(wt, 13.5f * fs, 400, tw - 20, true, 0, false);
    if (l) {
      gfx.pushClip(px0 + 28, y, tw, h + 12);
      gfx.drawLayout(l, px0 + 38, y + 6, pal.fieldText);
      gfx.popClip();
      l->Release();
    }
    y += h + 24;
  }
  gfx.popClip();

  {
    float bw = 92, bh = 32, bx = px0 + pw - 26 - bw, by = py0 + ph - 46;
    Hit h{HitType::OverlayClose, bx, by, bw, bh};
    hits_.push_back(h);
    bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
    gfx.fillRect(bx, by, bw, bh, hov ? pal.btnHover : pal.switchOn, 9);
    gfx.text(L"Close", bx, by, bw, bh, 13.5f * fs, pal.onAccent, 600, 1, false, false, 1);
  }
}

// ---------------------------------------------------------------- About

void MainWindow::paintAbout(const Palette& pal, float W, float H) {
  const float fs = static_cast<float>(app.settings.fontScale);
  hits_.push_back(Hit{HitType::OverlayClose, 0, 0, W, H});
  gfx.fillRect(0, 0, W, H, pal.overlay);
  float pw = 460, ph = 260;
  float px0 = (W - pw) / 2, py0 = (H - ph) / 2;
  drawPanelBase(px0, py0, pw, ph, pal);
  float cx = px0 + pw / 2;
  gfx.fillCircle(cx, py0 + 52, 24, pal.switchOn);
  gfx.line(cx - 11, py0 + 53, cx + 11, py0 + 44, pal.onAccent, 2.2f);
  gfx.line(cx + 11, py0 + 44, cx + 3, py0 + 62, pal.onAccent, 2.2f);
  gfx.line(cx + 3, py0 + 62, cx - 2, py0 + 54, pal.onAccent, 2.2f);
  gfx.line(cx - 2, py0 + 54, cx - 11, py0 + 53, pal.onAccent, 2.2f);
  gfx.text(L"TG Bot Client", px0, py0 + 88, pw, 26, 18 * fs, pal.text, 600, 1, false, false);
  gfx.text(L"Version 2.0.0  \u00B7  native", px0, py0 + 118, pw, 18, 13 * fs, pal.textSecondary, 400, 1, false, false);
  gfx.text(L"C++20 \u00B7 Win32 \u00B7 Direct2D \u00B7 TDLib 1.8.73", px0, py0 + 140, pw, 18, 12.5f * fs, pal.textSecondary, 400, 1,
           false, false);
  gfx.text(L"GPL-3.0-or-later  \u00B7  Built with Claude Opus 5.6.", px0, py0 + 162, pw, 18, 12 * fs, pal.textMuted, 400, 1,
           false, false);
  float bw = 92, bh = 32, bx = cx - bw / 2, by = py0 + ph - 48;
  Hit h{HitType::OverlayClose, bx, by, bw, bh};
  hits_.push_back(h);
  bool hov = hover_ == static_cast<int>(hits_.size()) - 1;
  gfx.fillRect(bx, by, bw, bh, hov ? pal.btnHover : pal.switchOn, 9);
  gfx.text(L"Close", bx, by, bw, bh, 13.5f * fs, pal.onAccent, 600, 1, false, false, 1);
}

// ---------------------------------------------------------------- Photo viewer

void MainWindow::paintPhotoViewer(float W, float H) {
  gfx.fillRect(0, 0, W, H, rgba(0x08, 0x0C, 0x11, 0xF2));
  hits_.push_back(Hit{HitType::ViewerArea, 0, 0, W, H});
  bool drawn = false;
  if (!viewerPath_.empty()) drawn = gfx.drawImageContain(viewerPath_, 28, 28, W - 56, H - 56);
  if (!drawn) {
    gfx.text(L"Photo is not available locally", 0, H / 2 - 10, W, 20, 14, rgb(0xC8, 0xD2, 0xDC), 400, 1, false, false);
  }
  gfx.text(L"Click anywhere to close", 0, H - 30, W, 18, 12, rgba(0xC8, 0xD2, 0xDC, 0xB0), 400, 1, false, false);
}

}  // namespace tbc
