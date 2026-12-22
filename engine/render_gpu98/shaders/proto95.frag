#version 450
// [1995-verified] The 1995 look: palette textures, one brightness per 16x16 block of
// texels, and the sky. The rules, and how they were checked, are in docs/PROTOTYPE95.md.
// Unlike the program, perspective is right at every pixel, not only at every 8th.
layout(location = 0) in vec3 uvLayer;       // texels
layout(location = 1) in vec3 color;         // xy = brightness blocks this polygon has
layout(location = 2) in vec3 viewPosition;
layout(location = 3) in vec2 light;         // where they start in lightMap
layout(location = 0) out vec4 outColor;
layout(set = 2, binding = 0) uniform sampler2DArray textures;  // r = palette index
layout(set = 2, binding = 1) uniform sampler2D lightMap;       // r = colour map row
layout(set = 2, binding = 2) uniform sampler2D colors;         // [row][index] -> rgb
layout(set = 3, binding = 0) uniform Sky {
  vec4 right, down, forward;  // of the view, z up
  vec4 params;                // xy = picture size, z = sky texture, w = 1 when drawing the sky
  vec4 lens;                  // x = focal length for a 320 wide picture, y = depth where the half-size texture takes over
};
const float kFocal = 159.8;       // the program's own
const int kNeutral = 16;         // the row that leaves colours alone

vec2 skyAt(float x, float y) {
  vec3 d = x * right.xyz + y * down.xyz + kFocal * forward.xyz;
  d.z = abs(-160.0 * right.z + y * down.z + kFocal * forward.z) + 130.0 + (x + 160.0) * right.z;
  return vec2(d.x, -d.y) * 400.0 / length(d);
}

int byteOf(float unorm) { return int(unorm * 255.0 + 0.5); }

void main() {
  if (params.w > 0.5) {
    vec2 p = (floor(gl_FragCoord.xy) - floor(params.xy * 0.5)) * 320.0 / params.x * kFocal / lens.x;
    float start = floor((p.x + 160.0) / 64.0) * 64.0 - 160.0;
    ivec2 t = ivec2(floor(mix(skyAt(start, p.y), skyAt(start + 64.0, p.y), (p.x - start) / 64.0))) & 63;
    outColor = vec4(texelFetch(colors, ivec2(byteOf(texelFetch(textures, ivec3(t, int(params.z + 0.5)), 0).r), kNeutral), 0).rgb, 1.0);
    return;
  }
  int level = viewPosition.z <= lens.y ? 0 : clamp(int(floor(log2(viewPosition.z / lens.y))) + 1, 0, 6);
  ivec2 last = ivec2(color.xy + 0.5) - 1;
  ivec2 uv = clamp(ivec2(floor(uvLayer.xy)), ivec2(0), last * 16 + 15);
  int row = byteOf(texelFetch(lightMap, ivec2(light + 0.5) + (uv >> 4), 0).r);
  int index = byteOf(texelFetch(textures, ivec3((uv >> level) & (63 >> level), int(uvLayer.z + 0.5)), level).r);
  outColor = vec4(texelFetch(colors, ivec2(index, row), 0).rgb, 1.0);
}
