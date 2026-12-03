#pragma once

#include "json.hpp"
#include <cstring>
#include <stdexcept>

namespace cane::format {

class BinaryReader {
public:
  const std::uint8_t* data;
  std::size_t size, at = 0;
  const std::vector<std::string>* strings;
  BinaryReader(const std::uint8_t* data, std::size_t size, const std::vector<std::string>* strings = nullptr)
      : data(data), size(size), strings(strings) {}
  [[noreturn]] void error() const { throw std::invalid_argument("Invalid or truncated Cane runtime binary"); }
  void check(bool valid) const { if (!valid) error(); }
  const std::uint8_t* bytes(std::size_t length) { check(length <= size - at); const auto* out = data + at; at += length; return out; }
  std::uint8_t byte() { return *bytes(1); }
  std::uint16_t u16() { const auto* p = bytes(2); return std::uint16_t(p[0]) | (std::uint16_t(p[1]) << 8); }
  std::uint32_t u32() { const auto* p = bytes(4); return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24); }
  float f32() { auto bits = u32(); float value; std::memcpy(&value, &bits, 4); return value; }
  double f64() { const std::uint64_t low = u32(), bits = low | (std::uint64_t(u32()) << 32); double value; std::memcpy(&value, &bits, 8); return value; }
  std::uint32_t uint();
  double number();
  double integer();
  bool boolean() { const auto value = byte(); check(value <= 1); return value == 1; }
  std::string string() { const auto index = uint(); check(strings && index < strings->size()); return (*strings)[index]; }
  std::string enumeration(std::initializer_list<const char*> values) {
    const auto index = uint(); check(index < values.size()); return *(values.begin() + index);
  }
  template<class F> Value list(F read) {
    const auto count = uint(); check(count <= size - at);
    Value::Array out; out.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) out.push_back(read(*this));
    return Value(std::move(out));
  }
};

using NumericBuffer = std::variant<std::vector<double>, std::vector<float>, std::vector<std::uint32_t>>;
struct Document { Value model; std::vector<NumericBuffer> buffers; };
struct Metadata { Value model, views; };
Metadata read_metadata(BinaryReader& reader);
NumericBuffer read_buffer(std::string_view type, std::string_view encoding, const std::uint8_t* data, std::size_t size, std::size_t count);
Document read_document(const std::uint8_t* bytes, std::size_t size);
Document read_document(std::string_view json);

}
