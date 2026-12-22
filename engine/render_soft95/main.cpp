// [1995-verified] Draws the 1995 map on the CPU the way PREY.EXE does: palette textures,
// baked light through the colour map. Differences: it always uses the full-size texture,
// draws in true colour at any size, and leaves out the sky.
#include <array>
#include <charconv>
#include <iostream>

#include "formats.hpp"

namespace {

struct Image {
  int w, h;
  std::vector<unsigned char> rgb;
};

struct Corner { double x, y, z, u, v; };  // camera space, then texels

Image render(const Prototype95Assets& a, const Camera95& cam, int w, int h) {
  Image im{w, h, std::vector<unsigned char>(size_t(w) * size_t(h) * 3)};
  std::vector<double> nearest(size_t(w) * size_t(h));  // 1/z
  const double focal = w * 0.5, kNear = 64;            // 90 degrees across
  for (const Poly& p : a.bsp.polys) {
    const Tex& tex = a.textures.at(p.tex);
    const Shade& shade = a.shades.at(p.id);
    std::vector<Corner> in, c;
    for (int id : p.v) {
      V at{a.bsp.x[size_t(id)], a.bsp.y[size_t(id)], a.bsp.z[size_t(id)]}, d = at - cam.eye;
      Corner q{dot(d, cam.right), dot(d, cam.down), dot(d, cam.forward), 0, 0};
      a.uv(p, at, q.u, q.v);
      in.push_back(q);
    }
    for (size_t i = 0; i < in.size(); ++i) {  // cut at the near plane
      const Corner &m = in[i], &n = in[(i + 1) % in.size()];
      if (m.z >= kNear) c.push_back(m);
      if ((m.z >= kNear) != (n.z >= kNear)) {
        double t = (kNear - m.z) / (n.z - m.z);
        c.push_back({m.x + (n.x - m.x) * t, m.y + (n.y - m.y) * t, kNear, m.u + (n.u - m.u) * t, m.v + (n.v - m.v) * t});
      }
    }
    for (size_t i = 1; i + 1 < c.size(); ++i) {
      const Corner* k[3] = {&c[0], &c[i], &c[i + 1]};
      double x[3], y[3], iz[3];
      for (int j = 0; j < 3; ++j) {
        iz[j] = 1 / k[j]->z;
        x[j] = w * 0.5 + k[j]->x * focal * iz[j];
        y[j] = h * 0.5 + k[j]->y * focal * iz[j];
      }
      double area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
      if (area >= -1e-9) continue;  // seen from behind
      auto lo = [](const double* v, int end) { return std::clamp(int(std::floor(std::clamp(std::min({v[0], v[1], v[2]}), -1.0, end + 1.0))), 0, end); };
      auto hi = [](const double* v, int end) { return std::clamp(int(std::ceil(std::clamp(std::max({v[0], v[1], v[2]}), -1.0, end + 1.0))), 0, end); };
      for (int py = lo(y, h); py < hi(y, h); ++py)
        for (int px = lo(x, w); px < hi(x, w); ++px) {
          double sx = px + 0.5, sy = py + 0.5;
          double b1 = ((sx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (sy - y[0])) / area;
          double b2 = ((x[1] - x[0]) * (sy - y[0]) - (sx - x[0]) * (y[1] - y[0])) / area, b0 = 1 - b1 - b2;
          if (b0 < 0 || b1 < 0 || b2 < 0) continue;
          double z = b0 * iz[0] + b1 * iz[1] + b2 * iz[2];
          size_t at = size_t(py) * size_t(w) + size_t(px);
          if (z <= nearest[at]) continue;
          nearest[at] = z;
          double u = (b0 * k[0]->u * iz[0] + b1 * k[1]->u * iz[1] + b2 * k[2]->u * iz[2]) / z;
          double v = (b0 * k[0]->v * iz[0] + b1 * k[1]->v * iz[1] + b2 * k[2]->v * iz[2]) / z;
          int tu = int(std::floor(u)) & (tex.w - 1), tv = int(std::floor(v)) & (tex.h - 1);
          double gu = std::clamp(u / 16, 0.0, shade.w - 1.001), gv = std::clamp(v / 16, 0.0, shade.h - 1.001);
          int iu = int(gu), iv = int(gv);
          double fu = gu - iu, fv = gv - iv;
          auto s = [&](int du, int dv) { return double(shadeSample(shade.light[size_t((iv + dv) * shade.w + iu + du)])); };
          double light = (s(0, 0) * (1 - fu) + s(1, 0) * fu) * (1 - fv) + (s(0, 1) * (1 - fu) + s(1, 1) * fu) * fv;
          int index = a.colormap[size_t(int(light) >> 3) * 256 + tex.px[size_t(tv * tex.w + tu)]];
          std::copy_n(&a.palette[size_t(index) * 3], 3, &im.rgb[at * 3]);
        }
    }
  }
  return im;
}

int number(const std::string& s) {
  int v = 0;
  auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), v);
  if (error != std::errc() || end != s.data() + s.size() || v < 0 || v > 1000000) throw std::runtime_error("bad number: " + s);
  return v;
}

const char* kUsage =
    "usage: prey_soft95 [--asset-root=DIR] [--output=FILE.ppm] [--size=WxH] [--demo=FILE.DMO --frame=N]\n"
    "Without --output it only checks the files.\n";

}  // namespace

int main(int argc, char** argv) {
  try {
    std::string root = "assets/1995_original", output, demo;
    int w = 1280, h = 720, frame = 0;
    for (int i = 1; i < argc; ++i) {
      std::string s = argv[i], value;
      size_t eq = s.find('=');
      if (eq != std::string::npos) { value = s.substr(eq + 1); s.resize(eq); }
      size_t x = value.find('x');
      if (s == "--asset-root") root = value;
      else if (s == "--output") output = value;
      else if (s == "--demo") demo = value;
      else if (s == "--frame") frame = number(value);
      else if (s == "--size" && x != std::string::npos) { w = number(value.substr(0, x)); h = number(value.substr(x + 1)); }
      else if (s == "--help") { std::cout << kUsage; return 0; }
      else throw std::runtime_error("unknown option " + std::string(argv[i]) + "\n" + kUsage);
    }
    if (w < 16 || h < 16 || w > 8192 || h > 8192) throw std::runtime_error("bad --size");
    auto assets = loadPrototype95(root);
    std::cout << "[1995-verified] " << assets.textures.size() << " textures, " << assets.bsp.x.size() << " vertices, "
              << assets.bsp.polys.size() << " polygons, " << assets.shades.size() << " light maps\n";
    if (output.empty()) return 0;
    Camera95 camera = startCamera(assets.bsp);
    if (!demo.empty()) {
      auto frames = loadDemo(demo);
      if (size_t(frame) >= frames.size()) throw std::runtime_error("the demo has " + std::to_string(frames.size()) + " frames");
      camera = frames[size_t(frame)];
    }
    Image im = render(assets, camera, w, h);
    std::ofstream out(output, std::ios::binary);
    out << "P6\n" << w << ' ' << h << "\n255\n";
    out.write(reinterpret_cast<const char*>(im.rgb.data()), std::streamsize(im.rgb.size()));
    if (!out) throw std::runtime_error("cannot write " + output);
    std::cout << "rendered " << output << "\n";
  } catch (const std::exception& e) {
    std::cerr << "error: " << e.what() << '\n';
    return 1;
  }
}
