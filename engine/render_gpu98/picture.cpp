#include "picture.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace prey {

Picture decodePicture(const std::vector<uint8_t>& f, const std::string& name) {
  auto fail = [&](const char* why) -> void { throw std::runtime_error("picture " + name + ": " + why); };
  auto byte = [&](size_t at) {
    if (at >= f.size()) fail("file is cut short");
    return uint32_t(f[at]);
  };
  auto u16 = [&](size_t at) { return byte(at) | byte(at + 1) << 8; };
  auto u32 = [&](size_t at) { return u16(at) | u16(at + 2) << 16; };
  Picture p;
  auto start = [&](int64_t w, int64_t h) {
    if (w < 1 || h < 1 || w > 4096 || h > 4096) fail("size is not between 1 and 4096");
    p.w = int(w);
    p.h = int(h);
    p.rgba.assign(size_t(w * h) * 4, 255);
  };
  auto put = [&](int x, int y, size_t bgr) {
    uint8_t* to = &p.rgba[(size_t(y) * size_t(p.w) + size_t(x)) * 4];
    for (size_t i = 0; i < 3; ++i) to[i] = uint8_t(byte(bgr + 2 - i));
  };
  if (f.size() > 2 && f[0] == 'B' && f[1] == 'M') {
    size_t pixels = u32(10), header = u32(14);
    int32_t w = int32_t(u32(18)), h = int32_t(u32(22));
    uint32_t bits = u16(28);
    if (header < 40 || u32(30) != 0) fail("only plain, uncompressed BMP files can be read");
    if (bits != 8 && bits != 24) fail("BMP must have 8 or 24 bits");
    bool upsideDown = h > 0;  // the usual order
    start(w, upsideDown ? int64_t(h) : -int64_t(h));
    size_t row = (size_t(p.w) * bits / 8 + 3) & ~size_t(3);
    for (int y = 0; y < p.h; ++y)
      for (int x = 0; x < p.w; ++x) {
        size_t at = pixels + size_t(upsideDown ? p.h - 1 - y : y) * row + size_t(x) * bits / 8;
        put(x, y, bits == 8 ? 14 + header + byte(at) * 4 : at);
      }
    return p;
  }
  // TGA has no mark at the start, so everything else must make sense.
  if (f.size() < 18 || f[1] != 0 || (f[2] != 2 && f[2] != 10) || (f[16] != 24 && f[16] != 32)) fail("not a BMP, nor a 24 or 32 bit TGA");
  start(u16(12), u16(14));
  size_t at = 18 + size_t(f[0]), step = f[16] / 8;
  bool packed = f[2] == 10, fromTop = f[17] & 0x20, fromRight = f[17] & 0x10;
  int left = 0;
  bool same = false;
  for (int i = 0; i < p.w * p.h; ++i) {
    if (packed && left == 0) {
      uint32_t head = byte(at++);
      same = head & 0x80;
      left = int(head & 0x7f) + 1;
    }
    int x = i % p.w, y = i / p.w;
    put(fromRight ? p.w - 1 - x : x, fromTop ? y : p.h - 1 - y, at);
    --left;
    if (!packed || !same || left == 0) at += step;
  }
  return p;
}

Picture loadPicture(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("picture " + path + ": cannot open");
  return decodePicture({std::istreambuf_iterator<char>(in), {}}, path);
}

std::vector<uint8_t> resizeTile(const Picture& p, int size, float gain) {
  std::vector<uint8_t> out(size_t(size) * size_t(size) * 4, 255);
  auto wrap = [](int v, int n) { return ((v % n) + n) % n; };
  for (int y = 0; y < size; ++y)
    for (int x = 0; x < size; ++x) {
      float fx = (float(x) + .5f) * float(p.w) / float(size) - .5f, fy = (float(y) + .5f) * float(p.h) / float(size) - .5f;
      int ix = int(std::floor(fx)), iy = int(std::floor(fy));
      float a = fx - float(ix), b = fy - float(iy);
      for (size_t i = 0; i < 3; ++i) {
        auto at = [&](int u, int v) { return float(p.rgba[(size_t(wrap(v, p.h)) * size_t(p.w) + size_t(wrap(u, p.w))) * 4 + i]); };
        float v = (at(ix, iy) * (1 - a) + at(ix + 1, iy) * a) * (1 - b) + (at(ix, iy + 1) * (1 - a) + at(ix + 1, iy + 1) * a) * b;
        out[(size_t(y) * size_t(size) + size_t(x)) * 4 + i] = uint8_t(std::clamp(v * gain, 0.0f, 255.0f) + .5f);
      }
    }
  return out;
}

}  // namespace prey
