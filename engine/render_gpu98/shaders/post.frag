#version 450
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;
layout(set = 2, binding = 0) uniform sampler2D scene;
layout(set = 3, binding = 0) uniform Post {
  vec4 params;  // xy=scene size, z=dither16, w=crosshair (2: hit, 3: head hit)
  vec4 hud;     // x=health 0..1 (negative: no hud), y=rounds, z=hurt flash, w=death fade
  vec4 more;    // x=heartbeat 0..1, y=reload progress, z=battery 0..1 (negative: revolver, 2: no ammunition), w=seconds
  vec4 film;    // x=the black bars of a scene, 0..1
};
// The body of the 1998 meter: an outline that a bright bar scans up and down. Our own drawing.
float limb(vec2 p, vec2 a, vec2 b, float ra, float rb) {
  vec2 ab = b - a;
  float t = clamp(dot(p - a, ab) / dot(ab, ab), 0.0, 1.0);
  return length(p - a - ab * t) - mix(ra, rb, t);
}
float body(vec2 p) {  // distance to the outline of a figure 100 high, standing at the origin
  p.x = abs(p.x);
  float d = length((p - vec2(0, 92)) * vec2(1.25, 1.0)) - 7.5;
  d = min(d, limb(p, vec2(0, 80), vec2(0, 88), 3.0, 3.0));
  d = min(d, limb(p, vec2(4, 74), vec2(3, 52), 8.5, 6.0));
  d = min(d, limb(p, vec2(12, 76), vec2(19, 58), 4.0, 3.0));
  d = min(d, limb(p, vec2(19, 58), vec2(23, 42), 3.0, 2.2));
  d = min(d, limb(p, vec2(23, 42), vec2(24, 37), 2.6, 1.2));
  d = min(d, limb(p, vec2(5, 48), vec2(7, 25), 6.0, 3.8));
  d = min(d, limb(p, vec2(7, 25), vec2(7, 4), 3.8, 2.2));
  return min(d, limb(p, vec2(7, 2.5), vec2(11, 1.5), 2.2, 1.4));
}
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
    float size = params.y / 480.0;
    vec2 at = (vec2(p.x, params.y - float(p.y)) / size - vec2(32.0, 5.0)) / 1.22;
    if (at.x > -31.0 && at.x < 31.0 && at.y > -4.0 && at.y < 104.0) {
      float d = body(at);
      vec3 tone = hud.x > 0.5 ? mix(vec3(0.95, 0.85, 0.1), vec3(0.1, 0.95, 0.2), hud.x * 2.0 - 1.0) : mix(vec3(1.0, 0.08, 0.03), vec3(0.95, 0.85, 0.1), hud.x * 2.0);
      float scan = 50.0 + 50.0 * cos(more.w * 1.7), bar = exp(-pow((at.y - scan) / 3.2, 2.0));
      c += tone * exp(-abs(d) * 0.5) * 0.18;                                              // glow
      c = mix(c, tone * (0.65 + 0.35 * more.x + 0.5 * bar), smoothstep(1.3, 0.5, abs(d)));  // outline
      if (d < 0.0) c = mix(c, tone * 0.5, at.y < hud.x * 100.0 ? 0.35 : 0.0);              // what is left
      c = mix(c, tone * 1.1, bar * 0.75 * smoothstep(31.0, 24.0, abs(at.x)));
    }
    float s = params.x / unit - q.x - 8.0;                    // from the right
    if (more.z < 1.5 && q.y >= 8.0 && q.y < 16.0 && s >= 0.0 && s < 48.0 && mod(s, 8.0) < 5.0) {
      float slot = floor(s / 8.0);
      bool loaded = hud.y > 0.5 ? slot < hud.y : (slot + 1.0) / 6.0 <= more.y;
      c = more.z >= 0.0 ? mix(c * 0.35, vec3(0.25, 0.85, 1.0), clamp(more.z * 6.0 - slot, 0.0, 1.0))  // the battery
                        : loaded ? vec3(0.9, 0.75, 0.35) * (hud.y > 0.5 ? 1.0 : 0.5) : c * 0.35;
    }
  }
  if (abs(uv.y - 0.5) > 0.5 - 0.115 * film.x) c = vec3(0.0);
  if (params.z > 0.5) {  // RGB565 with a 4x4 ordered dither
    vec3 levels = vec3(31.0, 63.0, 31.0);
    float t = (bayer[(p.y & 3) * 4 + (p.x & 3)] + 0.5) / 16.0;
    c = floor(c * levels + t) / levels;
  }
  outColor = vec4(c, 1.0);
}
