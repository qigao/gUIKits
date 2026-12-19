#pragma once

namespace gUIkits::mobile::detail {
// Shared GLSL ES and Metal functions. Both consume video-range BT.2020 NCL.
inline constexpr char hdr_color[] = R"shader(
float luminance(vec3 rgb) {
  return dot(rgb, vec3(0.2627, 0.6780, 0.0593));
}

vec3 bt2020(float y, float u, float v) {
  y = (y - 64.0) / 876.0;
  u = (u - 512.0) / 896.0;
  v = (v - 512.0) / 896.0;
  return clamp(y + vec3(1.4746 * v, -0.164553 * u - 0.571353 * v,
                        1.8814 * u), 0.0, 1.0);
}

vec3 toNits(vec3 code, bool pq) {
  if (pq) {
    // ST 2084 EOTF, normalized input to absolute nits.
    vec3 v = pow(code, vec3(32.0 / 2523.0));
    return 10000.0 * pow(max(v - 3424.0/4096.0, vec3(0.0)) /
        (2413.0/128.0 - 2392.0/128.0 * v), vec3(16384.0/2610.0));
  }
  // BT.2100 inverse HLG OETF and reference 1000 nit OOTF (gamma 1.2).
  vec3 scene = chooseColor(code * code / 3.0,
      (exp((code - 0.55991073) / 0.17883277) + 0.28466892) / 12.0,
      greaterThan(code, vec3(0.5)));
  return scene * (1000.0 * pow(luminance(scene), 0.2));
}

vec3 sdr(vec3 nits) {
  float y = luminance(nits);
  // Luminance shoulder. Map 203 nit diffuse white to ~74% linear SDR.
  float gain = 1.0075 / (y + 75.0);
  float gray = clamp(y * gain, 0.0, 1.0);
  vec3 rgb = mat3(vec3(1.66049, -0.12455, -0.01815),
                  vec3(-0.58764, 1.13290, -0.10058),
                  vec3(-0.07285, -0.00835, 1.11873)) * (nits * gain);
  // Reduce chroma towards equal luminance until inside the Rec.709 gamut.
  vec3 delta = rgb - gray;
  float high = max(max(delta.r, delta.g), delta.b);
  float low = min(min(delta.r, delta.g), delta.b);
  float saturation = min(1.0, min((1.0 - gray) / max(high, 1e-6), gray / max(-low, 1e-6)));
  vec3 mapped = clamp(gray + saturation * delta, 0.0, 1.0);
  return chooseColor(12.92 * mapped, 1.055 * pow(mapped, vec3(1.0/2.4)) - 0.055,
             greaterThan(mapped, vec3(0.0031308)));
}
)shader";
} // namespace gUIkits::mobile::detail
