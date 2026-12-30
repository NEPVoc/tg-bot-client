// Runtime logger for log.txt. Every line passes through the secret masker
// (registered secrets + token/hash shaped patterns) so tokens and API hashes
// never reach the file.
#pragma once

#include <string>

namespace tbc {

void logInit(const std::string& filePathUtf8);
void logShutdown();
void logAddSecret(const std::string& secret);
void logSetMirrorToStderr(bool on);
void logWrite(const char* level, const std::string& message);
std::string logMask(const std::string& text);

inline void logInfo(const std::string& m) { logWrite("INFO", m); }
inline void logWarn(const std::string& m) { logWrite("WARN", m); }
inline void logError(const std::string& m) { logWrite("ERROR", m); }

}  // namespace tbc
