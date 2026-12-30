// Shared small string/time/encoding helpers (platform neutral).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tbc {

using i64 = int64_t;
using u64 = uint64_t;

std::string toUtf8(const std::wstring& w);
std::wstring toWide(const std::string& s);

std::string trim(const std::string& s);
std::string lowerAscii(std::string s);
bool startsWith(const std::string& s, const std::string& prefix);
bool endsWith(const std::string& s, const std::string& suffix);
bool contains(const std::string& s, const std::string& needle);
std::vector<std::string> splitLines(const std::string& s);

// Time helpers (all timestamps are unix seconds, formatted in local time).
i64 nowSeconds();
std::string formatClock(i64 unixSeconds, bool withSeconds);
std::string formatDatePill(i64 unixSeconds);    // "December 30" / "Today" style
std::string formatChatTime(i64 unixSeconds);    // "15:04" today, "Dec 30" this year, "30.12.24" older
std::string formatFullDate(i64 unixSeconds);    // "2026-12-30 15:04:05"
std::string formatBytes(i64 bytes);
std::string formatDuration(int seconds);

// Base64 (used for TDLib `bytes` fields, which cross the JSON API as base64).
std::string base64Encode(const std::string& raw);
std::string base64Decode(const std::string& b64);
std::string randomHex(int bytes);

// Replaces control characters so a single-line preview stays clean.
std::string singleLine(const std::string& s, size_t maxChars);

std::string jsonEscape(const std::string& s);

}  // namespace tbc
