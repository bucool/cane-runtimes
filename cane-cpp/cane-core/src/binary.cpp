#include "document.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace cane::format {

std::uint32_t BinaryReader::uint() {
  std::uint32_t value = 0;
  for (int shift = 0; shift <= 28; shift += 7) {
    const auto b = byte(); check(shift < 28 || b < 16);
    value |= std::uint32_t(b & 127) << shift;
    if (!(b & 128)) return value;
  }
  error();
}
double BinaryReader::number() {
  const auto tag = byte();
  if (tag >= 16) return tag - 16;
  if (tag == 8) return uint();
  if (tag == 9) return -double(uint());
  check(tag == 3 || tag == 4);
  const double value = tag == 3 ? f32() : f64(); check(std::isfinite(value)); return value;
}
double BinaryReader::integer() {
  const double value = number(); check(value == std::trunc(value) && std::abs(value) <= 9007199254740991.0); return value;
}

static std::vector<double> read_packed(BinaryReader& reader, std::size_t length) {
  const auto* tags = reader.bytes((length + 3) / 4);
  std::vector<double> out(length);
  for (std::size_t i = 0; i < length; ++i) switch ((tags[i / 4] >> ((i % 4) * 2)) & 3) {
    case 1: out[i] = 1; break;
    case 2: out[i] = reader.f32(); break;
    case 3: out[i] = reader.f64(); break;
  }
  reader.check(reader.at == reader.size);
  return out;
}

static std::vector<double> read_curves(BinaryReader& r, std::size_t length) {
  const auto segments = r.u32(), info = r.u32(), time_count = info >> 1;
  r.check(time_count <= (r.size - r.at) / (info & 1 ? 8 : 4));
  std::vector<double> times(time_count);
  for (auto& time : times) time = info & 1 ? r.f64() : r.f32();
  r.check(segments <= r.size - r.at);
  std::vector<std::uint32_t> plan(segments);
  std::vector<std::size_t> offsets(segments + 1);
  std::size_t total = 0, flags_count = 0;
  for (std::size_t s = 0; s < segments; ++s) {
    const auto code = plan[s] = r.uint(), count = code >> 2;
    r.check((code & 3) < 3);
    if ((code & 3) == 2) { r.check(count < s); total += offsets[count + 1] - offsets[count]; }
    else { flags_count += count; total += std::size_t(count) * ((code & 1) ? 9 : 3); }
    r.check(total <= length); offsets[s + 1] = total;
  }
  r.check(total == length);
  const auto* flags = r.bytes(flags_count);
  std::size_t flag = 0;
  std::vector<double> out(length);
  for (std::size_t s = 0; s < segments; ++s) {
    const auto count = plan[s] >> 2; const auto offset = offsets[s];
    if ((plan[s] & 3) == 2) { std::copy_n(out.data() + offsets[count], offsets[count + 1] - offsets[count], out.data() + offset); continue; }
    const int stride = plan[s] & 1 ? 8 : 2; const auto base = offset + count;
    for (std::size_t i = 0; i < count; ++i) {
      const auto t = time_count <= 256 ? r.byte() : time_count <= 65536 ? r.u16() : r.u32();
      r.check(t < time_count); out[offset + i] = times[t];
      const auto f = flags[flag + i]; r.check(!(f & 128));
      const int kind = (f >> 3) & 3;
      out[base + i * stride] = kind == 0 ? double(r.f32()) : kind == 3 ? r.f64() : kind == 2 ? 1 : 0;
    }
    for (std::size_t i = 0; i < count; ++i) {
      const auto f = flags[flag++]; const int mode = f & 7;
      const auto at = base + i * stride, slope = stride == 2 ? at + 1 : at + 5;
      if (!mode) continue;
      if (mode == 2) { out[slope] = r.f64(); continue; }
      if (mode == 5) { r.check(stride == 8); for (int j = 1; j < 8; ++j) out[at + j] = r.f64(); continue; }
      r.check(i + 1 < count);
      const double dt = out[offset + i + 1] - out[offset + i], dv = out[at + stride] - out[at];
      if (mode == 1) { out[slope] = dv / dt; continue; }
      r.check(stride == 8 && (mode == 3 || mode == 4));
      auto control = [&](std::uint32_t base_bits) {
        const auto n = r.uint(), bits = base_bits + ((n >> 1) ^ (0u - (n & 1)));
        float value; std::memcpy(&value, &bits, 4); return double(value);
      };
      const double x1 = control(0x3e800000), x2 = control(0x3f400000);
      const double u = f & 32 ? 0 : r.f32(), v = f & 64 ? 0 : r.f32();
      const double y1 = mode == 3 ? u * dv : u, y2 = mode == 3 ? v * dv : dv + v;
      out[at + 1] = (x1 >= 0 && x1 <= 1 && x2 >= 0 && x2 <= 1 ? 1 : -1) / dt;
      out[at + 2] = 3 * x1; out[at + 3] = 3 * x2 - 6 * x1; out[at + 4] = 1 + 3 * x1 - 3 * x2;
      out[at + 5] = 3 * y1; out[at + 6] = 3 * y2 - 6 * y1; out[at + 7] = dv + 3 * y1 - 3 * y2;
    }
  }
  r.check(r.at == r.size);
  return out;
}

NumericBuffer read_buffer(std::string_view type, std::string_view encoding, const std::uint8_t* data, std::size_t size, std::size_t count) {
  BinaryReader r(data, size);
  if (encoding == "packed" || encoding == "curves") {
    r.check(type == "f64"); return encoding == "packed" ? read_packed(r, count) : read_curves(r, count);
  }
  const std::size_t width = encoding == "f64" ? 8 : encoding == "f32" || encoding == "u32" ? 4 : encoding == "u16" ? 2 : encoding == "u8" ? 1 : 0;
  r.check(width && count <= size / width && count * width == size);
  if (type == "f64") {
    r.check(encoding == "f64" || encoding == "f32"); std::vector<double> out(count);
    for (auto& value : out) value = width == 8 ? r.f64() : r.f32();
    return out;
  }
  if (type == "f32") {
    r.check(encoding == "f32"); std::vector<float> out(count);
    for (auto& value : out) value = r.f32();
    return out;
  }
  r.check(type == "u32" && (encoding == "u32" || encoding == "u16" || encoding == "u8"));
  std::vector<std::uint32_t> out(count);
  for (auto& value : out) value = width == 4 ? r.u32() : width == 2 ? r.u16() : r.byte();
  return out;
}

}
