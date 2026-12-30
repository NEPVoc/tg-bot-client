#include "ui_main.h"

#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "common.h"
#include "gfx.h"
#include "log.h"

namespace tbc {

namespace {
const int kIdSearch = 201;
const int kIdMsg = 202;
const UINT kMsgSend = WM_APP + 41;
const UINT kMsgSearchEnter = WM_APP + 42;
const float kSidebarW = 340.0f;
const float kHeaderH = 56.0f;

std::wstring editText(HWND h) {
  if (!h) return L"";
  int len = GetWindowTextLengthW(h);
  std::wstring s(len + 1, L'\0');
  GetWindowTextW(h, &s[0], len + 1);
  s.resize(len);
  return s;
}

std::wstring initialsFor(const std::string& utf8) {
  if (utf8.empty()) return L"?";
  std::wstring w = toWide(utf8);
  for (wchar_t c : w) {
    if (c == ' ' || c == '@' || c == '_') continue;
    return std::wstring(1, static_cast<wchar_t>(towupper(c)));
  }
  return L"?";
}

Color avatarColor(i64 id) {
  static const Color colors[] = {rgb(0x4E, 0x7A, 0xA8), rgb(0x5A, 0x8A, 0x6E), rgb(0x8A, 0x6E, 0x5A),
                                 rgb(0x7A, 0x5A, 0x8A), rgb(0x5A, 0x7A, 0x8A), rgb(0x8A, 0x7A, 0x5A),
                                 rgb(0x6E, 0x5A, 0x8A)};
  uint64_t h = static_cast<uint64_t>(id) * 2654435761ull;
  return colors[(h >> 4) % 7];
}

std::string docSubText(const Message& m) {
  std::string sub;
  if (m.kind == MsgKind::Voice || m.kind == MsgKind::VideoNote) {
    sub = formatDuration(m.duration);
    if (m.fileSize) sub += " · " + formatBytes(m.fileSize);
  } else if (m.kind == MsgKind::Video || m.kind == MsgKind::Animation) {
    if (m.duration) sub = formatDuration(m.duration) + " · ";
    sub += formatBytes(m.fileSize);
  } else {
    sub = m.fileSize ? formatBytes(m.fileSize) : "File";
  }
  return sub;
}
}  // namespace

std::wstring avatarInitials(const std::string& utf8) { return initialsFor(utf8); }
Color avatarColorFor(i64 id) { return avatarColor(id); }

bool MainWindow::create(HINSTANCE hInst) {
  WNDCLASSW wc{};
  wc.lpfnWndProc = MainWindow::wndProc;
  wc.hInstance = hInst;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.lpszClassName = L"TbcMainWindow";
  wc.hbrBackground = nullptr;
  RegisterClassW(&wc);

  DWORD style = WS_OVERLAPPEDWINDOW;
  RECT rc{0, 0, 1180, 760};
  AdjustWindowRectEx(&rc, style, FALSE, 0);
  hwnd_ = CreateWindowExW(0, L"TbcMainWindow", L"TG Bot Client", style, CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left,
                          rc.bottom - rc.top, nullptr, nullptr, hInst, this);
  if (!hwnd_) return false;
  SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
  applyThemeToTitleBar();

  searchEdit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 18, hwnd_,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdSearch)), hInst, nullptr);
  msgEdit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL, 0, 0,
                             10, 18, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdMsg)), hInst, nullptr);
  for (HWND e : {searchEdit_, msgEdit_}) {
    LONG_PTR old = SetWindowLongPtrW(e, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(MainWindow::editProc));
    SetPropW(e, L"tbc_oldproc", reinterpret_cast<HANDLE>(old));
    SendMessageW(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
  }
  DragAcceptFiles(hwnd_, TRUE);

  dpi_ = GetDpiForWindow(hwnd_);
  recreateEditResources();
  RECT cr;
  GetClientRect(hwnd_, &cr);
  wDip_ = static_cast<float>(cr.right) * 96.0f / dpi_;
  hDip_ = static_cast<float>(cr.bottom) * 96.0f / dpi_;
  updateComposerLayout();
  layoutEdits();
  return true;
}

void MainWindow::destroy() {
  if (rt_) {
    rt_->Release();
    rt_ = nullptr;
  }
  if (editFont_) {
    DeleteObject(editFont_);
    editFont_ = nullptr;
  }
  if (editBrush_) {
    DeleteObject(editBrush_);
    editBrush_ = nullptr;
  }
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
}

void MainWindow::show() {
  if (!hwnd_) return;
  ShowWindow(hwnd_, SW_SHOW);
  ShowWindow(hwnd_, SW_RESTORE);
  SetForegroundWindow(hwnd_);
  layoutEdits();
  invalidate();
  if (msgEdit_) SetFocus(msgEdit_);
}

void MainWindow::hide() {
  if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
}

void MainWindow::applyThemeToTitleBar() {
  if (!hwnd_) return;
  BOOL dark = app.settings.dark ? TRUE : FALSE;
  DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));
}

void MainWindow::recreateEditResources() {
  if (editFont_) DeleteObject(editFont_);
  LOGFONTW lf{};
  lf.lfHeight = -MulDiv(14, static_cast<int>(dpi_), 96);
  lf.lfWeight = FW_NORMAL;
  lf.lfCharSet = DEFAULT_CHARSET;
  lf.lfQuality = CLEARTYPE_QUALITY;
  wcscpy_s(lf.lfFaceName, static_cast<size_t>(LF_FACESIZE), L"Segoe UI");
  editFont_ = CreateFontIndirectW(&lf);
  for (HWND e : {searchEdit_, msgEdit_}) {
    if (e) SendMessageW(e, WM_SETFONT, reinterpret_cast<WPARAM>(editFont_), TRUE);
  }
  if (editBrush_) DeleteObject(editBrush_);
  Color bg = app.palette().fieldBg;
  editBrush_ = CreateSolidBrush(RGB((bg >> 16) & 0xFF, (bg >> 8) & 0xFF, bg & 0xFF));
}

int MainWindow::composerLines() const {
  std::wstring t = editText(msgEdit_);
  if (t.empty()) return 1;
  int lines = 1;
  for (wchar_t c : t) {
    if (c == L'\n') ++lines;
  }
  return lines;
}

float MainWindow::composerHeight() const { return composerH_; }

void MainWindow::updateComposerLayout() {
  int lines = composerLines();
  float fs = static_cast<float>(app.settings.fontScale);
  float lineH = 20.0f * fs;
  int shown = std::min(lines, 4);
  float fieldH = 38.0f + (shown - 1) * lineH;
  composerH_ = std::max(58.0f, fieldH + 18.0f);
  layoutEdits();
}

void MainWindow::layoutEdits() {
  if (!hwnd_) return;
  const float scale = dpi_ / 96.0f;
  // Search box
  {
    std::wstring t = editText(searchEdit_);
    float x = 78, w = t.empty() ? 1.0f : 212.0f, y = 19, h = 18;
    SetWindowPos(searchEdit_, nullptr, static_cast<int>(x * scale), static_cast<int>(y * scale),
                 static_cast<int>(w * scale), static_cast<int>(h * scale), SWP_NOZORDER | SWP_NOACTIVATE);
  }
  // Message composer
  if (app.activeChatId != 0) {
    float x0 = kSidebarW;
    float areaW = wDip_ - kSidebarW;
    std::wstring t = editText(msgEdit_);
    int lines = composerLines();
    float fs = static_cast<float>(app.settings.fontScale);
    float lineH = 20.0f * fs;
    int shown = std::min(lines, 4);
    float fieldH = 38.0f + (shown - 1) * lineH;
    float cy0 = hDip_ - composerH_;
    float fieldX = x0 + 56;
    float fieldW = areaW - 56 - 58;
    float fieldY = cy0 + (composerH_ - fieldH) / 2.0f;
    float editW = t.empty() ? 1.0f : (fieldW - 28);
    float editH = shown * lineH;
    float editX = fieldX + 14;
    float editY = fieldY + (fieldH - editH) / 2.0f;
    SetWindowPos(msgEdit_, nullptr, static_cast<int>(editX * scale), static_cast<int>(editY * scale),
                 static_cast<int>(editW * scale), static_cast<int>(editH * scale), SWP_NOZORDER | SWP_NOACTIVATE);
    ShowWindow(msgEdit_, SW_SHOW);
  } else if (msgEdit_) {
    ShowWindow(msgEdit_, SW_HIDE);
  }
}

void MainWindow::updateSearchLayout() { layoutEdits(); }

void MainWindow::showToast(const std::string& text) {
  toastText_ = toWide(text);
  toastUntil_ = GetTickCount() + 2600;
  if (hwnd_) {
    SetTimer(hwnd_, 1, 250, nullptr);
    invalidate();
  }
}

void MainWindow::onAppEvent(AppEvent ev, i64 a, i64 b) {
  (void)a;
  (void)b;
  if (!hwnd_) return;
  switch (ev) {
    case AppEvent::MessagesChanged:
      if (a == app.activeChatId || b == app.activeChatId || a == 0) {
        // New chat opened or active chat updated: reset scroll if chat changed.
        invalidate();
      }
      break;
    case AppEvent::FileChanged: {
      // Pending viewer / open / save-as triggered by a download finishing.
      if (a == 0) break;
      auto it = app.files.find(static_cast<int>(a));
      bool done = it != app.files.end() && it->second.completed && !it->second.path.empty();
      if (done) {
        if (app.pendingViewerMessageId) {
          const Message* m = findMessage(app.pendingViewerMessageId);
          if (m && (m->fullFileId == a || m->thumbFileId == a)) {
            std::string p = !app.fileLocalPath(m->fullFileId).empty() ? app.fileLocalPath(m->fullFileId) : it->second.path;
            app.pendingViewerMessageId = 0;
            viewerPath_ = p;
            overlay_ = Overlay::PhotoViewer;
          }
        }
        if (app.pendingOpenDocMessageId) {
          const Message* m = findMessage(app.pendingOpenDocMessageId);
          if (m && m->fileId == a) {
            app.pendingOpenDocMessageId = 0;
            ShellExecuteW(nullptr, L"open", toWide(it->second.path).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
          }
        }
        if (app.pendingSaveAsMessageId) {
          const Message* m = findMessage(app.pendingSaveAsMessageId);
          if (m && m->fileId == a) {
            app.pendingSaveAsMessageId = 0;
            doSaveAs(*m);
          }
        }
      }
      invalidate();
      break;
    }
    case AppEvent::ChatsChanged:
    case AppEvent::AuthChanged:
    case AppEvent::Repaint:
    case AppEvent::Ready:
    case AppEvent::Closed:
      if (ev == AppEvent::ChatsChanged && !searchQuery_.empty()) rebuildSearch();
      invalidate();
      break;
    default:
      break;
  }
}

void MainWindow::onPaint() {
  PAINTSTRUCT ps;
  BeginPaint(hwnd_, &ps);
  if (!gfx.d2d) {
    EndPaint(hwnd_, &ps);
    return;
  }
  RECT rc;
  GetClientRect(hwnd_, &rc);
  if (rc.right <= 0 || rc.bottom <= 0) {
    EndPaint(hwnd_, &ps);
    return;
  }
  if (!rt_) {
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties();
    props.dpiX = static_cast<float>(dpi_);
    props.dpiY = static_cast<float>(dpi_);
    D2D1_HWND_RENDER_TARGET_PROPERTIES hprops = D2D1::HwndRenderTargetProperties(hwnd_, D2D1::SizeU(rc.right, rc.bottom));
    if (FAILED(gfx.d2d->CreateHwndRenderTarget(props, hprops, &rt_))) {
      EndPaint(hwnd_, &ps);
      return;
    }
  }
  wDip_ = static_cast<float>(rc.right) * 96.0f / dpi_;
  hDip_ = static_cast<float>(rc.bottom) * 96.0f / dpi_;
  rt_->BeginDraw();
  paintScene(rt_, wDip_, hDip_);
  HRESULT hr = rt_->EndDraw();
  if (hr == D2DERR_RECREATE_TARGET) {
    rt_->Release();
    rt_ = nullptr;
  }
  EndPaint(hwnd_, &ps);
}

// ---------------------------------------------------------------- scene

void MainWindow::paintScene(ID2D1RenderTarget* rt, float W, float H) {
  gfx.begin(rt);
  hits_.clear();
  msgRects_.clear();
  const Palette& pal = app.palette();
  gfx.fillRect(0, 0, W, H, pal.chatBg);
  gfx.fillRect(0, 0, kSidebarW, H, pal.sidebar);
  gfx.fillRect(kSidebarW - 1, 0, 1, H, pal.divider);

  paintSidebar(pal, kSidebarW, H);
  if (app.activeChatId != 0) {
    paintChat(pal, kSidebarW, W - kSidebarW, H);
  } else {
    paintEmptyState(pal, kSidebarW, W - kSidebarW, H);
  }
  paintToast(pal, W, H);

  // Overlays (topmost last)
  if (overlay_ == Overlay::Menu) paintMenu(pal, W, H);
  else if (overlay_ == Overlay::CtxMenu) paintCtxMenu(pal, W, H);
  else if (overlay_ == Overlay::Prefs) paintPrefs(pal, W, H);
  else if (overlay_ == Overlay::DeletedViewer) paintDeletedViewer(pal, W, H);
  else if (overlay_ == Overlay::MessageInfo) paintMessageInfo(pal, W, H);
  else if (overlay_ == Overlay::EditHistory) paintEditHistory(pal, W, H);
  else if (overlay_ == Overlay::About) paintAbout(pal, W, H);
  else if (overlay_ == Overlay::PhotoViewer) paintPhotoViewer(W, H);
  gfx.end();
}

std::vector<ChatInfo> MainWindow::sortedChats() const {
  std::vector<ChatInfo> out;
  out.reserve(app.chats.size());
  for (const auto& kv : app.chats) {
    if (kv.second.lastDate > 0 || kv.second.lastMessageId > 0 || kv.second.unread > 0 || kv.first == app.activeChatId)
      out.push_back(kv.second);
  }
  std::sort(out.begin(), out.end(), [](const ChatInfo& a, const ChatInfo& b) {
    if (a.lastDate != b.lastDate) return a.lastDate > b.lastDate;
    return a.id > b.id;
  });
  return out;
}

// ---------------------------------------------------------------- sidebar

void MainWindow::paintSidebar(const Palette& pal, float sw, float H) {
  const float fs = static_cast<float>(app.settings.fontScale);
  // Hamburger
  {
    Hit h{HitType::Hamburger, 8, 10, 36, 36};
    hits_.push_back(h);
    bool hovered = hover_ == static_cast<int>(hits_.size()) - 1 || overlay_ == Overlay::Menu;
    Color ic = hovered ? pal.text : pal.textSecondary;
    gfx.fillCircle(26, 28, 18, hovered ? pal.hover : pal.sidebar);
    gfx.line(18, 22, 34, 22, ic, 2.0f);
    gfx.line(18, 28, 34, 28, ic, 2.0f);
    gfx.line(18, 34, 34, 34, ic, 2.0f);
  }
  // Search field
  {
    Hit hs{HitType::SearchField, 40, 8, sw - 44, 40};
    hits_.push_back(hs);
  }
  gfx.fillRect(48, 12, sw - 48 - 12, 32, pal.fieldBg, 16);
  gfx.strokeCircle(64, 27, 5.0f, pal.textSecondary, 1.6f);
  gfx.line(68, 31, 72, 35, pal.textSecondary, 1.8f);
  if (searchQuery_.empty()) {
    gfx.text(L"Search", 80, 12, sw - 80 - 20, 32, 14 * fs, pal.textSecondary, 400, 0, false, false, 1);
  } else if (!hwnd_) {
    gfx.text(toWide(searchQuery_), 78, 12, 210, 32, 14 * fs, pal.fieldText, 400, 0, false, true, 1);
  }
  if (!searchQuery_.empty()) {
    Hit clr{HitType::SearchClear, sw - 40, 16, 24, 24};
    hits_.push_back(clr);
    float hx = sw - 28, hy = 28;
    gfx.line(hx - 4, hy - 4, hx + 4, hy + 4, pal.textSecondary, 1.6f);
    gfx.line(hx + 4, hy - 4, hx - 4, hy + 4, pal.textSecondary, 1.6f);
  }

  float listY = 56;
  if (searchQuery_.empty()) {
    float rowH = app.settings.compactChatList ? 52.0f : 64.0f;
    float y = listY;
    auto chats = sortedChats();
    for (const auto& c : chats) {
      if (y + rowH > H) break;
      bool selected = c.id == app.activeChatId;
      Hit h{HitType::ChatRow, 0, y, sw, rowH, c.id};
      hits_.push_back(h);
      bool hovered = hover_ == static_cast<int>(hits_.size()) - 1 && !selected;
      if (selected) gfx.fillRect(0, y, sw, rowH, pal.selected);
      else if (hovered) gfx.fillRect(0, y, sw, rowH, pal.hover);

      float r = app.settings.compactChatList ? 16.0f : 20.0f;
      float acx = 12 + r, acy = y + rowH / 2;
      std::string path = app.fileLocalPath(c.photoFileId);
      if (path.empty()) path = c.photoPath;
      std::wstring initials = initialsFor(c.title);
      gfx.drawAvatar(path, initials, acx, acy, r, avatarColor(c.id), pal.avatarText);

      float tx = acx + r + 10;
      float tw = sw - tx - 62;
      Color titleCol = selected ? pal.onAccent : pal.text;
      Color subCol = selected ? rgba(0xFF, 0xFF, 0xFF, 0xC8) : pal.textSecondary;
      Color timeCol = selected ? rgba(0xFF, 0xFF, 0xFF, 0xC8) : pal.textSecondary;
      gfx.text(toWide(c.title), tx, y + (app.settings.compactChatList ? 7.0f : 11.0f), tw, 20, 14.5f * fs, titleCol, 600, 0,
               false, true);
      gfx.text(toWide(c.lastText), tx, y + (app.settings.compactChatList ? 27.0f : 33.0f), tw, 18, 13.0f * fs, subCol, 400,
               0, false, true);
      std::string time = formatChatTime(c.lastDate);
      if (app.settings.showSeconds && c.lastDate) time = formatClock(c.lastDate, true);
      gfx.text(toWide(time), sw - 64, y + (app.settings.compactChatList ? 8.0f : 12.0f), 52, 16, 11.5f * fs, timeCol, 400, 2,
               false, true);
      if (c.unread > 0) {
        float by = y + rowH - 20;
        std::wstring badge = c.unread > 99 ? L"99+" : toWide(std::to_string(c.unread));
        float bw = badge.size() > 2 ? 30.0f : 20.0f;
        Color badgeBg = selected && !app.settings.dark ? pal.onAccent : pal.badgeBg;
        Color badgeFg = selected && !app.settings.dark ? pal.switchOn : pal.badgeText;
        gfx.fillRect(sw - 12 - bw, by, bw, 20, badgeBg, 10);
        gfx.text(badge, sw - 12 - bw, by, bw, 20, 11 * fs, badgeFg, 600, 1, false, false, 1);
      }
      if (app.settings.showIds) {
        gfx.text(toWide("#" + std::to_string(c.id)), sw - 78, y + (app.settings.compactChatList ? 23.0f : 31.0f), 64, 14,
                 10.5f * fs, selected ? rgba(0xFF, 0xFF, 0xFF, 0x99) : pal.textMuted, 400, 2, false, true);
      }
      y += rowH;
    }
    if (chats.empty()) {
      gfx.text(L"No chats yet", 0, listY + 40, sw, 20, 13 * fs, pal.textSecondary, 400, 1, false, false);
      gfx.text(L"New messages sent to your bot will appear here.", 28, listY + 62, sw - 56, 40, 12 * fs, pal.textMuted, 400,
               1, true, true);
    }
  } else {
    float y = listY;
    for (size_t i = 0; i < searchItems_.size(); ++i) {
      const SideItem& it = searchItems_[i];
      float rowH = it.type == 1 ? 56.0f : 60.0f;
      if (y + rowH > H) break;
      Hit h{it.type == 0 ? HitType::ChatRow : (it.type == 1 ? HitType::SearchResult : HitType::SearchOpenRemote), 0, y, sw,
            rowH, it.chatId, it.messageId, static_cast<int>(i)};
      hits_.push_back(h);
      bool hovered = hover_ == static_cast<int>(hits_.size()) - 1;
      if (hovered) gfx.fillRect(0, y, sw, rowH, pal.hover);
      if (it.type == 1) {
        gfx.text(toWide(it.title), 14, y + 6, sw - 80, 18, 12.5f * fs, pal.accent, 600, 0, false, true);
        gfx.text(toWide(it.snippet), 14, y + 26, sw - 76, 18, 13.5f * fs, pal.text, 400, 0, false, true);
        gfx.text(toWide(formatChatTime(it.date)), sw - 66, y + 6, 54, 16, 11 * fs, pal.textSecondary, 400, 2, false, true);
        if (it.deleted) gfx.text(L"deleted", sw - 52, y + 26, 40, 16, 10.5f * fs, pal.deletedTag, 500, 2, false, true);
      } else if (it.type == 2) {
        gfx.fillCircle(28, y + rowH / 2, 16, pal.switchOn);
        gfx.text(L"@", 12, y + rowH / 2 - 16, 32, 32, 15 * fs, pal.onAccent, 600, 1, false, false, 1);
        gfx.text(toWide(it.title), 54, y + 10, sw - 66, 20, 14 * fs, pal.accent, 600, 0, false, true);
        gfx.text(toWide(it.snippet), 54, y + 30, sw - 66, 18, 12 * fs, pal.textSecondary, 400, 0, false, true);
      } else {
        std::string path = app.fileLocalPath(it.chatId);
        std::wstring initials = initialsFor(it.title);
        gfx.drawAvatar(path, initials, 30, y + rowH / 2, 18, avatarColor(it.chatId), pal.avatarText);
        gfx.text(toWide(it.title), 58, y + 9, sw - 72, 20, 14.5f * fs, pal.text, 600, 0, false, true);
        gfx.text(toWide(it.username.empty() ? it.snippet : "@" + it.username), 58, y + 30, sw - 72, 18, 12.5f * fs,
                 pal.textSecondary, 400, 0, false, true);
      }
      y += rowH;
    }
    if (searchItems_.empty()) {
      gfx.text(L"No results", 0, listY + 36, sw, 20, 13 * fs, pal.textSecondary, 400, 1, false, false);
    }
  }
}

// ---------------------------------------------------------------- empty state

void MainWindow::paintEmptyState(const Palette& pal, float x0, float w, float H) {
  const float fs = static_cast<float>(app.settings.fontScale);
  float cx = x0 + w / 2;
  if (app.isSignedIn()) {
    // Bot profile card: real avatar, name and @username.
    float cy = H / 2 - 40;
    float r = 44;
    std::string path = app.fileLocalPath(app.me.photoFileId);
    if (path.empty()) path = app.me.photoPath;
    gfx.drawAvatar(path, initialsFor(app.me.fullName()), cx, cy, r, avatarColor(app.me.id), pal.avatarText);
    gfx.text(toWide(app.me.fullName()), x0, cy + r + 16, w, 26, 18 * fs, pal.text, 600, 1, false, true);
    std::string sub = app.me.username.empty() ? "Bot" : "@" + app.me.username;
    if (app.settings.showIds) sub += "  ·  ID " + std::to_string(app.me.id);
    gfx.text(toWide(sub), x0, cy + r + 46, w, 20, 14 * fs, pal.textSecondary, 400, 1, false, true);
    gfx.text(L"Select a chat to start messaging", x0, cy + r + 92, w, 20, 13.5f * fs, pal.textMuted, 400, 1, false, true);
    if (app.connectionState != "connected") {
      std::string st = app.connectionState == "waiting" ? "Waiting for network…" : (app.connectionState == "updating" ? "Updating…" : "Connecting…");
      gfx.text(toWide(st), x0, cy + r + 118, w, 18, 12 * fs, pal.accent, 400, 1, false, true);
    }
  } else {
    gfx.fillCircle(cx, H / 2 - 20, 40, pal.emptyIcon);
    gfx.text(L"Connecting…", x0, H / 2 + 36, w, 22, 15 * fs, pal.textSecondary, 400, 1, false, false);
  }
}

// ---------------------------------------------------------------- composer

void MainWindow::paintComposer(const Palette& pal, float x0, float w, float H, float composerH) {
  const float fs = static_cast<float>(app.settings.fontScale);
  float cy0 = H - composerH;
  gfx.fillRect(x0, cy0, w, composerH, pal.header);
  gfx.fillRect(x0, cy0, w, 1, pal.divider);

  // Attach button
  {
    float bx = x0 + 10, by = cy0 + (composerH - 36) / 2;
    Hit h{HitType::AttachBtn, bx, by, 36, 36};
    hits_.push_back(h);
    bool hovered = hover_ == static_cast<int>(hits_.size()) - 1;
    gfx.fillCircle(bx + 18, by + 18, 18, hovered ? pal.hover : pal.header);
    gfx.line(bx + 18, by + 11, bx + 18, by + 25, pal.textSecondary, 2.0f);
    gfx.line(bx + 11, by + 18, bx + 25, by + 18, pal.textSecondary, 2.0f);
  }

  float lines = static_cast<float>(composerLines());
  float lineH = 20.0f * fs;
  int shown = static_cast<int>(std::min(lines, 4.0f));
  float fieldH = 38.0f + (shown - 1) * lineH;
  float fieldX = x0 + 56;
  float fieldW = w - 56 - 58;
  float fieldY = cy0 + (composerH - fieldH) / 2.0f;
  Hit hf{HitType::FieldClick, fieldX, fieldY, fieldW, fieldH};
  hits_.push_back(hf);
  gfx.fillRect(fieldX, fieldY, fieldW, fieldH, pal.fieldBg, 19);
  bool empty = editText(msgEdit_).empty();
  if (empty) {
    gfx.text(L"Write a message\u2026", fieldX + 14, fieldY + 9, fieldW - 28, 20, 14 * fs, pal.textSecondary, 400, 0, false,
             true);
  } else if (!hwnd_) {
    // Demo/screenshot mode: draw the text that the real EDIT control shows live.
    gfx.text(editText(msgEdit_), fieldX + 14, fieldY + 9, fieldW - 28, fieldH - 18, 14 * fs, pal.fieldText, 400, 0, true,
             true);
  }

  // Send button
  bool hasText = !empty;
  float sx = x0 + w - 40, sy = cy0 + composerH / 2;
  Hit hs{HitType::SendBtn, sx - 18, sy - 18, 36, 36};
  hits_.push_back(hs);
  bool hovered = hover_ == static_cast<int>(hits_.size()) - 1;
  Color sbg = hasText ? (hovered ? pal.btnHover : pal.switchOn) : (app.settings.dark ? rgb(0x2A, 0x37, 0x45) : rgb(0xCF, 0xD8, 0xE0));
  gfx.fillCircle(sx, sy, 18, sbg);
  Color sic = hasText ? pal.onAccent : pal.textMuted;
  // paper plane
  gfx.line(sx - 8, sy + 1, sx + 8, sy - 6, sic, 2.0f);
  gfx.line(sx + 8, sy - 6, sx + 2, sy + 8, sic, 2.0f);
  gfx.line(sx + 2, sy + 8, sx - 1, sy + 1, sic, 2.0f);
  gfx.line(sx - 1, sy + 1, sx - 8, sy + 1, sic, 2.0f);
}

// ---------------------------------------------------------------- chat

void MainWindow::drawDatePill(const Palette& pal, const std::string& label, float x0, float areaW, float y) {
  const float fs = static_cast<float>(app.settings.fontScale);
  std::wstring wl = toWide(label);
  float tw = 0;
  gfx.measure(wl, 12 * fs, 500, 100000, false, nullptr, &tw);
  float pw = tw + 24, ph = 22;
  float px0 = x0 + (areaW - pw) / 2;
  gfx.fillRect(px0, y, pw, ph, app.settings.dark ? rgb(0x1B, 0x28, 0x36) : rgb(0xCF, 0xD9, 0xE0), 11);
  gfx.text(wl, px0, y, pw, ph, 12 * fs, pal.textSecondary, 500, 1, false, false, 1);
}

MainWindow::MsgLayout MainWindow::buildMsgLayout(const Message& m, float maxBubbleW, const ChatInfo& chat) {
  MsgLayout L;
  const float fs = static_cast<float>(app.settings.fontScale);
  const float body = 14 * fs, smallFs = 11.5f * fs, senderSize = 13 * fs;
  const float padX = 10, padY = 8;
  const float textMaxW = maxBubbleW - 2 * padX;
  bool showSender = !m.outgoing && chat.type != "private" && !m.senderName.empty();

  {
    std::string ft;
    if (app.settings.showIds) ft += "#" + std::to_string(m.id) + "  ";
    ft += formatClock(m.date, app.settings.showSeconds);
    if (m.editDate) ft += "  edited";
    if (m.isDeleted) ft += "  deleted";
    if (m.sendingState == 1) ft += "  sending";
    if (m.sendingState == 2) ft += "  failed";
    L.footerText = toWide(ft);
    float w = 0;
    gfx.measure(L.footerText, smallFs, 400, 100000, false, nullptr, &w);
    L.footerW = w;
    L.footerH = 16 * fs + 2;
  }
  if (showSender) L.senderH = 19 * fs;
  if (!m.forwardFrom.empty()) L.fwdH = 17 * fs;
  if (!m.reply.text.empty()) L.replyH = 19 * fs;

  auto measureBlock = [&](const std::wstring& t, float maxW, float* outH) -> float {
    if (t.empty()) {
      *outH = 0;
      return 0;
    }
    float natW = 0, natH = 0;
    gfx.measure(t, body, 400, 100000, false, &natH, &natW);
    float wrapW = std::min(std::max(natW + 2, 40.0f), maxW);
    float h = 0;
    gfx.measure(t, body, 400, wrapW, true, &h, nullptr);
    *outH = h;
    return std::max(wrapW, 24.0f);
  };

  switch (m.kind) {
    case MsgKind::Sticker: {
      L.hasBubble = false;
      L.contentKind = 3;
      L.mediaW = 128;
      L.mediaH = 128;
      L.bw = std::max(L.mediaW, L.footerW) + 6;
      L.bubbleH = L.mediaH + L.footerH + 2;
      L.bh = L.bubbleH;
      return L;
    }
    case MsgKind::Photo: {
      L.contentKind = 1;
      L.mediaW = std::min(textMaxW, 330.0f);
      float aspect = 4.0f / 3.0f;
      if (m.mediaWidth > 0 && m.mediaHeight > 0) aspect = static_cast<float>(m.mediaWidth) / static_cast<float>(m.mediaHeight);
      L.mediaH = std::clamp(L.mediaW / aspect, 110.0f, 320.0f);
      if (!m.text.empty()) {
        L.caption = toWide(m.text);
        float capW = 0, capH = 0;
        gfx.measure(L.caption, body, 400, 100000, false, nullptr, &capW);
        float wrapW = std::min(std::max(capW + 2, 40.0f), L.mediaW + 2);
        gfx.measure(L.caption, body, 400, wrapW, true, &capH, nullptr);
        L.captionH = capH;
      }
      L.bw = std::min(std::max(L.mediaW + 12, L.footerW + 2 * padX), maxBubbleW);
      float inner = L.mediaH + (L.captionH > 0 ? L.captionH + 6 : 0);
      L.bubbleH = padY + L.senderH + L.fwdH + L.replyH + inner + L.footerH + padY;
      break;
    }
    case MsgKind::Document:
    case MsgKind::Video:
    case MsgKind::Animation:
    case MsgKind::Voice:
    case MsgKind::Audio:
    case MsgKind::VideoNote: {
      L.contentKind = 2;
      L.docW = std::min(textMaxW - 4, 236.0f);
      L.docH = 44;
      if (!m.text.empty()) {
        L.caption = toWide(m.text);
        float capW = 0, capH = 0;
        gfx.measure(L.caption, body, 400, 100000, false, nullptr, &capW);
        float wrapW = std::min(std::max(capW + 2, 40.0f), L.docW + 6);
        gfx.measure(L.caption, body, 400, wrapW, true, &capH, nullptr);
        L.captionH = capH;
      }
      L.bw = std::min(std::max(L.docW + 8, L.footerW + 2 * padX), maxBubbleW);
      float inner = L.docH + (L.captionH > 0 ? L.captionH + 6 : 0);
      L.bubbleH = padY + L.senderH + L.fwdH + L.replyH + inner + L.footerH + padY;
      break;
    }
    default: {
      L.contentKind = 0;
      std::string text = m.text;
      if (text.empty()) {
        if (m.kind == MsgKind::Poll) text = "Poll";
        else if (m.kind == MsgKind::Location) text = "Location";
        else if (m.kind == MsgKind::Contact) text = "Contact";
        else if (m.kind == MsgKind::Unsupported) text = "Unsupported message";
        else text = "(empty)";
      }
      L.text = toWide(text);
      float th = 0;
      float layoutW = measureBlock(L.text, textMaxW, &th);
      L.textH = th;
      L.bw = std::min(std::max(layoutW + 2 * padX, L.footerW + 2 * padX), maxBubbleW);
      L.bw = std::max(L.bw, 80.0f);
      L.bubbleH = padY + L.senderH + L.fwdH + L.replyH + L.textH + L.footerH + padY;
      break;
    }
  }
  L.btnRows = static_cast<int>(m.buttons.size());
  if (L.btnRows > 0) {
    L.btnAreaW = std::clamp(L.bw, 190.0f, maxBubbleW);
    L.btnAreaH = L.btnRows * (L.btnH + 4) + 4;
  } else {
    L.btnAreaW = L.bw;
    L.btnAreaH = 0;
  }
  L.bh = L.bubbleH + L.btnAreaH;
  return L;
}

void MainWindow::drawMessage(const Message& m, const MsgLayout& L, float x0, float areaW, float sy, const ChatInfo& chat) {
  const Palette& pal = app.palette();
  const float fs = static_cast<float>(app.settings.fontScale);
  const float body = 14 * fs, smallFs = 11.5f * fs, senderSize = 13 * fs;
  const float padX = 10, padY = 8;
  const float textMaxW = L.bw - 2 * padX;
  const bool out = m.outgoing;

  float blockW = std::max(L.bw, L.btnAreaW);
  float blockX = out ? (x0 + areaW - 16 - blockW) : (x0 + 16);
  float bx = out ? (x0 + areaW - 16 - L.bw) : (x0 + 16);
  float btnX = out ? (x0 + areaW - 16 - L.btnAreaW) : (x0 + 16);
  msgRects_.push_back(MsgRect{m.id, blockX, sy, blockW, L.bh});

  auto drawWrapped = [&](const std::wstring& t, float maxW, float x, float y, Color col) {
    if (t.empty()) return;
    float natW = 0;
    gfx.measure(t, body, 400, 100000, false, nullptr, &natW);
    float wrapW = std::min(std::max(natW + 2, 40.0f), maxW);
    IDWriteTextLayout* l = gfx.layout(t, body, 400, wrapW, true, 0, false);
    if (l) {
      gfx.drawLayout(l, x, y, col);
      l->Release();
    }
  };

  auto drawFooter = [&](float fx, float fy, bool rightAlign, Color timeCol) {
    std::vector<std::pair<std::wstring, Color>> pieces;
    if (app.settings.showIds) pieces.emplace_back(L"#" + toWide(std::to_string(m.id)) + L"  ", timeCol);
    pieces.emplace_back(toWide(formatClock(m.date, app.settings.showSeconds)), timeCol);
    if (m.editDate) pieces.emplace_back(L"  edited", out ? timeCol : pal.editedTag);
    if (m.isDeleted) pieces.emplace_back(L"  deleted", pal.deletedTag);
    if (m.sendingState == 1) pieces.emplace_back(L"  sending\u2026", timeCol);
    if (m.sendingState == 2) pieces.emplace_back(L"  failed", pal.danger);
    float total = 0;
    for (auto& p : pieces) {
      float w = 0;
      gfx.measure(p.first, smallFs, 400, 100000, false, nullptr, &w);
      p.first = p.first;  // keep
      total += w;
    }
    float x = rightAlign ? fx - total : fx;
    for (auto& p : pieces) {
      float w = 0;
      gfx.measure(p.first, smallFs, 400, 100000, false, nullptr, &w);
      gfx.text(p.first, x, fy, w + 2, L.footerH, smallFs, p.second, 400, 0, false, false);
      x += w;
    }
  };

  if (!L.hasBubble) {
    // Sticker
    std::string path = app.fileLocalPath(m.thumbFileId);
    if (path.empty()) path = m.thumbPath;
    float sw = 128;
    bool drawn = gfx.drawImageContain(path, bx, sy, sw, sw);
    if (!drawn) {
      std::wstring emoji = toWide(m.stickerEmoji.empty() ? "\xF0\x9F\x99\x82" : m.stickerEmoji);
      gfx.fillRect(bx, sy, sw, sw, app.settings.dark ? rgb(0x1B, 0x28, 0x36) : rgb(0xE9, 0xEE, 0xF2), 16);
      gfx.text(emoji, bx, sy, sw, sw, 64, pal.text, 400, 1, false, false, 1);
    }
    hits_.push_back(Hit{HitType::MsgPhoto, bx, sy, sw, sw, m.id});
    Color tc = out ? pal.bubbleOutTime : pal.bubbleInTime;
    drawFooter(bx + 4, sy + sw + 2, false, tc);
    return;
  }

  Color bg = out ? (m.isDeleted ? pal.deletedBubbleOut : pal.bubbleOut)
                 : (m.isDeleted ? pal.deletedBubbleIn : pal.bubbleIn);
  gfx.fillRect(bx, sy, L.bw, L.bubbleH, bg, 12);
  if (pal.bubbleBorder != 0 && !out) gfx.strokeRect(bx, sy, L.bw, L.bubbleH, pal.bubbleBorder, 12, 1);

  Color mainText = m.isDeleted ? (out ? pal.bubbleOutTime : pal.textSecondary)
                               : (out ? pal.bubbleOutText : pal.bubbleInText);
  Color timeCol = out ? pal.bubbleOutTime : pal.bubbleInTime;

  float cy = sy + padY;
  bool showSender = !out && chat.type != "private" && !m.senderName.empty();
  if (showSender && L.senderH > 0) {
    gfx.text(toWide(m.senderName), bx + padX, cy, L.bw - 2 * padX, L.senderH, senderSize, pal.accent, 600, 0, false, true);
    cy += L.senderH;
  }
  if (L.fwdH > 0) {
    gfx.text(toWide("Forwarded from " + m.forwardFrom), bx + padX, cy, L.bw - 2 * padX, L.fwdH, 12 * fs, timeCol, 400, 0,
             false, true);
    cy += L.fwdH;
  }
  if (L.replyH > 0) {
    gfx.fillRect(bx + padX, cy + 2, 2.5f, L.replyH - 4, pal.accent, 1);
    gfx.text(L"Reply  " + toWide(m.reply.text), bx + padX + 8, cy, L.bw - 2 * padX - 10, L.replyH, 12.5f * fs, timeCol, 400,
             0, false, true, 1);
    cy += L.replyH;
  }

  if (L.contentKind == 0) {
    drawWrapped(L.text, textMaxW, bx + padX, cy, mainText);
  } else if (L.contentKind == 1) {
    float mx = bx + 6, my = cy, mw = L.bw - 12, mh = L.mediaH;
    std::string path = app.fileLocalPath(m.thumbFileId);
    if (path.empty()) path = m.thumbPath;
    gfx.fillRect(mx, my, mw, mh, app.settings.dark ? rgb(0x22, 0x30, 0x41) : rgb(0xD7, 0xE1, 0xE9), 10);
    bool drawn = gfx.drawImageCover(path, mx, my, mw, mh, 10);
    if (!drawn) {
      // simple photo placeholder glyph
      float pcx = mx + mw / 2, pcy = my + mh / 2;
      gfx.strokeRect(pcx - 18, pcy - 14, 36, 28, timeCol, 4, 1.6f);
      gfx.fillCircle(pcx - 8, pcy - 5, 3, timeCol);
      gfx.line(pcx - 14, pcy + 10, pcx - 3, pcy, timeCol, 1.6f);
      gfx.line(pcx - 3, pcy, pcx + 5, pcy + 7, timeCol, 1.6f);
      gfx.line(pcx + 5, pcy + 7, pcx + 14, pcy - 2, timeCol, 1.6f);
    }
    hits_.push_back(Hit{HitType::MsgPhoto, mx, my, mw, mh, m.id});
    cy += mh;
    if (L.captionH > 0) {
      cy += 6;
      drawWrapped(L.caption, mw + 2, bx + padX, cy, mainText);
      cy += L.captionH;
    }
  } else if (L.contentKind == 2) {
    float dx = bx + padX, dy = cy, dw = L.bw - 2 * padX;
    gfx.fillCircle(dx + 21, dy + 22, 19, out ? pal.btnBg : pal.fieldBg);
    Color glyph = out ? pal.btnText : pal.accent;
    if (m.kind == MsgKind::Video || m.kind == MsgKind::Animation || m.kind == MsgKind::VideoNote) {
      gfx.line(dx + 17, dy + 15, dx + 27, dy + 22, glyph, 2.0f);
      gfx.line(dx + 27, dy + 22, dx + 17, dy + 29, glyph, 2.0f);
      gfx.line(dx + 17, dy + 29, dx + 17, dy + 15, glyph, 2.0f);
    } else if (m.kind == MsgKind::Voice) {
      gfx.strokeRect(dx + 17, dy + 13, 8, 13, glyph, 4, 1.6f);
      gfx.line(dx + 13, dy + 23, dx + 13, dy + 25, glyph, 1.6f);
      gfx.line(dx + 21, dy + 29, dx + 29, dy + 29, glyph, 1.6f);
      gfx.line(dx + 21, dy + 27, dx + 21, dy + 29, glyph, 1.6f);
      gfx.line(dx + 29, dy + 27, dx + 29, dy + 29, glyph, 1.6f);
      gfx.line(dx + 13, dy + 25, dx + 13, dy + 27, glyph, 1.6f);
      gfx.line(dx + 13, dy + 27, dx + 29, dy + 27, glyph, 1.6f);
    } else if (m.kind == MsgKind::Audio) {
      gfx.fillCircle(dx + 17, dy + 27, 4, glyph);
      gfx.line(dx + 21, dy + 27, dx + 21, dy + 14, glyph, 1.8f);
      gfx.line(dx + 21, dy + 14, dx + 28, dy + 16, glyph, 1.8f);
    } else {
      // document sheet with folded corner
      gfx.strokeRect(dx + 15, dy + 12, 13, 19, glyph, 2, 1.6f);
      gfx.line(dx + 18, dy + 18, dx + 25, dy + 18, glyph, 1.4f);
      gfx.line(dx + 18, dy + 22, dx + 25, dy + 22, glyph, 1.4f);
      gfx.line(dx + 18, dy + 26, dx + 23, dy + 26, glyph, 1.4f);
    }
    std::string name = m.fileName.empty() ? "File" : m.fileName;
    gfx.text(toWide(name), dx + 48, dy + 4, dw - 52, 18, 13.5f * fs, mainText, 600, 0, false, true);
    std::string sub = docSubText(m);
    auto fit = app.files.find(m.fileId);
    std::string lpath = app.fileLocalPath(m.fileId);
    if (lpath.empty()) lpath = m.filePath;
    if (!lpath.empty() || (fit != app.files.end() && fit->second.completed)) {
      sub += "  ·  open";
    } else if (fit != app.files.end() && fit->second.downloading && fit->second.expectedSize > 0) {
      int pct = static_cast<int>(fit->second.downloaded * 100 / std::max<int64_t>(1, fit->second.expectedSize));
      sub += "  ·  " + std::to_string(pct) + "%";
    } else {
      sub += "  ·  download";
    }
    gfx.text(toWide(sub), dx + 48, dy + 23, dw - 52, 16, smallFs, timeCol, 400, 0, false, true);
    hits_.push_back(Hit{HitType::MsgDoc, dx, dy, dw, L.docH, m.id});
    cy += L.docH;
    if (L.captionH > 0) {
      cy += 6;
      drawWrapped(L.caption, L.docW + 6, bx + padX, cy, mainText);
      cy += L.captionH;
    }
  }

  drawFooter(bx + L.bw - padX, sy + L.bubbleH - padY - L.footerH + 2, true, timeCol);

  // Inline keyboard buttons
  if (!m.buttons.empty()) {
    const float gap = 4;
    for (size_t r = 0; r < m.buttons.size(); ++r) {
      int cols = static_cast<int>(m.buttons[r].size());
      if (cols <= 0) continue;
      float bw = (L.btnAreaW - gap * (cols - 1)) / cols;
      for (int c = 0; c < cols; ++c) {
        float x = btnX + c * (bw + gap);
        float y = sy + L.bubbleH + 4 + static_cast<float>(r) * (L.btnH + 4);
        Hit hb{HitType::MsgButton, x, y, bw, L.btnH, m.id, 0, static_cast<int>(r * 10 + c), ""};
        hits_.push_back(hb);
        bool hovered = hover_ == static_cast<int>(hits_.size()) - 1;
        gfx.fillRect(x, y, bw, L.btnH, hovered ? pal.btnHover : pal.btnBg, 8);
        gfx.text(toWide(m.buttons[r][c].text), x + 6, y, bw - 12, L.btnH, 13.5f * fs, pal.btnText, 500, 1, false, true, 1);
      }
    }
  }
}

void MainWindow::paintChat(const Palette& pal, float x0, float w, float H) {
  const float fs = static_cast<float>(app.settings.fontScale);
  ChatInfo chat;
  auto it = app.chats.find(app.activeChatId);
  if (it != app.chats.end()) chat = it->second;
  chat.id = app.activeChatId;

  // Header
  gfx.fillRect(x0, 0, w, kHeaderH, pal.header);
  gfx.fillRect(x0, kHeaderH - 1, w, 1, pal.divider);
  {
    std::string path = app.fileLocalPath(chat.photoFileId);
    if (path.empty()) path = chat.photoPath;
    gfx.drawAvatar(path, initialsFor(chat.title), x0 + 16 + 20, kHeaderH / 2, 20, avatarColor(chat.id), pal.avatarText);
    gfx.text(toWide(chat.title.empty() ? "Chat" : chat.title), x0 + 68, 8, w - 68 - 20, 22, 15 * fs, pal.text, 600, 0, false,
             true);
    std::string sub;
    if (app.connectionState != "connected") {
      sub = app.connectionState == "waiting" ? "Waiting for network…" : (app.connectionState == "updating" ? "Updating…" : "Connecting…");
    } else if (!chat.username.empty()) {
      sub = "@" + chat.username;
    } else if (chat.type == "private") {
      sub = "Bot chat";
    } else if (!chat.type.empty()) {
      sub = chat.type;
    }
    if (app.settings.showIds) sub += "  ·  chat " + std::to_string(chat.id);
    gfx.text(toWide(sub), x0 + 68, 29, w - 68 - 20, 18, 12.5f * fs, app.connectionState != "connected" ? pal.accent : pal.textSecondary,
             400, 0, false, true);
  }

  const float composerH = composerH_;
  float areaX = x0, areaY = kHeaderH, areaW = w, areaH = H - kHeaderH - composerH;
  if (areaH < 20) areaH = 20;
  lastAreaX_ = areaX;
  lastAreaY_ = areaY;
  lastAreaW_ = areaW;
  lastAreaH_ = areaH;

  const auto& msgs = app.activeMessages;
  float maxBubbleW = std::clamp(areaW * 0.68f, 220.0f, 520.0f);
  std::vector<MsgLayout> lays(msgs.size());
  std::vector<float> ys(msgs.size());
  std::vector<bool> dayBreak(msgs.size(), false);
  std::vector<std::string> dayLabels(msgs.size());
  float y = 10;
  std::string prevDay;
  for (size_t i = 0; i < msgs.size(); ++i) {
    std::string day = formatDatePill(msgs[i].date);
    if (day != prevDay) {
      dayBreak[i] = true;
      dayLabels[i] = day;
      y += 30;
      prevDay = day;
    }
    lays[i] = buildMsgLayout(msgs[i], maxBubbleW, chat);
    ys[i] = y;
    y += lays[i].bh + 8;
  }
  float totalH = y + 6;
  float maxScroll = std::max(0.0f, totalH - areaH);
  if (app.scrollToMessageId != 0) {
    for (size_t i = 0; i < msgs.size(); ++i) {
      if (msgs[i].id == app.scrollToMessageId) {
        float targetTop = ys[i] - areaH / 2.0f + lays[i].bh / 2.0f;
        targetTop = std::clamp(targetTop, 0.0f, maxScroll);
        msgScrollBottom_ = totalH - targetTop - areaH;
        break;
      }
    }
    app.scrollToMessageId = 0;
  }
  msgScrollBottom_ = std::clamp(msgScrollBottom_, 0.0f, maxScroll);
  lastMaxScroll_ = maxScroll;
  lastViewH_ = areaH;
  scrollTotalH_ = totalH;
  scrollTrackY_ = areaY + 4;
  scrollTrackH_ = areaH - 8;
  float scrollTop = totalH - msgScrollBottom_ - areaH;

  if (scrollTop < 40 && app.hasMoreHistory && !app.historyLoading && !app.activeMessages.empty()) {
    loadOlderAfterPaint_ = true;
  }

  gfx.pushClip(areaX, areaY, areaW, areaH);
  for (size_t i = 0; i < msgs.size(); ++i) {
    float top = ys[i];
    if (top + lays[i].bh + 30 < scrollTop || top - 30 > scrollTop + areaH) continue;
    float sy = areaY + (top - scrollTop);
    if (dayBreak[i]) {
      drawDatePill(pal, dayLabels[i], areaX, areaW, sy - 27);
    }
    drawMessage(msgs[i], lays[i], areaX, areaW, sy, chat);
  }
  gfx.popClip();

  if (msgs.empty()) {
    std::string hint = app.authReady ? "No messages yet — say hello!" : "Loading local history…";
    gfx.text(toWide(hint), areaX, areaY + areaH / 2 - 10, areaW, 20, 13.5f * fs, pal.textMuted, 400, 1, false, false);
  }

  // Scrollbar
  if (maxScroll > 0.5f) {
    float trackX = areaX + areaW - 9;
    float thumbH = std::max(36.0f, scrollTrackH_ * (areaH / totalH));
    thumbH = std::min(thumbH, scrollTrackH_);
    float thumbY = scrollTrackY_ + (scrollTop / maxScroll) * (scrollTrackH_ - thumbH);
    gfx.fillRect(trackX, thumbY, 5, thumbH, pal.scrollThumb, 2.5f);
    hits_.push_back(Hit{HitType::ScrollThumb, trackX - 4, thumbY, 13, thumbH});
  }

  paintComposer(pal, x0, w, H, composerH);
  if (loadOlderAfterPaint_) {
    loadOlderAfterPaint_ = false;
    app.loadOlderHistory();
  }
}

// ---------------------------------------------------------------- input

const Message* MainWindow::findMessage(i64 id) const {
  for (const auto& m : app.activeMessages) {
    if (m.id == id) return &m;
  }
  return nullptr;
}

void MainWindow::scrollBy(float delta) {
  if (overlay_ == Overlay::DeletedViewer) {
    panelScroll_ = std::max(0.0f, panelScroll_ - delta);
    invalidate();
    return;
  }
  msgScrollBottom_ = std::clamp(msgScrollBottom_ + delta, 0.0f, lastMaxScroll_);
  invalidate();
}

LRESULT CALLBACK MainWindow::editProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  HWND parent = GetParent(hwnd);
  int id = GetDlgCtrlID(hwnd);
  if (msg == WM_KEYDOWN) {
    if (wp == VK_RETURN) {
      if (id == kIdSearch) {
        PostMessageW(parent, kMsgSearchEnter, 0, 0);
        return 0;
      }
      if (id == kIdMsg) {
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        if (!shift) {
          PostMessageW(parent, kMsgSend, 0, 0);
          return 0;
        }
        return 0;  // Shift+Enter: insert newline manually below (WM_CHAR handled by edit for '\r' -> '\n')
      }
    }
    if (wp == VK_ESCAPE) {
      PostMessageW(parent, WM_KEYDOWN, VK_ESCAPE, 0);
      return 0;
    }
  }
  if (msg == WM_CHAR) {
    if (id == kIdSearch && (wp == L'\r' || wp == L'\n')) return 0;
    if (id == kIdMsg) {
      if (wp == L'\r') {
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        if (!shift) return 0;
        // Shift+Enter → plain newline
        SendMessageW(hwnd, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L"\n"));
        return 0;
      }
    }
  }
  WNDPROC old = reinterpret_cast<WNDPROC>(GetPropW(hwnd, L"tbc_oldproc"));
  return old ? CallWindowProcW(old, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK MainWindow::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  MainWindow* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
    self = reinterpret_cast<MainWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  }
  if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
  return self->handleMessage(msg, wp, lp);
}

LRESULT MainWindow::handleMessage(UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_ERASEBKGND:
      return 1;
    case kMsgSend:
      doSendCurrent();
      return 0;
    case kMsgSearchEnter:
      doSearchEnter();
      return 0;
    case WM_CTLCOLOREDIT: {
      HDC hdc = reinterpret_cast<HDC>(wp);
      const Palette& pal = app.palette();
      SetTextColor(hdc, RGB((pal.fieldText >> 16) & 0xFF, (pal.fieldText >> 8) & 0xFF, pal.fieldText & 0xFF));
      SetBkColor(hdc, RGB((pal.fieldBg >> 16) & 0xFF, (pal.fieldBg >> 8) & 0xFF, pal.fieldBg & 0xFF));
      return editBrush_ ? reinterpret_cast<LRESULT>(editBrush_) : 0;
    }
    case WM_COMMAND: {
      int id = LOWORD(wp);
      int code = HIWORD(wp);
      if (code == EN_CHANGE && id == kIdSearch) {
        onSearchChanged();
      } else if (code == EN_CHANGE && id == kIdMsg) {
        updateComposerLayout();
        invalidate();
      }
      return 0;
    }
    case WM_SIZE: {
      if (wp == SIZE_MINIMIZED) return 0;
      UINT d = GetDpiForWindow(hwnd_);
      if (d != dpi_) {
        dpi_ = d;
        recreateEditResources();
        if (rt_) {
          rt_->SetDpi(static_cast<float>(dpi_), static_cast<float>(dpi_));
        }
      }
      if (rt_) rt_->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
      wDip_ = static_cast<float>(LOWORD(lp)) * 96.0f / dpi_;
      hDip_ = static_cast<float>(HIWORD(lp)) * 96.0f / dpi_;
      layoutEdits();
      invalidate();
      return 0;
    }
    case WM_WINDOWPOSCHANGED:
      // keep edits synced on move/size
      break;
    case WM_PAINT:
      onPaint();
      return 0;
    case WM_TIMER: {
      if (wp == 1) {
        if (toastUntil_ && GetTickCount() > toastUntil_) {
          toastText_.clear();
          toastUntil_ = 0;
          KillTimer(hwnd_, 1);
        }
        if (toastUntil_) invalidate();
        return 0;
      }
      if (wp == 2) {
        KillTimer(hwnd_, 2);
        if (!searchQuery_.empty() && searchQuery_[0] == '@' && searchQuery_.size() >= 4) resolveRemote(searchQuery_);
        return 0;
      }
      break;
    }
    case WM_MOUSEWHEEL: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      ScreenToClient(hwnd_, &pt);
      float x = toDip(pt.x), y = toDip(pt.y);
      int delta = GET_WHEEL_DELTA_WPARAM(wp);
      if (overlay_ == Overlay::DeletedViewer) {
        scrollBy(static_cast<float>(delta) / 120.0f * 60.0f);
      } else if (overlay_ == Overlay::None && x >= kSidebarW && y >= kHeaderH && y <= hDip_ - composerH_) {
        scrollBy(static_cast<float>(delta) / 120.0f * 90.0f);
      } else if (overlay_ == Overlay::None && x < kSidebarW) {
        // sidebar scroll not needed (chat list fits)
      }
      return 0;
    }
    case WM_MOUSEMOVE: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      float x = toDip(pt.x), y = toDip(pt.y);
      if (draggingScroll_) {
        float dy = y - dragStartY_;
        float range = scrollTrackH_ - 30.0f;
        if (range > 1.0f) {
          float dTop = dy / range * lastMaxScroll_;
          float newTop = std::clamp(dragStartScroll_ + dTop, 0.0f, lastMaxScroll_);
          msgScrollBottom_ = lastMaxScroll_ - newTop;
          invalidate();
        }
        return 0;
      }
      int found = -1;
      for (int i = static_cast<int>(hits_.size()) - 1; i >= 0; --i) {
        const Hit& h = hits_[i];
        if (h.type == HitType::ScrollThumb) continue;
        if (x >= h.x && x <= h.x + h.w && y >= h.y && y <= h.y + h.h) {
          found = i;
          break;
        }
      }
      if (found != hover_) {
        hover_ = found;
        invalidate();
      }
      bool hand = false;
      bool ibeam = false;
      if (found >= 0) {
        HitType t = hits_[found].type;
        hand = t != HitType::FieldClick && t != HitType::ScrollThumb && t != HitType::ViewerArea &&
               t != HitType::SearchField;
        ibeam = t == HitType::FieldClick || t == HitType::SearchField;
      }
      SetCursor(LoadCursor(nullptr, hand ? IDC_HAND : (ibeam ? IDC_IBEAM : IDC_ARROW)));
      if (!trackingMouse_) {
        trackingMouse_ = true;
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
        TrackMouseEvent(&tme);
      }
      return 0;
    }
    case WM_MOUSELEAVE:
      trackingMouse_ = false;
      if (hover_ != -1) {
        hover_ = -1;
        invalidate();
      }
      return 0;
    case WM_LBUTTONDOWN: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      float x = toDip(pt.x), y = toDip(pt.y);
      Hit chosen;
      bool have = false;
      for (int i = static_cast<int>(hits_.size()) - 1; i >= 0; --i) {
        const Hit& h = hits_[i];
        if (x >= h.x && x <= h.x + h.w && y >= h.y && y <= h.y + h.h) {
          chosen = h;
          have = true;
          break;
        }
      }
      if (have) {
        if (chosen.type == HitType::ScrollThumb) {
          draggingScroll_ = true;
          dragStartY_ = y;
          dragStartScroll_ = std::clamp(totalHScrollTop(), 0.0f, lastMaxScroll_);
          SetCapture(hwnd_);
        } else {
          handleClick(chosen);
        }
      } else if (overlay_ != Overlay::None && overlay_ != Overlay::PhotoViewer) {
        closeOverlay();
      }
      return 0;
    }
    case WM_LBUTTONUP:
      if (draggingScroll_) {
        draggingScroll_ = false;
        ReleaseCapture();
      }
      return 0;
    case WM_RBUTTONDOWN: {
      if (overlay_ != Overlay::None) return 0;
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      float x = toDip(pt.x), y = toDip(pt.y);
      for (int i = static_cast<int>(msgRects_.size()) - 1; i >= 0; --i) {
        const MsgRect& r = msgRects_[i];
        if (x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h) {
          ctxMessageId_ = r.id;
          ctxX_ = x;
          ctxY_ = y;
          overlay_ = Overlay::CtxMenu;
          invalidate();
          break;
        }
      }
      return 0;
    }
    case WM_KEYDOWN: {
      if (wp == VK_ESCAPE) {
        if (overlay_ != Overlay::None) {
          closeOverlay();
        }
        return 0;
      }
      if ((GetKeyState(VK_CONTROL) & 0x8000) && wp >= '1' && wp <= '9') {
        switchAccount(wp - '1');
        return 0;
      }
      return 0;
    }
    case WM_DROPFILES: {
      HDROP hd = reinterpret_cast<HDROP>(wp);
      UINT count = DragQueryFileW(hd, 0xFFFFFFFF, nullptr, 0);
      for (UINT i = 0; i < count; ++i) {
        UINT len = DragQueryFileW(hd, i, nullptr, 0);
        std::wstring path(len + 1, L'\0');
        DragQueryFileW(hd, i, &path[0], len + 1);
        path.resize(len);
        app.sendFilePath(toUtf8(path));
      }
      DragFinish(hd);
      return 0;
    }
    case WM_CLOSE:
      PostQuitMessage(0);
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd_, msg, wp, lp);
}

float MainWindow::totalHScrollTop() const { return scrollTotalH_ - msgScrollBottom_ - lastViewH_; }

}  // namespace tbc
