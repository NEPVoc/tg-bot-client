// Minimal JSON DOM used for the TDLib JSON API, accounts/settings files and message JSON copies.
// Numbers keep their raw literal so 64-bit ids never lose precision.
#pragma once

#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace tbc {

class Json {
 public:
  enum Type { Null, Bool, Number, String, Array, Object };

  Json() : type_(Null) {}
  explicit Json(bool b) : type_(Bool), bool_(b) {}
  explicit Json(int v) : type_(Number), numRaw_(std::to_string(v)) {}
  explicit Json(int64_t v) : type_(Number), numRaw_(std::to_string(v)) {}
  explicit Json(double v);
  explicit Json(const char* s) : type_(String), str_(s ? s : "") {}
  explicit Json(const std::string& s) : type_(String), str_(s) {}

  static Json object() { Json j; j.type_ = Object; return j; }
  static Json array() { Json j; j.type_ = Array; return j; }

  Type type() const { return type_; }
  bool isNull() const { return type_ == Null; }
  bool isObject() const { return type_ == Object; }
  bool isArray() const { return type_ == Array; }
  bool isString() const { return type_ == String; }
  bool isNumber() const { return type_ == Number; }
  bool isBool() const { return type_ == Bool; }

  // Accessors
  bool has(const std::string& key) const;
  const Json& get(const std::string& key) const;  // returns static null when missing
  Json& set(const std::string& key, Json value);
  Json& set(const std::string& key, const std::string& value) { return set(key, Json(value)); }
  Json& set(const std::string& key, const char* value) { return set(key, Json(value)); }
  template <typename T, typename std::enable_if<std::is_integral<T>::value && !std::is_same<T, bool>::value, int>::type = 0>
  Json& set(const std::string& key, T value) {
    return set(key, Json(static_cast<int64_t>(value)));
  }
  Json& set(const std::string& key, double value) { return set(key, Json(value)); }
  Json& set(const std::string& key, bool value) { return set(key, Json(value)); }
  Json& push(Json value);

  const std::vector<Json>& items() const { return arr_; }
  const std::vector<std::pair<std::string, Json>>& members() const { return obj_; }

  std::string str(const std::string& key, const std::string& def = "") const;
  int64_t i64(const std::string& key, int64_t def = 0) const;
  int i32(const std::string& key, int def = 0) const { return static_cast<int>(i64(key, def)); }
  bool boolean(const std::string& key, bool def = false) const;

  const std::string& asString() const { return str_; }
  int64_t asI64() const;
  double asDouble() const;
  bool asBool() const { return bool_; }

  std::string dump() const;
  static Json parse(const std::string& text, bool* ok = nullptr);

 private:
  friend struct JsonBuilder;
  void dumpTo(std::string& out) const;

  Type type_ = Null;
  bool bool_ = false;
  std::string str_;
  std::string numRaw_;
  std::vector<Json> arr_;
  std::vector<std::pair<std::string, Json>> obj_;
};

}  // namespace tbc
