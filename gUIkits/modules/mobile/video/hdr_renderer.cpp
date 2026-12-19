#include "hdr_renderer.h"
#include "hdr_color.h"
#include "raw_color.h"
#include <algorithm>
#include <android/log.h>

namespace gUIkits::mobile::detail {
namespace {
constexpr char vertex[] = R"glsl(#version 300 es
out highp vec2 pixel;
uniform int turn;
uniform bool mirror;
void main() {
  // Screen coordinates are bottom-up. Input row zero is the top.
  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
  p.y = 1.0 - p.y;
  if (mirror) p.x = 1.0 - p.x;
  if (turn == 1) p = vec2(p.y, 1.0 - p.x);
  else if (turn == 2) p = 1.0 - p;
  else if (turn == 3) p = vec2(1.0 - p.y, p.x);
  pixel = p;
}
)glsl";

constexpr char fragment[] = R"glsl(#version 300 es
precision highp float;
precision highp int;
in vec2 pixel;
uniform highp usampler2D luma;
uniform highp usampler2D chroma;
uniform bool pq;
uniform bool mapToSdr;
out vec4 color;

#define chooseColor mix
)glsl";

constexpr char main_fragment[] = R"glsl(
void main() {
  ivec2 size = textureSize(luma, 0);
  ivec2 xy = clamp(ivec2(pixel * vec2(size)), ivec2(0), size - 1);
  float y = float(texelFetch(luma, xy, 0).r >> 6u);
  vec2 uv = vec2(texelFetch(chroma, xy / 2, 0).rg >> 6u);
  vec3 rgb = bt2020(y, uv.x, uv.y);
  color = vec4(mapToSdr ? sdr(toNits(rgb, pq)) : rgb, 1.0);
}
)glsl";

// RGB16 sensor averages, before as-shot gains or display conversion.
// Match RawPreview::render for the CPU fallback. HLG white is 75% signal.
constexpr char raw_fragment[] = R"glsl(
uniform vec3 whiteBalance;
uniform mat3 cameraToSrgb;
uniform vec4 edits; // exposure in stops, warmth, highlights, shadows

vec3 encodeHlg(vec3 linear) {
  vec3 wide = rawWide(linear);
  vec3 scene = shoulder(wide * 0.26496);
  return mix(sqrt(3.0 * scene), 0.17883277 * log(max(12.0 * scene - 0.28466892,
             vec3(1e-6))) + 0.55991073, greaterThan(scene, vec3(1.0 / 12.0)));
}

void main() {
  ivec2 size = textureSize(luma, 0);
  ivec2 xy = clamp(ivec2(pixel * vec2(size)), ivec2(0), size - 1);
  vec3 sensor = vec3(texelFetch(luma, xy, 0).rgb) / 65535.0;
  vec3 linear = rawLinear(sensor, whiteBalance, cameraToSrgb, edits);
  color = vec4(mapToSdr ? rawSdr(linear) : encodeHlg(linear), 1.0);
}
)glsl";

bool compile(GLuint program, GLenum type, const char *source, bool raw = false) {
  const auto shader = glCreateShader(type);
  const char *parts[] = {source, raw ? raw_color : hdr_color, raw ? raw_fragment : main_fragment};
  glShaderSource(shader, type == GL_FRAGMENT_SHADER ? 3 : 1, parts, nullptr);
  glCompileShader(shader);
  GLint ok = 0;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
  if (ok) glAttachShader(program, shader);
  else {
    char message[512]{};
    glGetShaderInfoLog(shader, sizeof message, nullptr, message);
    __android_log_print(ANDROID_LOG_ERROR, "GuiHdr", "%s", message);
  }
  glDeleteShader(shader);
  return ok != 0;
}
} // namespace

bool HdrRenderer::init(bool raw) {
  raw_ = raw;
  program_ = glCreateProgram();
  if (!compile(program_, GL_VERTEX_SHADER, vertex) ||
      !compile(program_, GL_FRAGMENT_SHADER, fragment, raw)) return false;
  glLinkProgram(program_);
  GLint ok = 0;
  glGetProgramiv(program_, GL_LINK_STATUS, &ok);
  if (!ok) {
    char message[512]{};
    glGetProgramInfoLog(program_, sizeof message, nullptr, message);
    __android_log_print(ANDROID_LOG_ERROR, "GuiHdr", "%s", message);
    return false;
  }
  glUseProgram(program_);
  turn_ = glGetUniformLocation(program_, "turn");
  mirror_ = glGetUniformLocation(program_, "mirror");
  pq_ = glGetUniformLocation(program_, "pq");
  adjustments_ = glGetUniformLocation(program_, "edits");
  map_ = glGetUniformLocation(program_, "mapToSdr");
  glUniform1i(glGetUniformLocation(program_, "luma"), 0);
  glUniform1i(glGetUniformLocation(program_, "chroma"), 1);
  glGenTextures(2, textures_);
  glDisable(GL_DITHER);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
  glClearColor(0, 0, 0, 1);
  return glGetError() == GL_NO_ERROR;
}

HdrRenderer::~HdrRenderer() {
  glDeleteTextures(2, textures_);
  if (program_) glDeleteProgram(program_);
}

bool HdrRenderer::draw(const CameraOutput &f, int width, int height,
                       int clockwise, bool mirror, bool sdr) {
  if (raw_ || !f.is_hdr_video() || width <= 0 || height <= 0 ||
      clockwise % 90 || !program_) return false;
  const auto bytes = f.packed_size();
  if (!bytes) return false;
  const int turn = (clockwise / 90 % 4 + 4) % 4;
  const int w = f.width, h = f.height;
  VideoPlane planes[] = {f.first, f.uv};
  // Camera2 may expose split views with a truncated final Cb row.
  if ((f.cr.data && (f.cr.data != f.uv.data + 2 || f.cr.stride != f.uv.stride ||
       f.uv.bytes < size_t(h / 2 - 1) * f.uv.stride + w * 2)) || f.uv.stride % 4) {
    staging_.resize(bytes);
    if (!f.copy_to(staging_.data(), bytes)) return false;
    planes[0] = {staging_.data(), size_t(w * h * 2), w * 2};
    planes[1] = {staging_.data() + w * h * 2, size_t(w * h), w * 2};
  }
  glUseProgram(program_);
  for (int i = 0; i != 2; ++i) {
    glActiveTexture(GL_TEXTURE0 + i);
    glBindTexture(GL_TEXTURE_2D, textures_[i]);
    const GLenum format = i ? GL_RG_INTEGER : GL_RED_INTEGER;
    if (width_ != w || height_ != h) {
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      glTexImage2D(GL_TEXTURE_2D, 0, i ? GL_RG16UI : GL_R16UI, w >> i, h >> i,
                   0, format, GL_UNSIGNED_SHORT, nullptr);
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, planes[i].stride / (2 << i));
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w >> i, h >> i,
                    format, GL_UNSIGNED_SHORT, planes[i].data);
  }
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  if (glGetError() != GL_NO_ERROR) { width_ = height_ = 0; return false; }
  width_ = w;
  height_ = h;
  glUniform1i(pq_, f.encoding == CameraEncoding::P010Pq);
  return finish(width, height, turn, mirror, sdr);
}

bool HdrRenderer::upload(const RawPreview &source) {
  if (!raw_ || !program_ || !source.valid()) return false;
  glUseProgram(program_);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, textures_[0]);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16UI, source.width, source.height, 0,
               GL_RGB_INTEGER, GL_UNSIGNED_SHORT, source.rgb);
  glUniform3fv(glGetUniformLocation(program_, "whiteBalance"), 1, source.gains);
  glUniformMatrix3fv(glGetUniformLocation(program_, "cameraToSrgb"), 1, GL_FALSE, source.matrix);
  if (glGetError() != GL_NO_ERROR) { width_ = height_ = 0; return false; }
  width_ = source.width;
  height_ = source.height;
  return true;
}

bool HdrRenderer::draw_raw(const RawAdjustments &edits, int width, int height,
                           int clockwise, bool mirror, bool sdr) {
  if (!raw_ || !width_ || !edits.valid() || width <= 0 || height <= 0 || clockwise % 90)
    return false;
  glUseProgram(program_);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, textures_[0]);
  glUniform4f(adjustments_, edits.ev, edits.warmth, edits.highlights, edits.shadows);
  return finish(width, height, (clockwise / 90 % 4 + 4) % 4, mirror, sdr);
}

bool HdrRenderer::finish(int width, int height, int turn, bool mirror, bool sdr) {
  glUniform1i(turn_, turn);
  glUniform1i(mirror_, mirror);
  glUniform1i(map_, sdr);
  const int sw = turn & 1 ? height_ : width_, sh = turn & 1 ? width_ : height_;
  const double scale = std::min(double(width) / sw, double(height) / sh);
  const int vw = std::max(1, int(sw * scale + 0.5)), vh = std::max(1, int(sh * scale + 0.5));
  glClear(GL_COLOR_BUFFER_BIT);
  glViewport((width - vw) / 2, (height - vh) / 2, vw, vh);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  return glGetError() == GL_NO_ERROR;
}
} // namespace gUIkits::mobile::detail
