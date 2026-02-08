// File: src/json.hpp
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace dgpp {

struct JsonNull {};
using JsonStr  = std::string;
using JsonBool = bool;

// Keep *distinct* types inside the variant so std::get<JsonInt/JsonUInt> works
// and so we can represent signed/unsigned independently (no duplicate int64_t entries).
struct JsonInt  { int64_t  v; };
struct JsonUInt { uint64_t v; };

// Optional generic numeric (float) type (useful if your parser ever produces non-integers).
struct JsonNum  { double   v; };

struct JsonValue;

using JsonArr = std::vector<JsonValue>;
using JsonObj = std::map<std::string, JsonValue>;

struct JsonValue : std::variant<
  JsonNull,
  JsonBool,
  JsonInt,
  JsonUInt,
  JsonNum,
  JsonStr,
  JsonArr,
  JsonObj
> {
  using variant::variant;
};

// constructors
inline JsonValue jnull() { return JsonNull{}; }
inline JsonValue jbool(bool b) { return JsonBool{b}; }

inline JsonValue jint(int64_t x)   { return JsonInt{x}; }
inline JsonValue juint(uint64_t x) { return JsonUInt{x}; }

inline JsonValue jnum(double x) { return JsonNum{x}; }
inline JsonValue jnum(int64_t x) { return JsonNum{static_cast<double>(x)}; }
inline JsonValue jnum(uint64_t x) { return JsonNum{static_cast<double>(x)}; }

inline JsonValue jstr(const std::string& s) { return JsonStr{s}; }
inline JsonValue jarr(const JsonArr& a) { return a; }
inline JsonValue jobj(const JsonObj& o) { return o; }

// stringify
std::string json_stringify(const JsonValue& v);

} // namespace dgpp
