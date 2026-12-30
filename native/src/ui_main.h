// Main Telegram-style window: sidebar (search + chat list), chat view with bubbles,
// inline buttons, media, composer, hamburger menu, context menu and the overlay panels
// (TG Bot Preferences, Deleted & Edited viewer, Message Info, Edit History, About, Photo viewer).
#pragma once

#include <windows.h>

#include <d2d1.h>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "app.h"

namespace tbc {

std::wstring avatarInitials(const std::string& utf8);
Color avatarColorFor(i64 id);

class MainWindow {
 public:
  bool create(HINSTANCE hInst);
  void destroy();
  void show();
  void hide();
  bool isVisible() const { return hwnd_ && IsWindowVisible(hwnd_); }
  HWND hwnd() const { return hwnd_; }
  void onAppEvent(AppEvent ev, i64 a, i64 b);
  void showToast(const std::string& text);
  void toast(const std::string& text) { showToast(text); }

  // Render the whole scene into any D2D render target (also used for --demo-shot screenshots).
  void paintScene(ID2D1RenderTarget* rt, float W, float H);

  // Screenshot helpers
  void demoOpenOverlay(const std::string& name, i64 messageId = 0);
  void demoSetScrollBottom(float v) { msgScrollBottom_ = v; }
  float demoMaxScroll() const { return lastMaxScroll_; }

  // Set by the controller: closes the session and switches to the account manager.
  std::function<void()> requestAccountManager;

 private:
  enum class Overlay { None, Menu, CtxMenu, Prefs, DeletedViewer, MessageInfo, EditHistory, About, PhotoViewer };
  enum class HitType {
    None,
    Hamburger,
    SearchField,
    SearchOpenRemote,
    SearchResult,
    SearchClear,
    ChatRow,
    MenuNewAccount,
    MenuAccount,
    MenuPrefs,
    MenuExport,
    MenuDataFolder,
    MenuLogout,
    MenuAbout,
    CtxItem,
    SendBtn,
    AttachBtn,
    FieldClick,
    MsgButton,
    MsgPhoto,
    MsgDoc,
    MsgSaveAs,
    ScrollThumb,
    OverlayClose,
    PrefToggle,
    PrefTheme,
    PrefFontMinus,
    PrefFontPlus,
    PrefOpenDeleted,
    PrefExportJson,
    PrefExportTxt,
    PrefOpenData,
    DeletedTab,
    DeletedClear,
    DeletedItem,
    InfoCopyJson,
    InfoCopyIds,
    ViewerArea
  };

  struct Hit {
    HitType type = HitType::None;
    float x = 0, y = 0, w = 0, h = 0;
    i64 a = 0, b = 0;
    int idx = 0;
    std::string s;
  };

  struct MsgRect {
    i64 id = 0;
    float x = 0, y = 0, w = 0, h = 0;
  };

  struct MsgLayout {
    float bw = 0;
    float bh = 0;
    float bubbleH = 0;
    float textH = 0;
    float captionH = 0;
    float mediaW = 0;
    float mediaH = 0;
    float docW = 0;
    float docH = 0;
    float senderH = 0;
    float fwdH = 0;
    float replyH = 0;
    float footerH = 0;
    float btnAreaW = 0;
    float btnAreaH = 0;
    float btnH = 32;
    int btnRows = 0;
    bool hasBubble = true;
    int contentKind = 0;  // 0 text, 1 photo, 2 doc row, 3 sticker
    std::wstring text;
    std::wstring caption;
    std::wstring footerText;
    float footerW = 0;
  };

  struct SideItem {
    int type = 0;  // 0 chat, 1 message hit, 2 remote open @name
    i64 chatId = 0;
    i64 messageId = 0;
    std::string title;
    std::string username;
    std::string snippet;
    i64 date = 0;
    bool deleted = false;
  };

  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  static LRESULT CALLBACK editProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  LRESULT handleMessage(UINT msg, WPARAM wp, LPARAM lp);

  // Painting
  void onPaint();
  void paintSidebar(const Palette& pal, float sw, float H);
  void paintChat(const Palette& pal, float x0, float w, float H);
  void paintEmptyState(const Palette& pal, float x0, float w, float H);
  void paintComposer(const Palette& pal, float x0, float w, float H, float composerH);
  void paintToast(const Palette& pal, float W, float H);
  void paintMenu(const Palette& pal, float W, float H);
  void paintCtxMenu(const Palette& pal, float W, float H);
  void paintPrefs(const Palette& pal, float W, float H);
  void paintDeletedViewer(const Palette& pal, float W, float H);
  void paintMessageInfo(const Palette& pal, float W, float H);
  void paintEditHistory(const Palette& pal, float W, float H);
  void paintAbout(const Palette& pal, float W, float H);
  void paintPhotoViewer(float W, float H);

  MsgLayout buildMsgLayout(const Message& m, float maxBubbleW, const ChatInfo& chat);
  void drawMessage(const Message& m, const MsgLayout& L, float x0, float areaW, float sy, const ChatInfo& chat);
  void drawDatePill(const Palette& pal, const std::string& label, float x0, float areaW, float y);
  void drawSwitch(float x, float y, bool on, const Palette& pal);
  void drawPanelBase(float x, float y, float w, float h, const Palette& pal);

  // Layout / controls
  float composerHeight() const;
  int composerLines() const;
  void layoutEdits();
  void updateComposerLayout();
  void updateSearchLayout();
  void recreateEditResources();
  void applyThemeToTitleBar();
  float px(float dip) const { return dip * dpi_ / 96.0f; }
  float toDip(int pxv) const { return pxv * 96.0f / dpi_; }
  void invalidate() {
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
  }

  // State helpers
  const Message* findMessage(i64 id) const;
  std::vector<ChatInfo> sortedChats() const;
  void rebuildSearch();
  void resolveRemote(const std::string& username);
  void doSearchEnter();
  void onSearchChanged();
  void openOverlay(Overlay o);
  void closeOverlay();
  void refreshDeletedViewer();
  void doExport(bool json);
  void doSaveAs(const Message& m);
  void doOpenDoc(const Message& m);
  void doOpenPhoto(const Message& m);
  void doSendCurrent();
  void doAttachFile();
  void copyToClipboard(const std::string& utf8, const std::string& toastText);
  void switchAccount(int index);
  void handleClick(const Hit& h);
  void handleCtxItem(const std::string& id);
  void handlePrefToggle(int idx);
  void jumpTo(i64 chatId, i64 messageId);
  void scrollBy(float delta);
  float totalHScrollTop() const;

  HWND hwnd_ = nullptr;
  HWND searchEdit_ = nullptr;
  HWND msgEdit_ = nullptr;
  HFONT editFont_ = nullptr;
  HBRUSH editBrush_ = nullptr;
  UINT dpi_ = 96;
  ID2D1HwndRenderTarget* rt_ = nullptr;
  float wDip_ = 1180, hDip_ = 760;
  float composerH_ = 58;

  Overlay overlay_ = Overlay::None;
  i64 ctxMessageId_ = 0;
  float ctxX_ = 0, ctxY_ = 0;
  int hover_ = -1;
  std::vector<Hit> hits_;
  std::vector<MsgRect> msgRects_;

  // Scrolling
  float msgScrollBottom_ = 0;
  bool draggingScroll_ = false;
  float dragStartY_ = 0, dragStartScroll_ = 0;
  float scrollTrackY_ = 0, scrollTrackH_ = 0, scrollTotalH_ = 1;
  float lastMaxScroll_ = 0, lastViewH_ = 0, lastAreaX_ = 0, lastAreaY_ = 0, lastAreaW_ = 0, lastAreaH_ = 0;
  float panelScroll_ = 0;
  bool panelScrollActive_ = false;

  // Search
  std::string searchQuery_;
  std::vector<SideItem> searchItems_;
  std::string remoteUser_;      // username that resolved
  i64 remoteChatId_ = 0;
  std::string remoteStatus_;
  bool remoteSearching_ = false;

  // Deleted viewer
  int deletedTab_ = 0;  // 0 deleted, 1 edited
  std::vector<SearchHit> deletedItems_;
  std::vector<SearchHit> editedItems_;

  // Photo viewer
  std::string viewerPath_;

  // Toast
  std::wstring toastText_;
  DWORD toastUntil_ = 0;

  bool trackingMouse_ = false;
  bool demo_ = false;
  bool menuAnchoredDemo_ = false;
  bool loadOlderAfterPaint_ = false;
};

}  // namespace tbc
