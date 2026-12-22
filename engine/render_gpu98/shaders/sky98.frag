#version 450
// [reconstructed] Clouds drawn out along the horizon, as in the 1998 screenshots. The pattern is our own.
layout(location = 0) out vec4 outColor;
layout(set = 3, binding = 0) uniform Sky {
  vec4 right, down, forward;   // of the view, z up
  vec4 params;                 // xy = picture size, z = focal length in half widths, w = seconds
  vec4 high, low, cloud;
};
float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
float billow(vec2 p) {
  float sum = 0.0, size = 0.5;
  for (int i = 0; i < 6; ++i) {
    sum += noise(p) * size;
    p = mat2(1.6, 1.2, -1.2, 1.6) * p;
    size *= 0.5;
  }
  return sum;
}
void main() {
  vec2 p = (gl_FragCoord.xy - params.xy * 0.5) * 2.0 / params.x / params.z;
  vec3 d = normalize(p.x * right.xyz + p.y * down.xyz + forward.xyz);
  // A flat layer of clouds far above, and the same again below: the level hangs in the open.
  float rise = abs(d.z);
  vec2 at = d.xy / (rise + 0.12) * 1.3 + vec2(params.w * 0.006, 0.0) + (d.z < 0.0 ? 17.0 : 0.0);
  float bend = billow(at * 0.7 + 3.0);
  float c = billow(vec2(at.x * 0.55, at.y * 1.7) + bend * 1.6);
  float cover = smoothstep(0.38, 0.72, c), edge = smoothstep(0.55, 0.85, c);
  vec3 base = mix(low.rgb, high.rgb, smoothstep(0.0, 0.75, rise));
  vec3 color = mix(base, cloud.rgb, cover * 0.85) - edge * (cloud.rgb - base * 0.5) * 0.45;
  color = mix(color, low.rgb, exp(-rise * 9.0) * 0.8);
  outColor = vec4(max(color * (d.z < 0.0 ? 0.55 + 0.45 * exp(-rise * 4.0) : 1.0), vec3(0.0)), 1.0);
}
