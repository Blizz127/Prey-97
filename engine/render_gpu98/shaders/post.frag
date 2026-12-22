#version 450
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;
layout(set = 2, binding = 0) uniform sampler2D scene;
layout(set = 3, binding = 0) uniform Post { vec4 params; };  // xy=scene size, z=dither16, w=crosshair (2: red)
const float bayer[16] = float[](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
void main() {
  ivec2 p = ivec2(uv * params.xy);
  vec3 c = texelFetch(scene, p, 0).rgb;
  vec2 d = abs(vec2(p) - floor(params.xy * 0.5));
  if (params.w > 0.5 && min(d.x, d.y) < 1.0 && max(d.x, d.y) > 2.0 && max(d.x, d.y) < 7.0)
    c = mix(c, params.w > 1.5 ? vec3(1.0, 0.1, 0.05) : vec3(1.0), 0.7);
  if (params.z > 0.5) {  // RGB565 with a 4x4 ordered dither
    vec3 levels = vec3(31.0, 63.0, 31.0);
    float t = (bayer[(p.y & 3) * 4 + (p.x & 3)] + 0.5) / 16.0;
    c = floor(c * levels + t) / levels;
  }
  outColor = vec4(c, 1.0);
}
