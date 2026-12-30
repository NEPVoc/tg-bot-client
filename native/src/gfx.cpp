#include "gfx.h"

#include <algorithm>
#include <cmath>

namespace tbc {

Gfx gfx;

namespace {
D2D1_COLOR_F toD2D(Color c) {
  return D2D1::ColorF(((c >> 16) & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f, (c & 0xFF) / 255.0f,
                      ((c >> 24) & 0xFF) / 255.0f);
}
}  // namespace

bool Gfx::init() {
  if (d2d) return true;
  HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), nullptr,
                                 reinterpret_cast<void**>(&d2d));
  if (FAILED(hr)) return false;
  hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                           reinterpret_cast<IUnknown**>(&dwrite));
  if (FAILED(hr)) return false;
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory),
                        reinterpret_cast<void**>(&wic));
  return SUCCEEDED(hr);
}

void Gfx::shutdown() {
  clearBitmaps();
  clearBrushes();
  for (auto& kv : formats) {
    if (kv.second) kv.second->Release();
  }
  formats.clear();
  if (wic) { wic->Release(); wic = nullptr; }
  if (dwrite) { dwrite->Release(); dwrite = nullptr; }
  if (d2d) { d2d->Release(); d2d = nullptr; }
  rt = nullptr;
  cachedFor = nullptr;
}

void Gfx::clearBitmaps() {
  for (auto& kv : bitmaps) {
    if (kv.second) kv.second->Release();
  }
  bitmaps.clear();
}

void Gfx::clearBrushes() {
  for (auto& kv : brushes) {
    if (kv.second) kv.second->Release();
  }
  brushes.clear();
}

void Gfx::begin(ID2D1RenderTarget* target) {
  if (cachedFor != target) {
    clearBrushes();
    clearBitmaps();
    cachedFor = target;
  }
  rt = target;
}

void Gfx::end() { rt = nullptr; }

namespace {
ID2D1SolidColorBrush* getBrush(ID2D1RenderTarget* rt, std::map<uint32_t, ID2D1SolidColorBrush*>& cache, Color c,
                               float opacity = 1.0f) {
  if (!rt) return nullptr;
  uint32_t key = c ^ (static_cast<uint32_t>(opacity * 255.0f) << 24);
  auto it = cache.find(key);
  if (it != cache.end()) return it->second;
  ID2D1SolidColorBrush* b = nullptr;
  D2D1_COLOR_F col = toD2D(c);
  col.a *= opacity;
  if (FAILED(rt->CreateSolidColorBrush(col, &b))) return nullptr;
  cache[key] = b;
  return b;
}
}  // namespace

void Gfx::fillRect(float x, float y, float w, float h, Color c, float radius) {
  if (!rt || w <= 0 || h <= 0) return;
  ID2D1SolidColorBrush* b = getBrush(rt, brushes, c);
  if (!b) return;
  D2D1_RECT_F r = D2D1::RectF(x, y, x + w, y + h);
  float rad = std::min(radius, std::min(w, h) / 2.0f);
  if (rad > 0.5f) {
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r, rad, rad);
    rt->FillRoundedRectangle(rr, b);
  } else {
    rt->FillRectangle(r, b);
  }
}

void Gfx::strokeRect(float x, float y, float w, float h, Color c, float radius, float width) {
  if (!rt || w <= 0 || h <= 0) return;
  ID2D1SolidColorBrush* b = getBrush(rt, brushes, c);
  if (!b) return;
  D2D1_RECT_F r = D2D1::RectF(x + width / 2, y + width / 2, x + w - width / 2, y + h - width / 2);
  float rad = std::min(radius, std::min(w, h) / 2.0f);
  if (rad > 0.5f) {
    rt->DrawRoundedRectangle(D2D1::RoundedRect(r, rad, rad), b, width);
  } else {
    rt->DrawRectangle(r, b, width);
  }
}

void Gfx::fillCircle(float cx, float cy, float r, Color c) {
  if (!rt || r <= 0) return;
  ID2D1SolidColorBrush* b = getBrush(rt, brushes, c);
  if (!b) return;
  rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), b);
}

void Gfx::strokeCircle(float cx, float cy, float r, Color c, float width) {
  if (!rt || r <= 0) return;
  ID2D1SolidColorBrush* b = getBrush(rt, brushes, c);
  if (!b) return;
  rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), b, width);
}

void Gfx::line(float x1, float y1, float x2, float y2, Color c, float w) {
  if (!rt) return;
  ID2D1SolidColorBrush* b = getBrush(rt, brushes, c);
  if (!b) return;
  rt->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), b, w);
}

void Gfx::pushClip(float x, float y, float w, float h) {
  if (!rt) return;
  rt->PushAxisAlignedClip(D2D1::RectF(x, y, x + w, y + h), D2D1_ANTIALIAS_MODE_ALIASED);
}

void Gfx::pushRoundClip(float x, float y, float w, float h, float radius) {
  if (!rt || !d2d) return;
  float rad = std::min(radius, std::min(w, h) / 2.0f);
  ID2D1RoundedRectangleGeometry* geo = nullptr;
  D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), rad, rad);
  if (FAILED(d2d->CreateRoundedRectangleGeometry(&rr, &geo)) || !geo) return;
  D2D1_LAYER_PARAMETERS lp = D2D1::LayerParameters();
  lp.geometricMask = geo;
  lp.maskAntialiasMode = D2D1_ANTIALIAS_MODE_PER_PRIMITIVE;
  rt->PushLayer(lp, nullptr);
  geo->Release();
}

void Gfx::popLayer() {
  if (!rt) return;
  rt->PopLayer();
}

void Gfx::pushCircleClip(float cx, float cy, float r) {
  if (!rt || !d2d) return;
  ID2D1EllipseGeometry* geo = nullptr;
  D2D1_ELLIPSE e = D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r);
  if (FAILED(d2d->CreateEllipseGeometry(&e, &geo)) || !geo) return;
  D2D1_LAYER_PARAMETERS lp = D2D1::LayerParameters();
  lp.geometricMask = geo;
  lp.maskAntialiasMode = D2D1_ANTIALIAS_MODE_PER_PRIMITIVE;
  rt->PushLayer(lp, nullptr);
  geo->Release();
}

void Gfx::popClip() {
  if (!rt) return;
  rt->PopAxisAlignedClip();
}

IDWriteTextFormat* Gfx::format(float size, int weight) {
  if (!dwrite) return nullptr;
  uint64_t key = (static_cast<uint64_t>(weight) << 32) | static_cast<uint64_t>(std::lround(size * 100.0f));
  auto it = formats.find(key);
  if (it != formats.end()) return it->second;
  IDWriteTextFormat* fmt = nullptr;
  HRESULT hr = dwrite->CreateTextFormat(L"Segoe UI", nullptr, static_cast<DWRITE_FONT_WEIGHT>(weight),
                                        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"",
                                        &fmt);
  if (FAILED(hr) || !fmt) return nullptr;
  formats[key] = fmt;
  return fmt;
}

IDWriteTextLayout* Gfx::layout(const std::wstring& text, float size, int weight, float maxW, bool wrap, int align,
                               bool ellipsis) {
  if (!dwrite) return nullptr;
  IDWriteTextFormat* fmt = format(size, weight);
  if (!fmt) return nullptr;
  IDWriteTextLayout* l = nullptr;
  HRESULT hr = dwrite->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), fmt, maxW, 100000.0f, &l);
  if (FAILED(hr) || !l) return nullptr;
  l->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
  l->SetTextAlignment(align == 1 ? DWRITE_TEXT_ALIGNMENT_CENTER : (align == 2 ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                                             : DWRITE_TEXT_ALIGNMENT_LEADING));
  l->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
  if (ellipsis) {
    IDWriteInlineObject* sign = nullptr;
    if (SUCCEEDED(dwrite->CreateEllipsisTrimmingSign(fmt, &sign)) && sign) {
      DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
      l->SetTrimming(&trimming, sign);
      sign->Release();
    }
  }
  return l;
}

void Gfx::drawLayout(IDWriteTextLayout* l, float x, float y, Color c) {
  if (!rt || !l) return;
  ID2D1SolidColorBrush* b = getBrush(rt, brushes, c);
  if (!b) return;
  rt->DrawTextLayout(D2D1::Point2F(x, y), l, b, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT | D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

float Gfx::text(const std::wstring& s, float x, float y, float w, float h, float size, Color c, int weight, int align,
                bool wrap, bool ellipsis, int valign) {
  if (s.empty() || !rt) return 0;
  IDWriteTextLayout* l = layout(s, size, weight, w, wrap, align, ellipsis);
  if (!l) return 0;
  DWRITE_TEXT_METRICS m{};
  l->GetMetrics(&m);
  float th = wrap ? m.height : std::min(m.height, h > 0 ? h : m.height);
  float ty = y;
  if (valign == 1 && h > 0) ty = y + (h - th) / 2.0f;
  if (!wrap && h > 0 && th > h) {
    pushClip(x, y, w, h);
    drawLayout(l, x, ty, c);
    popClip();
  } else {
    drawLayout(l, x, ty, c);
  }
  float outH = m.height;
  l->Release();
  return outH;
}

float Gfx::measure(const std::wstring& s, float size, int weight, float maxW, bool wrap, float* outHeight,
                   float* outWidth) {
  if (s.empty()) {
    if (outHeight) *outHeight = 0;
    if (outWidth) *outWidth = 0;
    return 0;
  }
  IDWriteTextLayout* l = layout(s, size, weight, maxW, wrap, 0, false);
  if (!l) return 0;
  DWRITE_TEXT_METRICS m{};
  l->GetMetrics(&m);
  if (outHeight) *outHeight = m.height;
  if (outWidth) *outWidth = m.widthIncludingTrailingWhitespace;
  l->Release();
  return m.height;
}

ID2D1Bitmap* Gfx::loadBitmap(const std::string& pathUtf8) {
  if (!rt || !wic || pathUtf8.empty()) return nullptr;
  auto it = bitmaps.find(pathUtf8);
  if (it != bitmaps.end()) return it->second;
  std::wstring wpath = toWide(pathUtf8);
  if (missingFiles.count(wpath)) return nullptr;
  IWICBitmapDecoder* dec = nullptr;
  HRESULT hr = wic->CreateDecoderFromFilename(wpath.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &dec);
  if (FAILED(hr) || !dec) {
    missingFiles[wpath] = true;
    return nullptr;
  }
  IWICBitmapFrameDecode* frame = nullptr;
  hr = dec->GetFrame(0, &frame);
  ID2D1Bitmap* bmp = nullptr;
  if (SUCCEEDED(hr) && frame) {
    IWICFormatConverter* conv = nullptr;
    hr = wic->CreateFormatConverter(&conv);
    if (SUCCEEDED(hr) && conv) {
      hr = conv->Initialize(frame, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                            WICBitmapPaletteTypeCustom);
      if (SUCCEEDED(hr)) hr = rt->CreateBitmapFromWicBitmap(conv, nullptr, &bmp);
      conv->Release();
    }
    frame->Release();
  }
  dec->Release();
  if (!bmp) {
    missingFiles[wpath] = true;
    return nullptr;
  }
  if (bitmaps.size() > 160) clearBitmaps();
  bitmaps[pathUtf8] = bmp;
  return bmp;
}

void Gfx::drawBitmapRect(ID2D1Bitmap* bmp, float x, float y, float w, float h, float opacity) {
  if (!rt || !bmp || w <= 0 || h <= 0) return;
  D2D1_RECT_F dest = D2D1::RectF(x, y, x + w, y + h);
  D2D1_SIZE_F size = bmp->GetSize();
  D2D1_RECT_F src = D2D1::RectF(0, 0, size.width, size.height);
  rt->DrawBitmap(bmp, &dest, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &src);
}

bool Gfx::drawImageCover(const std::string& pathUtf8, float x, float y, float w, float h, float radius) {
  ID2D1Bitmap* bmp = loadBitmap(pathUtf8);
  if (!bmp || w <= 0 || h <= 0) return false;
  D2D1_SIZE_F size = bmp->GetSize();
  if (size.width <= 0 || size.height <= 0) return false;
  float srcAspect = size.width / size.height;
  float dstAspect = w / h;
  D2D1_RECT_F src;
  if (srcAspect > dstAspect) {
    float cw = size.height * dstAspect;
    float x0 = (size.width - cw) / 2.0f;
    src = D2D1::RectF(x0, 0, x0 + cw, size.height);
  } else {
    float ch = size.width / dstAspect;
    float y0 = (size.height - ch) / 2.0f;
    src = D2D1::RectF(0, y0, size.width, y0 + ch);
  }
  D2D1_RECT_F dest = D2D1::RectF(x, y, x + w, y + h);
  if (radius > 0.5f && d2d) {
    ID2D1RoundedRectangleGeometry* geo = nullptr;
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(dest, radius, radius);
    if (SUCCEEDED(d2d->CreateRoundedRectangleGeometry(&rr, &geo)) && geo) {
      D2D1_LAYER_PARAMETERS lp = D2D1::LayerParameters();
      lp.geometricMask = geo;
      lp.maskAntialiasMode = D2D1_ANTIALIAS_MODE_PER_PRIMITIVE;
      rt->PushLayer(lp, nullptr);
      rt->DrawBitmap(bmp, &dest, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &src);
      rt->PopLayer();
      geo->Release();
      return true;
    }
  }
  rt->DrawBitmap(bmp, &dest, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &src);
  return true;
}

bool Gfx::drawImageContain(const std::string& pathUtf8, float x, float y, float w, float h) {
  ID2D1Bitmap* bmp = loadBitmap(pathUtf8);
  if (!bmp || w <= 0 || h <= 0) return false;
  D2D1_SIZE_F size = bmp->GetSize();
  if (size.width <= 0 || size.height <= 0) return false;
  float scale = std::min(w / size.width, h / size.height);
  float dw = size.width * scale, dh = size.height * scale;
  drawBitmapRect(bmp, x + (w - dw) / 2.0f, y + (h - dh) / 2.0f, dw, dh);
  return true;
}

void Gfx::drawAvatar(const std::string& pathUtf8, const std::wstring& initials, float cx, float cy, float r,
                     Color fallbackBg, Color textColor) {
  if (!rt) return;
  ID2D1Bitmap* bmp = nullptr;
  if (!pathUtf8.empty()) bmp = loadBitmap(pathUtf8);
  if (bmp) {
    pushCircleClip(cx, cy, r);
    float x = cx - r, y = cy - r, d = r * 2;
    D2D1_SIZE_F size = bmp->GetSize();
    if (size.width > 0 && size.height > 0) {
      float s = std::min(size.width, size.height);
      D2D1_RECT_F src = D2D1::RectF((size.width - s) / 2, (size.height - s) / 2, (size.width + s) / 2, (size.height + s) / 2);
      D2D1_RECT_F dest = D2D1::RectF(x, y, x + d, y + d);
      rt->DrawBitmap(bmp, &dest, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &src);
    }
    popLayer();
    return;
  }
  fillCircle(cx, cy, r, fallbackBg);
  if (!initials.empty()) {
    float fs = r * 0.85f;
    text(initials, cx - r, cy - r, r * 2, r * 2, fs, textColor, 600, 1, false, false, 1);
  }
}

}  // namespace tbc
