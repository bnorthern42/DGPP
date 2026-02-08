// File: src/json.cpp
#include "json.hpp"

#include <iomanip>
#include <sstream>

namespace dgpp {

static std::string escape_json(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 8);
  for (unsigned char c : s) {
    switch (c) {
      case '\"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          std::ostringstream oss;
          oss << "\\u" << std::hex << std::setw(4) << std::setfill('0') << (int)c;
          out += oss.str();
        } else {
          out.push_back((char)c);
        }
    }
  }
  return out;
}

static void stringify_into(std::string& out, const JsonValue& v);

static void stringify_obj(std::string& out, const JsonObj& o) {
  out.push_back('{');
  bool first = true;
  for (const auto& kv : o) {
    if (!first) out.push_back(',');
    first = false;
    out.push_back('\"');
    out += escape_json(kv.first);
    out += "\":";
    stringify_into(out, kv.second);
  }
  out.push_back('}');
}

static void stringify_arr(std::string& out, const JsonArr& a) {
  out.push_back('[');
  for (size_t i = 0; i < a.size(); i++) {
    if (i) out.push_back(',');
    stringify_into(out, a[i]);
  }
  out.push_back(']');
}

static void stringify_into(std::string& out, const JsonValue& v) {
  std::visit([&](auto&& x) {
    using T = std::decay_t<decltype(x)>;
    if constexpr (std::is_same_v<T, JsonNull>) {
      out += "null";
    } else if constexpr (std::is_same_v<T, JsonBool>) {
      out += (x ? "true" : "false");
    } else if constexpr (std::is_same_v<T, JsonInt>) {
      out += std::to_string(x.v);
    } else if constexpr (std::is_same_v<T, JsonUInt>) {
      out += std::to_string(x.v);
    } else if constexpr (std::is_same_v<T, JsonNum>) {
      std::ostringstream oss;
      oss << std::setprecision(15) << x.v;
      out += oss.str();
    } else if constexpr (std::is_same_v<T, JsonStr>) {
      out.push_back('\"');
      out += escape_json(x);
      out.push_back('\"');
    } else if constexpr (std::is_same_v<T, JsonArr>) {
      stringify_arr(out, x);
    } else if constexpr (std::is_same_v<T, JsonObj>) {
      stringify_obj(out, x);
    }
  }, v);
}

std::string json_stringify(const JsonValue& v) {
  std::string out;
  out.reserve(256);
  stringify_into(out, v);
  return out;
}

} // namespace dgpp
