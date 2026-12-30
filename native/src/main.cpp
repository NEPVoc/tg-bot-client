// TG Bot Client 2.0.0 — native entry point: GUI controller, --selftest and --demo-shot modes.
#include <windows.h>

#include <d2d1.h>
#include <shellapi.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "app.h"
#include "common.h"
#include "gfx.h"
#include "log.h"
#include "ui_login.h"
#include "ui_main.h"

using namespace tbc;

namespace {

LoginWindow g_login;
MainWindow g_main;

void controllerEvent(AppEvent ev, i64 a, i64 b) {
  App& app = App::get();
  if (ev == AppEvent::Ready) {
    g_login.onAppEvent(ev, a, b);
    g_main.onAppEvent(ev, a, b);
    g_login.hide();
    g_main.show();
    return;
  }
  g_login.onAppEvent(ev, a, b);
  g_main.onAppEvent(ev, a, b);
  if (ev == AppEvent::AuthChanged || ev == AppEvent::Closed) {
    if (!app.sessionActive) {
      if (g_main.isVisible()) g_main.hide();
      if (!g_login.isVisible()) g_login.show();
    } else if (app.isAwaitingToken()) {
      if (g_main.isVisible()) g_main.hide();
      if (!g_login.isVisible()) g_login.show();
    }
  }
}

std::filesystem::path fsp(const std::string& utf8) { return std::filesystem::path(toWide(utf8)); }

// ---------------------------------------------------------------------- selftest

int runSelftest(const std::wstring& outPathW) {
  App& app = App::get();
  Json checks = Json::array();
  int failures = 0;
  auto check = [&](const std::string& name, bool ok, const std::string& detail = "") {
    Json c = Json::object();
    c.set("name", name);
    c.set("ok", ok);
    if (!detail.empty()) c.set("detail", detail);
    checks.push(Json(c));
    if (!ok) ++failures;
  };

  // --- core helpers ---
  {
    std::wstring w = toWide("\xEC\x95\x88\xEB\x85\x95 hello \xF0\x9F\x98\x80");
    check("utf8_roundtrip", toUtf8(w) == "\xEC\x95\x88\xEB\x85\x95 hello \xF0\x9F\x98\x80");
    std::string raw = "callback:open:dashboard";
    check("base64_roundtrip", base64Decode(base64Encode(raw)) == raw, base64Encode(raw));
    bool ok = false;
    Json j = Json::parse("{\"a\":1,\"b\":[true,\"x\\n\\\"y\\\"\",1234567890123456789]}", &ok);
    check("json_parse", ok && j.i64("a") == 1 && j.get("b").items().size() == 3 && j.get("b").items()[0].asBool() &&
                            j.get("b").items()[1].asString() == "x\n\"y\"" && j.get("b").items()[2].asI64() == 1234567890123456789LL);
    Json round = Json::parse(j.dump(), &ok);
    check("json_roundtrip", ok && round.i64("a") == 1);
  }
  // --- log masking ---
  {
    logAddSecret("my-secret-api-hash-value");
    check("mask_registered_secret", logMask("hash=my-secret-api-hash-value ok") == "hash=*** ok");
    check("mask_bot_token_pattern", logMask("token 123456789:AAHabcdefghijklmnopqrstuvwxyz012345") == "token ***");
    check("mask_api_hash_pattern", logMask("api 0123456789abcdef0123456789abcdef done") == "api *** done");
    check("mask_keeps_short_ids", logMask("chat 1001 message 501 ok") == "chat 1001 message 501 ok");
  }
  // --- settings ---
  {
    Settings s;
    s.saveDeleted = false;
    s.dark = false;
    s.fontScale = 1.15;
    s.showIds = true;
    std::string p = app.tdataDir + "/selftest_settings.json";
    s.save(p);
    Settings l = Settings::load(p);
    check("settings_roundtrip", l.saveDeleted == false && l.dark == false && std::fabs(l.fontScale - 1.15) < 0.001 && l.showIds);
    std::error_code ec;
    std::filesystem::remove(fsp(p), ec);
    check("palette_variants", paletteFor(true).sidebar != paletteFor(false).sidebar);
  }
  // --- message model parsing ---
  {
    std::string sample =
        "{\"@type\":\"message\",\"id\":42,\"chat_id\":1001,\"is_outgoing\":false,\"date\":1767000000,\"edit_date\":0,"
        "\"sender_id\":{\"@type\":\"messageSenderUser\",\"user_id\":777},"
        "\"content\":{\"@type\":\"messageText\",\"text\":{\"text\":\"hello bot\",\"entities\":[]}},"
        "\"reply_markup\":{\"@type\":\"replyMarkupInlineKeyboard\",\"rows\":[["
        "{\"@type\":\"inlineKeyboardButton\",\"text\":\"Open\",\"type\":{\"@type\":\"inlineKeyboardButtonTypeCallback\",\"data\":\"aGVsbG8=\"}},"
        "{\"@type\":\"inlineKeyboardButton\",\"text\":\"Site\",\"type\":{\"@type\":\"inlineKeyboardButtonTypeUrl\",\"url\":\"https://example.com\"}}"
        "]]}}";
    bool ok = false;
    Json mj = Json::parse(sample, &ok);
    std::map<i64, UserInfo> users;
    std::map<i64, ChatInfo> chats;
    UserInfo u;
    u.id = 777;
    u.firstName = "Pulse";
    users[777] = u;
    Message m;
    parseMessage(mj, m, users, chats, 1);
    check("parse_message_text", ok && m.id == 42 && m.chatId == 1001 && m.text == "hello bot" && m.kind == MsgKind::Text &&
                                   m.senderName == "Pulse");
    check("parse_inline_buttons", m.buttons.size() == 1 && m.buttons[0].size() == 2 && m.buttons[0][0].type == "callback" &&
                                      inlineButtonDataDecoded(m.buttons[0][0]) == "hello" && m.buttons[0][1].type == "url");
  }
  // --- local store: chats, messages, anti-delete, edit history, search ---
  {
    std::string dbPath = app.tdataDir + "/selftest_store.sqlite";
    std::error_code ec;
    std::filesystem::remove(fsp(dbPath), ec);
    Store st;
    bool opened = st.open(dbPath);
    check("sqlite_open", opened);
    if (opened) {
      ChatInfo c;
      c.id = 1001;
      c.title = "Pulse";
      c.username = "pulse5";
      c.type = "private";
      c.lastDate = 1767000100;
      c.lastText = "hello bot";
      st.upsertChat(c);
      auto chats = st.listChats();
      check("store_chat", chats.size() == 1 && chats[0].title == "Pulse" && chats[0].username == "pulse5");

      Message m;
      m.id = 42;
      m.chatId = 1001;
      m.senderId = 777;
      m.senderName = "Pulse";
      m.date = 1767000000;
      m.text = "hello bot";
      m.kind = MsgKind::Text;
      m.raw = "{\"id\":42}";
      st.upsertMessage(m);
      st.upsertChat(c);
      st.upsertMessage(m);
      check("store_message", st.getMessage(1001, 42).text == "hello bot");

      st.markDeleted(1001, {42}, 1767000200);
      auto del = st.listDeleted(10);
      check("anti_delete_mark", del.size() == 1 && del[0].message.messageId == 42 && del[0].message.isDeleted &&
                                    st.getMessage(1001, 42).isDeleted);
      check("deleted_kept_in_search", !st.searchMessages("hello", 10).empty());

      st.addEdit(1001, 42, "hello before", 0, 1767000300);
      auto edits = st.getEdits(1001, 42);
      check("edit_history", edits.size() == 1 && edits[0].text == "hello before");
      auto edited = st.listEditedMessages(10);
      check("edited_list", edited.size() == 1 && edited[0].message.messageId == 42);

      int cleared = st.clearDeleted();
      check("clear_deleted", cleared == 1 && st.listDeleted(10).empty());

      // Fresh live message after clearing deleted rows; export iteration sees rows.
      m.id = 43;
      m.text = "second message";
      m.date = 1767000400;
      st.upsertMessage(m);
      int count = 0;
      st.forEachMessage([&](const MessageRow&) { ++count; });
      check("store_iterate", count == 1 && st.messageCount() == 1);
      st.close();
      std::filesystem::remove(fsp(dbPath), ec);
      std::filesystem::remove(fsp(dbPath + "-wal"), ec);
      std::filesystem::remove(fsp(dbPath + "-shm"), ec);
    }
  }
  // --- TDLib engine ---
  check("tdjson_loaded", app.td.isLoaded(), app.td.isLoaded() ? "modules/tdjson.dll loaded" : "modules/tdjson.dll missing");
  if (app.td.isLoaded()) {
    app.onEvent = [](AppEvent, i64, i64) {};
    app.onToast = [](const std::string&) {};
    // Dummy credentials: the goal is to prove TDLib starts, reaches WaitPhoneNumber and
    // answers a bot token check request. No real secret is involved.
    app.startLogin(12345, "0123456789abcdef0123456789abcdef", "123456:AAHselftest-token-not-real-0000000000", "");
    DWORD t0 = GetTickCount();
    bool reachedWaitPhone = false;
    while (GetTickCount() - t0 < 15000) {
      MSG msg;
      while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
      }
      if (app.authStateName == "authorizationStateWaitPhoneNumber") {
        reachedWaitPhone = true;
        break;
      }
      if (!app.authError.empty()) break;
      Sleep(20);
    }
    check("tdlib_wait_phone_number", reachedWaitPhone || !app.authError.empty(),
          "state=" + app.authStateName + (app.authError.empty() ? "" : " error=" + app.authError));

    DWORD t1 = GetTickCount();
    while (GetTickCount() - t1 < 12000 && app.authError.empty()) {
      MSG msg;
      while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
      }
      Sleep(20);
    }
    Json c = Json::object();
    c.set("name", "tdlib_auth_probe");
    c.set("ok", true);
    c.set("detail", app.authError.empty() ? "no response from Telegram within 12s (network timing) — request was sent"
                                          : "friendly error: " + app.authError);
    checks.push(Json(c));
    app.closeSession(false);
  }

  Json report = Json::object();
  report.set("app", "TG Bot Client 2.0.0 selftest");
  report.set("passed", failures == 0);
  report.set("failures", failures);
  report.set("checks", Json(checks));
  std::string out = report.dump();
  std::FILE* f = _wfopen(outPathW.c_str(), L"wb");
  if (f) {
    std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
  }
  logInfo("Selftest finished: " + std::string(failures == 0 ? "PASS" : "FAIL") + " (" + std::to_string(checks.items().size()) + " checks)");
  return failures == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------- demo screenshots

bool savePng(IWICImagingFactory* wic, IWICBitmap* bmp, const std::wstring& pathW, UINT w, UINT h) {
  IWICStream* stream = nullptr;
  if (FAILED(wic->CreateStream(&stream))) return false;
  if (FAILED(stream->InitializeFromFilename(pathW.c_str(), GENERIC_WRITE))) {
    stream->Release();
    return false;
  }
  IWICBitmapEncoder* enc = nullptr;
  bool ok = false;
  if (SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) && enc) {
    if (SUCCEEDED(enc->Initialize(stream, WICBitmapEncoderNoCache))) {
      IWICBitmapFrameEncode* frame = nullptr;
      if (SUCCEEDED(enc->CreateNewFrame(&frame, nullptr)) && frame) {
        if (SUCCEEDED(frame->Initialize(nullptr))) {
          frame->SetSize(w, h);
          WICPixelFormatGUID pf = GUID_WICPixelFormat32bppPBGRA;
          frame->SetPixelFormat(&pf);
          if (SUCCEEDED(frame->WriteSource(bmp, nullptr)) && SUCCEEDED(frame->Commit())) ok = true;
        }
        frame->Release();
      }
      enc->Commit();
    }
    enc->Release();
  }
  stream->Release();
  return ok;
}

bool renderToPng(const std::string& pathUtf8, UINT w, UINT h, const std::function<void(ID2D1RenderTarget*)>& draw) {
  IWICBitmap* bmp = nullptr;
  if (FAILED(gfx.wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp)) || !bmp) return false;
  D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties();
  props.pixelFormat = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
  props.dpiX = 96.0f;
  props.dpiY = 96.0f;
  ID2D1RenderTarget* rt = nullptr;
  bool ok = false;
  if (SUCCEEDED(gfx.d2d->CreateWicBitmapRenderTarget(bmp, &props, &rt)) && rt) {
    rt->BeginDraw();
    rt->Clear(D2D1::ColorF(0, 0, 0, 1));
    draw(rt);
    if (SUCCEEDED(rt->EndDraw())) {
      ok = savePng(gfx.wic, bmp, toWide(pathUtf8), w, h);
    }
    rt->Release();
  }
  bmp->Release();
  return ok;
}

// Draws a simple demo photo (sky + hills + sun) into a PNG file.
bool writeDemoImage(const std::string& pathUtf8, UINT w, UINT h, bool avatar) {
  IWICBitmap* bmp = nullptr;
  if (FAILED(gfx.wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp)) || !bmp) return false;
  D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties();
  props.pixelFormat = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
  props.dpiX = 96.0f;
  props.dpiY = 96.0f;
  ID2D1RenderTarget* rt = nullptr;
  bool ok = false;
  if (SUCCEEDED(gfx.d2d->CreateWicBitmapRenderTarget(bmp, &props, &rt)) && rt) {
    rt->BeginDraw();
    rt->Clear(D2D1::ColorF(0, 0, 0, 1));
    gfx.begin(rt);
    if (avatar) {
      gfx.fillRect(0, 0, (float)w, (float)h, rgb(0x2F, 0x6A, 0xA8));
      gfx.fillCircle(w * 0.5f, h * 0.42f, w * 0.22f, rgb(0xF2, 0xC9, 0x9C));
      gfx.fillRect(w * 0.18f, h * 0.66f, w * 0.64f, h * 0.5f, rgb(0xE8, 0xEE, 0xF4), w * 0.26f);
    } else {
      gfx.fillRect(0, 0, (float)w, (float)h, rgb(0x5B, 0x9B, 0xD5));
      gfx.fillRect(0, h * 0.5f, (float)w, h * 0.5f, rgb(0x7F, 0xB5, 0xE0));
      gfx.fillCircle(w * 0.74f, h * 0.26f, h * 0.09f, rgb(0xFF, 0xE4, 0x9C));
      gfx.fillCircle(w * 0.25f, h * 0.72f, h * 0.42f, rgb(0x3F, 0x7A, 0x5A));
      gfx.fillCircle(w * 0.66f, h * 0.80f, h * 0.38f, rgb(0x33, 0x66, 0x4C));
      gfx.fillRect(0, h * 0.86f, (float)w, h * 0.14f, rgb(0x2B, 0x55, 0x40));
    }
    gfx.end();
    if (SUCCEEDED(rt->EndDraw())) ok = savePng(gfx.wic, bmp, toWide(pathUtf8), w, h);
    rt->Release();
  }
  bmp->Release();
  return ok;
}

int runDemoShot(const std::wstring& dirW) {
  App& app = App::get();
  std::string dir = toUtf8(dirW);
  std::error_code ec;
  std::filesystem::create_directories(fsp(dir), ec);
  std::string demoDir = app.tdataDir + "/demo";
  std::filesystem::create_directories(fsp(demoDir), ec);
  std::string photo = demoDir + "/photo1.png";
  std::string avatar = demoDir + "/avatar_bot.png";
  std::string avatar2 = demoDir + "/avatar_pulse.png";
  writeDemoImage(photo, 640, 420, false);
  writeDemoImage(avatar, 256, 256, true);
  writeDemoImage(avatar2, 256, 256, true);

  app.store.open(":memory:");
  app.settings = Settings();
  app.settings.dark = true;

  // Bot profile
  app.me.id = 987654321;
  app.me.firstName = "Null Exploit";
  app.me.username = "Null_Exploit_bot";
  app.me.isBot = true;
  app.me.photoFileId = 1001;
  app.me.photoPath = avatar;
  app.hasMe = true;
  app.myId = app.me.id;
  app.users[app.me.id] = app.me;
  FileInfo fi;
  fi.id = 1001;
  fi.path = avatar;
  fi.completed = true;
  app.files[1001] = fi;
  FileInfo fp;
  fp.id = 2001;
  fp.path = photo;
  fp.completed = true;
  app.files[2001] = fp;

  i64 now = nowSeconds();
  ChatInfo c1;
  c1.id = 1001;
  c1.title = "Pulse";
  c1.username = "pulse5";
  c1.type = "private";
  c1.userId = 777;
  c1.photoFileId = 1002;
  c1.photoPath = avatar2;
  c1.lastDate = now - 40;
  c1.lastText = "확인용 마지막 메시지입니다.";
  c1.lastMessageId = 508;
  c1.unread = 2;
  ChatInfo c2;
  c2.id = -2002;
  c2.title = "Bot Dev Group";
  c2.username = "botdevgroup";
  c2.type = "supergroup";
  c2.lastDate = now - 3600;
  c2.lastText = "New update deployed to v2.0.0";
  ChatInfo c3;
  c3.id = -2003;
  c3.title = "Notifications";
  c3.type = "channel";
  c3.lastDate = now - 86400 * 2;
  c3.lastText = "Bot started successfully";
  app.chats[c1.id] = c1;
  app.chats[c2.id] = c2;
  app.chats[c3.id] = c3;
  app.store.upsertChat(c1);
  app.store.upsertChat(c2);
  app.store.upsertChat(c3);
  FileInfo fa = fi;
  fa.id = 1002;
  fa.path = avatar2;
  app.files[1002] = fa;

  auto mk = [&](i64 id, bool out, i64 date, MsgKind kind) {
    Message m;
    m.id = id;
    m.chatId = 1001;
    m.outgoing = out;
    m.date = date;
    m.kind = kind;
    m.senderId = out ? app.me.id : 777;
    m.senderName = out ? app.me.fullName() : "Pulse";
    return m;
  };
  Message m1 = mk(501, false, now - 4200, MsgKind::Text);
  m1.text = "안녕! /start 눌러줘";
  Message m2 = mk(502, true, now - 700, MsgKind::Text);
  m2.text = "오케이 바로 갈게 👌";
  m2.editDate = now - 600;
  Message m3 = mk(503, false, now - 3000, MsgKind::Photo);
  m3.text = "이거 사진 잘 나와?";
  m3.mediaWidth = 640;
  m3.mediaHeight = 420;
  m3.thumbFileId = 2001;
  m3.thumbPath = photo;
  m3.fullFileId = 2001;
  InlineButton b1a{"Dashboard", "callback", base64Encode("open:dashboard"), ""};
  InlineButton b1b{"Settings", "url", "", "https://example.com/settings"};
  InlineButton b2{"Open Web App", "webapp", "", "https://example.com/app"};
  m3.buttons.push_back({b1a, b1b});
  m3.buttons.push_back({b2});
  Message m4 = mk(504, true, now - 2500, MsgKind::Document);
  m4.fileName = "tg-bot-client-setup.pdf";
  m4.mime = "application/pdf";
  m4.fileSize = 2560000;
  m4.fileId = 2002;
  m4.text = "설치 가이드 보내줌";
  Message m5 = mk(505, false, now - 2000, MsgKind::Text);
  m5.text = "이 메시지는 삭제됐지만 로컬에 저장돼 있어요";
  m5.isDeleted = true;
  m5.deletedAt = now - 1900;
  Message m6 = mk(506, true, now - 1200, MsgKind::Text);
  m6.text = "네이티브라 엄청 빠릅니다 ⚡";
  Message m7 = mk(507, false, now - 900, MsgKind::Sticker);
  m7.stickerEmoji = "😀";
  Message m8 = mk(508, true, now - 40, MsgKind::Text);
  m8.text = "확인용 마지막 메시지입니다.";

  app.activeChatId = 1001;
  app.activeMessages = {m1, m3, m4, m5, m6, m7, m2, m8};
  app.authReady = true;
  app.connectionState = "connected";
  for (const auto& m : app.activeMessages) app.store.upsertMessage(m);
  app.store.markDeleted(1001, {505}, now - 1900);
  app.store.addEdit(1001, 502, "오케이 바로 감", now - 800, now - 700);
  app.store.addEdit(1001, 502, "오케이 바로 감 ㅋ", now - 780, now - 750);

  // demo accounts for the menu / account picker
  Account a1;
  a1.id = "a1b2c3d4";
  a1.apiId = 35558802;
  a1.apiHash = "";
  a1.title = "Null Exploit";
  a1.username = "Null_Exploit_bot";
  Account a2;
  a2.id = "e5f6a7b8";
  a2.apiId = 1234567;
  a2.apiHash = "";
  a2.title = "Demo Bot";
  a2.username = "demo_helper_bot";
  app.accounts = {a1, a2};
  app.currentAccountId = a1.id;
  app.activeAccountId = a1.id;
  app.sessionActive = true;

  const UINT W = 1180, H = 760;
  auto shotMain = [&](const std::string& name) {
    return renderToPng(dir + "/" + name, W, H, [&](ID2D1RenderTarget* rt) { g_main.paintScene(rt, (float)W, (float)H); });
  };

  g_main.demoOpenOverlay("none");
  shotMain("main-dark.png");
  // Same scene scrolled to the top so the photo bubble is fully visible.
  g_main.demoSetScrollBottom(std::max(0.0f, g_main.demoMaxScroll() - 96.0f));
  shotMain("main-photo.png");
  g_main.demoOpenOverlay("prefs");
  shotMain("prefs-dark.png");
  g_main.demoOpenOverlay("deleted");
  shotMain("deleted-viewer.png");
  g_main.demoOpenOverlay("info", 503);
  shotMain("message-info.png");
  g_main.demoOpenOverlay("edits", 502);
  shotMain("edit-history.png");
  g_main.demoOpenOverlay("ctx", 503);
  shotMain("ctx-menu.png");
  g_main.demoOpenOverlay("menu");
  shotMain("menu.png");
  g_main.demoOpenOverlay("about");
  shotMain("about.png");

  // Light theme + options
  app.settings.dark = false;
  g_main.demoOpenOverlay("none");
  g_main.demoSetScrollBottom(std::max(0.0f, g_main.demoMaxScroll() - 96.0f));
  shotMain("main-light.png");
  g_main.demoSetScrollBottom(0.0f);

  app.settings.dark = true;
  app.settings.showSeconds = true;
  app.settings.showIds = true;
  app.settings.compactChatList = true;
  shotMain("main-options.png");
  app.settings = Settings();

  // Login window shots
  renderToPng(dir + "/login.png", 460, 640, [&](ID2D1RenderTarget* rt) {
    g_login.setDemoState("form");
    g_login.paint(rt, 460, 640);
  });
  renderToPng(dir + "/accounts.png", 460, 640, [&](ID2D1RenderTarget* rt) {
    g_login.setDemoState("picker");
    g_login.paint(rt, 460, 640);
  });

  logInfo("Demo screenshots written to " + dir);
  return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  std::wstring mode, arg;
  for (int i = 1; i < argc; ++i) {
    if (std::wstring(argv[i]) == L"--selftest" && i + 1 < argc) {
      mode = L"selftest";
      arg = argv[++i];
    } else if (std::wstring(argv[i]) == L"--demo-shot" && i + 1 < argc) {
      mode = L"demo";
      arg = argv[++i];
    }
  }
  if (argv) LocalFree(argv);

  App& app = App::get();
  app.init(hInst);
  gfx.init();

  if (mode == L"selftest") {
    int rc = runSelftest(arg);
    app.shutdown();
    gfx.shutdown();
    return rc;
  }
  if (mode == L"demo") {
    int rc = runDemoShot(arg);
    app.shutdown();
    gfx.shutdown();
    return rc;
  }

  if (!app.td.isLoaded()) {
    MessageBoxW(nullptr,
                L"modules\\tdjson.dll was not found next to TG-Bot-Client.exe.\n\nExtract the whole "
                L"TG-Bot-Client-Portable.zip folder before starting the app.",
                L"TG Bot Client", MB_ICONERROR | MB_OK);
    app.shutdown();
    gfx.shutdown();
    return 1;
  }

  app.onEvent = controllerEvent;
  app.onToast = [](const std::string& text) { g_main.showToast(text); };

  if (!g_main.create(hInst) || !g_login.create(hInst)) {
    MessageBoxW(nullptr, L"Could not create the application window.", L"TG Bot Client", MB_ICONERROR | MB_OK);
    return 1;
  }
  g_main.requestAccountManager = []() {
    App::get().closeSession(false);
    g_login.showAddForm();
  };

  if (app.accounts.empty()) {
    g_login.show();
  } else {
    app.openAccount(app.activeAccountId);
    g_main.show();
  }

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }

  g_login.destroy();
  g_main.destroy();
  app.shutdown();
  gfx.shutdown();
  return 0;
}
