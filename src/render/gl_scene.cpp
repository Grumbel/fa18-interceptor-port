#include "render/gl_scene.hpp"
#include "render/cockpit.hpp"
#include "render/ground_detail.hpp"

#include "native/terrain.hpp"
#include "native/mesh_viewer.hpp"
#include "render/buildings.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numbers>
#include <map>
#include <set>
#include <span>
#include <tuple>
#include <iomanip>
#include <limits>

namespace render {
namespace {

// ---- the GL subset used (GL 2.1 and GLES 2 share it) ---------------------------

using GLenum = unsigned int;
using GLuint = unsigned int;
using GLint = int;
using GLsizei = int;
using GLfloat = float;
using GLboolean = unsigned char;
using GLbitfield = unsigned int;
using GLsizeiptr = std::ptrdiff_t;
using GLchar = char;
using GLubyte = unsigned char;

enum : GLenum {
  GL_POINTS = 0,
  GL_LINES = 1,
  GL_TRIANGLES = 0x0004,
  GL_ONE = 1,
  GL_ONE_MINUS_SRC_ALPHA = 0x0303,
  GL_LESS = 0x0201,
  GL_EQUAL = 0x0202,
  GL_ALWAYS = 0x0207,
  GL_BLEND = 0x0BE2,
  GL_CULL_FACE = 0x0B44,
  GL_DEPTH_BITS = 0x0D56,
  GL_DEPTH_BUFFER_BIT = 0x0100,
  GL_DEPTH_TEST = 0x0B71,
  GL_STENCIL_TEST = 0x0B90,
  GL_SCISSOR_TEST = 0x0C11,
  GL_STENCIL_BITS = 0x0D57,
  GL_TEXTURE_2D = 0x0DE1,
  GL_UNSIGNED_BYTE = 0x1401,
  GL_FLOAT = 0x1406,
  GL_INVERT = 0x150A,
  GL_RGB = 0x1907,
  GL_RGBA = 0x1908,
  GL_KEEP = 0x1E00,
  GL_REPLACE = 0x1E01,
  GL_NEAREST = 0x2600,
  GL_LINEAR = 0x2601,
  GL_TEXTURE_MAG_FILTER = 0x2800,
  GL_TEXTURE_MIN_FILTER = 0x2801,
  GL_TEXTURE_WRAP_S = 0x2802,
  GL_TEXTURE_WRAP_T = 0x2803,
  GL_CLAMP_TO_EDGE = 0x812F,
  GL_TEXTURE0 = 0x84C0,
  GL_ARRAY_BUFFER = 0x8892,
  GL_STREAM_DRAW = 0x88E0,
  GL_FRAGMENT_SHADER = 0x8B30,
  GL_VERTEX_SHADER = 0x8B31,
  GL_COMPILE_STATUS = 0x8B81,
  GL_LINK_STATUS = 0x8B82,
  GL_PACK_ALIGNMENT = 0x0D05,
  GL_UNPACK_ALIGNMENT = 0x0CF5,
  GL_COLOR_BUFFER_BIT = 0x4000,
  GL_STENCIL_BUFFER_BIT = 0x0400,
};

#if defined(_WIN32)
#define FA18_GLAPI __stdcall
#else
#define FA18_GLAPI
#endif

struct GL {
  void (FA18_GLAPI* Viewport)(GLint, GLint, GLsizei, GLsizei);
  void (FA18_GLAPI* Scissor)(GLint, GLint, GLsizei, GLsizei);
  void (FA18_GLAPI* Enable)(GLenum);
  void (FA18_GLAPI* Disable)(GLenum);
  void (FA18_GLAPI* ClearColor)(GLfloat, GLfloat, GLfloat, GLfloat);
  void (FA18_GLAPI* ClearStencil)(GLint);
  void (FA18_GLAPI* Clear)(GLbitfield);
  void (FA18_GLAPI* ColorMask)(GLboolean, GLboolean, GLboolean, GLboolean);
  void (FA18_GLAPI* Uniform1f)(GLint, GLfloat);
  void (FA18_GLAPI* DepthFunc)(GLenum);
  void (FA18_GLAPI* DepthMask)(GLboolean);
  void (FA18_GLAPI* StencilFunc)(GLenum, GLint, GLuint);
  void (FA18_GLAPI* StencilOp)(GLenum, GLenum, GLenum);
  void (FA18_GLAPI* StencilMask)(GLuint);
  void (FA18_GLAPI* BlendFunc)(GLenum, GLenum);
  GLuint (FA18_GLAPI* CreateShader)(GLenum);
  void (FA18_GLAPI* ShaderSource)(GLuint, GLsizei, const GLchar* const*, const GLint*);
  void (FA18_GLAPI* CompileShader)(GLuint);
  void (FA18_GLAPI* GetShaderiv)(GLuint, GLenum, GLint*);
  void (FA18_GLAPI* GetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
  GLuint (FA18_GLAPI* CreateProgram)();
  void (FA18_GLAPI* AttachShader)(GLuint, GLuint);
  void (FA18_GLAPI* BindAttribLocation)(GLuint, GLuint, const GLchar*);
  void (FA18_GLAPI* LinkProgram)(GLuint);
  void (FA18_GLAPI* GetProgramiv)(GLuint, GLenum, GLint*);
  void (FA18_GLAPI* UseProgram)(GLuint);
  GLint (FA18_GLAPI* GetUniformLocation)(GLuint, const GLchar*);
  void (FA18_GLAPI* Uniform1i)(GLint, GLint);
  void (FA18_GLAPI* Uniform3f)(GLint, GLfloat, GLfloat, GLfloat);
  void (FA18_GLAPI* Uniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
  void (FA18_GLAPI* UniformMatrix3fv)(GLint, GLsizei, GLboolean, const GLfloat*);
  void (FA18_GLAPI* GenBuffers)(GLsizei, GLuint*);
  void (FA18_GLAPI* BindBuffer)(GLenum, GLuint);
  void (FA18_GLAPI* BufferData)(GLenum, GLsizeiptr, const void*, GLenum);
  void (FA18_GLAPI* EnableVertexAttribArray)(GLuint);
  void (FA18_GLAPI* DisableVertexAttribArray)(GLuint);
  void (FA18_GLAPI* VertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
  void (FA18_GLAPI* DrawArrays)(GLenum, GLint, GLsizei);
  void (FA18_GLAPI* GenTextures)(GLsizei, GLuint*);
  void (FA18_GLAPI* BindTexture)(GLenum, GLuint);
  void (FA18_GLAPI* TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum,
                                const void*);
  void (FA18_GLAPI* TexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum,
                                   const void*);
  void (FA18_GLAPI* TexParameteri)(GLenum, GLenum, GLint);
  void (FA18_GLAPI* ActiveTexture)(GLenum);
  void (FA18_GLAPI* PixelStorei)(GLenum, GLint);
  void (FA18_GLAPI* ReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);
  void (FA18_GLAPI* GetIntegerv)(GLenum, GLint*);
  const GLubyte* (FA18_GLAPI* GetString)(GLenum);
};

template <typename F>
void load(GetProc proc, F& f, const char* name, std::string& missing) {
  f = reinterpret_cast<F>(proc(name));
  if (!f) missing += std::string(missing.empty() ? "" : ", ") + name;
}

bool load_gl(GetProc p, GL& gl, std::string& err) {
  std::string m;
#define L(n) load(p, gl.n, "gl" #n, m)
  L(Viewport); L(Scissor); L(Enable); L(Disable); L(ClearColor); L(ClearStencil); L(Clear);
  L(ColorMask); L(DepthMask); L(DepthFunc); L(Uniform1f); L(StencilFunc); L(StencilOp); L(StencilMask); L(BlendFunc);
  L(CreateShader); L(ShaderSource); L(CompileShader); L(GetShaderiv); L(GetShaderInfoLog);
  L(CreateProgram); L(AttachShader); L(BindAttribLocation); L(LinkProgram); L(GetProgramiv);
  L(UseProgram); L(GetUniformLocation); L(Uniform1i); L(Uniform3f); L(Uniform4f);
  L(UniformMatrix3fv); L(GenBuffers); L(BindBuffer); L(BufferData); L(EnableVertexAttribArray);
  L(DisableVertexAttribArray); L(VertexAttribPointer); L(DrawArrays); L(GenTextures);
  L(BindTexture); L(TexImage2D); L(TexSubImage2D); L(TexParameteri); L(ActiveTexture);
  L(PixelStorei); L(ReadPixels); L(GetIntegerv); L(GetString);
#undef L
  if (!m.empty()) {
    err = "missing OpenGL functions: " + m;
    return false;
  }
  return true;
}

// ---- shaders -------------------------------------------------------------------
// Scene: v = u_m (a_pos + u_off) is view space (see display_list.hpp), and
// u_clip takes it to clip space (x, y, w).  For the window that is the
// original's projection, columns 159 - 160 x/z and rows 89 - 90 y/z of a
// 320x200 screen (x = -x/z - half a pixel, y = 0.105 + 0.9 y/z); for an eye
// of a headset its own projection.  A constant z of 0 leaves only the w > 0
// side of the frustum to clip against.

const char* kSceneVertex = R"(
#ifdef GL_ES
precision highp float;
#endif
attribute vec3 a_pos;
uniform mat3 u_m;
uniform vec3 u_off;
uniform float u_near;
uniform vec3 u_km;
#ifdef GL_ES
varying mediump vec3 v_km;
#else
varying vec3 v_km;
#endif
uniform mat3 u_clip;
void main() {
  vec3 c = u_clip * (u_m * (a_pos + u_off));
  v_km = a_pos * u_km;
  gl_PointSize = 1.0;
  // Infinite far projection only for the metric depth pass.
  gl_Position = vec4(c.xy, u_near > 0.0 ? c.z - 2.0 * u_near : 0.0, c.z);
}
)";

const char* kSceneFragment = R"(
#ifdef GL_ES
precision mediump float;
#endif
uniform vec4 u_colour;
uniform bool u_sun;
varying vec3 v_km;
const vec3 air = vec3(132.0, 180.0, 240.0) / 255.0;
uniform float u_height_km; // positive for sea, negative for sky, zero for geometry

// Ordered rounding before the 8-bit colour write. Screen coordinates keep
// the pattern stationary between presentations, including during a pause.
float bayer2(vec2 p) {
  vec2 b = mod(p, 2.0);
  return 2.0 * abs(b.x - b.y) + b.y;
}
void main() {
  if (u_sun) {
    // $43306 points towards (-8192, 14336, -8192). Chord distance
    // stays well conditioned near the centre even at mediump precision.
    // Eight rows at the standard focal length of 90 * 252/128 pixels.
    vec3 ray = normalize(v_km);
    float r = length(ray - vec3(-4.0, 7.0, -4.0) / 9.0) * 22.15;
    float mu = sqrt(max(0.0, 1.0 - r*r));
    vec3 gold = vec3(1.0, 0.60, 0.14);
    vec3 core = mix(gold, vec3(1.0, 1.0, 0.86), mu);
    float glow = 0.55 * exp(-1.6 * max(0.0, r - 1.0));
    float face = 1.0 - smoothstep(0.98, 1.02, r);
    gl_FragColor = mix(vec4(gold, 1.0) * glow, vec4(core, 1.0), face);
    return;
  }
  float distance_km = length(v_km);
  if (u_height_km > 0.0) {
    // v_km is a direction on the reflected sky mesh in this pass.
    distance_km *= u_height_km / max(abs(v_km.y), 0.0001);
  }
  // Aerial perspective keeps at least 80% of the surface contrast,
  // even at grazing incidence. Both passes use the same blue tint.
  float tint = 0.20 * (1.0 - exp(-distance_km / 8.0));
  if (u_height_km < 0.0) {
    // Match the distant surface tint at the horizon, fading with elevation.
    tint = 0.20 * (1.0 - smoothstep(0.0, 0.6, normalize(v_km).y));
  }
  // Zero alpha requests a premultiplied layer over resolved colours.
  gl_FragColor = u_colour.a == 0.0 ? vec4(air, 1.0) * tint
                                  : vec4(mix(u_colour.rgb, air, tint), 1.0);
  if (tint > 0.0) {
    vec2 p = floor(gl_FragCoord.xy);
    float threshold = (4.0 * bayer2(p) + bayer2(floor(p * 0.5)) + 0.5) / 16.0;
    gl_FragColor.rgb += vec3((threshold - 0.5) / 255.0);
  }
}
)";

const char* kImageVertex = R"(
#ifdef GL_ES
precision highp float;
#endif
attribute vec3 a_pos;
attribute vec2 a_uv;
uniform mat3 u_clip;
varying vec2 v_uv;
void main() {
  v_uv = a_uv;
  vec3 c = u_clip * a_pos;
  gl_Position = vec4(c.xy, 0.0, c.z);
}
)";

const char* kImageFragment = R"(
#ifdef GL_ES
precision mediump float;
#endif
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#endif
uniform sampler2D u_image;
uniform vec4 u_tex;  // texture size, output pixels per texel
varying vec2 v_uv;
void main() {
  // Enlarged pixels stay sharp: blend only across the last output pixel
  // between two texels (the texture is filtered linearly).
  vec2 p = v_uv * u_tex.xy - 0.5;
  vec2 i = floor(p);
  vec2 f = clamp((p - i - 0.5) * u_tex.zw + 0.5, 0.0, 1.0);
  gl_FragColor = texture2D(u_image, (i + f + 0.5) / u_tex.xy);
}
)";

struct V3 {
  double x, y, z;
};

V3 xform(const std::array<float, 9>& m, const Vec3& p) {
  return {double(m[0]) * p.x + double(m[1]) * p.y + double(m[2]) * p.z,
          double(m[3]) * p.x + double(m[4]) * p.y + double(m[5]) * p.z,
          double(m[6]) * p.x + double(m[7]) * p.y + double(m[8]) * p.z};
}

// Ear clipping of a planar polygon given in 2D; indices into `p`.
void ear_clip(const std::vector<std::pair<double, double>>& p, std::vector<int>& tris) {
  const int n = int(p.size());
  if (n < 3) return;
  std::vector<int> idx(size_t(n), 0);
  double area = 0;
  for (int i = 0; i < n; ++i) {
    idx[size_t(i)] = i;
    const auto &a = p[size_t(i)], &b = p[size_t((i + 1) % n)];
    area += a.first * b.second - b.first * a.second;
  }
  const double sign = area < 0 ? -1.0 : 1.0;
  auto cross = [&](int a, int b, int c) {
    return sign * ((p[size_t(b)].first - p[size_t(a)].first) * (p[size_t(c)].second - p[size_t(a)].second) -
                   (p[size_t(b)].second - p[size_t(a)].second) * (p[size_t(c)].first - p[size_t(a)].first));
  };
  for (int guard = 0; idx.size() > 3 && guard < 4096; ++guard) {
    bool clipped = false;
    const int m = int(idx.size());
    for (int i = 0; i < m; ++i) {
      const int a = idx[size_t((i + m - 1) % m)], b = idx[size_t(i)], c = idx[size_t((i + 1) % m)];
      if (cross(a, b, c) <= 0) continue;
      bool inside = false;
      for (int k : idx) {
        if (k == a || k == b || k == c) continue;
        if (cross(a, b, k) > 0 && cross(b, c, k) > 0 && cross(c, a, k) > 0) {
          inside = true;
          break;
        }
      }
      if (inside) continue;
      tris.insert(tris.end(), {a, b, c});
      idx.erase(idx.begin() + i);
      clipped = true;
      break;
    }
    if (!clipped) break;  // degenerate: fan the rest
  }
  for (size_t i = 1; i + 1 < idx.size(); ++i) tris.insert(tris.end(), {idx[0], idx[i], idx[i + 1]});
}

void triangulate(const std::vector<V3>& v, std::vector<std::pair<double, double>>& flat,
                 std::vector<int>& tris) {
  V3 n{0, 0, 0};
  for (size_t i = 0; i < v.size(); ++i) {
    const V3 &a = v[i], &b = v[(i + 1) % v.size()];
    n.x += (a.y - b.y) * (a.z + b.z);
    n.y += (a.z - b.z) * (a.x + b.x);
    n.z += (a.x - b.x) * (a.y + b.y);
  }
  const double nx = std::fabs(n.x), ny = std::fabs(n.y), nz = std::fabs(n.z);
  flat.clear();
  for (const V3& q : v) {
    if (nx >= ny && nx >= nz) flat.push_back({q.y, q.z});
    else if (ny >= nz) flat.push_back({q.x, q.z});
    else flat.push_back({q.x, q.y});
  }
  tris.clear();
  ear_clip(flat, tris);
}

struct Batch {
  PlaneOp op;
  GLint first = 0;
  GLsizei count = 0;
  GLenum mode = GL_TRIANGLES;
  bool ground_shadow = false;
  animation::Condition condition{};
};

struct StaticMesh {
  std::vector<V3> vertices;
  std::vector<Batch> batches;
  struct PaintedSurface {
    size_t begin, end;
    double plane;
    int side;  // 0 for the upper deck, +/-1 for outward-facing island walls
  };
  std::vector<PaintedSurface> surfaces;
};

// Enterprise S9/S10 draw each base followed by its coplanar paint.
// Identify these lists before eye transforms and screen-space expansion.
void find_carrier_paint(std::map<int, StaticMesh>& meshes) {
  for (int type : {-9, -10}) {
    auto it = meshes.find(type);
    if (it == meshes.end()) continue;
    auto& mesh = it->second;
    const auto& batches = mesh.batches;
    for (size_t i = 0; i + 1 < batches.size(); ++i) {
      const auto& base = batches[i];
      const auto& lines = batches[i + 1];
      if (base.mode != GL_TRIANGLES || lines.mode != GL_LINES) continue;
      const bool wall = base.op.set == 7 && lines.op.set == 13;
      if (!wall && base.op.set != 3) continue;
      auto coordinate = [wall](const V3& v) { return wall ? v.x : v.y; };
      const auto* v = mesh.vertices.data() + base.first;
      const double plane = coordinate(v[0]);
      auto coplanar = [&](const Batch& b) {
        const auto start = mesh.vertices.begin() + b.first;
        return std::all_of(start, start + b.count, [&](const V3& q) { return coordinate(q) == plane; });
      };
      if (!coplanar(base) || !coplanar(lines)) continue;
      size_t end = i + 2;
      int side = 0;
      if (wall) {
        // The two number panels have opposite winding in the YZ plane.
        const double nx = (v[1].y-v[0].y)*(v[2].z-v[0].z) - (v[1].z-v[0].z)*(v[2].y-v[0].y);
        side = nx > 0 ? 1 : -1;
      } else {
        while (end < batches.size() && coplanar(batches[end])) ++end;
      }
      mesh.surfaces.push_back({i, end, plane, side});
      i = end - 1;
    }
  }
}

// The viewer has undone its temporary pool shift. At every detail band
// the two shifts at -6 and -8 in render_body sum to the low nibble of
// mesh byte 6 plus the dispatch shift, which cancels in world units.
StaticMesh static_mesh(const mesh_viewer::Lod& lod, Layer layer, bool distant) {
  StaticMesh result;
  // Distant headers are six bytes. The next word is X, not a shift.
  const double unit = distant ? 256.0 : std::ldexp(256.0, -lod.scale_shift);
  std::vector<V3> v;
  std::vector<std::pair<double, double>> flat;
  std::vector<int> tris;
  using Vertices = std::vector<std::array<int32_t, 3>>;
  std::set<std::tuple<mesh_viewer::Prim::Kind, uint8_t, animation::Condition, Vertices>> seen;
  for (const auto& p : lod.prims) {
    // The disk builds asphalt by setting bit 3 on land (4 -> 12),
    // then toggles bit 1 for the paint (12 -> 14). Resolve those pens
    // explicitly so overlapping strips and repeated lists are idempotent.
    uint8_t pen = p.colour;
    if (layer == Layer::Ground && p.mask == 3 && !p.xr)
      pen = p.index(4);
    else if ((layer == Layer::Pavement || layer == Layer::Road) && p.mask == 8 && p.colour == 8 && !p.xr)
      pen = 12;
    else if (layer == Layer::Markings && p.mask == 2 && p.xr == 2)
      pen = 14;
    else if (p.mask != 15 || p.xr)
      continue;
    auto condition = p.condition;
    condition.plane[3] *= unit;
    // The offline walk follows both sides of visibility nodes. An
    // identical opaque primitive cannot pass GL_LESS a second time.
    // Pavement and paint have no depth writes, so keep their order intact.
    if (layer == Layer::Structure) {
      Vertices key;
      key.reserve(p.v.size());
      for (const auto& q : p.v) key.push_back({q.x, q.y, q.z});
      if (!seen.emplace(p.kind, pen, condition, std::move(key)).second) continue;
    }
    // Some road lists reserve coincident vertices for runtime edits.
    if (layer == Layer::Road && std::all_of(p.v.begin(), p.v.end(), [&](const auto& q) {
          return q.x == p.v.front().x && q.z == p.v.front().z;
        })) continue;
    v.clear();
    for (auto q : p.v) v.push_back({q.x * unit, q.y * unit, q.z * unit});
    const GLint first = GLint(result.vertices.size());
    GLenum mode = GL_TRIANGLES;
    if (p.kind == mesh_viewer::Prim::Poly) {
      triangulate(v, flat, tris);
      for (int i : tris) result.vertices.push_back(v[size_t(i)]);
    } else {
      mode = p.kind == mesh_viewer::Prim::Line ? GL_LINES : GL_POINTS;
      result.vertices.insert(result.vertices.end(), v.begin(), v.end());
    }
    const GLsizei count = GLsizei(result.vertices.size()) - first;
    if (!count) continue;
    if (!result.batches.empty() && result.batches.back().mode == mode &&
        result.batches.back().condition == condition && result.batches.back().op.set == pen &&
        result.batches.back().ground_shadow == p.ground_shadow)
      result.batches.back().count += count;
    else
      result.batches.push_back({{pen, uint8_t(15 ^ pen)}, first, count, mode, p.ground_shadow, condition});
  }
  return result;
}

}  // namespace

struct GlScene::Impl {
  GroundDetail detail;
  std::map<int, Cockpit> airframes;
  Cockpit cockpit;
  std::array<float, 3> panel_size{};
  GL gl{};
  GLint u_sun = -1, u_near = -1, u_km = -1, u_height_km = -1;
  bool haze = false;
  const bool audit = std::getenv("FA18_SCENE_AUDIT") != nullptr;
  size_t submitted_placements = 0;
  std::array<bool, 128> mapped{};
  std::vector<Placement> placements;
  std::map<int, StaticMesh> meshes;
  std::vector<float> occluders;
  std::vector<Batch> ground, roads, pavement, markings, faces, painted_faces;
  std::vector<size_t> surface_starts;
  void append_scenery(const Frame& frame, double x, double y, double z);
  GLuint scene_prog = 0, image_prog = 0, vbo = 0;
  GLint u_m = -1, u_off = -1, u_clip = -1, u_colour = -1, u_image = -1, u_tex = -1, u_image_clip = -1;
  struct Tex {
    GLuint id = 0;
    int w = 0, h = 0;
  };
  static constexpr int glare_slot = 4;
  Tex tex[glare_slot + 1];
  int win_w = 0, win_h = 0;
  struct WaterTri {
    double x[3], z[3];
  };
  std::vector<WaterTri> water;
  std::vector<float> buf;
  std::vector<Batch> batches;
  std::vector<uint8_t> rgba;
  Stats stats;

  // How a scene is projected: the window (the original's projection) or one
  // eye of a headset.
  struct Target {
    GLint x = 0, y = 0, w = 0, h = 0;  // viewport, GL window coordinates
    // Size in output pixels of the picture that the original's projection
    // of this frame (clip -1..1) would make: sets the stroke of the lines.
    double vw = 0, vh = 0;
    float clip[9] = {};                // view space -> clip (x, y, w), column-major
    float depth_scale = 1;  // clip w per world unit straight ahead
    // A headset's eye: where it is from the camera, in world units along
    // the axes of the frame's view space (unscaled), and the scales from the
    // frame's view space to those axes (x widen / s0, y heighten / s1, z / s2).
    bool offset = false;
    double eye[3] = {}, axis[3] = {1, 1, 1};
  };
  void expand_lines(const Target& target, const float cam[9], double width);
  void scene(const Frame& f, const uint32_t* palette, const Target& t);
  void upload(int slot, const uint32_t* argb, int w, int h, bool blend);
  void image(int slot, const float* quad, const float* clip, float sx, float sy, bool blend);
  // Projection of one eye as a matrix on eye-space vectors (x left, y up,
  // z forward), row-major.
  static void eye_projection(const EyeView& e, double out[9]);

  GLuint compile(GLenum type, const char* src, std::string& err) {
    GLuint s = gl.CreateShader(type);
    gl.ShaderSource(s, 1, &src, nullptr);
    gl.CompileShader(s);
    GLint ok = 0;
    gl.GetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char log[512] = {};
      gl.GetShaderInfoLog(s, sizeof log - 1, nullptr, log);
      err = std::string("shader: ") + log;
      return 0;
    }
    return s;
  }
  GLuint link(const char* vs, const char* fs, bool uv, std::string& err) {
    const GLuint v = compile(GL_VERTEX_SHADER, vs, err);
    const GLuint f = v ? compile(GL_FRAGMENT_SHADER, fs, err) : 0;
    if (!v || !f) return 0;
    const GLuint p = gl.CreateProgram();
    gl.AttachShader(p, v);
    gl.AttachShader(p, f);
    gl.BindAttribLocation(p, 0, "a_pos");
    if (uv) gl.BindAttribLocation(p, 1, "a_uv");
    gl.LinkProgram(p);
    GLint ok = 0;
    gl.GetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
      err = "shader program does not link";
      return 0;
    }
    return p;
  }

  void push(double x, double y, double z) {
    buf.push_back(float(x));
    buf.push_back(float(y));
    buf.push_back(float(z));
  }
  void batch(const PlaneOp& op, size_t first_float) {
    const GLint first = GLint(first_float / 3);
    const GLsizei count = GLsizei(buf.size() / 3) - first;
    if (count <= 0) return;
    if (!batches.empty() && batches.back().op == op &&
        batches.back().first + batches.back().count == first)
      batches.back().count += count;
    else
      batches.push_back({op, first, count});
  }
  void apply(const Batch& b) {
    if (b.op.copy3to2) {
      gl.StencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
      gl.StencilMask(4 | 32);
      gl.StencilFunc(GL_EQUAL, 12, 8);
      gl.DrawArrays(b.mode, b.first, b.count);
      gl.StencilFunc(GL_EQUAL, 0, 8);
      gl.DrawArrays(b.mode, b.first, b.count);
      return;
    }
    if (b.op.set | b.op.clr) {
      gl.StencilFunc(GL_ALWAYS, b.op.set, 0xFF);
      gl.StencilMask(GLuint(b.op.set | b.op.clr | 32));
      gl.StencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
      gl.DrawArrays(b.mode, b.first, b.count);
    }
    if (b.op.xr) {
      gl.StencilFunc(GL_ALWAYS, 0, 0xFF);
      gl.StencilMask(b.op.xr);
      gl.StencilOp(GL_KEEP, GL_KEEP, GL_INVERT);
      gl.DrawArrays(b.mode, b.first, b.count);
    }
  }
};

GlScene::GlScene() : p_(std::make_unique<Impl>()) {}
GlScene::~GlScene() = default;

void GlScene::set_ground_detail(GroundDetail detail) { p_->detail = std::move(detail); }

bool GlScene::set_scenery(std::vector<Placement> placements, const std::array<bool, 128>& mapped,
                           const std::vector<mesh_viewer::Model>& models, bool haze, std::string& err) {
  std::map<int, StaticMesh> meshes;
  for (const Placement& b : placements) {
    if (!b.type || meshes.contains(b.type)) continue;
    auto it = std::find_if(models.begin(), models.end(), [&](const auto& model) {
      return std::find(model.types.begin(), model.types.end(), b.type) != model.types.end();
    });
    if (it != models.end() && !it->lods.empty())
      meshes.emplace(b.type, static_mesh(it->lods.front(), layer_for(b.type), it->distant));
    if (!meshes.contains(b.type) || meshes.at(b.type).vertices.empty()) {
      err = "no supported static geometry for type " + std::to_string(b.type);
      return false;
    }
  }
  if (std::any_of(mapped.begin(), mapped.end(), [](bool enabled) { return enabled; })) {
    for (const auto& model : models) {
      if (model.lods.empty()) continue;
      for (int type : model.types) {
        if (type >= 0) continue;
        auto mesh = static_mesh(model.lods.front(), Layer::Structure, false);
        if (!mesh.vertices.empty()) meshes.emplace(type, std::move(mesh));
      }
    }
  }
  p_->mapped = mapped;
  p_->haze = haze;
  p_->placements = std::move(placements);
  find_carrier_paint(meshes);
  p_->meshes = std::move(meshes);
  return true;
}

// Store each model once in local world units. The viewer still performs
// range selection, camera-relative transforms and depth testing per frame.
bool GlScene::write_map_scenery(std::ostream& out) const {
  out << "fa18-scenery 4\n" << std::setprecision(std::numeric_limits<double>::max_digits10);
  for (const auto& [type, mesh] : p_->meshes) {
    out << "mesh " << type << ' ' << mesh.batches.size() << '\n';
    for (const auto& b : mesh.batches) {
      const char kind = b.ground_shadow ? 'S' : b.mode == GL_TRIANGLES ? 'T' : b.mode == GL_LINES ? 'L' : 'P';
      if (b.condition.mask) {
        out << "when " << b.condition.mask << ' ' << b.condition.value;
        for (double v : b.condition.plane) out << ' ' << v;
        out << ' ';
      }
      out << kind << ' ' << int(b.op.set) << ' ' << b.count << '\n';
      for (int i = 0; i < b.count; ++i) {
        const auto& v = mesh.vertices[size_t(b.first + i)];
        out << v.x << ' ' << v.y << ' ' << v.z << '\n';
      }
    }
  }
  for (const auto& b : p_->placements) {
    if (!b.type || b.yaw != 0) return false;
    out << "place " << b.type << ' ' << b.x << ' ' << b.z << '\n';
  }
  p_->detail.write(out);
  return bool(out << "end\n");
}

bool GlScene::read_map_scenery(std::istream& in) {
  std::string tag;
  int version;
  if (!(in >> tag >> version) || tag != "fa18-scenery" || (version < 1 || version > 4)) return false;
  std::map<int, StaticMesh> meshes;
  std::vector<Placement> placements;
  std::array<bool, 128> mapped{};
  GroundDetail detail;
  int remaining = 1000000;
  while (in >> tag && tag != "end") {
    if (tag == "detail") {
      if (version < 3 || !detail.empty() || !detail.read(in)) return false;
      continue;
    }
    int type;
    if (!(in >> type) || type == 0 || type < (version >= 2 ? -16 : 1) || type >= int(mapped.size())) return false;
    if (tag == "place") {
      int32_t x, z;
      if (type < 0 || !(in >> x >> z) || !meshes.contains(type) || placements.size() >= 65536) return false;
      Placement b{};
      b.type = type;
      b.x = x;
      b.z = z;
      placements.push_back(b);
      mapped[size_t(type)] = true;
      continue;
    }
    int batches;
    if (tag != "mesh" || meshes.contains(type) || !(in >> batches) ||
        batches <= 0 || batches > remaining) return false;
    auto& mesh = meshes[type];
    for (int i = 0; i < batches; ++i) {
      char kind;
      int pen, count;
      animation::Condition condition;
      if (version >= 4 && (in >> std::ws).peek() == 'w') {
        std::string keyword;
        if (!(in >> keyword >> condition.mask >> condition.value) || keyword != "when" ||
            condition.mask > 0x7ffff || (condition.value & ~condition.mask)) return false;
        for (double& v : condition.plane) if (!(in >> v) || !std::isfinite(v)) return false;
      }
      if (!(in >> kind >> pen >> count) || pen < 0 || pen > 15 ||
          count <= 0 || count > remaining) return false;
      const bool shadow = kind == 'S' && type < 0 && version >= 3;
      const int stride = (kind == 'T' || shadow) ? 3 : kind == 'L' ? 2 : kind == 'P' ? 1 : 0;
      if (!stride || count % stride) return false;
      remaining -= count;
      const GLenum mode = stride == 3 ? GL_TRIANGLES : stride == 2 ? GL_LINES : GL_POINTS;
      mesh.batches.push_back({{uint8_t(pen), uint8_t(15 ^ pen)},
                              GLint(mesh.vertices.size()), count, mode, shadow, condition});
      for (int j = 0; j < count; ++j) {
        V3 v;
        if (!(in >> v.x >> v.y >> v.z) || std::abs(v.x) > 1e12 ||
            std::abs(v.y) > 1e12 || std::abs(v.z) > 1e12) return false;
        mesh.vertices.push_back(v);
      }
    }
  }
  if (!in || tag != "end" || !(in >> std::ws).eof()) return false;
  set_ground_detail(std::move(detail));
  p_->mapped = mapped;
  p_->placements = std::move(placements);
  find_carrier_paint(meshes);
  p_->meshes = std::move(meshes);
  return true;
}

bool GlScene::has_model(int type) const { return p_->meshes.contains(type); }

bool GlScene::needs_depth() const {
  return !p_->airframes.empty() || p_->haze || !p_->placements.empty() || !p_->meshes.empty();
}

void GlScene::Impl::append_scenery(const Frame& frame, double x, double y, double z) {
  submitted_placements = 0;
  ground.clear();
  roads.clear();
  pavement.clear();
  markings.clear();
  faces.clear();
  painted_faces.clear();
  surface_starts.clear();
  for (const auto& o : frame.objects) {
    auto it = meshes.find(o.model);
    if (it == meshes.end()) continue;
    const auto& mesh = it->second;
    const auto& m = o.axes;
    auto local = [&](size_t i) {
      return (x-o.x)*m[i] + (y-o.y)*m[i+1] + (z-o.z)*m[i+2];
    };
    auto surface = mesh.surfaces.begin();
    for (size_t index = 0; index < mesh.batches.size(); ++index) {
      if (surface != mesh.surfaces.end() && index == surface->end) ++surface;
      const bool painted = surface != mesh.surfaces.end() && index >= surface->begin;
      if (painted && index != surface->begin) {
        const double facing = surface->side ? surface->side * (local(0) - surface->plane)
                                            : local(3) - surface->plane;
        if (facing <= 0) continue;
      }
      auto batch = mesh.batches[index];
      if (!batch.condition.visible(o.animation | (frame.phase << 8), local(0), local(3), local(6))) continue;
      // The $33936 lists use altitude limits of $0300 for template
      // -11 and $0a00 for aircraft. The viewer's artificial floor
      // must never rotate with, or rise above ground with, the body.
      if (batch.ground_shadow && o.y > (o.model == -11 ? 768 : 2560) * 256) continue;
      const GLint first = GLint(buf.size() / 3);
      for (int i = 0; i < batch.count; ++i) {
        const auto& v = mesh.vertices[size_t(batch.first + i)];
        const double local_y = batch.ground_shadow ? 0 : v.y;
        auto component = [&](size_t axis) {
          return m[axis] * v.x + m[axis + 3] * local_y + m[axis + 6] * v.z;
        };
        push(o.x - x + component(0), batch.ground_shadow ? -y : o.y - y + component(1),
             o.z - z + component(2));
      }
      batch.first = first;
      if (painted) {
        if (index == surface->begin) surface_starts.push_back(painted_faces.size());
        painted_faces.push_back(batch);
      } else {
        faces.push_back(batch);
      }
    }
  }
  for (const Placement& b : placements) {
    // Subtract in double precision before converting to GPU coordinates.
    const double dx = b.x * 256 - x, dz = b.z * 256 - z;
    if (std::hypot(dx, dz) > 20000 * kUnitsPerMetre) continue;
    ++submitted_placements;
    const double c = std::cos(b.yaw), sn = std::sin(b.yaw);
    if (b.type) {
      const auto& mesh = meshes.at(b.type);
      const GLint first = GLint(buf.size() / 3);
      for (const V3& v : mesh.vertices)
        push(dx + c * v.x - sn * v.z, v.y - y, dz + sn * v.x + c * v.z);
      const Layer layer = layer_for(b.type);
      auto& destination = layer == Layer::Ground ? ground : layer == Layer::Road ? roads :
                          layer == Layer::Pavement ? pavement :
                          layer == Layer::Markings ? markings : faces;
      for (auto batch : mesh.batches) {
        if (!batch.condition.visible(frame.phase << 8, -c*dx-sn*dz, y, sn*dx-c*dz)) continue;
        batch.first += first;
        destination.push_back(batch);
      }
      continue;
    }
    V3 corners[8];
    for (int i = 0; i < 8; ++i) {
      const double u = (i & 1 ? .5 : -.5) * b.width * kUnitsPerMetre;
      const double v = (i & 2 ? .5 : -.5) * b.length * kUnitsPerMetre;
      corners[i] = {dx + c*u - sn*v, (i & 4 ? b.height * kUnitsPerMetre : 0) - y,
                    dz + sn*u + c*v};
    }
    auto face = [&](int pen, int a, int j, int k, int l) {
      faces.push_back({{uint8_t(pen), uint8_t(15 ^ pen)}, GLint(buf.size()/3), 6});
      for (int i : {a, j, k, a, k, l}) push(corners[i].x, corners[i].y, corners[i].z);
    };
    face(b.wall, 0, 1, 5, 4);
    face(b.wall, 2, 3, 7, 6);
    face(b.side, 0, 2, 6, 4);
    face(b.side, 1, 3, 7, 5);
    face(b.roof, 4, 5, 7, 6);
  }
}

bool GlScene::init(GetProc proc, std::string& err) {
  Impl& s = *p_;
  if (!load_gl(proc, s.gl, err)) return false;
  GLint bits = 0;
  s.gl.GetIntegerv(GL_STENCIL_BITS, &bits);
  if (bits < 6) {
    err = "the OpenGL window needs at least six stencil bits";
    return false;
  }
  s.gl.GetIntegerv(GL_DEPTH_BITS, &bits);
  if (needs_depth() && bits < 24) {
    err = "scenery and haze require a 24-bit depth buffer";
    return false;
  }
  s.scene_prog = s.link(kSceneVertex, kSceneFragment, false, err);
  s.image_prog = s.scene_prog ? s.link(kImageVertex, kImageFragment, true, err) : 0;
  if (!s.scene_prog || !s.image_prog) return false;
  s.u_m = s.gl.GetUniformLocation(s.scene_prog, "u_m");
  s.u_km = s.gl.GetUniformLocation(s.scene_prog, "u_km");
  s.u_sun = s.gl.GetUniformLocation(s.scene_prog, "u_sun");
  s.u_height_km = s.gl.GetUniformLocation(s.scene_prog, "u_height_km");
  s.u_near = s.gl.GetUniformLocation(s.scene_prog, "u_near");
  s.u_off = s.gl.GetUniformLocation(s.scene_prog, "u_off");
  s.u_clip = s.gl.GetUniformLocation(s.scene_prog, "u_clip");
  s.u_colour = s.gl.GetUniformLocation(s.scene_prog, "u_colour");
  s.u_image = s.gl.GetUniformLocation(s.image_prog, "u_image");
  s.u_tex = s.gl.GetUniformLocation(s.image_prog, "u_tex");
  s.u_image_clip = s.gl.GetUniformLocation(s.image_prog, "u_clip");
  s.gl.GenBuffers(1, &s.vbo);
  return true;
}

void GlScene::set_terrain(const terrain::Terrain& t) {
  Impl& s = *p_;
  s.water.clear();
  auto add_tile = [&](const terrain::Tile& tile) {
    for (const terrain::Polygon& poly : tile.polys) {
      std::vector<std::pair<double, double>> v;
      for (auto& [x, z] : poly.v) v.push_back({double(x), double(z)});
      v.erase(std::unique(v.begin(), v.end()), v.end());
      if (v.size() > 1 && v.front() == v.back()) v.pop_back();
      std::vector<int> tris;
      ear_clip(v, tris);
      for (size_t i = 0; i + 2 < tris.size(); i += 3) {
        Impl::WaterTri w;
        for (int k = 0; k < 3; ++k) {
          w.x[k] = v[size_t(tris[i + size_t(k)])].first;
          w.z[k] = v[size_t(tris[i + size_t(k)])].second;
        }
        s.water.push_back(w);
      }
    }
  };
  // Inside the map (far tiles 4-5) the near grid is the detailed version.
  for (int r = 0; r < 8; ++r)
    for (int c = 0; c < 8; ++c)
      if (!(r >= 4 && r <= 5 && c >= 4 && c <= 5)) add_tile(t.far[r][c]);
  for (int r = 0; r < 32; ++r)
    for (int c = 0; c < 32; ++c) add_tile(t.near[r][c]);
}

Rect GlScene::centre_4x3(int win_w, int win_h) {
  Rect r;
  r.h = win_h;
  r.w = int(std::lround(win_h * 4.0 / 3.0));
  if (r.w > win_w) {
    r.w = win_w;
    r.h = int(std::lround(win_w * 3.0 / 4.0));
  }
  r.x = (win_w - r.w) / 2;
  r.y = (win_h - r.h) / 2;
  return r;
}

Rect GlScene::wide_area(int win_w, int win_h, float max_widen) {
  const Rect c = centre_4x3(win_w, win_h);
  Rect r = c;
  r.w = std::min(win_w, int(std::lround(double(c.w) * double(max_widen))));
  r.x = (win_w - r.w) / 2;
  return r;
}

void GlScene::begin(int win_w, int win_h) {
  Impl& s = *p_;
  const GL& gl = s.gl;
  s.win_w = win_w;
  s.win_h = win_h;
  gl.Viewport(0, 0, win_w, win_h);
  gl.Disable(GL_SCISSOR_TEST);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_CULL_FACE);
  gl.Disable(GL_STENCIL_TEST);
  gl.Disable(GL_BLEND);
  gl.DepthMask(0);
  gl.ColorMask(1, 1, 1, 1);
  gl.StencilMask(0xFF);
  gl.ClearColor(0, 0, 0, 1);
  gl.ClearStencil(0);
  gl.Clear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
}

void GlScene::draw_scene(const Frame& f, const uint32_t* palette, const Rect& area) {
  Impl& s = *p_;
  if (area.w <= 0 || area.h <= 0) return;
  Impl::Target t;
  // GL's window origin is bottom left
  t.x = area.x;
  t.y = s.win_h - area.y - area.h;
  t.w = area.w;
  t.h = area.h;
  t.vw = area.w;
  t.vh = area.h;
  const float half = float(1.0 / (320.0 * std::max(1.0, double(f.widen))));
  const float clip[9] = {-1, 0, 0, 0, 0.9f, 0, -half, 0.105f, 1};
  std::copy(clip, clip + 9, t.clip);
  t.depth_scale = f.camera.scale[2];
  s.scene(f, palette, t);
}

void GlScene::Impl::eye_projection(const EyeView& e, double out[9]) {
  const double dx = double(e.tan_right) - double(e.tan_left), dy = double(e.tan_up) - double(e.tan_down);
  const double p[9] = {-2.0 / dx, 0, -(double(e.tan_right) + double(e.tan_left)) / dx,
                       0, 2.0 / dy, -(double(e.tan_up) + double(e.tan_down)) / dy,
                       0, 0, 1};
  // P * from_head
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c) {
      double v = 0;
      for (int k = 0; k < 3; ++k) v += p[r * 3 + k] * double(e.from_head[size_t(k * 3 + c)]);
      out[r * 3 + c] = v;
    }
}

void GlScene::draw_scene_eye(const Frame& f, const uint32_t* palette, const EyeView& eye) {
  Impl& s = *p_;
  if (eye.width <= 0 || eye.height <= 0) return;
  // The frame's view space is the head's, scaled: true direction =
  // (x widen / s0, y heighten / s1, z / s2).
  const double k[3] = {double(f.widen) / double(f.camera.scale[0]), double(f.heighten) / double(f.camera.scale[1]),
                       1.0 / double(f.camera.scale[2])};
  double pe[9];
  Impl::eye_projection(eye, pe);
  Impl::Target t;
  t.w = eye.width;
  t.h = eye.height;
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c) t.clip[c * 3 + r] = float(pe[r * 3 + c] * k[c]);
  // output pixels per unit of x/z and y/z of the frame's view space, at the
  // centre of the eye's picture
  t.vw = 2.0 * double(eye.width) / (double(eye.tan_right) - double(eye.tan_left)) * k[0] / k[2];
  t.vh = 2.0 * double(eye.height) / (double(eye.tan_up) - double(eye.tan_down)) * k[1] / k[2] / 0.9;
  // Stereo: every primitive whose distance is known is seen from the eye's
  // own place.
  for (int i = 0; i < 3; ++i) {
    t.eye[i] = double(eye.pos[size_t(i)]) * double(kUnitsPerMetre);
    t.axis[i] = k[i];
    t.offset = t.offset || eye.pos[size_t(i)] != 0.f;
  }
  s.scene(f, palette, t);
}

// Keep the original stroke through 100 m, then project its width
// with perspective. Unscaled captures have zero depth and stay full size.
static double line_width_px(double near_width, double depth_metres) {
  constexpr double full_width_metres = 100.0;
  return std::max(1.0, near_width * full_width_metres / std::max(full_width_metres, depth_metres));
}

void GlScene::Impl::expand_lines(const Target& target, const float cam[9], double near_width) {
  // Expand mesh lines before the depth pass. GL implementations may
  // clamp line width to one pixel. Use the same physical stroke as the
  // captured lines, with the actual eye projection for canted VR views.

  auto row = [&](int r) {
    auto entry = [&](int c) {
      double sum = 0;
      for (int k = 0; k < 3; ++k) sum += double(target.clip[k * 3 + r]) * cam[c * 3 + k];
      return sum;
    };
    return V3{entry(0), entry(1), entry(2)};
  };
  const V3 right = row(0), up = row(1), forward = row(2);
  auto cross = [](V3 a, V3 b) {
    return V3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
  };
  auto project = [](V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
  // Dual basis for displacing a vertex in clip X/Y at constant W.
  const V3 rx = cross(up, forward), ry = cross(forward, right);
  const double det = project(right, rx);
  const double near_w = 0.5 * kUnitsPerMetre * target.depth_scale;
  auto vertex = [&](size_t index) { return V3{buf[3 * index], buf[3 * index + 1], buf[3 * index + 2]}; };
  auto expand = [&](Batch& batch) {
    if (batch.mode != GL_LINES || !det) return;
    const size_t start = buf.size() / 3;
    for (int i = 0; i < batch.count; i += 2) {
      V3 a = vertex(size_t(batch.first + i)), b = vertex(size_t(batch.first + i + 1));
      double za = project(forward, a), zb = project(forward, b);
      if (za < near_w && zb < near_w) continue;
      if (za < near_w) {
        std::swap(a, b);
        std::swap(za, zb);
      }
      if (zb < near_w) {
        const double t = (near_w - zb) / (za - zb);
        b = {std::lerp(b.x, a.x, t), std::lerp(b.y, a.y, t), std::lerp(b.z, a.z, t)};
        zb = near_w;
      }
      double dx = target.w * (project(right, b) / zb - project(right, a) / za);
      double dy = target.h * (project(up, b) / zb - project(up, a) / za);
      const double len = std::hypot(dx, dy);
      if (len < 1e-8) {
        dx = 1;
        dy = 0;
      } else {
        dx /= len;
        dy /= len;
      }
      auto corner = [&](V3 p, double depth, int end, int side) {
        const double width = line_width_px(near_width, depth / (kUnitsPerMetre * target.depth_scale));
        const double u = (end * dx - side * dy) * width * depth / (det * target.w);
        const double v = (end * dy + side * dx) * width * depth / (det * target.h);
        push(p.x + u * rx.x + v * ry.x, p.y + u * rx.y + v * ry.y, p.z + u * rx.z + v * ry.z);
      };
      corner(a, za, -1, -1);
      corner(b, zb, 1, -1);
      corner(b, zb, 1, 1);
      corner(a, za, -1, -1);
      corner(b, zb, 1, 1);
      corner(a, za, -1, 1);
    }
    batch.mode = GL_TRIANGLES;
    batch.first = GLint(start);
    batch.count = GLsizei(buf.size() / 3 - start);
  };
  for (auto* layer : {&ground, &roads, &pavement, &markings, &faces, &painted_faces})
    for (auto& batch : *layer) expand(batch);
}

void GlScene::Impl::scene(const Frame& f, const uint32_t* palette, const Target& target) {
  Impl& s = *this;
  const GL& gl = s.gl;
  s.stats = {};
  s.buf.clear();
  s.batches.clear();
  occluders.clear();
  const bool metric = haze || !placements.empty();
  const double widen = std::max(1e-3, double(f.widen)), heighten = std::max(1e-3, double(f.heighten));
  // one low-res pixel / row in the clip units of the original's projection
  // (the view is 320 * widen x 200 * heighten)
  const double px = 2.0 / (320.0 * widen), py = 2.0 / (200.0 * heighten);
  const double half = 1.0 / (320.0 * widen);  // the projector's half-pixel offset
  // a low-res position (clip units) as a view-space point at depth 1
  // Keep the painter vertices at z=1. For the depth pass unproject
  // each corner along the same ray to its anchor's scaled world depth.
  auto clip_point = [&](double cx, double cy, double depth) {
    const double x = -cx - half, y = (cy - 0.105) / 0.9;
    s.push(x, y, 1.0);
    if (metric && depth > 0) {
      occluders.push_back(float(x * depth));
      occluders.push_back(float(y * depth));
      occluders.push_back(float(depth));
    }
  };
  auto disc = [&](double cx, double cy, double depth, double rx, double ry) {
    const int seg = 32;
    for (int i = 0; i < seg; ++i) {
      const double a0 = 2 * std::numbers::pi * i / seg,
                   a1 = 2 * std::numbers::pi * (i + 1) / seg;
      clip_point(cx, cy, depth);
      clip_point(cx + rx * std::cos(a0), cy + ry * std::sin(a0), depth);
      clip_point(cx + rx * std::cos(a1), cy + ry * std::sin(a1), depth);
    }
  };
  auto quad = [&](double cx, double cy, double hx, double hy, double depth) {
    clip_point(cx - hx, cy - hy, depth);
    clip_point(cx + hx, cy - hy, depth);
    clip_point(cx + hx, cy + hy, depth);
    clip_point(cx - hx, cy - hy, depth);
    clip_point(cx + hx, cy + hy, depth);
    clip_point(cx - hx, cy + hy, depth);
  };
  // Lines are one low-res pixel wide in the original; at the window's
  // resolution a narrower stroke keeps their weight without the steps.
  const double row_px = target.vh / (200.0 * heighten);
  const double near_width = std::max(1.25, 0.6 * row_px);
  auto line = [&](V3 a, V3 b, double unit) {
    const double zmin = 1e-4 * std::max({std::fabs(a.z), std::fabs(b.z), 1e-6});
    if (a.z < zmin && b.z < zmin) return;
    if (a.z < zmin) std::swap(a, b);
    if (b.z < zmin) {
      const double t = (zmin - a.z) / (b.z - a.z);
      b = {a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), zmin};
    }
    const double ax = -a.x / a.z - half, ay = 0.105 + 0.9 * a.y / a.z;
    const double bx = -b.x / b.z - half, by = 0.105 + 0.9 * b.y / b.z;
    // Normalize in window pixels to keep width independent of orientation.
    double dx = (bx - ax) * target.vw, dy = (by - ay) * target.vh;
    const double len = std::hypot(dx, dy);
    if (len < 1e-6) {
      dx = 1;
      dy = 0;
    } else {
      dx /= len;
      dy /= len;
    }
    auto corner = [&](double x, double y, double depth, int end, int side) {
      const double width = line_width_px(near_width, depth / (kUnitsPerMetre * f.camera.scale[2]));
      clip_point(x + (end * dx - side * dy) * width / target.vw,
                 y + (end * dy + side * dx) * width / target.vh, depth);
    };
    corner(ax, ay, a.z * unit, -1, -1);
    corner(ax, ay, a.z * unit, -1, 1);
    corner(bx, by, b.z * unit, 1, 1);
    corner(ax, ay, a.z * unit, -1, -1);
    corner(bx, by, b.z * unit, 1, 1);
    corner(bx, by, b.z * unit, 1, -1);
  };

  std::vector<V3> v;
  std::vector<std::pair<double, double>> flat;
  std::vector<int> tris;
  // The original point and triangle writers modify only plane 2.
  // Project relative to each eye but select marks once about the head.
  auto ground_vertex = [&](double x, double z) {
    auto axis = [&](size_t i) {
      const auto& m = f.camera.rot;
      return (x * m[3*i] - f.camera.y * m[3*i+1] + z * m[3*i+2] - target.eye[i])
             * f.camera.scale[i];
    };
    return V3{axis(0) / widen, axis(1) / heighten, axis(2)};
  };
  auto dot = [&](double x, double z, int width) {
    const auto q = ground_vertex(x, z);
    if (q.z <= 0) return;
    const auto start = s.buf.size();
    quad(-q.x / q.z - width * half, 0.105 + 0.9 * q.y / q.z - py,
         width * half, py * 0.5, 0);
    s.batch({0, 4}, start);
  };
  auto patch = [&](double x, double z, const auto& corners, int scale) {
    const auto start = s.buf.size();
    for (size_t i = 0; i < 6; i += 2) {
      const auto q = ground_vertex(x + scale * corners[i], z + scale * corners[i+1]);
      s.push(q.x, q.y, q.z);
    }
    s.batch({0, 0, 0, true}, start);
  };
  detail.visit(f.camera.x, f.camera.y, f.camera.z, f.detail_ceiling, dot, patch);
  // Count scene inputs before clipping, including the ones behind the eye.
  size_t replaced = 0, unscaled = 0;
  std::map<uint16_t, size_t> retained;
  auto replaced_types = mapped;
  size_t moving = 0;
  for (const auto& o : f.objects) {
    if (meshes.contains(o.model)) {
      replaced_types.at(size_t(o.slot)) = true;
      ++moving;
    }
  }
  for (const Prim& p : f.prims) {
    if ((p.ground_mark && !detail.empty()) ||
        (p.object_type < replaced_types.size() && replaced_types[p.object_type])) {
      ++replaced;
      continue;
    }
    if (audit) {
      ++retained[p.object_type];
      if (p.unit <= 0) ++unscaled;
    }
    const size_t start = s.buf.size();
    v.clear();
    for (int i = 0; i < p.count; ++i) v.push_back(xform(f.refine, f.verts[p.first + size_t(i)]));
    if (target.offset && p.unit > 0) {
      // the eye in the primitive's own units, in the frame's view space
      const double u = double(p.unit);
      const V3 e{target.eye[0] / u / target.axis[0], target.eye[1] / u / target.axis[1],
                 target.eye[2] / u / target.axis[2]};
      for (V3& q : v) q = {q.x - e.x, q.y - e.y, q.z - e.z};
    }
    switch (p.kind) {
      case Prim::Poly: {
        // triangulate in the polygon's plane (it may be concave and may
        // pass behind the eye)
        triangulate(v, flat, tris);
        for (int i : tris) s.push(v[size_t(i)].x, v[size_t(i)].y, v[size_t(i)].z);
        // The polygon vertices already include the eye offset.
        if (metric && p.unit > 0)
          for (size_t i = start; i < s.buf.size(); ++i) occluders.push_back(s.buf[i] * p.unit);
        s.stats.triangles += int(tris.size() / 3);
        // The original's fill never loses a polygon: one or two pixels
        // wide or high it becomes a line or a dot ($44dfe).
        bool front = true;
        double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
        size_t lo = 0, hi = 0;
        for (size_t i = 0; i < v.size() && front; ++i) {
          if (v[i].z <= 0) { front = false; break; }
          const double cx = -v[i].x / v[i].z - half, cy = 0.105 + 0.9 * v[i].y / v[i].z;
          if (cx < x0) { x0 = cx; lo = i; }
          if (cx > x1) { x1 = cx; hi = i; }
          y0 = std::min(y0, cy);
          y1 = std::max(y1, cy);
        }
        if (front) {
          const double dx = (x1 - x0) / px, dy = (y1 - y0) / py;
          if (dx <= 1.0 && dy <= 1.0) {
            quad((x0 + x1) / 2, (y0 + y1) / 2, 0.5 * px * std::max(dx, 1.0), 0.5 * py * std::max(dy, 1.0),
                 v[0].z * p.unit);
          } else if (dx <= 1.0 || dy <= 1.0) {
            if (dy > dx) {  // tall: from the lowest to the highest vertex
              lo = hi = 0;
              for (size_t i = 1; i < v.size(); ++i) {
                if (v[i].y / v[i].z < v[lo].y / v[lo].z) lo = i;
                if (v[i].y / v[i].z > v[hi].y / v[hi].z) hi = i;
              }
            }
            line(v[lo], v[hi], p.unit);
          }
        }
        break;
      }
      case Prim::Line:
        if (v.size() == 2) line(v[0], v[1], p.unit);
        break;
      case Prim::Point:
      case Prim::Disc: {
        if (v.empty() || v[0].z <= 0) break;
        // pixel centre: column 159 - 160 x/z, row 90 - 90 y/z (one row
        // below a polygon vertex)
        double cx = -v[0].x / v[0].z - half, cy = 0.105 + 0.9 * v[0].y / v[0].z - py;
        const double depth = v[0].z * p.unit;
        if (p.kind == Prim::Disc) {
          disc(cx, cy, depth, p.radius * px, p.radius * py);
        } else {
          if (p.w == 2) cx -= 0.5 * px;  // columns x-1 and x
          if (p.h == 2) cy += 0.5 * py;
          quad(cx, cy, 0.5 * px * p.w, 0.5 * py * p.h, depth);
        }
        break;
      }
    }
    s.batch(p.op, start);
    ++s.stats.prims;
  }


  // ---- ground: water polygons at sea level, relative to the camera ----
  const size_t water_first = s.buf.size() / 3;
  double eye_world[3] = {0, 0, 0};  // the eye relative to the camera, world axes
  if (target.offset)
    for (int c = 0; c < 3; ++c)
      for (int r = 0; r < 3; ++r) eye_world[c] += double(f.camera.rot[size_t(r * 3 + c)]) * target.eye[r];
  for (const Impl::WaterTri& t : s.water) {
    for (int i = 0; i < 3; ++i)
      s.push(t.x[i] - f.camera.x - eye_world[0], -f.camera.y - eye_world[1], t.z[i] - f.camera.z - eye_world[2]);
    ++s.stats.water_triangles;
  }
  const size_t water_count = s.buf.size() / 3 - water_first;
  // sky: every direction above the horizontal, as points at infinity
  const size_t sky_first = s.buf.size() / 3;
  const double h[5][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 0}};
  for (int i = 0; i < 4; ++i) {
    s.push(0, 1, 0);
    s.push(h[i][0], 0, h[i][1]);
    s.push(h[i + 1][0], 0, h[i + 1][1]);
  }
  append_scenery(f, f.camera.x + eye_world[0], f.camera.y + eye_world[1], f.camera.z + eye_world[2]);
  float cam[9];
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c) {
      float k = f.camera.scale[size_t(r)];
      if (r == 0) k /= float(widen);
      if (r == 1) k /= float(heighten);
      cam[c * 3 + r] = f.camera.rot[size_t(r * 3 + c)] * k;  // column-major for GL
    }
  expand_lines(target, cam, near_width);
  if (audit) {
    std::fprintf(stderr, "scene-audit frame=%llu placements=%zu water_triangles=%d "
                 "captured=%zu replaced=%zu retained=%zu unscaled=%zu moving=%zu tags=",
                 static_cast<unsigned long long>(f.game_frame), submitted_placements,
                 stats.water_triangles, f.prims.size(), replaced, f.prims.size() - replaced, unscaled, moving);
    for (auto [type, count] : retained) {
      if (type == Prim::untagged) std::fprintf(stderr, " none:%zu", count);
      else std::fprintf(stderr, " %u:%zu", unsigned(type), count);
    }
    std::fprintf(stderr, "\n");
  }
  const GLint original_first = GLint(buf.size() / 3);
  const bool draw_scenery = haze || !ground.empty() || !roads.empty() || !pavement.empty() || !markings.empty() ||
                            !faces.empty() || !painted_faces.empty();
  if (draw_scenery) buf.insert(buf.end(), occluders.begin(), occluders.end());

  // Keep the palette quad in the same VBO for the subsequent haze pass.
  const GLint quad_first = GLint(buf.size() / 3);
  const double full[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
  for (auto& q : full) push(-q[0], q[1], 1.0);
  constexpr float km = 1.f / (1000.f * kUnitsPerMetre);

  // ---- draw ----
  gl.Viewport(target.x, target.y, target.w, target.h);
  gl.Scissor(target.x, target.y, target.w, target.h);
  gl.Enable(GL_SCISSOR_TEST);
  gl.Enable(GL_STENCIL_TEST);
  gl.StencilMask(0xFF);
  gl.ClearStencil(f.backdrop);
  gl.Clear(GL_STENCIL_BUFFER_BIT);
  gl.ColorMask(0, 0, 0, 0);
  gl.UseProgram(s.scene_prog);
  gl.BindBuffer(GL_ARRAY_BUFFER, s.vbo);
  gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(s.buf.size() * sizeof(float)), s.buf.data(),
                GL_STREAM_DRAW);
  gl.EnableVertexAttribArray(0);
  gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, 0, nullptr);
  // view space as built above (the original's projection inverted) -> clip
  gl.UniformMatrix3fv(s.u_clip, 1, 0, target.clip);

  // world -> view of the exact camera (row scales hold the field of view)
  gl.UniformMatrix3fv(s.u_m, 1, 0, cam);
  gl.Uniform3f(s.u_off, 0, 0, 0);
  {
    Batch w;
    if (f.water_all_planes) {
      w.op.set = uint8_t(f.water_colour & 15);
      w.op.clr = uint8_t(~f.water_colour & 15);
    } else {
      w.op.set = 2;
    }
    w.first = GLint(water_first);
    w.count = GLsizei(water_count);
    if (w.count > 0) s.apply(w);
    Batch sky;  // plane 0 set; over the open sea plane 1 is cleared as well
    // Bit 5 marks untouched sky even when a foreground face uses sky blue.
    sky.op.set = 1 | 32;
    if (f.backdrop & 2) sky.op.clr = 2;
    sky.first = GLint(sky_first);
    sky.count = 12;
    s.apply(sky);
  }
  const float ident[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
  gl.UniformMatrix3fv(s.u_m, 1, 0, ident);
  for (const Batch& b : s.batches) s.apply(b);
  s.stats.batches = int(s.batches.size());

  if (draw_scenery) {
    // Seed depth from the remaining game geometry without changing colour.
    gl.DepthMask(1);
    gl.Clear(GL_DEPTH_BUFFER_BIT);
    gl.Enable(GL_DEPTH_TEST);
    gl.Disable(GL_STENCIL_TEST);
    gl.Uniform1f(u_near, 0.5f * kUnitsPerMetre * target.depth_scale);
    gl.DrawArrays(GL_TRIANGLES, original_first, GLsizei(occluders.size() / 3));
    gl.Enable(GL_STENCIL_TEST);
    gl.UniformMatrix3fv(s.u_m, 1, 0, cam);
    if (haze) {
      // Write tinted RGB directly. Bit 4 protects these samples from
      // the four-bit palette resolve, including at multisampled edges.
      gl.ColorMask(1, 1, 1, 1);
      gl.StencilMask(16);
      gl.StencilFunc(GL_ALWAYS, 16, 16);
      gl.StencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
      gl.Uniform3f(u_km, km, km, km);
    }
    auto draw = [&](std::span<const Batch> layer) {
      for (const Batch& face : layer) {
        if (!haze) {
          apply(face);
          continue;
        }
        const uint32_t c = palette[face.op.set];
        gl.Uniform4f(u_colour, float((c >> 16) & 255) / 255.f, float((c >> 8) & 255) / 255.f,
                     float(c & 255) / 255.f, 1.f);
        gl.DrawArrays(face.mode, face.first, face.count);
      }
    };
    // These are coplanar decals. Test both against the captured scene,
    // but do not let equal-depth fragments hide later paint.
    gl.DepthMask(0);
    draw(ground);
    draw(roads);
    draw(pavement);
    draw(markings);
    gl.DepthMask(1);
    draw(faces);
    // Keep testing against the hull, island and other objects, but let
    // each base and its paint overwrite each other in list order. Commit only
    // the base surface to depth before processing another surface.
    for (size_t i = 0; i < surface_starts.size(); ++i) {
      const size_t first = surface_starts[i];
      const size_t end = i + 1 < surface_starts.size() ? surface_starts[i + 1] : painted_faces.size();
      gl.DepthMask(0);
      draw(std::span(painted_faces).subspan(first, end - first));
      gl.DepthMask(1);
      gl.StencilMask(0);
      if (haze) gl.ColorMask(0, 0, 0, 0);
      const auto& base = painted_faces[first];
      gl.DrawArrays(base.mode, base.first, base.count);
      if (haze) {
        gl.ColorMask(1, 1, 1, 1);
        gl.StencilMask(16);
      }
    }
    gl.Uniform3f(u_km, 0, 0, 0);
    gl.UniformMatrix3fv(s.u_m, 1, 0, ident);
    gl.Uniform1f(u_near, 0);
    gl.Disable(GL_DEPTH_TEST);
    gl.DepthMask(0);
  }

  // ---- palette: one pass per index ----
  gl.ColorMask(1, 1, 1, 1);
  gl.StencilMask(0);
  gl.StencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
  const float flip[9] = {-1, 0, 0, 0, 1, 0, 0, 0, 1};
  gl.UniformMatrix3fv(s.u_clip, 1, 0, flip);
  for (int i = 0; i < 16; ++i) {
    const uint32_t c = palette[i];
    gl.StencilFunc(GL_EQUAL, i, 0x1F);
    gl.Uniform4f(s.u_colour, float((c >> 16) & 255) / 255.f, float((c >> 8) & 255) / 255.f,
                 float(c & 255) / 255.f, 1.f);
    gl.DrawArrays(GL_TRIANGLES, quad_first, 6);
  }
  // Interpolate world directions on the sky hemisphere. The eye's
  // projection supplies the ray at each pixel, even across a view edge.
  gl.Enable(GL_BLEND);
  gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  gl.StencilFunc(GL_EQUAL, 32, 48);
  gl.UniformMatrix3fv(u_clip, 1, 0, target.clip);
  gl.UniformMatrix3fv(u_m, 1, 0, cam);
  gl.Uniform3f(u_km, 1, 1, 1);
  gl.Uniform1i(u_sun, 1);
  gl.DrawArrays(GL_TRIANGLES, GLint(sky_first), 12);
  gl.Uniform1i(u_sun, 0);
  gl.Uniform3f(u_km, 0, 0, 0);
  gl.UniformMatrix3fv(u_m, 1, 0, ident);
  if (haze) {
    // Reuse the depth seed to tint captured primitives after their palette
    // operations. Claim each sample once, skipping already tinted scenery.
    gl.StencilMask(16);
    gl.StencilFunc(GL_EQUAL, 0, 16);
    gl.StencilOp(GL_KEEP, GL_KEEP, GL_INVERT);
    gl.Uniform4f(u_colour, 0, 0, 0, 0);
    gl.UniformMatrix3fv(u_clip, 1, 0, target.clip);
    gl.Uniform1f(u_near, 0.5f * kUnitsPerMetre * target.depth_scale);
    // Undo projection scales to recover eye-relative distances in km.
    gl.Uniform3f(u_km, float(km * widen / f.camera.scale[0]),
                 float(km * heighten / f.camera.scale[1]), km / f.camera.scale[2]);
    gl.Enable(GL_DEPTH_TEST);
    gl.DepthFunc(GL_EQUAL);
    gl.DrawArrays(GL_TRIANGLES, original_first, GLsizei(occluders.size() / 3));
    gl.DepthFunc(GL_LESS);
    gl.Disable(GL_DEPTH_TEST);

    // Reflect the sky hemisphere about its exact horizon. Intersect each
    // eye ray with sea level in the shader, without a finite far edge.
    gl.Uniform1f(u_near, 0);
    gl.UniformMatrix3fv(u_m, 1, 0, cam);
    gl.Uniform3f(u_km, 1, 1, 1);
    gl.Uniform1f(u_height_km, -1);
    gl.DrawArrays(GL_TRIANGLES, GLint(sky_first), 12);
    const float height = float(f.camera.y + eye_world[1]) * km;
    if (height > 0) {
      for (int r = 0; r < 3; ++r) cam[3 + r] = -cam[3 + r];
      gl.UniformMatrix3fv(u_m, 1, 0, cam);
      gl.Uniform1f(u_height_km, height);
      gl.DrawArrays(GL_TRIANGLES, GLint(sky_first), 12);
    }
    gl.Uniform1f(u_height_km, 0);
    gl.Uniform3f(u_km, 0, 0, 0);
  }
  gl.Disable(GL_BLEND);
  gl.Disable(GL_STENCIL_TEST);
  gl.Disable(GL_SCISSOR_TEST);
  gl.StencilMask(0xFF);
  gl.Viewport(0, 0, s.win_w, s.win_h);
}

void GlScene::Impl::upload(int slot, const uint32_t* argb, int w, int h, bool blend) {
  Impl& s = *this;
  Tex& t = s.tex[slot];
  s.rgba.resize(size_t(w) * size_t(h) * 4);
  for (size_t i = 0; i < size_t(w) * size_t(h); ++i) {
    const uint32_t c = argb[i];
    // premultiplied alpha: filtering towards a transparent texel must not darken
    const uint32_t a = blend ? c >> 24 : 255;
    s.rgba[i * 4] = uint8_t(((c >> 16) & 255) * a / 255);
    s.rgba[i * 4 + 1] = uint8_t(((c >> 8) & 255) * a / 255);
    s.rgba[i * 4 + 2] = uint8_t((c & 255) * a / 255);
    s.rgba[i * 4 + 3] = uint8_t(a);
  }
  gl.ActiveTexture(GL_TEXTURE0);
  if (!t.id) gl.GenTextures(1, &t.id);
  gl.BindTexture(GL_TEXTURE_2D, t.id);
  gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
  if (t.w != w || t.h != h) {
    gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, s.rgba.data());
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    t.w = w;
    t.h = h;
  } else {
    gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, s.rgba.data());
  }
}

// quad: 6 vertices of x, y, z, u, v; clip: column-major; sx, sy: output
// pixels per texel (1: plain bilinear filtering).
void GlScene::Impl::image(int slot, const float* quad, const float* clip, float sx, float sy, bool blend) {
  Impl& s = *this;
  const Tex& t = s.tex[slot];
  if (!t.id) return;
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D, t.id);
  gl.UseProgram(s.image_prog);
  gl.Uniform1i(s.u_image, 0);
  gl.Uniform4f(s.u_tex, float(t.w), float(t.h), std::max(1.f, sx), std::max(1.f, sy));
  gl.UniformMatrix3fv(s.u_image_clip, 1, 0, clip);
  gl.BindBuffer(GL_ARRAY_BUFFER, s.vbo);
  gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(30 * sizeof(float)), quad, GL_STREAM_DRAW);
  gl.EnableVertexAttribArray(0);
  gl.EnableVertexAttribArray(1);
  gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, 5 * sizeof(float), nullptr);
  gl.VertexAttribPointer(1, 2, GL_FLOAT, 0, 5 * sizeof(float),
                         reinterpret_cast<const void*>(3 * sizeof(float)));
  if (blend) {
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  }
  gl.DrawArrays(GL_TRIANGLES, 0, 6);
  gl.Disable(GL_BLEND);
  gl.DisableVertexAttribArray(1);
}

void GlScene::draw_sun_glare(const Frame& f, const Rect& area) {
  if (!sun_glare_) return;
  // Use the head's forward axis before either eye's projection. The
  // angular separation from $43306 is independent of zoom and IPD.
  const auto& m = f.camera.rot;
  const double alignment = (-4.0 * m[6] + 7.0 * m[7] - 4.0 * m[8]) / 9.0;
  constexpr double rad = std::numbers::pi / 180.0;
  // Spread the fade over a wider turn and reserve full white for
  // looking at the centre, so the limb remains visible for longer.
  constexpr double outer = 22.0, inner = 1.0;
  if (alignment <= std::cos(outer * rad)) return;
  const double angle = std::acos(std::min(1.0, alignment)) / rad;
  const double t = std::clamp((outer - angle) / (outer - inner), 0.0, 1.0);
  const auto alpha = uint32_t(std::lround(255 * t * t * (3 - 2 * t)));
  const uint32_t white = (alpha << 24) | 0xffffffu;
  draw_image(Impl::glare_slot, &white, 1, 1, area, true, true);
}

void GlScene::draw_image(int slot, const uint32_t* argb, int w, int h, const Rect& dst, bool blend,
                         bool smooth) {
  Impl& s = *p_;
  if (slot < 0 || slot > Impl::glare_slot || w <= 0 || h <= 0 || dst.w <= 0 || dst.h <= 0) return;
  s.upload(slot, argb, w, h, blend);
  const float x0 = 2.f * float(dst.x) / float(s.win_w) - 1.f;
  const float x1 = 2.f * float(dst.x + dst.w) / float(s.win_w) - 1.f;
  const float y0 = 1.f - 2.f * float(dst.y) / float(s.win_h);
  const float y1 = 1.f - 2.f * float(dst.y + dst.h) / float(s.win_h);
  const float q[] = {x0, y0, 1, 0, 0, x1, y0, 1, 1, 0, x1, y1, 1, 1, 1,
                     x0, y0, 1, 0, 0, x1, y1, 1, 1, 1, x0, y1, 1, 0, 1};
  const float ident[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
  // smooth: plain bilinear; otherwise sharp enlarged pixels
  s.image(slot, q, ident, smooth ? 1.f : float(dst.w) / float(w), smooth ? 1.f : float(dst.h) / float(h),
          blend);
}

void GlScene::set_image(int slot, const uint32_t* argb, int w, int h, bool blend) {
  if (slot < 0 || slot >= Impl::glare_slot || w <= 0 || h <= 0) return;
  p_->upload(slot, argb, w, h, blend);
}

void GlScene::set_airframes(const std::vector<mesh_viewer::Model>& models) {
  p_->airframes.clear();
  // The exterior models have no interior. Place the seat at the canopy
  // apex and omit the painted glass, gear and projected ground shadow.
  for (const auto& model : models) {
    if (model.lods.empty()) continue;
    const auto& lod = model.lods.front();
    const bool twin = lod.mesh == 0x49d54;
    if (!twin && lod.mesh != 0x4dcc0) continue;
    const float unit = std::ldexp(256.f / float(kUnitsPerMetre), -lod.scale_shift);
    const int seat_z = twin ? 216 : 176;
    auto body = lod;
    std::erase_if(body.prims, [](const auto& p) {
      return p.ground_shadow || p.kind != mesh_viewer::Prim::Poly || p.colour == 3;
    });
    const auto mesh = static_mesh(body, Layer::Structure, false);
    Cockpit shell;
    for (const auto& b : mesh.batches) {
      const unsigned grey = b.op.set == 13   ? 0x858e95
                            : b.op.set == 10 ? 0x69757e
                            : b.op.set == 8  ? 0x515e68
                                             : 0x262d34;
      auto& vertices = shell.paint[grey];
      for (int i = 0; i < b.count; ++i) {
        const auto& v = mesh.vertices[size_t(b.first + i)];
        vertices.push_back({float(v.x / kUnitsPerMetre), float(v.y / kUnitsPerMetre) - 40 * unit,
                            float(v.z / kUnitsPerMetre) - float(seat_z) * unit});
      }
    }
    for (int type : model.types) p_->airframes[type] = shell;
  }
}

void GlScene::draw_screen_eye(int slot, const EyeView& eye, const std::array<float, 9>& head_from_seat,
                              const std::array<float, 3>& scale, float size, bool blend, bool console,
                              float distance, int player_model) {
  Impl& s = *p_;
  if (slot < 0 || slot >= Impl::glare_slot || !s.tex[slot].id || eye.width <= 0 || eye.height <= 0) return;
  // The 320x200 screen in the directions the original's projection gives
  // its pixels: columns 0..320 are x/z = 1..-1 and rows 0..200 are
  // (1 - 0.105) / 0.9 .. (-1 - 0.105) / 0.9 of y/z in the scaled view space.
  const float ax = size * scale[2] / scale[0], ay = size * scale[2] / scale[1];
  const float xl = ax, xr = -ax, yt = ay * (1.f - 0.105f) / 0.9f, yb = ay * (-1.f - 0.105f) / 0.9f;
  float q[] = {xl, yt, 1, 0, 0, xr, yt, 1, 1, 0, xr, yb, 1, 1, 1,
               xl, yt, 1, 0, 0, xr, yb, 1, 1, 1, xl, yb, 1, 0, 1};
  double pe[9];
  Impl::eye_projection(eye, pe);
  float clip[9];
  // At infinity the vertices are seat-space directions; at a distance they
  // are placed in head space (seat direction * distance, turned into the
  // head, minus the eye's place) and only the eye's projection remains.
  const bool near = distance > 0;
  auto place = [&](float* v) {
    if (!near) return;
    double h[3];
    for (int r = 0; r < 3; ++r) {
      h[r] = -double(eye.pos[size_t(r)]);
      for (int c = 0; c < 3; ++c) h[r] += double(head_from_seat[size_t(r * 3 + c)]) * double(v[c]) * double(distance);
    }
    for (int r = 0; r < 3; ++r) v[r] = float(h[r]);
  };
  for (int i = 0; i < 6; ++i) place(&q[i * 5]);
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c) {
      double v = 0;
      if (near) v = pe[r * 3 + c];
      else
        for (int k = 0; k < 3; ++k) v += pe[r * 3 + k] * double(head_from_seat[size_t(k * 3 + c)]);
      clip[c * 3 + r] = float(v);
    }
  // output pixels per texel where the eye looks straight at the screen
  const float sx = float(eye.width) / (eye.tan_right - eye.tan_left) * 2.f * ax / float(s.tex[slot].w);
  const float sy = float(eye.height) / (eye.tan_up - eye.tan_down) * (yt - yb) / float(s.tex[slot].h);
  s.gl.Viewport(0, 0, eye.width, eye.height);
  if (console) {
    const float depth = near ? distance : .7f;
    const std::array<float, 3> dimensions{xl * depth, yb * depth, depth};
    if (s.panel_size != dimensions) {
      s.panel_size = dimensions;
      s.cockpit.build(dimensions[0], dimensions[1], depth);
    }
    const float ident[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    const GL& gl = s.gl;
    gl.UseProgram(s.scene_prog);
    gl.Uniform3f(s.u_off, 0, 0, 0);
    gl.UniformMatrix3fv(s.u_clip, 1, 0, clip);
    gl.Uniform1f(s.u_near, .015f);
    gl.DepthMask(1);
    gl.Enable(GL_DEPTH_TEST);
    gl.BindBuffer(GL_ARRAY_BUFFER, s.vbo);
    gl.EnableVertexAttribArray(0);
    gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, 0, nullptr);
    // The closed exterior would cut through the seat. Depth-test each
    // shell internally, with the cockpit lining covering the fuselage.
    auto draw = [&](const Cockpit& mesh) {
      gl.Clear(GL_DEPTH_BUFFER_BIT);
      for (const auto& [colour, vertices] : mesh.paint) {
        gl.Uniform4f(s.u_colour, float(colour >> 16) / 255.f, float((colour >> 8) & 255) / 255.f,
                     float(colour & 255) / 255.f, 1);
        gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(vertices.size() * sizeof(Cockpit::Point)), vertices.data(),
                      GL_STREAM_DRAW);
        gl.DrawArrays(GL_TRIANGLES, 0, GLsizei(vertices.size()));
      }
    };
    float rotation[9];
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 3; ++c)
        rotation[3 * c + r] = near ? head_from_seat[size_t(3 * r + c)] : ident[3 * c + r];
    gl.UniformMatrix3fv(s.u_m, 1, 0, rotation);
    if (near) {
      float offset[3]{};
      for (int c = 0; c < 3; ++c)
        for (int r = 0; r < 3; ++r) offset[c] -= rotation[3 * c + r] * eye.pos[size_t(r)];
      gl.Uniform3f(s.u_off, offset[0], offset[1], offset[2]);
    }
    if (auto it = s.airframes.find(player_model); it != s.airframes.end()) draw(it->second);
    draw(s.cockpit);
    gl.DepthMask(0);
    gl.Disable(GL_DEPTH_TEST);
    gl.Uniform1f(s.u_near, 0);
  }
  s.image(slot, q, clip, sx, sy, blend);
}

void GlScene::set_size(int win_w, int win_h) {
  Impl& s = *p_;
  s.win_w = win_w;
  s.win_h = win_h;
  s.gl.Viewport(0, 0, win_w, win_h);
  s.gl.Disable(GL_SCISSOR_TEST);
  s.gl.Disable(GL_STENCIL_TEST);
  s.gl.ColorMask(1, 1, 1, 1);
}

bool GlScene::read_window(std::vector<uint8_t>& rgb, int win_w, int win_h) {
  Impl& s = *p_;
  if (win_w <= 0 || win_h <= 0) return false;
  std::vector<uint8_t> px(size_t(win_w) * size_t(win_h) * 4);
  s.gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
  s.gl.ReadPixels(0, 0, win_w, win_h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
  rgb.resize(size_t(win_w) * size_t(win_h) * 3);
  for (int y = 0; y < win_h; ++y)
    for (int x = 0; x < win_w; ++x) {
      const uint8_t* p = &px[(size_t(win_h - 1 - y) * size_t(win_w) + size_t(x)) * 4];
      uint8_t* o = &rgb[(size_t(y) * size_t(win_w) + size_t(x)) * 3];
      o[0] = p[0];
      o[1] = p[1];
      o[2] = p[2];
    }
  return true;
}

GlScene::Stats GlScene::last_stats() const { return p_->stats; }

}  // namespace render
