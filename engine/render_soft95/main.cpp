// [1995-verified] Draws the 1995 map on the CPU the way PREY.EXE does: palette textures,
// baked light through the colour map, smaller textures far away, and its sky. At 320x200
// it is compared with pictures from the program itself; see docs/PROTOTYPE95.md.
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

// The part of a convex polygon with side * (z - at) >= 0.
std::vector<Corner> cutAtDepth(const std::vector<Corner>& in, double at, double side) {
  std::vector<Corner> out;
  for (size_t i = 0; i < in.size(); ++i) {
    const Corner &m = in[i], &n = in[(i + 1) % in.size()];
    bool a = side * (m.z - at) >= 0, b = side * (n.z - at) >= 0;
    if (a) out.push_back(m);
    if (a != b) {
      double t = (at - m.z) / (n.z - m.z);
      out.push_back({m.x + (n.x - m.x) * t, m.y + (n.y - m.y) * t, at, m.u + (n.u - m.u) * t, m.v + (n.v - m.v) * t});
    }
  }
  return out;
}

Image render(const Prototype95Assets& a, const Camera95& cam, int w, int h) {
  Image im{w, h, std::vector<unsigned char>(size_t(w) * size_t(h) * 3)};
  std::vector<double> nearest(size_t(w) * size_t(h));  // 1/z
  const double focal = w * kFocal, kNear = 64;
  auto paint = [&](size_t at, int color) { std::copy_n(&a.palette[size_t(color) * 3], 3, &im.rgb[at * 3]); };

  // One polygon, all at one texture size. Like the program, a pixel is sampled at its top
  // left corner, and between every 8th pixel the texture runs straight.
  auto fill = [&](const std::vector<Corner>& c, const Tex& tex, const Shade& shade, int level) {
    if (c.size() < 3) return;
    std::vector<double> x(c.size()), y(c.size());
    double area = 0, lowest = h, highest = 0;
    for (size_t i = 0; i < c.size(); ++i) {
      x[i] = w * 0.5 + c[i].x * focal / c[i].z;
      y[i] = h * 0.5 + c[i].y * focal / c[i].z;
      lowest = std::min(lowest, y[i]);
      highest = std::max(highest, y[i]);
    }
    for (size_t i = 0, j = c.size() - 1; i < c.size(); j = i++) area += x[j] * y[i] - x[i] * y[j];
    if (area >= 0) return;  // seen from behind
    // 1/z, u/z and v/z are flat over the picture. Solve them from the plane of the polygon.
    size_t p = 0, q = 1, r = 2;
    double best = 0;
    for (size_t i = 1; i + 1 < c.size(); ++i) {
      double t = std::abs((x[i] - x[0]) * (y[i + 1] - y[0]) - (x[i + 1] - x[0]) * (y[i] - y[0]));
      if (t > best) { best = t; q = i; r = i + 1; }
    }
    if (best < 1e-9) return;
    double det = (x[q] - x[p]) * (y[r] - y[p]) - (x[r] - x[p]) * (y[q] - y[p]);
    struct Plane { double at, dx, dy; double operator()(double px, double py) const { return at + dx * px + dy * py; } };
    auto plane = [&](double fp, double fq, double fr) {
      double dx = ((fq - fp) * (y[r] - y[p]) - (fr - fp) * (y[q] - y[p])) / det;
      double dy = ((fr - fp) * (x[q] - x[p]) - (fq - fp) * (x[r] - x[p])) / det;
      return Plane{fp - dx * x[p] - dy * y[p], dx, dy};
    };
    Plane iz = plane(1 / c[p].z, 1 / c[q].z, 1 / c[r].z);
    Plane uz = plane(c[p].u / c[p].z, c[q].u / c[q].z, c[r].u / c[r].z);
    Plane vz = plane(c[p].v / c[p].z, c[q].v / c[q].z, c[r].v / c[r].z);
    const auto& texels = level ? tex.mips[size_t(level - 1)] : tex.px;
    const int mask = (tex.w >> level) - 1;
    const double maxU = (shade.w - 1) * 16 - 0.001, maxV = (shade.h - 1) * 16 - 0.001;
    for (int py = std::max(0, int(std::ceil(lowest))); py < h && py < highest; ++py) {
      double from = w, to = 0;
      for (size_t i = 0, j = c.size() - 1; i < c.size(); j = i++) {
        if ((y[j] <= py) == (y[i] <= py)) continue;
        double cross = x[j] + (x[i] - x[j]) * (py - y[j]) / (y[i] - y[j]);
        from = std::min(from, cross);
        to = std::max(to, cross);
      }
      int x0 = std::max(0, int(std::ceil(from))), x1 = std::min(w, int(std::ceil(to)));
      auto divide = [&](int px, double& u, double& v) {
        double z = 1 / std::max(iz(px, py), 1e-12);
        u = std::clamp(uz(px, py) * z, 0.0, maxU);
        v = std::clamp(vz(px, py) * z, 0.0, maxV);
      };
      double u0 = 0, v0 = 0, u1, v1;
      if (x0 < x1) divide(x0, u0, v0);
      for (int start = x0; start < x1; start += 8, u0 = u1, v0 = v1) {
        divide(start + 8, u1, v1);
        for (int px = start; px < std::min(start + 8, x1); ++px) {
          size_t at = size_t(py) * size_t(w) + size_t(px);
          double z = iz(px, py), t = (px - start) / 8.0;
          if (z <= nearest[at]) continue;
          nearest[at] = z;
          int u = int(u0 + (u1 - u0) * t), v = int(v0 + (v1 - v0) * t);
          int texel = texels[size_t(((v >> level) & mask) * (mask + 1) + ((u >> level) & mask))];
          paint(at, a.colormap[size_t(blockLight(shade, u >> 4, v >> 4) * 256 + texel)]);
        }
      }
    }
  };

  for (const Poly& p : a.bsp.polys) {
    std::vector<Corner> c;
    for (int id : p.v) {
      V at{a.bsp.x[size_t(id)], a.bsp.y[size_t(id)], a.bsp.z[size_t(id)]}, d = at - cam.eye;
      Corner q{dot(d, cam.right), dot(d, cam.down), dot(d, cam.forward), 0, 0};
      a.uv(p, at, q.u, q.v);
      c.push_back(q);
    }
    c = cutAtDepth(c, kNear, 1);
    for (int level = 0; level <= 6 && c.size() > 2; ++level) {
      double end = levelEnd(level);
      fill(level < 6 ? cutAtDepth(c, end, -1) : c, a.textures.at(p.tex), a.shades.at(p.id), level);
      if (level < 6) c = cutAtDepth(c, end, 1);
    }
  }

  // Sky wherever nothing was drawn.
  const Tex& sky = a.textures.at("PREY22");
  for (int py = 0; py < h; ++py)
    for (int px = 0; px < w; ++px) {
      size_t at = size_t(py) * size_t(w) + size_t(px);
      if (nearest[at] > 0) continue;
      int u, v;
      skyTexel(cam, (px - w * 0.5) * 320 / w, (py - h * 0.5) * 320 / w, u, v);
      paint(at, sky.px[size_t(v * 64 + u)]);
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
