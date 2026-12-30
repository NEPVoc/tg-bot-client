#include "ui_login.h"

#include <dwmapi.h>
#include <windowsx.h>

#include <cctype>
#include <cstdlib>

#include "common.h"
#include "gfx.h"
#include "log.h"

namespace tbc {

namespace {
const int kIdApiId = 101;
const int kIdApiHash = 102;
const int kIdToken = 103;
const UINT kMsgSubmit = WM_APP + 31;

std::wstring getEditText(HWND h) {
  if (!h) return L"";
  int len = GetWindowTextLengthW(h);
  std::wstring s(len + 1, L'\0');
  GetWindowTextW(h, &s[0], len + 1);
  s.resize(len);
  return s;
}

void setEditText(HWND h, const std::wstring& s) {
  if (!h) return;
  SetWindowTextW(h, s.c_str());
}
}  // namespace

bool LoginWindow::create(HINSTANCE hInst) {
  WNDCLASSW wc{};
  wc.lpfnWndProc = LoginWindow::wndProc;
  wc.hInstance = hInst;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.lpszClassName = L"TbcLoginWindow";
  wc.hbrBackground = nullptr;
  RegisterClassW(&wc);

  DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  DWORD exStyle = WS_EX_APPWINDOW;
  RECT rc{0, 0, 460, 640};
  AdjustWindowRectEx(&rc, style, FALSE, exStyle);
  hwnd_ = CreateWindowExW(exStyle, L"TbcLoginWindow", L"TG Bot Client", style, CW_USEDEFAULT, CW_USEDEFAULT,
                          rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, hInst, this);
  if (!hwnd_) return false;
  SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

  BOOL dark = !app.settings.dark ? TRUE : FALSE;
  DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));

  editApiId_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 20, hwnd_,
                               reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdApiId)), hInst, nullptr);
  editApiHash_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | ES_PASSWORD, 0, 0, 10, 20, hwnd_,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdApiHash)), hInst, nullptr);
  editToken_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | ES_PASSWORD, 0, 0, 10, 20, hwnd_,
                               reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdToken)), hInst, nullptr);
  for (HWND e : {editApiId_, editApiHash_, editToken_}) {
    LONG_PTR old = SetWindowLongPtrW(e, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(LoginWindow::editProc));
    SetPropW(e, L"tbc_oldproc", reinterpret_cast<HANDLE>(old));
    SendMessageW(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
  }
  dpi_ = GetDpiForWindow(hwnd_);
  applyMode();
  layoutEdits();
  return true;
}

void LoginWindow::destroy() {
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

void LoginWindow::applyMode() {
  const bool form = mode_ == Mode::Form;
  if (editApiId_) ShowWindow(editApiId_, form ? SW_SHOW : SW_HIDE);
  if (editApiHash_) ShowWindow(editApiHash_, form ? SW_SHOW : SW_HIDE);
  if (editToken_) ShowWindow(editToken_, form ? SW_SHOW : SW_HIDE);
}

void LoginWindow::updateEditWidths() {
  if (!editApiId_) return;
  const float scale = dpi_ / 96.0f;
  auto setW = [&](HWND e, float fullDip, bool multilineDummy) {
    (void)multilineDummy;
    std::wstring t = getEditText(e);
    float w = t.empty() ? 1.0f : fullDip;
    SetWindowPos(e, nullptr, 0, 0, static_cast<int>(px(w)), 0, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  };
  setW(editApiId_, 396 - 28, false);
  setW(editApiHash_, 396 - 28, false);
  setW(editToken_, 396 - 28, false);
  (void)scale;
}

void LoginWindow::layoutEdits() {
  if (!hwnd_) return;
  const float scale = dpi_ / 96.0f;
  auto place = [&](HWND e, float x, float y, float w, float h) {
    SetWindowPos(e, nullptr, static_cast<int>(x * scale), static_cast<int>(y * scale), static_cast<int>(w * scale),
                 static_cast<int>(h * scale), SWP_NOZORDER | SWP_NOACTIVATE);
  };
  const float fieldX = 32, fieldW = 396, fieldH = 44, editH = 22;
  place(editApiId_, fieldX + 14, 190 + (fieldH - editH) / 2, fieldW - 28, editH);
  place(editApiHash_, fieldX + 14, 268 + (fieldH - editH) / 2, fieldW - 28, editH);
  place(editToken_, fieldX + 14, 346 + (fieldH - editH) / 2, fieldW - 28, editH);

  if (editFont_) DeleteObject(editFont_);
  LOGFONTW lf{};
  lf.lfHeight = -MulDiv(14, static_cast<int>(dpi_), 96);
  lf.lfWeight = FW_NORMAL;
  lf.lfCharSet = DEFAULT_CHARSET;
  lf.lfQuality = CLEARTYPE_QUALITY;
  wcscpy_s(lf.lfFaceName, static_cast<size_t>(LF_FACESIZE), L"Segoe UI");
  editFont_ = CreateFontIndirectW(&lf);
  for (HWND e : {editApiId_, editApiHash_, editToken_}) SendMessageW(e, WM_SETFONT, reinterpret_cast<WPARAM>(editFont_), TRUE);

  if (editBrush_) DeleteObject(editBrush_);
  Color bg = app.palette().fieldBg;
  editBrush_ = CreateSolidBrush(RGB((bg >> 16) & 0xFF, (bg >> 8) & 0xFF, bg & 0xFF));
  updateEditWidths();
}

void LoginWindow::show() {
  if (!hwnd_) return;
  refreshFromApp();
  if (app.sessionActive && app.isAwaitingToken() && app.findAccount(app.currentAccountId)) {
    Account* acc = app.findAccount(app.currentAccountId);
    mode_ = Mode::Form;
    selectedAccountId = acc->id;
    setEditText(editApiId_, toWide(std::to_string(acc->apiId)));
    setEditText(editApiHash_, toWide(acc->apiHash));
    setEditText(editToken_, L"");
    status = app.authError.empty() ? "Session expired — enter the bot token again" : app.authError;
    statusError = true;
    busy_ = false;
  } else if (app.accounts.empty()) {
    mode_ = Mode::Form;
    selectedAccountId.clear();
    setEditText(editApiId_, L"");
    setEditText(editApiHash_, L"");
    setEditText(editToken_, L"");
    status.clear();
    statusError = false;
    busy_ = false;
  } else if (mode_ != Mode::Form || !app.sessionActive) {
    mode_ = Mode::Picker;
    status.clear();
    statusError = false;
    busy_ = false;
  }
  ShowWindow(hwnd_, SW_SHOW);
  SetForegroundWindow(hwnd_);
  applyMode();
  layoutEdits();
  invalidate();
  if (mode_ == Mode::Form) {
    bool hasApi = GetWindowTextLengthW(editApiId_) > 0;
    SetFocus(hasApi ? editToken_ : editApiId_);
  }
}

void LoginWindow::showAddForm() {
  if (!hwnd_) return;
  mode_ = Mode::Form;
  selectedAccountId.clear();
  setEditText(editApiId_, L"");
  setEditText(editApiHash_, L"");
  setEditText(editToken_, L"");
  status.clear();
  statusError = false;
  busy_ = false;
  ShowWindow(hwnd_, SW_SHOW);
  SetForegroundWindow(hwnd_);
  applyMode();
  layoutEdits();
  invalidate();
  SetFocus(editApiId_);
}

void LoginWindow::hide() {
  if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
}

void LoginWindow::refreshFromApp() {
  if (mode_ == Mode::Form && !selectedAccountId.empty()) {
    Account* acc = app.findAccount(selectedAccountId);
    if (acc && GetWindowTextLengthW(editApiId_) == 0) {
      setEditText(editApiId_, toWide(std::to_string(acc->apiId)));
      setEditText(editApiHash_, toWide(acc->apiHash));
    }
  }
}

void LoginWindow::openAccount(const std::string& id) {
  if (busy_) return;
  busy_ = true;
  status = "Opening…";
  statusError = false;
  invalidate();
  app.openAccount(id);
}

void LoginWindow::submitForm() {
  if (busy_) return;
  std::string apiIdStr = trim(toUtf8(getEditText(editApiId_)));
  std::string apiHash = trim(toUtf8(getEditText(editApiHash_)));
  std::string token = trim(toUtf8(getEditText(editToken_)));
  if (apiIdStr.empty() || apiIdStr.find_first_not_of("0123456789") != std::string::npos ||
      std::atoll(apiIdStr.c_str()) <= 0) {
    status = "Enter a numeric API ID from my.telegram.org";
    statusError = true;
    invalidate();
    return;
  }
  if (apiHash.empty()) {
    status = "Enter your API Hash";
    statusError = true;
    invalidate();
    return;
  }
  if (token.find(':') == std::string::npos || token.size() < 20) {
    status = "Enter the bot token from @BotFather (123456789:AA…)";
    statusError = true;
    invalidate();
    return;
  }
  int apiId = static_cast<int>(std::atoll(apiIdStr.c_str()));
  busy_ = true;
  status = "Signing in…";
  statusError = false;
  invalidate();
  app.startLogin(apiId, apiHash, token, selectedAccountId);
}

void LoginWindow::onAppEvent(AppEvent ev, i64 a, i64 b) {
  (void)a;
  (void)b;
  if (!hwnd_) return;
  if (ev == AppEvent::Ready) {
    busy_ = false;
    hide();
    return;
  }
  if (ev == AppEvent::Closed) {
    busy_ = false;
    if (isVisible()) invalidate();
    return;
  }
  if (ev == AppEvent::AuthChanged) {
    if (!app.sessionActive) {
      busy_ = false;
    } else if (app.isAwaitingToken()) {
      busy_ = false;
      Account* acc = app.findAccount(app.currentAccountId);
      if (acc && mode_ != Mode::Form) {
        mode_ = Mode::Form;
        selectedAccountId = acc->id;
        setEditText(editApiId_, toWide(std::to_string(acc->apiId)));
        setEditText(editApiHash_, toWide(acc->apiHash));
        setEditText(editToken_, L"");
        applyMode();
        layoutEdits();
      }
      if (!app.authError.empty()) {
        status = app.authError;
        statusError = true;
      }
    } else if (!app.authError.empty()) {
      busy_ = false;
      status = app.authError;
      statusError = true;
    } else if (app.interactiveLogin && !app.authReady) {
      busy_ = true;
      status = "Signing in…";
      statusError = false;
    }
    if (isVisible()) invalidate();
  }
}

LRESULT CALLBACK LoginWindow::editProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_KEYDOWN && wp == VK_RETURN) {
    PostMessageW(GetParent(hwnd), kMsgSubmit, 0, 0);
    return 0;
  }
  if (msg == WM_CHAR && (wp == L'\r' || wp == L'\n')) return 0;
  WNDPROC old = reinterpret_cast<WNDPROC>(GetPropW(hwnd, L"tbc_oldproc"));
  return old ? CallWindowProcW(old, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK LoginWindow::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  LoginWindow* self = reinterpret_cast<LoginWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
    self = reinterpret_cast<LoginWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  }
  if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
  return self->handleMessage(msg, wp, lp);
}

LRESULT LoginWindow::handleMessage(UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_ERASEBKGND:
      return 1;
    case kMsgSubmit:
      submitForm();
      return 0;
    case WM_COMMAND: {
      int id = LOWORD(wp);
      int code = HIWORD(wp);
      if (code == EN_CHANGE && (id == kIdApiId || id == kIdApiHash || id == kIdToken)) {
        updateEditWidths();
        invalidate();
      }
      return 0;
    }
    case WM_CTLCOLOREDIT: {
      HDC hdc = reinterpret_cast<HDC>(wp);
      const Palette& pal = app.palette();
      SetTextColor(hdc, RGB((pal.fieldText >> 16) & 0xFF, (pal.fieldText >> 8) & 0xFF, pal.fieldText & 0xFF));
      SetBkColor(hdc, RGB((pal.fieldBg >> 16) & 0xFF, (pal.fieldBg >> 8) & 0xFF, pal.fieldBg & 0xFF));
      if (editBrush_) return reinterpret_cast<LRESULT>(editBrush_);
      return 0;
    }
    case WM_PAINT:
      onPaint();
      return 0;
    case WM_SIZE: {
      if (wp != SIZE_MINIMIZED) {
        UINT d = GetDpiForWindow(hwnd_);
        if (d != dpi_) {
          dpi_ = d;
          layoutEdits();
        }
        if (rt_) {
          rt_->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
        }
        RECT rc;
        GetClientRect(hwnd_, &rc);
        wDip_ = static_cast<int>(rc.right * 96 / dpi_);
        hDip_ = static_cast<int>(rc.bottom * 96 / dpi_);
        invalidate();
      }
      return 0;
    }
    case WM_MOUSEMOVE: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      float x = pt.x * 96.0f / dpi_, y = pt.y * 96.0f / dpi_;
      int found = -1;
      for (int i = 0; i < static_cast<int>(hits_.size()); ++i) {
        const Hit& h = hits_[i];
        if (x >= h.x && x <= h.x + h.w && y >= h.y && y <= h.y + h.h) found = i;
      }
      if (found != hover_) {
        hover_ = found;
        invalidate();
      }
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
      float x = pt.x * 96.0f / dpi_, y = pt.y * 96.0f / dpi_;
      for (int i = static_cast<int>(hits_.size()) - 1; i >= 0; --i) {
        const Hit& h = hits_[i];
        if (x >= h.x && x <= h.x + h.w && y >= h.y && y <= h.y + h.h) {
          if (h.kind == 0) {
            openAccount(h.s);
          } else if (h.kind == 1) {
            submitForm();
          } else if (h.kind == 2) {
            mode_ = Mode::Form;
            selectedAccountId.clear();
            setEditText(editApiId_, L"");
            setEditText(editApiHash_, L"");
            setEditText(editToken_, L"");
            status.clear();
            statusError = false;
            applyMode();
            layoutEdits();
            invalidate();
            SetFocus(editApiId_);
          } else if (h.kind == 3) {
            if (busy_) break;
            app.removeAccount(h.s);
            invalidate();
          } else if (h.kind == 4) {
            if (app.sessionActive) app.closeSession(false);
            mode_ = Mode::Picker;
            status.clear();
            statusError = false;
            busy_ = false;
            applyMode();
            invalidate();
          }
          break;
        }
      }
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

void LoginWindow::onPaint() {
  PAINTSTRUCT ps;
  BeginPaint(hwnd_, &ps);
  if (!gfx.d2d) {
    EndPaint(hwnd_, &ps);
    return;
  }
  RECT rc;
  GetClientRect(hwnd_, &rc);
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
  wDip_ = static_cast<int>(rc.right * 96 / dpi_);
  hDip_ = static_cast<int>(rc.bottom * 96 / dpi_);
  rt_->BeginDraw();
  paint(rt_, wDip_, hDip_);
  HRESULT hr = rt_->EndDraw();
  if (hr == D2DERR_RECREATE_TARGET) {
    rt_->Release();
    rt_ = nullptr;
  }
  EndPaint(hwnd_, &ps);
}

void LoginWindow::setDemoState(const std::string& mode) {
  demo_ = true;
  if (mode == "picker") {
    mode_ = Mode::Picker;
  } else {
    mode_ = Mode::Form;
    demoApiId_ = L"35558802";
    demoApiHash_ = L"0123456789abcdef0123456789abcdef";
    demoToken_ = L"123456789:AAHdemo-token-not-real-000000000";
    status.clear();
  }
}

void LoginWindow::paint(ID2D1RenderTarget* rt, int wDip, int hDip) {
  gfx.begin(rt);
  hits_.clear();
  const Palette& pal = app.palette();
  const float W = static_cast<float>(wDip), H = static_cast<float>(hDip);
  const float fs = static_cast<float>(app.settings.fontScale);
  gfx.fillRect(0, 0, W, H, pal.sidebar);

  // Logo mark: rounded accent circle with a paper plane.
  float cx = W / 2, logoY = 58;
  gfx.fillCircle(cx, logoY, 26, pal.switchOn);
  gfx.line(cx - 12, logoY + 1, cx + 12, logoY - 9, pal.onAccent, 2.4f);
  gfx.line(cx + 12, logoY - 9, cx + 3, logoY + 11, pal.onAccent, 2.4f);
  gfx.line(cx + 3, logoY + 11, cx - 2, logoY + 2, pal.onAccent, 2.4f);
  gfx.line(cx - 2, logoY + 2, cx - 12, logoY + 1, pal.onAccent, 2.4f);

  gfx.text(L"TG Bot Client", 0, 96, W, 30, 22 * fs, pal.text, 600, 1, false, false);
  gfx.text(L"Native Telegram client for bots", 0, 128, W, 20, 13 * fs, pal.textSecondary, 400, 1, false, false);

  if (mode_ == Mode::Picker) {
    gfx.text(L"SAVED ACCOUNTS", 32, 166, 200, 16, 11 * fs, pal.textSecondary, 600, 0, false, false);
    float y = 190;
    int idx = 0;
    for (const auto& acc : app.accounts) {
      Hit row{0, 24, y, W - 48, 68};
      row.s = acc.id;
      hits_.push_back(row);
      bool hovered = hover_ == static_cast<int>(hits_.size()) - 1;
      gfx.fillRect(24, y, W - 48, 68, hovered ? pal.hover : pal.fieldBg, 12);
      Color av = rgb(0x4E, 0x7A, 0xA8);
      if (idx == 1) av = rgb(0x5A, 0x8A, 0x6E);
      if (idx == 2) av = rgb(0x8A, 0x6E, 0x5A);
      std::wstring initials = L"B";
      std::string name = acc.username.empty() ? acc.title : acc.username;
      if (!name.empty()) {
        std::string first = name.substr(0, 1);
        for (char& c : first) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
        initials = toWide(first);
      }
      gfx.drawAvatar("", initials, 62, y + 34, 21, av, pal.avatarText);
      gfx.text(toWide(acc.title.empty() ? acc.username : acc.title), 96, y + 12, W - 96 - 130, 22, 15 * fs, pal.text, 600,
               0, false, true);
      gfx.text((acc.username.empty() ? L"" : L"@" + toWide(acc.username)) + L"  ·  API ID " +
                   toWide(std::to_string(acc.apiId)),
               96, y + 36, W - 96 - 130, 18, 12.5 * fs, pal.textSecondary, 400, 0, false, true);
      Hit rm{3, W - 24 - 96, y + 22, 84, 26};
      rm.s = acc.id;
      hits_.push_back(rm);
      bool rmHover = hover_ == static_cast<int>(hits_.size()) - 1;
      gfx.text(L"Remove", W - 24 - 96, y + 22, 84, 26, 12.5f * fs, rmHover ? pal.danger : pal.textMuted, 500, 2, false,
               false, 1);
      y += 78;
      ++idx;
      if (idx >= 4) break;
    }
    // Add account button
    float by = y + 8;
    Hit add{2, 24, by, W - 48, 46};
    hits_.push_back(add);
    bool addHover = hover_ == static_cast<int>(hits_.size()) - 1;
    gfx.fillRect(24, by, W - 48, 46, addHover ? pal.hover : pal.fieldBg, 12);
    gfx.text(L"+  Add Bot Account", 24, by, W - 48, 46, 14.5f * fs, pal.accent, 600, 1, false, false, 1);
    if (!status.empty() && busy_) {
      gfx.text(toWide(status), 24, by + 56, W - 48, 20, 13 * fs, pal.accent, 400, 1, false, false);
    }
  } else {
    bool hasAccounts = !app.accounts.empty();
    if (hasAccounts) {
      Hit back{4, 14, 10, 116, 30};
      hits_.push_back(back);
      bool bh = hover_ == static_cast<int>(hits_.size()) - 1;
      gfx.text(L"\u2039  Accounts", 22, 10, 116, 30, 13.5f * fs, bh ? pal.text : pal.accent, 500, 0, false, false, 1);
    }
    auto field = [&](float y, const wchar_t* label, const std::wstring& demoValue, bool masked) {
      gfx.text(label, 32, y - 22, 300, 16, 11.5f * fs, pal.textSecondary, 600, 0, false, false);
      gfx.fillRect(32, y, 396, 44, pal.fieldBg, 10);
      if (!hwnd_) {
        // Screenshot/demo mode: emulate the EDIT control text in D2D.
        std::wstring shown = masked ? std::wstring(demoValue.size(), L'\u2022') : demoValue;
        if (masked && shown.size() > 34) shown = std::wstring(34, L'\u2022') + L"\u2026";
        gfx.text(shown, 46, y, 368, 44, 14 * fs, pal.fieldText, 400, 0, false, true, 1);
      }
    };
    field(190, L"API ID", demoApiId_, false);
    field(268, L"API HASH", demoApiHash_, true);
    field(346, L"BOT TOKEN", demoToken_, true);

    gfx.text(L"Create a bot with @BotFather and copy its token. API ID and API Hash are on my.telegram.org.",
             32, 404, 396, 36, 11.5f * fs, pal.textSecondary, 400, 0, true, true);

    Hit submit{1, 32, 454, 396, 46};
    hits_.push_back(submit);
    bool sh = hover_ == static_cast<int>(hits_.size()) - 1;
    Color btn = sh ? pal.btnHover : pal.switchOn;
    gfx.fillRect(32, 454, 396, 46, btn, 10);
    gfx.text(busy_ ? L"Signing in\u2026" : L"Sign In", 32, 454, 396, 46, 15 * fs, pal.onAccent, 600, 1, false, false, 1);

    if (!status.empty()) {
      gfx.text(toWide(status), 32, 512, 396, 40, 13 * fs, statusError ? pal.danger : pal.accent, 500, 1, true, true);
    }
  }
  gfx.text(L"Local-first native client \u00B7 GPL-3.0", 0, H - 30, W, 18, 11 * fs, pal.textMuted, 400, 1, false, false);
  gfx.end();
}

}  // namespace tbc
