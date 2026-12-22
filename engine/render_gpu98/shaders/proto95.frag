#version 450
// The 1995 look: a palette texture, brightened or darkened through the colour map.
layout(location = 0) in vec3 uvLayer;
layout(location = 1) in vec3 color;
layout(location = 2) in vec3 viewPosition;
layout(location = 3) in vec2 light;  // in samples
layout(location = 0) out vec4 outColor;
layout(set = 2, binding = 0) uniform sampler2DArray textures;  // r = palette index
layout(set = 2, binding = 1) uniform sampler2D lightMap;       // r = brightness
layout(set = 2, binding = 2) uniform sampler2D colors;         // [brightness row][index] -> rgb
void main() {
  int index = int(texture(textures, uvLayer).r * 255.0 + 0.5);
  // The small nudge keeps an exact multiple of 8 from rounding down a row.
  float brightness = texture(lightMap, light / vec2(textureSize(lightMap, 0))).r * 255.0 + 0.01;
  outColor = vec4(texelFetch(colors, ivec2(index, min(int(brightness) >> 3, 31)), 0).rgb, 1.0);
}
