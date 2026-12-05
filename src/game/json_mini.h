#pragma once
// A small strict JSON reader / writer for the dictionary files (typing_dictionary.h). Values: null, bool, integer, string,
// array, object (member order kept). Reader limits: nesting depth 32, at most kJsonMaxValues values, numbers must be integers, strings UTF-8 with \uXXXX
// escapes (surrogate pairs combined). The error text names the byte offset.
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace game {

// Reader limit on the number of values (scalars, arrays and objects) in one document; a full export has about 66000.
constexpr size_t kJsonMaxValues = 400000;

struct JsonMember;   // one "key": value pair of an object; defined below (std::pair<std::string, Json> needs a complete Json)

struct Json {
    enum class Type { Null, Bool, Int, String, Array, Object } type = Type::Null;
    bool boolean = false;
    int64_t integer = 0;
    std::string string;
    std::vector<Json> array;
    std::vector<JsonMember> object;

    static Json Null();
    static Json Bool(bool b);
    static Json Int(int64_t v);
    static Json String(std::string s);
    static Json Array();
    static Json Object();

    const Json* Find(std::string_view key) const;
};

struct JsonMember {
    std::string first;   // key
    Json second;         // value
};

inline Json Json::Null() { return {}; }
inline Json Json::Bool(bool b) { Json j; j.type = Type::Bool; j.boolean = b; return j; }
inline Json Json::Int(int64_t v) { Json j; j.type = Type::Int; j.integer = v; return j; }
inline Json Json::String(std::string s) { Json j; j.type = Type::String; j.string = std::move(s); return j; }
inline Json Json::Array() { Json j; j.type = Type::Array; return j; }
inline Json Json::Object() { Json j; j.type = Type::Object; return j; }

inline const Json* Json::Find(std::string_view key) const {
    for (const auto& [k, v] : object) if (k == key) return &v;
    return nullptr;
}

// Parses `text` (all of it). On failure returns false and sets `error`.
bool JsonParse(std::string_view text, Json& out, std::string& error);
// Pretty-printed with two-space indentation, strings escaped (non-ASCII kept as UTF-8), arrays of scalars on one line.
std::string JsonWrite(const Json& value);

}  // namespace game
