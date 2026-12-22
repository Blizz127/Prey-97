#version 450
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;
layout(set = 2, binding = 0) uniform sampler2D scene;
layout(set = 3, binding = 0) uniform Post {
  vec4 params;  // xy=scene size, z=dither16, w=crosshair (2: hit, 3: head hit)
  vec4 hud;     // x=health 0..1 (negative: no hud), y=rounds, z=hurt flash, w=death fade
  vec4 more;    // x=heartbeat 0..1, y=reload progress
};
const float bayer[16] = float[](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
void main() {
  ivec2 p = ivec2(uv * params.xy);
  vec3 c = texelFetch(scene, p, 0).rgb;
  vec2 d = abs(vec2(p) - floor(params.xy * 0.5));
  if (params.w > 0.5 && min(d.x, d.y) < 1.0 && max(d.x, d.y) > 2.0 && max(d.x, d.y) < 7.0)
    c = mix(c, params.w > 2.5 ? vec3(1.0, 0.75, 0.1) : params.w > 1.5 ? vec3(1.0, 0.1, 0.05) : vec3(1.0), 0.7);
  if (hud.x >= 0.0) {
    vec2 edge = abs(uv * 2.0 - 1.0);
    c = mix(c, vec3(0.6, 0.02, 0.0), hud.z * smoothstep(0.55, 1.1, max(edge.x, edge.y)) * 0.8);
    c = mix(c, vec3(0.12, 0.0, 0.0), hud.w * 0.75);
    float unit = max(floor(params.y / 240.0), 1.0);
    vec2 q = vec2(p.x, params.y - 1.0 - float(p.y)) / unit;  // from the bottom left
    if (q.y >= 8.0 && q.y < 16.0 && q.x >= 8.0 && q.x < 92.0) {
      bool frame = q.y < 9.0 || q.y >= 15.0 || q.x < 9.0 || q.x >= 91.0;
      vec3 full = mix(vec3(0.75, 0.1, 0.05), vec3(0.35, 0.7, 0.4), hud.x) * (0.65 + 0.6 * more.x);
      c = frame ? vec3(0.5) : (q.x - 9.0) / 82.0 < hud.x ? full : c * 0.35;
    }
    float s = params.x / unit - q.x - 8.0;                    // from the right
    if (q.y >= 8.0 && q.y < 16.0 && s >= 0.0 && s < 48.0 && mod(s, 8.0) < 5.0) {
      float slot = floor(s / 8.0);
      bool loaded = hud.y > 0.5 ? slot < hud.y : (slot + 1.0) / 6.0 <= more.y;
      c = loaded ? vec3(0.9, 0.75, 0.35) * (hud.y > 0.5 ? 1.0 : 0.5) : c * 0.35;
    }
  }
  if (params.z > 0.5) {  // RGB565 with a 4x4 ordered dither
    vec3 levels = vec3(31.0, 63.0, 31.0);
    float t = (bayer[(p.y & 3) * 4 + (p.x & 3)] + 0.5) / 16.0;
    c = floor(c * levels + t) / levels;
  }
  outColor = vec4(c, 1.0);
}
