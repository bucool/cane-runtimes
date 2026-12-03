#include "json.hpp"
#include <charconv>
#include <cmath>
#include <stdexcept>

namespace cane::format {

[[noreturn]] static void invalid(const char* message) { throw std::invalid_argument(message); }
bool Value::boolean() const { if (const auto* v = std::get_if<bool>(&data)) return *v; invalid("Expected JSON boolean"); }
double Value::number() const { if (const auto* v = std::get_if<double>(&data)) return *v; invalid("Expected JSON number"); }
std::uint32_t Value::uint() const {
  const double v = number();
  if (v < 0 || v > 4294967295.0 || v != std::trunc(v)) invalid("Expected unsigned integer");
  return static_cast<std::uint32_t>(v);
}
const std::string& Value::string() const { if (const auto* v = std::get_if<std::string>(&data)) return *v; invalid("Expected JSON string"); }
const Value::Array& Value::array() const { if (const auto* v = std::get_if<Array>(&data)) return *v; invalid("Expected JSON array"); }
const Value::Object& Value::object() const { if (const auto* v = std::get_if<Object>(&data)) return *v; invalid("Expected JSON object"); }
const Value* Value::find(std::string_view key) const {
  for (const auto& [name, value] : object()) if (name == key) return &value;
  return nullptr;
}
const Value& Value::at(std::string_view key) const {
  if (const auto* value = find(key)) return *value;
  throw std::invalid_argument("Missing runtime field: " + std::string(key));
}
Value& Value::at(std::string_view key) {
  return const_cast<Value&>(static_cast<const Value&>(*this).at(key));
}

void validate_utf8(std::string_view text) {
  for (std::size_t i = 0; i < text.size();) {
    std::uint32_t code = static_cast<unsigned char>(text[i++]);
    if (code < 128) continue;
    int count; std::uint32_t minimum;
    if (code >= 0xc2 && code <= 0xdf) { count = 1; minimum = 0x80; code &= 31; }
    else if (code >= 0xe0 && code <= 0xef) { count = 2; minimum = 0x800; code &= 15; }
    else if (code >= 0xf0 && code <= 0xf4) { count = 3; minimum = 0x10000; code &= 7; }
    else invalid("Invalid UTF-8");
    if (static_cast<std::size_t>(count) > text.size() - i) invalid("Truncated UTF-8");
    while (count--) {
      const auto c = static_cast<unsigned char>(text[i++]);
      if ((c & 0xc0) != 0x80) invalid("Invalid UTF-8 continuation");
      code = (code << 6) | (c & 63);
    }
    if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) invalid("Invalid UTF-8 code point");
  }
}

class JsonReader {
public:
  explicit JsonReader(std::string_view text) : text_(text) {}
  Value read() { auto value = item(0); space(); if (at_ != text_.size()) invalid("Trailing JSON content"); return value; }
private:
  std::string_view text_;
  std::size_t at_ = 0;
  void space() { while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\t' || text_[at_] == '\r' || text_[at_] == '\n')) ++at_; }
  bool take(char c) { space(); if (at_ < text_.size() && text_[at_] == c) { ++at_; return true; } return false; }
  void expect(char c) { if (!take(c)) invalid("Unexpected JSON token"); }
  void literal(std::string_view word) { if (text_.substr(at_, word.size()) != word) invalid("Invalid JSON literal"); at_ += word.size(); }
  void digits() {
    const auto first = at_;
    while (at_ < text_.size() && text_[at_] >= '0' && text_[at_] <= '9') ++at_;
    if (at_ == first) invalid("Expected JSON digits");
  }
  double number() {
    const auto first = at_;
    if (text_[at_] == '-') ++at_;
    if (at_ == text_.size()) invalid("Truncated JSON number");
    if (text_[at_] == '0') ++at_;
    else { if (text_[at_] < '1' || text_[at_] > '9') invalid("Expected JSON number"); digits(); }
    if (at_ < text_.size() && text_[at_] == '.') { ++at_; digits(); }
    if (at_ < text_.size() && (text_[at_] == 'e' || text_[at_] == 'E')) {
      ++at_; if (at_ < text_.size() && (text_[at_] == '+' || text_[at_] == '-')) ++at_; digits();
    }
    double value;
    const auto result = std::from_chars(text_.data() + first, text_.data() + at_, value);
    if (result.ec != std::errc{} || result.ptr != text_.data() + at_ || !std::isfinite(value)) invalid("Invalid JSON number");
    return value;
  }
  std::uint32_t hex() {
    if (text_.size() - at_ < 4) invalid("Truncated Unicode escape");
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) {
      const char c = text_[at_++];
      const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
      if (digit < 0) invalid("Invalid Unicode escape");
      value = (value << 4) | digit;
    }
    return value;
  }
  static void utf8(std::string& out, std::uint32_t code) {
    if (code < 0x80) out.push_back(static_cast<char>(code));
    else if (code < 0x800) { out.push_back(static_cast<char>(0xc0 | (code >> 6))); out.push_back(static_cast<char>(0x80 | (code & 63))); }
    else {
      if (code >= 0x10000) { out.push_back(static_cast<char>(0xf0 | (code >> 18))); out.push_back(static_cast<char>(0x80 | ((code >> 12) & 63))); }
      else out.push_back(static_cast<char>(0xe0 | (code >> 12)));
      out.push_back(static_cast<char>(0x80 | ((code >> 6) & 63))); out.push_back(static_cast<char>(0x80 | (code & 63)));
    }
  }
  std::string string() {
    expect('"');
    std::string out;
    auto start = at_;
    while (at_ < text_.size()) {
      const auto c = static_cast<unsigned char>(text_[at_++]);
      if (c == '"') { out.append(text_.substr(start, at_ - start - 1)); return out; }
      if (c < 32) invalid("Control character in JSON string");
      if (c != '\\') continue;
      out.append(text_.substr(start, at_ - start - 1));
      if (at_ == text_.size()) invalid("Truncated JSON escape");
      switch (text_[at_++]) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          auto code = hex();
          if (code >= 0xd800 && code <= 0xdbff) {
            if (text_.substr(at_, 2) != "\\u") invalid("Missing Unicode low surrogate");
            at_ += 2; const auto low = hex();
            if (low < 0xdc00 || low > 0xdfff) invalid("Invalid Unicode low surrogate");
            code = 0x10000 + ((code - 0xd800) << 10) + low - 0xdc00;
          } else if (code >= 0xdc00 && code <= 0xdfff) invalid("Unpaired Unicode surrogate");
          utf8(out, code); break;
        }
        default: invalid("Invalid JSON escape");
      }
      start = at_;
    }
    invalid("Unterminated JSON string");
  }
  Value item(int depth) {
    if (depth > 64) invalid("Runtime JSON exceeds its nesting limit");
    space(); if (at_ == text_.size()) invalid("Truncated JSON");
    switch (text_[at_]) {
      case 'n': literal("null"); return {};
      case 't': literal("true"); return Value(true);
      case 'f': literal("false"); return Value(false);
      case '"': return Value(string());
      case '[': {
        ++at_; Value::Array out;
        if (take(']')) return Value(std::move(out));
        do { out.push_back(item(depth + 1)); if (take(']')) return Value(std::move(out)); expect(','); } while (true);
      }
      case '{': {
        ++at_; Value::Object out;
        if (take('}')) return Value(std::move(out));
        do {
          auto key = string(); expect(':'); auto value = item(depth + 1);
          auto existing = out.begin(); while (existing != out.end() && existing->first != key) ++existing;
          if (existing == out.end()) out.emplace_back(std::move(key), std::move(value)); else existing->second = std::move(value);
          if (take('}')) return Value(std::move(out));
          expect(',');
        } while (true);
      }
      default: return Value(number());
    }
  }
};

Value read_json(std::string_view text) { validate_utf8(text); return JsonReader(text).read(); }

}
