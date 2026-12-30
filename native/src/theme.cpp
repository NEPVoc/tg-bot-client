#include "theme.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "json.h"
#include "common.h"

namespace tbc {

Palette paletteFor(bool dark) {
  Palette p{};
  if (dark) {
    p.chatBg = rgb(0x0E, 0x16, 0x21);
    p.sidebar = rgb(0x17, 0x21, 0x2B);
    p.header = rgb(0x17, 0x21, 0x2B);
    p.divider = rgb(0x10, 0x19, 0x21);
    p.hover = rgb(0x20, 0x2B, 0x36);
    p.selected = rgb(0x2B, 0x52, 0x78);
    p.onAccent = rgb(0xFF, 0xFF, 0xFF);
    p.text = rgb(0xF5, 0xF5, 0xF5);
    p.textSecondary = rgb(0x7D, 0x8E, 0x9E);
    p.textMuted = rgb(0x5E, 0x6E, 0x7E);
    p.accent = rgb(0x64, 0xB5, 0xEF);
    p.fieldBg = rgb(0x24, 0x2F, 0x3D);
    p.fieldText = rgb(0xF5, 0xF5, 0xF5);
    p.bubbleIn = rgb(0x18, 0x25, 0x33);
    p.bubbleOut = rgb(0x2B, 0x52, 0x78);
    p.bubbleInText = rgb(0xF5, 0xF5, 0xF5);
    p.bubbleOutText = rgb(0xFF, 0xFF, 0xFF);
    p.bubbleInTime = rgb(0x6C, 0x7E, 0x8E);
    p.bubbleOutTime = rgb(0xA6, 0xC3, 0xDE);
    p.bubbleBorder = 0x00000000;
    p.btnBg = rgb(0x35, 0x5A, 0x80);
    p.btnHover = rgb(0x3F, 0x69, 0x94);
    p.btnText = rgb(0xE8, 0xF1, 0xFA);
    p.badgeBg = rgb(0x4E, 0x9A, 0xE8);
    p.badgeText = rgb(0xFF, 0xFF, 0xFF);
    p.panelBg = rgb(0x17, 0x21, 0x2B);
    p.panelBorder = rgb(0x2A, 0x37, 0x45);
    p.menuBg = rgb(0x1B, 0x26, 0x33);
    p.menuHover = rgb(0x2B, 0x3A, 0x4A);
    p.overlay = rgba(0x00, 0x00, 0x00, 0xB0);
    p.toastBg = rgb(0x2B, 0x3A, 0x4A);
    p.toastText = rgb(0xF5, 0xF5, 0xF5);
    p.switchOn = rgb(0x4E, 0x9A, 0xE8);
    p.switchOff = rgb(0x3A, 0x4A, 0x5A);
    p.danger = rgb(0xE0, 0x7A, 0x7A);
    p.deletedTag = rgb(0xB0, 0x85, 0x85);
    p.editedTag = rgb(0x7D, 0x8E, 0x9E);
    p.scrollThumb = rgb(0x2F, 0x3E, 0x4E);
    p.emptyIcon = rgb(0x24, 0x32, 0x41);
    p.deletedBubbleIn = rgb(0x16, 0x21, 0x2D);
    p.deletedBubbleOut = rgb(0x27, 0x45, 0x65);
    p.avatarText = rgb(0xFF, 0xFF, 0xFF);
  } else {
    p.chatBg = rgb(0xE6, 0xEB, 0xEE);
    p.sidebar = rgb(0xFF, 0xFF, 0xFF);
    p.header = rgb(0xFF, 0xFF, 0xFF);
    p.divider = rgb(0xE3, 0xE8, 0xEC);
    p.hover = rgb(0xF2, 0xF4, 0xF5);
    p.selected = rgb(0x33, 0x90, 0xEC);
    p.onAccent = rgb(0xFF, 0xFF, 0xFF);
    p.text = rgb(0x0F, 0x14, 0x19);
    p.textSecondary = rgb(0x6B, 0x7A, 0x88);
    p.textMuted = rgb(0x99, 0xA6, 0xB2);
    p.accent = rgb(0x33, 0x90, 0xEC);
    p.fieldBg = rgb(0xF1, 0xF3, 0xF5);
    p.fieldText = rgb(0x0F, 0x14, 0x19);
    p.bubbleIn = rgb(0xFF, 0xFF, 0xFF);
    p.bubbleOut = rgb(0xEF, 0xFD, 0xDE);
    p.bubbleInText = rgb(0x0F, 0x14, 0x19);
    p.bubbleOutText = rgb(0x0F, 0x14, 0x19);
    p.bubbleInTime = rgb(0x99, 0xA6, 0xB2);
    p.bubbleOutTime = rgb(0x62, 0xAE, 0x4C);
    p.bubbleBorder = rgb(0xE4, 0xE8, 0xEC);
    p.btnBg = rgb(0xE8, 0xF2, 0xFD);
    p.btnHover = rgb(0xD7, 0xE9, 0xFB);
    p.btnText = rgb(0x1B, 0x74, 0xC4);
    p.badgeBg = rgb(0x33, 0x90, 0xEC);
    p.badgeText = rgb(0xFF, 0xFF, 0xFF);
    p.panelBg = rgb(0xFF, 0xFF, 0xFF);
    p.panelBorder = rgb(0xE0, 0xE5, 0xEA);
    p.menuBg = rgb(0xFF, 0xFF, 0xFF);
    p.menuHover = rgb(0xF1, 0xF3, 0xF5);
    p.overlay = rgba(0x00, 0x00, 0x00, 0x66);
    p.toastBg = rgb(0x2B, 0x3A, 0x4A);
    p.toastText = rgb(0xFF, 0xFF, 0xFF);
    p.switchOn = rgb(0x33, 0x90, 0xEC);
    p.switchOff = rgb(0xC8, 0xD1, 0xDA);
    p.danger = rgb(0xD1, 0x4E, 0x4E);
    p.deletedTag = rgb(0xB0, 0x7A, 0x7A);
    p.editedTag = rgb(0x99, 0xA6, 0xB2);
    p.scrollThumb = rgb(0xC4, 0xCD, 0xD6);
    p.emptyIcon = rgb(0xD2, 0xDA, 0xE1);
    p.deletedBubbleIn = rgb(0xF6, 0xF7, 0xF8);
    p.deletedBubbleOut = rgb(0xE6, 0xF7, 0xD2);
    p.avatarText = rgb(0xFF, 0xFF, 0xFF);
  }
  return p;
}

Settings Settings::load(const std::string& pathUtf8, bool* ok) {
  Settings s;
  std::ifstream f(std::filesystem::path(toWide(pathUtf8)), std::ios::binary);
  if (!f) {
    if (ok) *ok = false;
    return s;
  }
  std::stringstream ss;
  ss << f.rdbuf();
  bool parsed = false;
  Json j = Json::parse(ss.str(), &parsed);
  if (ok) *ok = parsed && j.isObject();
  if (!parsed || !j.isObject()) return s;
  s.saveDeleted = j.boolean("save_deleted", s.saveDeleted);
  s.saveEdits = j.boolean("save_edits", s.saveEdits);
  s.keepDeletedMedia = j.boolean("keep_deleted_media", s.keepDeletedMedia);
  s.showSeconds = j.boolean("show_seconds", s.showSeconds);
  s.showIds = j.boolean("show_ids", s.showIds);
  s.compactChatList = j.boolean("compact_chat_list", s.compactChatList);
  s.dark = j.boolean("dark", s.dark);
  double fs = j.get("font_scale").asDouble();
  if (fs < 0.8) fs = 1.0;
  if (fs > 1.35) fs = 1.3;
  s.fontScale = fs;
  return s;
}

bool Settings::save(const std::string& pathUtf8) const {
  Json j = Json::object();
  j.set("save_deleted", saveDeleted);
  j.set("save_edits", saveEdits);
  j.set("keep_deleted_media", keepDeletedMedia);
  j.set("show_seconds", showSeconds);
  j.set("show_ids", showIds);
  j.set("compact_chat_list", compactChatList);
  j.set("dark", dark);
  j.set("font_scale", fontScale);
  std::error_code ec;
  std::filesystem::path p = std::filesystem::path(toWide(pathUtf8));
  if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  std::string text = j.dump();
  f.write(text.data(), static_cast<std::streamsize>(text.size()));
  return f.good();
}

}  // namespace tbc
