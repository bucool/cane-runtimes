#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace cane::format {

// Temporary load-time values; no JSON objects survive in the evaluated skeleton.
struct Value {
  using Array = std::vector<Value>;
  using Object = std::vector<std::pair<std::string, Value>>;
  std::variant<std::nullptr_t, bool, double, std::string, Array, Object> data = nullptr;
  Value() = default;
  Value(bool v) : data(v) {}
  Value(double v) : data(v) {}
  Value(std::uint32_t v) : data(double(v)) {}
  Value(std::string v) : data(std::move(v)) {}
  Value(const char* v) : data(std::string(v)) {}
  Value(Array v) : data(std::move(v)) {}
  Value(Object v) : data(std::move(v)) {}
  bool null() const { return std::holds_alternative<std::nullptr_t>(data); }
  bool boolean() const;
  double number() const;
  std::uint32_t uint() const;
  const std::string& string() const;
  const Array& array() const;
  const Object& object() const;
  const Value* find(std::string_view key) const;
  Value& at(std::string_view key);
  const Value& at(std::string_view key) const;
};

Value read_json(std::string_view text);
void validate_utf8(std::string_view text);

}
