// Account manager / bot sign-in window (also the first screen on a fresh install).
#pragma once

#include <windows.h>

#include <d2d1.h>
#include <string>
#include <vector>

#include "app.h"

namespace tbc {

class LoginWindow {
 public:
  bool create(HINSTANCE hInst);
  void destroy();
  void show();
  void showAddForm();
  void hide();
  bool isVisible() const { return hwnd_ && IsWindowVisible(hwnd_); }
  HWND hwnd() const { return hwnd_; }
  void onAppEvent(AppEvent ev, i64 a, i64 b);

  // Screenshot / demo rendering into an arbitrary render target.
  void paint(ID2D1RenderTarget* rt, int wDip, int hDip);
  void setDemoState(const std::string& mode);

 private:
  enum class Mode { Picker, Form };
  struct Hit {
    int kind = 0;  // 0 account open, 1 submit, 2 add account, 3 remove account, 4 back to picker
    float x = 0, y = 0, w = 0, h = 0;
    std::string s;
  };

  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  static LRESULT CALLBACK editProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  LRESULT handleMessage(UINT msg, WPARAM wp, LPARAM lp);
  void onPaint();
  void layoutEdits();
  void updateEditWidths();
  void applyMode();
  void submitForm();
  void openAccount(const std::string& id);
  void refreshFromApp();
  float px(float dip) const { return dip * dpi_ / 96.0f; }
  void invalidate() {
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
  }

  HWND hwnd_ = nullptr;
  HWND editApiId_ = nullptr;
  HWND editApiHash_ = nullptr;
  HWND editToken_ = nullptr;
  HFONT editFont_ = nullptr;
  HBRUSH editBrush_ = nullptr;
  UINT dpi_ = 96;
  ID2D1HwndRenderTarget* rt_ = nullptr;
  int wDip_ = 460, hDip_ = 640;

  Mode mode_ = Mode::Picker;
  std::string selectedAccountId;  // account being re-authenticated (needs token)
  std::string status;
  bool statusError = false;
  bool busy_ = false;
  bool demo_ = false;
  std::vector<Hit> hits_;
  int hover_ = -1;
  bool trackingMouse_ = false;
  std::wstring demoApiId_, demoApiHash_, demoToken_;
};

}  // namespace tbc
