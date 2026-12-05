#include "document.hpp"
#include <algorithm>
#include <limits>
extern "C" {
#include "puff/puff.h"
}

namespace cane::format {

static std::vector<std::uint8_t> base64(std::string_view text) {
  if (text.size() % 4) throw std::invalid_argument("Invalid runtime Base64 length");
  std::vector<std::uint8_t> out; out.reserve(text.size() / 4 * 3);
  auto digit = [](char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    throw std::invalid_argument("Invalid runtime Base64 character");
  };
  for (std::size_t i = 0; i < text.size(); i += 4) {
    const bool pad2 = text[i + 2] == '=', pad3 = text[i + 3] == '=';
    if ((pad2 && !pad3) || ((pad2 || pad3) && i + 4 != text.size())) throw std::invalid_argument("Invalid runtime Base64 padding");
    const auto a = digit(text[i]), b = digit(text[i + 1]), c = pad2 ? 0 : digit(text[i + 2]), d = pad3 ? 0 : digit(text[i + 3]);
    const std::uint32_t bits = (a << 18) | (b << 12) | (c << 6) | d;
    out.push_back(static_cast<std::uint8_t>(bits >> 16));
    if (!pad2) out.push_back(static_cast<std::uint8_t>(bits >> 8));
    if (!pad3) out.push_back(static_cast<std::uint8_t>(bits));
  }
  return out;
}

Document read_document(std::string_view text) {
  auto root = read_json(text);
  if (root.at("version").number() != 2) throw std::invalid_argument("Unsupported Cane runtime version");
  Document out{std::move(root.at("model")), {}};
  for (const auto& descriptor : root.at("buffers").array()) {
    const auto& type = descriptor.at("type").string();
    if (const auto* encoding = descriptor.find("encoding")) {
      const auto bytes = base64(descriptor.at("data").string());
      out.buffers.push_back(read_buffer(type, encoding->string(), bytes.data(), bytes.size(), descriptor.at("length").uint()));
    } else {
      const auto& values = descriptor.at("data").array();
      if (type == "f64") { std::vector<double> buffer; buffer.reserve(values.size()); for (const auto& v : values) buffer.push_back(v.number()); out.buffers.emplace_back(std::move(buffer)); }
      else if (type == "f32") { std::vector<float> buffer; buffer.reserve(values.size()); for (const auto& v : values) buffer.push_back(static_cast<float>(v.number())); out.buffers.emplace_back(std::move(buffer)); }
      else if (type == "u32") { std::vector<std::uint32_t> buffer; buffer.reserve(values.size()); for (const auto& v : values) buffer.push_back(v.uint()); out.buffers.emplace_back(std::move(buffer)); }
      else throw std::invalid_argument("Unknown runtime buffer type");
    }
  }
  return out;
}

Document read_document(const std::uint8_t* bytes, std::size_t size) {
  if (size && bytes[0] != 'C')
    return read_document(std::string_view(reinterpret_cast<const char*>(bytes), size));
  BinaryReader header(bytes, size);
  header.check(size >= 16 && std::memcmp(bytes, "CANE2IDX", 8) == 0);
  header.at = 8;
  auto dictionary_size = header.u32();
  std::vector<std::uint8_t> expanded;
  if (dictionary_size == UINT32_MAX) {
    const auto length = header.u32();
    header.check(length >= 12 && length <= 256u * 1024 * 1024 && size - 16 <= std::numeric_limits<unsigned long>::max());
    header.check(length <= (size - 16) * 1032ull);
    expanded.resize(8 + length);
    unsigned long written = length, consumed = static_cast<unsigned long>(size - 16);
    header.check(puff(expanded.data() + 8, &written, bytes + 16, &consumed) == 0 && written == length && consumed == size - 16);
    bytes = expanded.data(); size = expanded.size();
    header = BinaryReader(bytes, size); header.at = 8;
    dictionary_size = header.u32();
  }
  const auto metadata_size = header.u32(), body_size = header.u32();
  const auto end = 20ull + dictionary_size + metadata_size, body_start = (end + 7) & ~7ull;
  header.check(end <= size && body_start <= size && body_size == size - body_start);
  auto dictionary = read_json(std::string_view(reinterpret_cast<const char*>(bytes + 20), dictionary_size));
  std::vector<std::string> strings; strings.reserve(dictionary.array().size());
  for (const auto& value : dictionary.array()) strings.push_back(value.string());
  BinaryReader reader(bytes + 20 + dictionary_size, metadata_size, &strings);
  auto metadata = read_metadata(reader); reader.check(reader.at == reader.size);
  Document out{std::move(metadata.model), {}};
  for (const auto& view : metadata.views.array()) {
    const auto& type = view.at("type").string(); const auto& encoding = view.at("encoding").string();
    const auto offset = view.at("offset").uint(), count = view.at("length").uint(), declared_bytes = view.at("bytes").uint();
    const bool packed = encoding == "packed" || encoding == "curves";
    const std::size_t width = encoding == "f64" || encoding == "curves" ? 8 : encoding == "f32" || encoding == "u32" ? 4 : encoding == "u16" ? 2 : 1;
    const std::size_t length = packed ? declared_bytes : std::size_t(count) * width;
    reader.check(offset <= body_size && length <= body_size - offset && offset % width == 0);
    reader.check(packed || !declared_bytes || length == declared_bytes);
    out.buffers.push_back(read_buffer(type, encoding, bytes + body_start + offset, length, count));
  }
  return out;
}

}
