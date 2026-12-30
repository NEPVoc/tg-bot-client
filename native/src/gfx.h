// Direct2D / DirectWrite / WIC drawing helpers. All coordinates are in DIPs;
// the render target DPI handles scaling. Rendering works into an HWND render
// target (live app) or a WIC bitmap render target (screenshot / tests).
#pragma once

#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>

#include <map>
#include <string>

#include "common.h"
#include "theme.h"

namespace tbc {

struct Gfx {
  ID2D1Factory* d2d = nullptr;
  IDWriteFactory* dwrite = nullptr;
  IWICImagingFactory* wic = nullptr;
  ID2D1RenderTarget* rt = nullptr;

  // Caches are tied to the current render target instance.
  ID2D1RenderTarget* cachedFor = nullptr;
  std::map<uint32_t, ID2D1SolidColorBrush*> brushes;
  std::map<std::string, ID2D1Bitmap*> bitmaps;
  std::map<uint64_t, IDWriteTextFormat*> formats;
  std::map<std::wstring, bool> missingFiles;

  bool init();
  void shutdown();

  void begin(ID2D1RenderTarget* target);
  void end();

  // Primitives
  void fillRect(float x, float y, float w, float h, Color c, float radius = 0);
  void strokeRect(float x, float y, float w, float h, Color c, float radius = 0, float width = 1.0f);
  void fillCircle(float cx, float cy, float r, Color c);
  void strokeCircle(float cx, float cy, float r, Color c, float width = 1.0f);
  void line(float x1, float y1, float x2, float y2, Color c, float w = 1.0f);
  void pushClip(float x, float y, float w, float h);
  void pushRoundClip(float x, float y, float w, float h, float radius);
  void pushCircleClip(float cx, float cy, float r);
  void popClip();
  void popLayer();

  // Text
  IDWriteTextFormat* format(float size, int weight);
  IDWriteTextLayout* layout(const std::wstring& text, float size, int weight, float maxW, bool wrap, int align,
                            bool ellipsis);
  void drawLayout(IDWriteTextLayout* l, float x, float y, Color c);
  // Draws text inside a box. Returns the height the text took. valign: 0 top, 1 middle.
  float text(const std::wstring& s, float x, float y, float w, float h, float size, Color c, int weight = 400,
             int align = 0, bool wrap = false, bool ellipsis = true, int valign = 0);
  float measure(const std::wstring& s, float size, int weight, float maxW, bool wrap, float* outHeight = nullptr,
                float* outWidth = nullptr);

  // Images
  ID2D1Bitmap* loadBitmap(const std::string& pathUtf8);
  void drawBitmapRect(ID2D1Bitmap* bmp, float x, float y, float w, float h, float opacity = 1.0f);
  bool drawImageCover(const std::string& pathUtf8, float x, float y, float w, float h, float radius = 0);
  bool drawImageContain(const std::string& pathUtf8, float x, float y, float w, float h);
  void drawAvatar(const std::string& pathUtf8, const std::wstring& initials, float cx, float cy, float r,
                  Color fallbackBg, Color textColor);

  void clearBitmaps();
  void clearBrushes();
};

extern Gfx gfx;

}  // namespace tbc
