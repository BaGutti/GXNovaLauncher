// hair_find.h

#include "hair_find.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <map>
#include <numeric>
#include <set>
#include <stdexcept>
#include <unordered_map>

namespace gh {
namespace {

using Span = std::span<const uint8_t>;
using V3 = std::array<double, 3>;

[[noreturn]] void Fail(const char* what) { throw std::runtime_error(what); }
uint32_t W(Span b, size_t at) {
  if (at + 4 > b.size()) Fail("a read past the skin's end");
  return BE32(b, at);
}
uint16_t H(Span b, size_t at) {
  if (at + 2 > b.size()) Fail("a read past the skin's end");
  return BE16(b, at);
}
double Half(uint16_t h) {
  const int e = h >> 10 & 31, m = h & 1023;
  const double v = e == 0 ? std::ldexp(m, -24) : e == 31 ? 0.0 : std::ldexp(m + 1024, e - 25);
  return h & 0x8000 ? -v : v;
}

// A mesh as this needs it: its places, UVs and triangles, and its weights on the head, on the head's own bones (the jaw,
// the lids...) and on the whole.
struct Mesh {
  uint32_t material = 0;
  std::vector<V3> pos;
  std::vector<std::array<double, 2>> uv;
  std::vector<float> head, face;
  std::vector<uint32_t> tri;
};

std::vector<Mesh> ReadMeshes(Span b, int head, const std::set<int>& face_bones) {
  const size_t s0 = (0x80 + size_t(W(b, 0x84)) + 0x7F) & ~size_t(0x7F), base = s0 + 0x20;
  const uint32_t n = W(b, s0 + 0x4C);
  const size_t r0 = s0 + W(b, s0 + 0x80);
  if (n > 4096) Fail("a skin's mesh count not understood");
  std::vector<Mesh> out(n);
  for (uint32_t i = 0; i < n; ++i) {
    Mesh& m = out[i];
    const size_t r = r0 + 0x90 * size_t(i);
    m.material = W(b, r + 0x50);
    const uint32_t vcount = W(b, r + 0x7C) >> 16, icount = W(b, r + 0x78), stride = W(b, r + 0x1C) >> 24;
    const size_t a = base + W(b, r + 0x18), idx = base + W(b, r + 0x30), c = base + W(b, r + 0x68);
    if (stride < 8) Fail("a mesh's first stream not understood");
    for (uint32_t v = 0; v < vcount; ++v) {
      m.uv.push_back({Half(H(b, a + size_t(stride) * v + 4)), Half(H(b, a + size_t(stride) * v + 6))});
    }
    for (uint32_t t = 0; t + 2 < icount; t += 3) {
      uint32_t q[3];
      for (int k = 0; k < 3; ++k) q[k] = H(b, idx + 2 * size_t(t + k));
      if (q[0] >= vcount || q[1] >= vcount || q[2] >= vcount) Fail("an index past its mesh's vertices");
      m.tri.insert(m.tri.end(), q, q + 3);
    }
    uint32_t classes[4];
    for (int k = 0; k < 4; ++k) classes[k] = W(b, c - 0x10 + 4 * size_t(k));
    size_t p = c;
    for (uint32_t g = 0; m.pos.size() < vcount; ++g) {
      const uint32_t count = W(b, p);
      if (count == 0 || p + 16 + 32 * size_t(count) > b.size()) Fail("a mesh's skinning group not understood");
      const int kinds = g < classes[1] ? 1 : g < classes[1] + classes[2] ? 2 : 3;
      for (uint32_t j = 0; j < count; ++j) {
        const size_t at = p + 16 + 32 * size_t(j);
        m.pos.push_back({BEF(b, at), BEF(b, at + 4), BEF(b, at + 8)});
        const double w1 = H(b, at + 12) / 65535.0, w0 = H(b, at + 14) / 65535.0;
        const double w[3] = {kinds == 1 ? 1.0 : w0, kinds == 1 ? 0.0 : kinds == 2 ? 1.0 - w0 : w1,
                             kinds == 3 ? 1.0 - w0 - w1 : 0.0};
        double on_head = 0, on_face = 0;
        for (int k = 0; k < kinds; ++k) {
          const int bone = b[p + 4 + size_t(k)];
          if (bone == head) on_head += w[k];
          else if (face_bones.contains(bone)) on_face += w[k];
        }
        m.head.push_back(float(on_head));
        m.face.push_back(float(on_face));
      }
      p += 16 + 32 * size_t(count);
    }
    m.pos.resize(vcount);
    m.head.resize(vcount);
    m.face.resize(vcount);
  }
  return out;
}

// The skin's materials: the textures each names, by the material's key (SkinTextureKeys's layout).
std::map<uint32_t, std::vector<uint32_t>> Materials(Span b) {
  std::map<uint32_t, std::vector<uint32_t>> out;
  const uint32_t count = H(b, 0x82);
  size_t at = 0x90;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t size = W(b, at + 0x94), n = W(b, at + 0x88), first = W(b, at + 0x8C);
    if (size < 0xA0) Fail("a skin's materials not understood");
    std::vector<uint32_t>& keys = out[W(b, at)];
    for (uint32_t k = 0; k < n && k < 32; ++k) keys.push_back(W(b, at + first + 4 * size_t(k)));
    at += size;
  }
  return out;
}

// What a texture looks like by its mean: a color, a normal map (mostly blue and even), or a darker blue in a flat normal
// map's proportions, half as much red and green as blue. Some characters' maps were darkened so (Axel Steel's 91, 91, 197).
enum class Look { kColor, kNormalMap, kDarkMap };
Look LookOf(const Image& t) {
  double sum[3] = {};
  size_t n = 0;
  for (int y = 0; y < t.height; y += 8) {
    for (int x = 0; x < t.width; x += 8, ++n) {
      for (int c = 0; c < 3; ++c) sum[c] += t.rgba[(size_t(y) * size_t(t.width) + size_t(x)) * 4 + size_t(c)];
    }
  }
  if (!n) return Look::kNormalMap;
  const double r = sum[0] / double(n), g = sum[1] / double(n), b = sum[2] / double(n);
  if (b > 190 && std::fabs(r - 128) < 30 && std::fabs(g - 128) < 30) return Look::kNormalMap;
  if (b > 160 && std::fabs(r / b - 0.5) < 0.12 && std::fabs(g / b - 0.5) < 0.12) return Look::kDarkMap;
  return Look::kColor;
}

// A color's lightness and its two opponent axes: distances between colors, cheaply.
V3 Opponent(const V3& c) {
  return {(c[0] + c[1] + c[2]) / 3 * 0.6, (c[0] - c[1]) * 1.4, (c[0] + c[1]) / 2 - c[2]};
}
double Distance(const V3& a, const V3& b) {
  return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

struct Triangle {
  uint32_t mesh, island;
  V3 centre, color;
  double area, head, face;
  bool seen;
};

V3 MedianColor(const std::vector<Triangle>& all, const std::vector<uint8_t>& in) {
  V3 out{};
  for (int c = 0; c < 3; ++c) {
    std::vector<std::pair<double, double>> v;
    double sum = 0;
    for (size_t i = 0; i < all.size(); ++i) {
      if (!in[i]) continue;
      v.push_back({all[i].color[size_t(c)], all[i].area});
      sum += all[i].area;
    }
    std::sort(v.begin(), v.end());
    double at = 0;
    for (const auto& [x, area] : v) {
      at += area;
      out[size_t(c)] = x;
      if (at >= sum / 2) break;
    }
  }
  return out;
}

}  // namespace

FoundHair FindHair(Span skin, const Skeleton& s, const std::function<Image(uint32_t key)>& texture) {
  FoundHair out;
  const std::vector<Mat4> worlds = Worlds(s);
  std::unordered_map<uint32_t, int> index;
  for (int i = 0; i < s.count; ++i) index.emplace(s.names[size_t(i)], i);
  const auto bone = [&](const char* name) {
    const auto it = index.find(Key(name));
    return it == index.end() ? -1 : it->second;
  };
  const auto at = [&](int b) { return V3{worlds[size_t(b)].m[3][0], worlds[size_t(b)].m[3][1], worlds[size_t(b)].m[3][2]}; };
  const int head = bone("Bone_Head"), neck_bone = bone("Bone_Neck"), left = bone("Bone_Eye_L"), right = bone("Bone_Eye_R");
  if (head < 0 || neck_bone < 0 || left < 0 || right < 0) {
    out.report = "no head, neck or eye bone";
    return out;
  }
  const V3 el = at(left), er = at(right), neck = at(neck_bone);
  const V3 eye = {(el[0] + er[0]) / 2, (el[1] + er[1]) / 2, (el[2] + er[2]) / 2};
  std::set<int> under = {head};
  for (bool more = true; more;) {
    more = false;
    for (int i = 0; i < s.count; ++i) {
      const auto it = index.find(s.parents[size_t(i)]);
      if (it != index.end() && it->second != i && under.contains(it->second)) more |= under.insert(i).second;
    }
  }
  under.erase(head);

  const std::vector<Mesh> meshes = ReadMeshes(skin, head, under);
  const auto materials = Materials(skin);
  for (const Mesh& m : meshes) {
    out.vertices.emplace_back(m.pos.size(), uint8_t(0));
    out.triangles.emplace_back();
    out.materials.push_back(m.material);
  }

  // The triangles, each with its color (its texture at four places) and its island.
  std::vector<Triangle> tris;
  std::vector<uint32_t> first_vertex;
  size_t total = 0;
  for (const Mesh& m : meshes) {
    first_vertex.push_back(uint32_t(total));
    total += m.pos.size();
  }
  std::vector<uint32_t> group(total);
  std::iota(group.begin(), group.end(), 0u);
  const auto find = [&](uint32_t x) {
    while (group[x] != x) x = group[x] = group[group[x]];
    return x;
  };
  struct Picture {
    Image image;
    Look look = Look::kColor;
  };
  std::map<uint32_t, Picture> pictures;
  double top = 0;
  for (size_t mi = 0; mi < meshes.size(); ++mi) {
    const Mesh& m = meshes[mi];
    for (size_t v = 0; v < m.pos.size(); ++v) {
      if (m.head[v] + m.face[v] > 0.5f) top = std::max(top, m.pos[v][1]);
    }
    // Its color: the first of its textures that is no normal map. A material has one such map, so a dark blue one counts as
    // it only before any other was seen, and gives the color itself when nothing else does.
    const Image *picture = nullptr, *dark = nullptr;
    if (const auto it = materials.find(m.material); it != materials.end()) {
      bool mapped = false;
      for (uint32_t key : it->second) {
        auto [p, made] = pictures.try_emplace(key);
        if (made) {
          p->second.image = texture(key);
          p->second.look = LookOf(p->second.image);
        }
        if (p->second.image.width <= 0 || p->second.image.height <= 0) continue;
        const bool map = p->second.look == Look::kNormalMap || (p->second.look == Look::kDarkMap && !mapped);
        if (!map) {
          picture = &p->second.image;
          break;
        }
        mapped = true;
        if (p->second.look == Look::kDarkMap && !dark) dark = &p->second.image;
      }
      if (!picture) picture = dark;
    }
    for (size_t t = 0; t < m.tri.size(); t += 3) {
      const uint32_t q[3] = {m.tri[t], m.tri[t + 1], m.tri[t + 2]};
      const V3 &a = m.pos[q[0]], &b = m.pos[q[1]], &c = m.pos[q[2]];
      Triangle x{};
      x.mesh = uint32_t(mi);
      for (size_t k = 0; k < 3; ++k) x.centre[k] = (a[k] + b[k] + c[k]) / 3;
      const V3 u = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, w = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
      const V3 n = {u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]};
      x.area = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) / 2;
      x.head = (m.head[q[0]] + m.head[q[1]] + m.head[q[2]]) / 3;
      x.face = (m.face[q[0]] + m.face[q[1]] + m.face[q[2]]) / 3;
      V3 rgb = {160, 160, 160};
      double alpha = 160;
      if (picture) {
        static constexpr double kPlaces[4][3] = {{1 / 3.0, 1 / 3.0, 1 / 3.0}, {.6, .2, .2}, {.2, .6, .2}, {.2, .2, .6}};
        rgb = {};
        alpha = 0;
        for (const auto& place : kPlaces) {
          double st[2] = {};
          for (size_t k = 0; k < 3; ++k) {
            st[0] += m.uv[q[k]][0] * place[k];
            st[1] += m.uv[q[k]][1] * place[k];
          }
          const int px = std::clamp(int((st[0] - std::floor(st[0])) * picture->width), 0, picture->width - 1);
          const int py = std::clamp(int((st[1] - std::floor(st[1])) * picture->height), 0, picture->height - 1);
          const uint8_t* texel = picture->rgba.data() + (size_t(py) * size_t(picture->width) + size_t(px)) * 4;
          for (size_t k = 0; k < 3; ++k) rgb[k] += texel[k] / 4.0;
          alpha += texel[3] / 4.0;
        }
      }
      x.color = Opponent(rgb);
      x.seen = alpha > 20;
      for (int k = 1; k < 3; ++k) group[find(first_vertex[mi] + q[k])] = find(first_vertex[mi] + q[0]);
      tris.push_back(x);
    }
  }
  {
    size_t i = 0;
    for (size_t mi = 0; mi < meshes.size(); ++mi) {
      for (size_t t = 0; t < meshes[mi].tri.size(); t += 3) tris[i++].island = find(first_vertex[mi] + meshes[mi].tri[t]);
    }
  }

  // How much of the middle of the face each island holds: of 12 lines from the neck's bone up to the eyes' height, each
  // straight ahead, those that cross it (a bit a line).
  constexpr int kLines = 12;
  std::map<uint32_t, uint32_t> crossed;
  for (size_t mi = 0; mi < meshes.size(); ++mi) {
    const Mesh& m = meshes[mi];
    for (size_t t = 0; t < m.tri.size(); t += 3) {
      const V3 &a = m.pos[m.tri[t]], &b = m.pos[m.tri[t + 1]], &c = m.pos[m.tri[t + 2]];
      const double flat = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]);
      if (std::fabs(flat) < 1e-12) continue;
      for (int l = 0; l < kLines; ++l) {
        const double x = eye[0] + 0.002, y = neck[1] + (eye[1] - neck[1]) * (l + 0.5) / kLines;
        const double u = ((x - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (y - a[1])) / flat;
        const double w = ((b[0] - a[0]) * (y - a[1]) - (x - a[0]) * (b[1] - a[1])) / flat;
        if (u < 0 || w < 0 || u + w > 1) continue;
        if (a[2] + u * (b[2] - a[2]) + w * (c[2] - a[2]) > neck[2]) crossed[find(first_vertex[mi] + m.tri[t])] |= 1u << l;
      }
    }
  }
  const auto holds_middle = [&](uint32_t island) {
    const auto it = crossed.find(island);
    return it != crossed.end() && std::popcount(it->second) * 4 >= kLines;
  };

  const double height = std::max(top - neck[1], 0.05);  // the head's
  std::vector<uint8_t> crown(tris.size()), skin_of(tris.size());
  size_t crowns = 0, skins = 0;
  for (size_t i = 0; i < tris.size(); ++i) {
    const Triangle& t = tris[i];
    crown[i] = t.head > 0.5 && t.seen && t.centre[1] > eye[1] + 0.35 * (top - eye[1]) && t.centre[2] < eye[2] - 0.15 * height;
    skin_of[i] = t.face > 0.5 && t.seen && t.centre[1] < eye[1] && t.centre[1] > neck[1];
    crowns += crown[i];
    skins += skin_of[i];
  }
  if (crowns < 6) {
    out.report = "no crown of the head found";
    return out;
  }
  // A mesh with more of the crown than of the face is the hair's: its locks before the face, weighted to the face's
  // bones, or to others under the head's, are no skin (Claire Walker's made her brown hair "the skin's color"). Unless
  // nothing else is left to tell the skin by.
  std::vector<size_t> of_crown(meshes.size()), of_skin(meshes.size());
  {
    for (size_t i = 0; i < tris.size(); ++i) {
      of_crown[tris[i].mesh] += crown[i];
      of_skin[tris[i].mesh] += skin_of[i];
    }
    size_t left_over = 0;
    for (size_t m = 0; m < meshes.size(); ++m) left_over += of_crown[m] > of_skin[m] ? 0 : of_skin[m];
    if (left_over >= 6) {
      for (size_t i = 0; i < tris.size(); ++i) {
        Triangle& t = tris[i];
        if (of_crown[t.mesh] <= of_skin[t.mesh]) continue;
        skin_of[i] = 0;
        t.head += t.face;  // a ponytail on a bone of its own under the head's
        t.face = 0;
      }
      skins = left_over;
    }
  }
  const V3 hair_color = MedianColor(tris, crown);
  V3 skin_color = skins >= 6 ? MedianColor(tris, skin_of) : V3{999, 0, 0};
  // Before it is called bald: long hair weighted to the face's bones can have more of the "face" than of the crown, and
  // was compared with itself (Casey Lynch's). The skin is then what holds the middle of the face, and a mesh with some
  // of the crown and nothing of that middle is the hair's.
  if (Distance(hair_color, skin_color) < 18) {
    std::vector<uint8_t> holds(meshes.size()), face_of(tris.size());
    size_t faces = 0;
    for (const Triangle& t : tris) holds[t.mesh] |= uint8_t(holds_middle(t.island));
    for (size_t i = 0; i < tris.size(); ++i) {
      face_of[i] = skin_of[i] && holds_middle(tris[i].island);
      faces += face_of[i];
    }
    const V3 face_color = faces >= 6 ? MedianColor(tris, face_of) : skin_color;
    if (Distance(hair_color, face_color) >= 18) {
      skin_color = face_color;
      for (Triangle& t : tris) {
        if (holds[t.mesh] || of_crown[t.mesh] < 6) continue;
        of_skin[t.mesh] = 0;
        t.head += t.face;
        t.face = 0;
      }
    }
  }
  if (Distance(hair_color, skin_color) < 18) {
    out.report = "the crown is the skin's color: bald";
    return out;
  }

  // The islands: how much of each is of the hair's color, hangs from the head and from the face's bones, how high
  // it reaches. One that holds the middle of the face, a quarter of its lines, is the face's or the neck's skin (or a mask,
  // a beard), whatever its color: hair falls at the sides. A bald head and a yellow one were taken for hair without this.
  struct Island {
    double area = 0, like = 0, head = 0, face = 0, high = -1e9;
    bool fits = false, hair = false;
  };
  std::map<uint32_t, Island> islands;
  for (size_t i = 0; i < tris.size(); ++i) {
    const Triangle& t = tris[i];
    Island& s2 = islands[t.island];
    const double d = Distance(t.color, hair_color);
    s2.area += t.area;
    if (d < 38 && d < Distance(t.color, skin_color) && t.face < 0.3) s2.like += t.area;
    s2.head += t.area * t.head;
    s2.face += t.area * t.face;
  }
  for (size_t mi = 0; mi < meshes.size(); ++mi) {
    const Mesh& m = meshes[mi];
    for (size_t t = 0; t < m.tri.size(); t += 3) {
      Island& s2 = islands[find(first_vertex[mi] + m.tri[t])];
      const V3 &a = m.pos[m.tri[t]], &b = m.pos[m.tri[t + 1]], &c = m.pos[m.tri[t + 2]];
      for (const V3* p : {&a, &b, &c}) {
        s2.high = std::max(s2.high, (*p)[1]);
      }
    }
  }
  std::vector<uint32_t> next;
  bool bald = false;
  for (auto& [id, i] : islands) {
    const double area = std::max(i.area, 1e-12);
    i.fits = i.like / area > 0.6 && i.face / area < 0.25;
    if (i.fits && holds_middle(id)) {
      i.fits = false;
      bald = true;
    }
    i.hair = i.fits && i.high > eye[1] && i.head / area > 0.15;
    if (i.hair) next.push_back(id);
  }
  // What shares its mesh with such hair, a mesh more of the crown than of the face, goes with it whatever its color:
  // the ribbons on Chun-Li's buns, the other pigtail of Snow Miku. Never what holds the face.
  std::map<uint32_t, uint32_t> mesh_of;
  for (const Triangle& t : tris) mesh_of.emplace(t.island, t.mesh);
  std::set<uint32_t> hair_meshes;
  for (uint32_t id : next) {
    if (const uint32_t m = mesh_of.at(id); of_crown[m] > of_skin[m]) hair_meshes.insert(m);
  }
  for (auto& [id, i] : islands) {
    const double area = std::max(i.area, 1e-12);
    const bool holds_face = i.face / area >= 0.25 || holds_middle(id);
    if (i.fits || holds_face || !hair_meshes.contains(mesh_of.at(id))) continue;
    i.fits = true;
    i.hair = i.high > eye[1] && i.head / area > 0.15;
    if (i.hair) next.push_back(id);
  }
  // And the islands that fit and touch one of those (their vertices in the same 4 mm).
  std::map<std::array<int, 3>, std::vector<uint32_t>> cells;
  std::map<uint32_t, std::set<uint32_t>> touching;
  for (size_t mi = 0; mi < meshes.size(); ++mi) {
    for (size_t v = 0; v < meshes[mi].pos.size(); ++v) {
      const uint32_t id = find(first_vertex[mi] + uint32_t(v));
      const auto it = islands.find(id);
      if (it == islands.end() || !it->second.fits) continue;
      const V3& p = meshes[mi].pos[v];
      std::vector<uint32_t>& cell = cells[{int(std::lround(p[0] / .004)), int(std::lround(p[1] / .004)), int(std::lround(p[2] / .004))}];
      if (std::find(cell.begin(), cell.end(), id) == cell.end()) cell.push_back(id);
    }
  }
  for (const auto& [place, ids] : cells) {
    for (uint32_t a : ids) {
      for (uint32_t b : ids) {
        if (a != b) touching[a].insert(b);
      }
    }
  }
  while (!next.empty()) {
    const uint32_t id = next.back();
    next.pop_back();
    for (uint32_t o : touching[id]) {
      Island& i = islands[o];
      if (i.hair || i.high <= neck[1] - 0.1 * height || i.head <= 0) continue;
      i.hair = true;
      next.push_back(o);
    }
  }
  std::vector<V3> cap;
  std::vector<double> xs;
  double low_z = 1e9, high_z = -1e9;
  for (size_t mi = 0; mi < meshes.size(); ++mi) {
    const Mesh& m = meshes[mi];
    for (size_t t = 0; t < m.tri.size(); t += 3) {
      if (!islands[find(first_vertex[mi] + m.tri[t])].hair) continue;
      for (size_t k = 0; k < 3; ++k) {
        out.triangles[mi].push_back(m.tri[t + k]);
        out.vertices[mi][m.tri[t + k]] = 1;
      }
    }
    for (size_t v = 0; v < m.pos.size(); ++v) {
      if (!out.vertices[mi][v]) continue;
      ++out.count;
      if (m.pos[v][1] <= eye[1]) continue;
      cap.push_back(m.pos[v]);
      xs.push_back(m.pos[v][0]);
      low_z = std::min(low_z, m.pos[v][2]);
      high_z = std::max(high_z, m.pos[v][2]);
    }
  }
  if (out.count < 30 || cap.empty()) {
    out.count = 0;
    for (auto& v : out.vertices) std::fill(v.begin(), v.end(), uint8_t(0));
    for (auto& t : out.triangles) t.clear();
    out.report = bald ? "bald: what has the crown's color holds the face" : "no hair of the crown's color apart from the body";
    return out;
  }
  std::nth_element(xs.begin(), xs.begin() + ptrdiff_t(xs.size() / 2), xs.end());
  out.centre = {xs[xs.size() / 2], eye[1], (low_z + high_z) / 2};
  std::vector<double> d;
  for (const V3& p : cap) d.push_back(Distance(p, out.centre));
  std::sort(d.begin(), d.end());
  out.radius = d[std::min(d.size() - 1, size_t(double(d.size() - 1) * 0.8))];
  // Buns and pigtails above the eyes are no scalp: a head they widen is measured along its middle.
  std::vector<double> middle;
  for (const V3& p : cap) {
    if (std::fabs(p[0] - out.centre[0]) < 0.03) middle.push_back(Distance(p, out.centre));
  }
  std::sort(middle.begin(), middle.end());
  if (middle.size() >= 20) {
    const double along = middle[size_t(double(middle.size() - 1) * 0.8)];
    if (out.radius > 1.2 * along) out.radius = along;
  }
  out.eyes = eye[1];
  char text[96];
  std::snprintf(text, sizeof text, "%zu vertices, the scalp %.0f cm round", out.count, out.radius * 100);
  out.report = text;
  return out;
}

}  // namespace gh
