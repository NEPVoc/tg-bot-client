#include "json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "common.h"

namespace tbc {

struct JsonBuilder {
  static Json numberRaw(const std::string& raw) {
    Json j;
    j.type_ = Json::Number;
    j.numRaw_ = raw;
    return j;
  }
  static void arrayPush(Json& a, Json v) { a.arr_.push_back(std::move(v)); }
};

namespace {
const Json kNullValue;

struct Parser {
  const std::string& s;
  size_t i = 0;
  bool ok = true;

  explicit Parser(const std::string& text) : s(text) {}

  void skipWs() {
    while (i < s.size()) {
      char c = s[i];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
        ++i;
      } else {
        break;
      }
    }
  }

  bool consume(char c) {
    skipWs();
    if (i < s.size() && s[i] == c) {
      ++i;
      return true;
    }
    ok = false;
    return false;
  }

  std::string parseString() {
    std::string out;
    if (!consume('"')) return out;
    while (i < s.size()) {
      char c = s[i++];
      if (c == '"') return out;
      if (c == '\\') {
        if (i >= s.size()) break;
        char e = s[i++];
        switch (e) {
          case '"': out.push_back('"'); break;
          case '\\': out.push_back('\\'); break;
          case '/': out.push_back('/'); break;
          case 'b': out.push_back('\b'); break;
          case 'f': out.push_back('\f'); break;
          case 'n': out.push_back('\n'); break;
          case 'r': out.push_back('\r'); break;
          case 't': out.push_back('\t'); break;
          case 'u': {
            if (i + 4 > s.size()) { ok = false; return out; }
            unsigned cp = 0;
            for (int k = 0; k < 4; ++k) {
              char h = s[i + k];
              cp <<= 4;
              if (h >= '0' && h <= '9') cp |= static_cast<unsigned>(h - '0');
              else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned>(h - 'a' + 10);
              else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned>(h - 'A' + 10);
              else { ok = false; return out; }
            }
            i += 4;
            // Surrogate pair
            if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') {
              unsigned lo = 0;
              bool good = true;
              for (int k = 0; k < 4; ++k) {
                char h = s[i + 2 + k];
                lo <<= 4;
                if (h >= '0' && h <= '9') lo |= static_cast<unsigned>(h - '0');
                else if (h >= 'a' && h <= 'f') lo |= static_cast<unsigned>(h - 'a' + 10);
                else if (h >= 'A' && h <= 'F') lo |= static_cast<unsigned>(h - 'A' + 10);
                else { good = false; break; }
              }
              if (good && lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                i += 6;
              }
            }
            // Encode as UTF-8 (manual, keeps core platform-free).
            if (cp < 0x80) {
              out.push_back(static_cast<char>(cp));
            } else if (cp < 0x800) {
              out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
              out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            } else if (cp < 0x10000) {
              out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
              out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
              out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            } else {
              out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
              out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
              out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
              out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            }
            break;
          }
          default: out.push_back(e); break;
        }
      } else {
        out.push_back(c);
      }
    }
    ok = false;
    return out;
  }

  Json parseValue(int depth) {
    if (depth > 200) { ok = false; return Json(); }
    skipWs();
    if (i >= s.size()) { ok = false; return Json(); }
    char c = s[i];
    if (c == '{') {
      ++i;
      Json obj = Json::object();
      skipWs();
      if (i < s.size() && s[i] == '}') { ++i; return obj; }
      while (ok) {
        skipWs();
        std::string key = parseString();
        if (!ok) break;
        if (!consume(':')) break;
        Json value = parseValue(depth + 1);
        if (!ok) break;
        obj.set(key, std::move(value));
        skipWs();
        if (i < s.size() && s[i] == ',') { ++i; continue; }
        if (i < s.size() && s[i] == '}') { ++i; break; }
        ok = false;
      }
      return obj;
    }
    if (c == '[') {
      ++i;
      Json arr = Json::array();
      skipWs();
      if (i < s.size() && s[i] == ']') { ++i; return arr; }
      while (ok) {
        Json value = parseValue(depth + 1);
        if (!ok) break;
        JsonBuilder::arrayPush(arr, std::move(value));
        skipWs();
        if (i < s.size() && s[i] == ',') { ++i; continue; }
        if (i < s.size() && s[i] == ']') { ++i; break; }
        ok = false;
      }
      return arr;
    }
    if (c == '"') {
      std::string str = parseString();
      return Json(str);
    }
    if (c == 't' && s.compare(i, 4, "true") == 0) { i += 4; return Json(true); }
    if (c == 'f' && s.compare(i, 5, "false") == 0) { i += 5; return Json(false); }
    if (c == 'n' && s.compare(i, 4, "null") == 0) { i += 4; return Json(); }
    // Number
    size_t start = i;
    if (i < s.size() && (s[i] == '-' || s[i] == '+')) ++i;
    while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.' || s[i] == 'e' || s[i] == 'E' ||
                            s[i] == '-' || s[i] == '+')) {
      ++i;
    }
    if (i == start) { ok = false; return Json(); }
    return JsonBuilder::numberRaw(s.substr(start, i - start));
  }
};
}  // namespace

Json::Json(double v) : type_(Number) {
  char buf[64];
  if (std::isfinite(v) && v == std::floor(v) && std::fabs(v) < 9e15) {
    std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(v));
  } else {
    std::snprintf(buf, sizeof(buf), "%.10g", v);
  }
  numRaw_ = buf;
}

bool Json::has(const std::string& key) const {
  if (type_ != Object) return false;
  for (const auto& kv : obj_) {
    if (kv.first == key) return true;
  }
  return false;
}

const Json& Json::get(const std::string& key) const {
  if (type_ == Object) {
    for (const auto& kv : obj_) {
      if (kv.first == key) return kv.second;
    }
  }
  return kNullValue;
}

Json& Json::set(const std::string& key, Json value) {
  if (type_ != Object) {
    type_ = Object;
    obj_.clear();
  }
  for (auto& kv : obj_) {
    if (kv.first == key) {
      kv.second = std::move(value);
      return kv.second;
    }
  }
  obj_.emplace_back(key, std::move(value));
  return obj_.back().second;
}

Json& Json::push(Json value) {
  if (type_ != Array) {
    type_ = Array;
    arr_.clear();
  }
  arr_.push_back(std::move(value));
  return arr_.back();
}

std::string Json::str(const std::string& key, const std::string& def) const {
  const Json& v = get(key);
  if (v.type_ == String) return v.str_;
  return def;
}

int64_t Json::i64(const std::string& key, int64_t def) const {
  const Json& v = get(key);
  if (v.type_ == Number) return v.asI64();
  if (v.type_ == String) {
    char* end = nullptr;
    long long r = std::strtoll(v.str_.c_str(), &end, 10);
    if (end != v.str_.c_str()) return r;
  }
  return def;
}

bool Json::boolean(const std::string& key, bool def) const {
  const Json& v = get(key);
  if (v.type_ == Bool) return v.bool_;
  if (v.type_ == Number) return v.asI64() != 0;
  return def;
}

int64_t Json::asI64() const {
  if (type_ == Number) {
    if (numRaw_.find('.') == std::string::npos && numRaw_.find('e') == std::string::npos &&
        numRaw_.find('E') == std::string::npos) {
      return std::strtoll(numRaw_.c_str(), nullptr, 10);
    }
    return static_cast<int64_t>(std::strtod(numRaw_.c_str(), nullptr));
  }
  if (type_ == String) return std::strtoll(str_.c_str(), nullptr, 10);
  if (type_ == Bool) return bool_ ? 1 : 0;
  return 0;
}

double Json::asDouble() const {
  if (type_ == Number) return std::strtod(numRaw_.c_str(), nullptr);
  if (type_ == String) return std::strtod(str_.c_str(), nullptr);
  return 0;
}

void Json::dumpTo(std::string& out) const {
  switch (type_) {
    case Null: out += "null"; break;
    case Bool: out += bool_ ? "true" : "false"; break;
    case Number: out += numRaw_.empty() ? "0" : numRaw_; break;
    case String:
      out.push_back('"');
      out += jsonEscape(str_);
      out.push_back('"');
      break;
    case Array: {
      out.push_back('[');
      bool first = true;
      for (const auto& v : arr_) {
        if (!first) out.push_back(',');
        first = false;
        v.dumpTo(out);
      }
      out.push_back(']');
      break;
    }
    case Object: {
      out.push_back('{');
      bool first = true;
      for (const auto& kv : obj_) {
        if (!first) out.push_back(',');
        first = false;
        out.push_back('"');
        out += jsonEscape(kv.first);
        out += "\":";
        kv.second.dumpTo(out);
      }
      out.push_back('}');
      break;
    }
  }
}

std::string Json::dump() const {
  std::string out;
  dumpTo(out);
  return out;
}

Json Json::parse(const std::string& text, bool* okOut) {
  Parser p(text);
  Json v = p.parseValue(0);
  p.skipWs();
  bool good = p.ok && p.i >= text.size();
  if (okOut) *okOut = good;
  if (!good) return Json();
  return v;
}

}  // namespace tbc
