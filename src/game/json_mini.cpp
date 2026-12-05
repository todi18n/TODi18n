#include "game/json_mini.h"
#include <cstdio>
#include <cstdlib>
#include <unordered_set>

namespace game {
namespace {
struct Reader {
    std::string_view s;
    size_t at = 0;
    size_t values = 0;   // every parsed value counts: a 4 MB file of "0,0,0" must not become millions of Json nodes
    std::string error;

    bool Fail(const char* what) {
        if (error.empty()) error = std::string(what) + " at byte " + std::to_string(at);
        return false;
    }
    void Space() { while (at < s.size() && (s[at] == ' ' || s[at] == '\t' || s[at] == '\n' || s[at] == '\r')) ++at; }
    static void Utf8(std::string& out, uint32_t cp) {
        if (cp < 0x80) out += char(cp);
        else if (cp < 0x800) { out += char(0xC0 | (cp >> 6)); out += char(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { out += char(0xE0 | (cp >> 12)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
        else { out += char(0xF0 | (cp >> 18)); out += char(0x80 | ((cp >> 12) & 0x3F)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
    }
    bool Hex4(uint32_t& v) {
        if (at + 4 > s.size()) return Fail("short \\u escape");
        v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s[at++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= uint32_t(c - '0');
            else if (c >= 'a' && c <= 'f') v |= uint32_t(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= uint32_t(c - 'A' + 10);
            else return Fail("bad \\u escape");
        }
        return true;
    }
    bool String(std::string& out) {
        if (at >= s.size() || s[at] != '"') return Fail("string expected");
        ++at;
        while (true) {
            if (at >= s.size()) return Fail("unterminated string");
            const unsigned char c = static_cast<unsigned char>(s[at++]);
            if (c == '"') return true;
            if (c < 0x20) return Fail("control character in string");
            if (c != '\\') { out += char(c); continue; }
            if (at >= s.size()) return Fail("unterminated escape");
            const char e = s[at++];
            switch (e) {
            case '"': out += '"'; break;   case '\\': out += '\\'; break;  case '/': out += '/'; break;
            case 'b': out += '\b'; break;  case 'f': out += '\f'; break;   case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;  case 't': out += '\t'; break;
            case 'u': {
                uint32_t cp = 0;
                if (!Hex4(cp)) return false;
                if (cp >= 0xD800 && cp < 0xDC00) {
                    uint32_t low = 0;
                    if (at + 2 > s.size() || s[at] != '\\' || s[at + 1] != 'u') return Fail("lone surrogate");
                    at += 2;
                    if (!Hex4(low)) return false;
                    if (low < 0xDC00 || low > 0xDFFF) return Fail("bad surrogate pair");
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                } else if (cp >= 0xDC00 && cp < 0xE000) return Fail("lone surrogate");
                Utf8(out, cp);
                break;
            }
            default: return Fail("bad escape");
            }
        }
    }
    bool Value(Json& out, int depth) {
        if (depth > 32) return Fail("nesting too deep");
        if (++values > kJsonMaxValues) return Fail("too many values");
        Space();
        if (at >= s.size()) return Fail("value expected");
        const char c = s[at];
        if (c == '{') {
            ++at; out = Json::Object(); Space();
            std::unordered_set<std::string> seen;   // duplicate keys in O(1): a linear Find per key was quadratic
            if (at < s.size() && s[at] == '}') { ++at; return true; }
            while (true) {
                Space();
                std::string key;
                if (!String(key)) return false;
                if (!seen.insert(key).second) return Fail("duplicate key");
                Space();
                if (at >= s.size() || s[at] != ':') return Fail("':' expected");
                ++at;
                Json v;
                if (!Value(v, depth + 1)) return false;
                out.object.emplace_back(std::move(key), std::move(v));
                Space();
                if (at < s.size() && s[at] == ',') { ++at; continue; }
                if (at < s.size() && s[at] == '}') { ++at; return true; }
                return Fail("',' or '}' expected");
            }
        }
        if (c == '[') {
            ++at; out = Json::Array(); Space();
            if (at < s.size() && s[at] == ']') { ++at; return true; }
            while (true) {
                Json v;
                if (!Value(v, depth + 1)) return false;
                out.array.push_back(std::move(v));
                Space();
                if (at < s.size() && s[at] == ',') { ++at; continue; }
                if (at < s.size() && s[at] == ']') { ++at; return true; }
                return Fail("',' or ']' expected");
            }
        }
        if (c == '"') { out = Json::String({}); return String(out.string); }
        if (s.compare(at, 4, "true") == 0) { at += 4; out = Json::Bool(true); return true; }
        if (s.compare(at, 5, "false") == 0) { at += 5; out = Json::Bool(false); return true; }
        if (s.compare(at, 4, "null") == 0) { at += 4; out = Json::Null(); return true; }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const size_t start = at;
            if (s[at] == '-') ++at;
            if (at >= s.size() || s[at] < '0' || s[at] > '9') return Fail("digit expected");
            if (s[at] == '0' && at + 1 < s.size() && s[at + 1] >= '0' && s[at + 1] <= '9') return Fail("leading zero");
            while (at < s.size() && s[at] >= '0' && s[at] <= '9') ++at;
            if (at < s.size() && (s[at] == '.' || s[at] == 'e' || s[at] == 'E')) return Fail("only integers are allowed");
            if (at - start > 18) return Fail("number too long");
            out = Json::Int(std::strtoll(std::string(s.substr(start, at - start)).c_str(), nullptr, 10));
            return true;
        }
        return Fail("unexpected character");
    }
};

void Escape(std::string& out, const std::string& s) {
    out += '"';
    for (const unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;  case '\\': out += "\\\\"; break;  case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;  case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) { char b[8]; std::snprintf(b, sizeof(b), "\\u%04x", c); out += b; }
            else out += char(c);
        }
    }
    out += '"';
}

bool Scalar(const Json& v) { return v.type != Json::Type::Array && v.type != Json::Type::Object; }

void Write(std::string& out, const Json& v, int indent) {
    const std::string pad(size_t(indent) * 2, ' '), inner(size_t(indent + 1) * 2, ' ');
    switch (v.type) {
    case Json::Type::Null: out += "null"; break;
    case Json::Type::Bool: out += v.boolean ? "true" : "false"; break;
    case Json::Type::Int: out += std::to_string(v.integer); break;
    case Json::Type::String: Escape(out, v.string); break;
    case Json::Type::Array: {
        if (v.array.empty()) { out += "[]"; break; }
        bool flat = true;
        for (const auto& e : v.array) flat = flat && Scalar(e);
        if (flat) {
            out += '[';
            for (size_t i = 0; i < v.array.size(); ++i) { if (i) out += ", "; Write(out, v.array[i], 0); }
            out += ']';
            break;
        }
        out += "[\n";
        for (size_t i = 0; i < v.array.size(); ++i) {
            out += inner; Write(out, v.array[i], indent + 1);
            out += i + 1 < v.array.size() ? ",\n" : "\n";
        }
        out += pad + ']';
        break;
    }
    case Json::Type::Object: {
        if (v.object.empty()) { out += "{}"; break; }
        bool flat = true;   // an object of scalars (one record) stays on one line
        for (const auto& [k, e] : v.object) flat = flat && Scalar(e);
        if (flat && indent > 0) {
            out += "{ ";
            for (size_t i = 0; i < v.object.size(); ++i) {
                if (i) out += ", ";
                Escape(out, v.object[i].first); out += ": "; Write(out, v.object[i].second, 0);
            }
            out += " }";
            break;
        }
        out += "{\n";
        for (size_t i = 0; i < v.object.size(); ++i) {
            out += inner; Escape(out, v.object[i].first); out += ": "; Write(out, v.object[i].second, indent + 1);
            out += i + 1 < v.object.size() ? ",\n" : "\n";
        }
        out += pad + '}';
        break;
    }
    }
}
}  // namespace

bool JsonParse(std::string_view text, Json& out, std::string& error) {
    Reader r{text};
    Json v;
    if (!r.Value(v, 0)) { error = r.error; return false; }
    r.Space();
    if (r.at != text.size()) { r.Fail("trailing data"); error = r.error; return false; }
    out = std::move(v);
    return true;
}

std::string JsonWrite(const Json& value) {
    std::string out;
    Write(out, value, 0);
    out += '\n';
    return out;
}
}  // namespace game
