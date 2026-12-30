// Appearance palette (dark / light) and persistent preferences (TG Bot Preferences).
#pragma once

#include <cstdint>
#include <string>

namespace tbc {

using Color = uint32_t;  // 0xAARRGGBB

inline Color rgb(uint8_t r, uint8_t g, uint8_t b) {
  return 0xFF000000u | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | b;
}
inline Color rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  return (static_cast<uint32_t>(a) << 24) | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | b;
}

struct Palette {
  Color chatBg;
  Color sidebar;
  Color header;
  Color divider;
  Color hover;
  Color selected;
  Color onAccent;
  Color text;
  Color textSecondary;
  Color textMuted;
  Color accent;
  Color fieldBg;
  Color fieldText;
  Color bubbleIn;
  Color bubbleOut;
  Color bubbleInText;
  Color bubbleOutText;
  Color bubbleInTime;
  Color bubbleOutTime;
  Color bubbleBorder;
  Color btnBg;
  Color btnHover;
  Color btnText;
  Color badgeBg;
  Color badgeText;
  Color panelBg;
  Color panelBorder;
  Color menuBg;
  Color menuHover;
  Color overlay;
  Color toastBg;
  Color toastText;
  Color switchOn;
  Color switchOff;
  Color danger;
  Color deletedTag;
  Color editedTag;
  Color scrollThumb;
  Color emptyIcon;
  Color deletedBubbleIn;
  Color deletedBubbleOut;
  Color avatarText;
};

Palette paletteFor(bool dark);

struct Settings {
  bool saveDeleted = true;     // Save Deleted Messages (Anti-Delete)
  bool saveEdits = true;       // Save Edit History
  bool keepDeletedMedia = true;  // Keep Deleted Media
  bool showSeconds = false;    // Show Seconds in Timestamps
  bool showIds = false;        // Show Message / Chat IDs
  bool compactChatList = false;
  bool dark = true;
  double fontScale = 1.0;      // 0.85 .. 1.30

  static Settings load(const std::string& pathUtf8, bool* ok = nullptr);
  bool save(const std::string& pathUtf8) const;
};

}  // namespace tbc
