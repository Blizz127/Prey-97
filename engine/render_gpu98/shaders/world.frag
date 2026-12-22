#version 450
layout(location = 0) in vec3 uvLayer;
layout(location = 1) in vec3 color;
layout(location = 2) in vec3 viewPosition;
layout(location = 3) in vec2 light;  // in luxels
layout(location = 0) out vec4 outColor;
layout(set = 2, binding = 0) uniform sampler2DArray textures;  // alpha: how much it shines
layout(set = 2, binding = 1) uniform sampler2D lightMap;
layout(set = 3, binding = 0) uniform Surface {
  vec4 fogColor;
  vec4 params;         // x=fog start, y=fog end, z=alpha (-1 fire, -2 light that is only added), w=brightness
  vec4 rich;           // x=1 for everything that cards of 1998 and 1999 added, yzw=up, in the space of the view
  vec4 lightAt[4];     // moving lights, in the space of the view; w=radius
  vec4 lightColor[4];
};
const vec3 kLuma = vec3(0.30, 0.59, 0.11);
void main() {
  vec4 picture = texture(textures, uvLayer);
  vec3 baked = texture(lightMap, light / vec2(textureSize(lightMap, 0))).rgb;
  vec3 base = picture.rgb * color;
  if (params.z < 0.0) {  // fire: the brighter it is, the more it hides
    vec3 lit = min(base * baked * params.w * 2.0, vec3(1.0));
    outColor = vec4(lit, params.z < -1.5 ? 0.0 : min(max(lit.r, max(lit.g, lit.b)) * 1.3, 1.0));
    return;
  }
  float away = length(viewPosition);
  // What moves brings its light along, and its shine: only walls get the rest.
  float wall = abs(light.x - 1.5) + abs(light.y - 1.5) < 0.01 ? 0.0 : rich.x;
  vec3 across = dFdx(viewPosition), down = dFdy(viewPosition);
  vec3 n = normalize(cross(across, down));
  if (dot(n, viewPosition) > 0.0) n = -n;
  // Detail texture: close to a wall its own picture, much smaller, is laid over it.
  vec3 fine = texture(textures, vec3(uvLayer.xy * 5.3 + 0.37, uvLayer.z)).rgb;
  float mean = max(dot(textureLod(textures, vec3(0.5, 0.5, uvLayer.z), 8.0).rgb, kLuma), 0.03);
  float close = wall * clamp(1.0 - away / 5.0, 0.0, 1.0);
  base *= mix(1.0, clamp(dot(fine, kLuma) / mean, 0.45, 1.7), close * 0.5);
  // The same the other way round, for what has no pattern: light and dark patches, so that a wide
  // floor does not show that its picture repeats.
  if (wall > 0.0 && picture.a < 0.1) {
    float wide = dot(textureLod(textures, vec3(uvLayer.yx * 0.137 + 0.21, uvLayer.z), 3.0).rgb, kLuma) / mean;
    float wider = dot(textureLod(textures, vec3(uvLayer.xy * 0.043 + 0.63, uvLayer.z), 4.0).rgb, kLuma) / mean;
    base *= clamp(1.0 + (wide - 1.0) * 0.8 + (wider - 1.0) * 0.9, 0.72, 1.3);
  }
  // Embossing: the picture's own light and dark, read as height.
  float height = dot(picture.rgb, kLuma), dx = dFdx(height), dy = dFdy(height);
  vec3 r1 = cross(down, n), r2 = cross(n, across);
  float turn = dot(across, r1);
  vec3 slope = sign(turn) * (dx * r1 + dy * r2);
  vec3 bumpy = normalize(abs(turn) * n - slope * (0.035 * wall * clamp(1.0 - away / 12.0, 0.0, 1.0)) + n * 1e-9);
  vec3 lit = base * baked * params.w * 2.0;  // 2x overbright
  // Metal catches the light of the room: from above, and at a glancing angle.
  vec3 toEye = -viewPosition / max(away, 1e-4);
  float glance = pow(1.0 - clamp(dot(bumpy, toEye), 0.0, 1.0), 4.0);
  float lamp = smoothstep(0.55, 1.0, dot(reflect(-toEye, bumpy), rich.yzw));
  float shine = wall * picture.a * (0.35 + 1.3 * height);
  lit += baked * params.w * shine * (0.55 * glance + 0.40 * lamp) * mix(vec3(1.0), color, 0.5);
  for (int i = 0; i < 4; ++i) {
    vec3 to = lightAt[i].xyz - viewPosition;
    float reach = 1.0 - dot(to, to) / (lightAt[i].w * lightAt[i].w);
    if (reach <= 0.0) continue;
    vec3 l = normalize(to);
    float facing = mix(abs(dot(n, l)), max(dot(bumpy, l), 0.0), wall);
    float gleam = pow(max(dot(bumpy, normalize(l + toEye)), 0.0), 24.0) * shine * 1.6;
    lit += lightColor[i].rgb * reach * reach * (base * (0.35 + 0.65 * facing) + gleam);
  }
  lit = min(lit, vec3(1.0));
  // Distance is measured from the virtual camera, so fog is continuous through portals.
  float fog = clamp((away - params.x) / (params.y - params.x), 0.0, 1.0);
  outColor = vec4(mix(lit, fogColor.rgb, fog), params.z);
}
