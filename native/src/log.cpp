#include "log.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <vector>

#include "common.h"

namespace tbc {

namespace {
std::mutex g_mutex;
std::string g_logPath;
std::vector<std::string> g_secrets;
bool g_mirror = false;
constexpr long long kRotateBytes = 2LL * 1024 * 1024;

std::string localStamp() {
  std::time_t t = std::time(nullptr);
  std::tm tm{};
#if defined(_WIN32)
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                tm.tm_hour, tm.tm_min, tm.tm_sec);
  return buf;
}

bool isHex(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
bool isAlnum(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

std::string maskLocked(std::string text) {
  for (const auto& secret : g_secrets) {
    if (secret.size() < 4) continue;
    size_t pos = 0;
    while ((pos = text.find(secret, pos)) != std::string::npos) {
      text.replace(pos, secret.size(), "***");
      pos += 3;
    }
  }
  // Pattern pass: bot tokens look like "123456789:AAH..." (long), API hashes are 32 hex chars.
  std::string out;
  out.reserve(text.size());
  size_t i = 0;
  const size_t n = text.size();
  while (i < n) {
    // Token-shaped: 6-12 digits ':' 25+ url-safe chars
    if (text[i] >= '0' && text[i] <= '9') {
      size_t j = i;
      while (j < n && text[j] >= '0' && text[j] <= '9') ++j;
      if (j - i >= 5 && j - i <= 12 && j < n && text[j] == ':') {
        size_t k = j + 1;
        while (k < n && (isAlnum(text[k]) || text[k] == '-' || text[k] == '_')) ++k;
        if (k - (j + 1) >= 25) {
          out += "***";
          i = k;
          continue;
        }
      }
    }
    // 32-hex run: API hash shaped
    if (isHex(text[i])) {
      size_t j = i;
      while (j < n && isHex(text[j])) ++j;
      if (j - i == 32 && (j == n || !isAlnum(text[j]))) {
        // Keep shorter ids intact; mask only exact 32-char hex runs
        out += "***";
        i = j;
        continue;
      }
      out.append(text, i, j - i);
      i = j;
      continue;
    }
    out.push_back(text[i]);
    ++i;
  }
  return out;
}
}  // namespace

void logInit(const std::string& filePathUtf8) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_logPath = filePathUtf8;
  try {
    std::filesystem::path p = std::filesystem::path(toWide(filePathUtf8));
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
    if (std::filesystem::exists(p) && std::filesystem::file_size(p) > kRotateBytes) {
      std::filesystem::path old = p;
      old += ".1";
      std::error_code ec;
      std::filesystem::remove(old, ec);
      std::filesystem::rename(p, old, ec);
    }
  } catch (...) {
  }
}

void logShutdown() {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_logPath.clear();
}

void logAddSecret(const std::string& secret) {
  if (secret.size() < 4) return;
  std::lock_guard<std::mutex> lock(g_mutex);
  for (const auto& s : g_secrets) {
    if (s == secret) return;
  }
  g_secrets.push_back(secret);
}

void logSetMirrorToStderr(bool on) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_mirror = on;
}

std::string logMask(const std::string& text) {
  std::lock_guard<std::mutex> lock(g_mutex);
  return maskLocked(text);
}

void logWrite(const char* level, const std::string& message) {
  std::lock_guard<std::mutex> lock(g_mutex);
  std::string line = "[" + localStamp() + "] [" + level + "] " + maskLocked(message) + "\n";
  if (g_mirror) std::fputs(line.c_str(), stderr);
  if (g_logPath.empty()) return;
  std::FILE* f = std::fopen(g_logPath.c_str(), "ab");
  if (!f) return;
  std::fwrite(line.data(), 1, line.size(), f);
  std::fclose(f);
  // Size check for rotation happens on next logInit; keep per-write cost tiny.
}

}  // namespace tbc
