#pragma once

namespace gUIkits::mobile::detail {
// GLSL ES and Metal share sensor correction and tone controls. The host
// selects an output transfer appropriate for the actual display surface.
inline constexpr char raw_color[] = R"shader(
vec3 shoulder(vec3 x) {
  return min(x, vec3(0.65)) + 0.35 * max(x - 0.65, vec3(0.0)) / max(x - 0.30, vec3(0.35));
}

vec3 rawWide(vec3 linear) {
  vec3 wide = mat3(vec3(0.627404, 0.069097, 0.016391),
                   vec3(0.329283, 0.919540, 0.088013),
                   vec3(0.043313, 0.011363, 0.895596)) * linear;
  return wide;
}

vec3 rawLinear(vec3 sensor, vec3 whiteBalance, mat3 cameraToSrgb, vec4 edits) {
  vec3 balanced = sensor * whiteBalance;
  // With negative highlights, infer a neutral lower bound only from
  // surviving channels. A fully saturated site has no remaining detail.
  vec3 clipped = clamp((sensor - 0.98) * 50.0, vec3(0.0), vec3(1.0));
  vec3 valid = 1.0 - clipped;
  float weight = dot(valid, vec3(1.0));
  if (weight > 0.001 && edits.z < 0.0) {
    float estimate = dot(balanced, valid) / weight;
    balanced += -edits.z * clipped * max(estimate - balanced, vec3(0.0));
  }
  balanced *= exp2(vec3(edits.y, 0.0, -edits.y));
  vec3 linear = max(cameraToSrgb * balanced, vec3(0.0)) * exp2(edits.x);
  float y = dot(linear, vec3(0.2126, 0.7152, 0.0722));
  linear *= exp2(1.5 * (edits.w / (1.0 + 16.0 * y) + edits.z * y / (y + 0.5)));
  return linear;
}

vec3 rawSdr(vec3 linear) {
  vec3 x = shoulder(linear);
  return chooseColor(12.92 * x, 1.055 * pow(x, vec3(1.0 / 2.4)) - 0.055,
                     greaterThan(x, vec3(0.0031308)));
}
)shader";
} // namespace gUIkits::mobile::detail
